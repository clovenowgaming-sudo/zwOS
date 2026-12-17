/*
 * zwOS - kernel/js/js.c
 * Mesin JavaScript: lexer, parser (recursive descent), interpreter,
 * environment (lingkup), DOM sederhana, dan built-in (print, getElementById).
 * Semua dalam C murni, tidak bergantung pada libc eksternal.
 */

#include "js.h"
#include "kernel.h"
#include "gui/gui.h"
#include "gui/font.h"
#include "fb.h"

/* ========================================================================
 *  Nilai (JS Value)
 * ======================================================================== */

static js_value js_null(void) {
	js_value v; v.type = JS_NULL; v.number = 0; v.boolean = 0;
	v.object = 0; v.string[0] = 0; return v;
}
static js_value js_number(double n) {
	js_value v = js_null(); v.type = JS_NUMBER; v.number = n; return v;
}
static js_value js_string(const char *s) {
	js_value v = js_null(); v.type = JS_STRING;
	if (s) kstrcpy(v.string, s); return v;
}
static js_value js_boolean(int b) {
	js_value v = js_null(); v.type = JS_BOOLEAN; v.boolean = b ? 1 : 0; return v;
}
static js_value js_object_val(js_object *o) {
	js_value v = js_null(); v.type = JS_OBJECT; v.object = o; return v;
}

static int js_is_truthy(js_value *v) {
	switch (v->type) {
		case JS_NULL: return 0;
		case JS_NUMBER: return v->number != 0;
		case JS_BOOLEAN: return v->boolean;
		case JS_STRING: return v->string[0] != 0;
		case JS_OBJECT: return v->object != 0;
		default: return 0;
	}
}

/* ========================================================================
 *  Objek / DOM
 * ======================================================================== */

js_object *js_dom_create_element(const char *tag, const char *id) {
	js_object *o = (js_object *)kalloc(sizeof(js_object));
	if (!o) return 0;
	kmemset(o, 0, sizeof(*o));
	if (tag) kstrcpy(o->tag, tag);
	if (id) kstrcpy(o->id, id);
	o->inner_html[0] = 0;
	o->child_count = 0;
	o->parent = 0;
	return o;
}

void js_dom_append_child(js_object *parent, js_object *child) {
	if (!parent || !child) return;
	if (parent->child_count >= JS_MAX_ELEMENTS) return;
	parent->children[parent->child_count++] = child;
	child->parent = parent;
}

void js_dom_set_inner_html(js_object *el, const char *html) {
	if (!el) return;
	kstrcpy(el->inner_html, html ? html : "");
}

/* ========================================================================
 *  Lingkup (Environment) dan variabel
 * ======================================================================== */

typedef struct js_env {
	struct js_env *outer;
	char names[JS_MAX_VARS][64];
	js_value values[JS_MAX_VARS];
	int count;
} js_env;

static js_env *env_new(js_env *outer) {
	js_env *e = (js_env *)kalloc(sizeof(js_env));
	if (!e) return 0;
	kmemset(e, 0, sizeof(*e));
	e->outer = outer;
	e->count = 0;
	return e;
}

static js_value *env_get(js_env *e, const char *name) {
	while (e) {
		for (int i = 0; i < e->count; i++)
			if (kstrcmp(e->names[i], name) == 0) return &e->values[i];
		e = e->outer;
	}
	return 0;
}

static void env_set(js_env *e, const char *name, js_value v) {
	js_value *slot = env_get(e, name);
	if (slot) { *slot = v; return; }
	if (e->count < JS_MAX_VARS) {
		kstrcpy(e->names[e->count], name);
		e->values[e->count] = v;
		e->count++;
	}
}

/* ========================================================================
 *  Fungsi & AST node
 * ======================================================================== */

typedef enum {
	ND_NULL, ND_NUM, ND_STR, ND_VAR, ND_ASSIGN, ND_DECL,
	ND_BINARY, ND_UNARY, ND_CALL, ND_IF, ND_WHILE, ND_FOR,
	ND_BLOCK, ND_RETURN, ND_FUNCTION, ND_EXPR_STMT, ND_GETELEM
} nd_type;

typedef struct nd_node nd_node;
struct nd_node {
	nd_type type;
	char op[8];
	nd_node *left, *right;
	nd_node *callee;
	nd_node *args[16];
	int arg_count;
	nd_node *cond, *then_branch, *else_branch;
	nd_node *init, *update;
	char name[64];
	char str[JS_MAX_STRING];
	char params[16][64];
	int param_count;
	double num;
	nd_node *body;
	js_object *obj;
};

#define AST_MAX_NODES 4096
static nd_node ast_pool[AST_MAX_NODES];
static int ast_count = 0;

static nd_node *ast_new(nd_type type) {
	if (ast_count >= AST_MAX_NODES) return 0;
	nd_node *n = &ast_pool[ast_count++];
	kmemset(n, 0, sizeof(*n));
	n->type = type;
	return n;
}

typedef struct js_func {
	char name[64];
	char params[16][64];
	int param_count;
	nd_node *body;
	int is_native;
	js_native_fn native;
	js_env *closure;
} js_func;

struct js_context {
	js_env *global;
	js_env *current;
	js_func funcs[JS_MAX_FUNCS];
	int func_count;
	int call_depth;
	js_object *root;
	js_value last_result;
};

/* DOM operations yang butuh lengkapnya struct js_context. */
js_object *js_dom_get_element_by_id(js_context *ctx, const char *id) {
	if (!ctx || !ctx->root || !id) return 0;
	js_object *queue[JS_MAX_ELEMENTS]; int qh = 0, qt = 0;
	queue[qt++] = ctx->root;
	while (qh < qt) {
		js_object *cur = queue[qh++];
		if (cur->id[0] && kstrcmp(cur->id, id) == 0) return cur;
		for (int i = 0; i < cur->child_count; i++)
			if (qt < JS_MAX_ELEMENTS) queue[qt++] = cur->children[i];
	}
	return 0;
}

js_object *js_dom_get_root(js_context *ctx) {
	return ctx ? ctx->root : 0;
}

static void dom_render_node(js_context *ctx, js_object *node, int *cx, int *cy) {
	(void)ctx;
	char line[JS_MAX_STRING];
	line[0] = 0;
	if (node->id[0]) {
		kstrcpy(line, "[");
		kstrcpy(line + 1, node->id);
		kstrcpy(line + 1 + kstrlen(node->id), "] ");
	}
	if (node->tag[0]) {
		kstrcpy(line + kstrlen(line), node->tag);
		kstrcpy(line + kstrlen(line), ": ");
	}
	if (node->inner_html[0]) {
		kstrcpy(line + kstrlen(line), node->inner_html);
	} else {
		kstrcpy(line + kstrlen(line), "(kosong)");
	}
	font_draw(*cx, *cy, line, C_TEXT, 1);
	*cy += 11;
	for (int i = 0; i < node->child_count; i++)
		dom_render_node(ctx, node->children[i], cx, cy);
}

void js_dom_render(js_context *ctx, int x, int y) {
	if (!ctx || !ctx->root) return;
	int cx = x, cy = y;
	dom_render_node(ctx, ctx->root, &cx, &cy);
}

/* forward */
static js_value interp_node(js_context *ctx, nd_node *n);
static js_value interp_call(js_context *ctx, nd_node *n);

js_context *js_create(void) {
	js_context *ctx = (js_context *)kalloc(sizeof(js_context));
	if (!ctx) return 0;
	kmemset(ctx, 0, sizeof(*ctx));
	ctx->global = env_new(0);
	ctx->current = ctx->global;
	ctx->call_depth = 0;
	ctx->root = js_dom_create_element("root", "__root__");
	return ctx;
}

void js_destroy(js_context *ctx) {
	if (!ctx) return;
	/* kalloc adalah bump allocator; tidak perlu free individual. */
	(void)ctx;
}

/* ========================================================================
 *  Built-in functions
 * ======================================================================== */

static js_value js_print(js_value *args, int argc) {
	for (int i = 0; i < argc; i++) {
		if (i) kputc(' ');
		switch (args[i].type) {
			case JS_NUMBER: kprintf("%g", args[i].number); break;
			case JS_STRING: kputs(args[i].string); break;
			case JS_BOOLEAN: kputs(args[i].boolean ? "true" : "false"); break;
			case JS_NULL: kputs("null"); break;
			case JS_OBJECT:
				if (args[i].object)
					kputs(args[i].object->id[0] ? args[i].object->id : args[i].object->tag);
				else kputs("object");
				break;
			default: kputs("undefined"); break;
		}
	}
	kputc('\n');
	return js_null();
}

static js_value js_get_element_by_id(js_value *args, int argc) {
	(void)argc;
	if (argc < 1) return js_null();
	return js_null(); /* penanganan spesifik di interp_call (butuh ctx) */
}

static js_value js_set_inner_html(js_value *args, int argc) {
	if (argc < 2) return js_null();
	if (args[0].type == JS_OBJECT && args[0].object) {
		const char *html = (args[1].type == JS_STRING) ? args[1].string : "";
		js_dom_set_inner_html(args[0].object, html);
	}
	return js_null();
}

/* ========================================================================
 *  Lexer
 * ======================================================================== */

typedef enum {
	TK_EOF, TK_NUM, TK_STR, TK_ID, TK_ASSIGN, TK_SEMI, TK_LPAREN, TK_RPAREN,
	TK_LBRACE, TK_RBRACE, TK_PLUS, TK_MINUS, TK_STAR, TK_SLASH,
	TK_EQ, TK_NE, TK_LT, TK_GT, TK_LE, TK_GE, TK_AND, TK_OR, TK_NOT,
	TK_COMMA, TK_DOT, TK_VAR, TK_FUNCTION, TK_IF, TK_ELSE, TK_WHILE, TK_FOR,
	TK_RETURN, TK_TRUE, TK_FALSE, TK_NULL
} tk_type;

typedef struct { tk_type type; char text[128]; double num; } tk_token;

typedef struct { const char *p; tk_token cur; } js_lexer;

static int is_id_start(char c) { return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_'||c=='$'; }
static int is_id_char(char c) { return is_id_start(c)||(c>='0'&&c<='9'); }

static void lexer_next(js_lexer *lx) {
	while (*lx->p == ' ' || *lx->p == '\t' || *lx->p == '\n' || *lx->p == '\r' || *lx->p == '\v' || *lx->p == '\f')
		lx->p++;
	lx->cur.text[0] = 0;
	lx->cur.num = 0;
	char c = *lx->p;
	if (c == 0) { lx->cur.type = TK_EOF; return; }
	if (c == '"' || c == '\'') {
		char q = c; lx->p++;
		int i = 0;
		while (*lx->p && *lx->p != q && i < 127) {
			if (*lx->p == '\\' && lx->p[1]) { lx->p++; lx->cur.text[i++] = *lx->p++; }
			else lx->cur.text[i++] = *lx->p++;
		}
		lx->cur.text[i] = 0;
		if (*lx->p) lx->p++;
		lx->cur.type = TK_STR; return;
	}
	if (c >= '0' && c <= '9') {
		char buf[64]; int i = 0;
		while (*lx->p >= '0' && *lx->p <= '9' && i < 63) buf[i++] = *lx->p++;
		if (*lx->p == '.') { buf[i++] = '.'; lx->p++;
			while (*lx->p >= '0' && *lx->p <= '9' && i < 63) buf[i++] = *lx->p++; }
		buf[i] = 0; lx->cur.num = kstrtod(buf);
		lx->cur.type = TK_NUM; return;
	}
	if (is_id_start(c)) {
		int i = 0;
		while (is_id_char(*lx->p) && i < 127) lx->cur.text[i++] = *lx->p++;
		lx->cur.text[i] = 0;
		if (kstrcmp(lx->cur.text, "var") == 0) lx->cur.type = TK_VAR;
		else if (kstrcmp(lx->cur.text, "function") == 0) lx->cur.type = TK_FUNCTION;
		else if (kstrcmp(lx->cur.text, "if") == 0) lx->cur.type = TK_IF;
		else if (kstrcmp(lx->cur.text, "else") == 0) lx->cur.type = TK_ELSE;
		else if (kstrcmp(lx->cur.text, "while") == 0) lx->cur.type = TK_WHILE;
		else if (kstrcmp(lx->cur.text, "for") == 0) lx->cur.type = TK_FOR;
		else if (kstrcmp(lx->cur.text, "return") == 0) lx->cur.type = TK_RETURN;
		else if (kstrcmp(lx->cur.text, "true") == 0) lx->cur.type = TK_TRUE;
		else if (kstrcmp(lx->cur.text, "false") == 0) lx->cur.type = TK_FALSE;
		else if (kstrcmp(lx->cur.text, "null") == 0) lx->cur.type = TK_NULL;
		else lx->cur.type = TK_ID;
		return;
	}
	lx->p++;
	switch (c) {
		case '=': if (*lx->p=='='){lx->p++;lx->cur.type=TK_EQ;} else lx->cur.type=TK_ASSIGN; break;
		case ';': lx->cur.type=TK_SEMI; break;
		case '(': lx->cur.type=TK_LPAREN; break;
		case ')': lx->cur.type=TK_RPAREN; break;
		case '{': lx->cur.type=TK_LBRACE; break;
		case '}': lx->cur.type=TK_RBRACE; break;
		case '+': lx->cur.type=TK_PLUS; break;
		case '-': lx->cur.type=TK_MINUS; break;
		case '*': lx->cur.type=TK_STAR; break;
		case '/': lx->cur.type=TK_SLASH; break;
		case '!': if (*lx->p=='='){lx->p++;lx->cur.type=TK_NE;} else lx->cur.type=TK_NOT; break;
		case '<': if (*lx->p=='='){lx->p++;lx->cur.type=TK_LE;} else lx->cur.type=TK_LT; break;
		case '>': if (*lx->p=='='){lx->p++;lx->cur.type=TK_GE;} else lx->cur.type=TK_GT; break;
		case '&': if (*lx->p=='&'){lx->p++;lx->cur.type=TK_AND;} break;
		case '|': if (*lx->p=='|'){lx->p++;lx->cur.type=TK_OR;} break;
		case ',': lx->cur.type=TK_COMMA; break;
		case '.': lx->cur.type=TK_DOT; break;
		default: lx->cur.type=TK_EOF; break;
	}
}

/* ========================================================================
 *  Parser
 * ======================================================================== */

static int prec_of(tk_type t) {
	switch (t) {
		case TK_OR: return 1;
		case TK_AND: return 2;
		case TK_EQ: case TK_NE: return 3;
		case TK_LT: case TK_GT: case TK_LE: case TK_GE: return 4;
		case TK_PLUS: case TK_MINUS: return 5;
		case TK_STAR: case TK_SLASH: return 6;
		default: return 0;
	}
}

typedef struct { js_lexer lx; } js_parser;

static void parser_init(js_parser *p, const char *src) {
	p->lx.p = src;
	lexer_next(&p->lx);
}

static nd_node *parse_primary(js_parser *p);
static nd_node *parse_expression(js_parser *p, int min_prec);
static nd_node *parse_statement(js_parser *p);
static nd_node *parse_block(js_parser *p);

static nd_node *parse_primary(js_parser *p) {
	tk_type t = p->lx.cur.type;
	if (t == TK_NUM) {
		nd_node *n = ast_new(ND_NUM); n->num = p->lx.cur.num;
		lexer_next(&p->lx); return n;
	}
	if (t == TK_STR) {
		nd_node *n = ast_new(ND_STR); kstrcpy(n->str, p->lx.cur.text);
		lexer_next(&p->lx); return n;
	}
	if (t == TK_TRUE) { lexer_next(&p->lx); nd_node *n = ast_new(ND_NUM); n->num = 1; return n; }
	if (t == TK_FALSE) { lexer_next(&p->lx); nd_node *n = ast_new(ND_NUM); n->num = 0; return n; }
	if (t == TK_NULL) { lexer_next(&p->lx); return ast_new(ND_NULL); }
	if (t == TK_ID) {
		char name[64]; kstrcpy(name, p->lx.cur.text);
		lexer_next(&p->lx);
		if (p->lx.cur.type == TK_LPAREN) {
			lexer_next(&p->lx);
			nd_node *n = ast_new(ND_CALL); kstrcpy(n->name, name);
			if (p->lx.cur.type != TK_RPAREN) {
				for (;;) {
					nd_node *arg = parse_expression(p, 0);
					if (n->arg_count < 16) n->args[n->arg_count++] = arg;
					if (p->lx.cur.type == TK_COMMA) { lexer_next(&p->lx); continue; }
					break;
				}
			}
			if (p->lx.cur.type == TK_RPAREN) lexer_next(&p->lx);
			return n;
		}
		if (p->lx.cur.type == TK_DOT) {
			lexer_next(&p->lx);
			nd_node *n = ast_new(ND_GETELEM);
			nd_node *obj = ast_new(ND_VAR); kstrcpy(obj->name, name);
			n->left = obj;
			if (p->lx.cur.type == TK_ID) { kstrcpy(n->str, p->lx.cur.text); lexer_next(&p->lx); }
			if (p->lx.cur.type == TK_LPAREN) {
				n->type = ND_CALL;
				lexer_next(&p->lx);
				if (p->lx.cur.type != TK_RPAREN) {
					for (;;) {
						nd_node *arg = parse_expression(p, 0);
						if (n->arg_count < 16) n->args[n->arg_count++] = arg;
						if (p->lx.cur.type == TK_COMMA) { lexer_next(&p->lx); continue; }
						break;
					}
				}
				if (p->lx.cur.type == TK_RPAREN) lexer_next(&p->lx);
			}
			return n;
		}
		nd_node *n = ast_new(ND_VAR); kstrcpy(n->name, name); return n;
	}
	if (t == TK_LPAREN) {
		lexer_next(&p->lx);
		nd_node *n = parse_expression(p, 0);
		if (p->lx.cur.type == TK_RPAREN) lexer_next(&p->lx);
		return n;
	}
	return 0;
}

static nd_node *parse_expression(js_parser *p, int min_prec) {
	nd_node *left = parse_primary(p);
	if (!left) return 0;
	while (1) {
		tk_type t = p->lx.cur.type;
		int pr = prec_of(t);
		if (pr < min_prec) break;
		lexer_next(&p->lx);
		nd_node *right = parse_expression(p, pr + 1);
		if (!right) break;
		nd_node *n = ast_new(ND_BINARY);
		if (t == TK_PLUS) kstrcpy(n->op, "+");
		else if (t == TK_MINUS) kstrcpy(n->op, "-");
		else if (t == TK_STAR) kstrcpy(n->op, "*");
		else if (t == TK_SLASH) kstrcpy(n->op, "/");
		else if (t == TK_EQ) kstrcpy(n->op, "==");
		else if (t == TK_NE) kstrcpy(n->op, "!=");
		else if (t == TK_LT) kstrcpy(n->op, "<");
		else if (t == TK_GT) kstrcpy(n->op, ">");
		else if (t == TK_LE) kstrcpy(n->op, "<=");
		else if (t == TK_GE) kstrcpy(n->op, ">=");
		else if (t == TK_AND) kstrcpy(n->op, "&&");
		else if (t == TK_OR) kstrcpy(n->op, "||");
		else kstrcpy(n->op, "?");
		n->left = left; n->right = right;
		left = n;
	}
	return left;
}

static nd_node *parse_statement(js_parser *p) {
	tk_type t = p->lx.cur.type;
	if (t == TK_VAR) {
		lexer_next(&p->lx);
		nd_node *n = ast_new(ND_DECL);
		if (p->lx.cur.type == TK_ID) { kstrcpy(n->name, p->lx.cur.text); lexer_next(&p->lx); }
		if (p->lx.cur.type == TK_ASSIGN) { lexer_next(&p->lx); n->right = parse_expression(p, 0); }
		if (p->lx.cur.type == TK_SEMI) lexer_next(&p->lx);
		return n;
	}
	if (t == TK_IF) {
		lexer_next(&p->lx);
		nd_node *n = ast_new(ND_IF);
		if (p->lx.cur.type == TK_LPAREN) { lexer_next(&p->lx); n->cond = parse_expression(p, 0); if (p->lx.cur.type == TK_RPAREN) lexer_next(&p->lx); }
		n->then_branch = parse_statement(p);
		if (p->lx.cur.type == TK_ELSE) { lexer_next(&p->lx); n->else_branch = parse_statement(p); }
		return n;
	}
	if (t == TK_WHILE) {
		lexer_next(&p->lx);
		nd_node *n = ast_new(ND_WHILE);
		if (p->lx.cur.type == TK_LPAREN) { lexer_next(&p->lx); n->cond = parse_expression(p, 0); if (p->lx.cur.type == TK_RPAREN) lexer_next(&p->lx); }
		n->then_branch = parse_statement(p);
		return n;
	}
	if (t == TK_FOR) {
		lexer_next(&p->lx);
		nd_node *n = ast_new(ND_FOR);
		if (p->lx.cur.type == TK_LPAREN) { lexer_next(&p->lx);
			if (p->lx.cur.type != TK_SEMI) n->init = parse_statement(p);
			else lexer_next(&p->lx);
			if (p->lx.cur.type != TK_SEMI) n->cond = parse_expression(p, 0);
			else lexer_next(&p->lx);
			if (p->lx.cur.type != TK_RPAREN) n->update = parse_expression(p, 0);
			if (p->lx.cur.type == TK_RPAREN) lexer_next(&p->lx);
		}
		n->then_branch = parse_statement(p);
		return n;
	}
	if (t == TK_FUNCTION) {
		lexer_next(&p->lx);
		nd_node *n = ast_new(ND_FUNCTION);
		if (p->lx.cur.type == TK_ID) { kstrcpy(n->name, p->lx.cur.text); lexer_next(&p->lx); }
		if (p->lx.cur.type == TK_LPAREN) { lexer_next(&p->lx);
			while (p->lx.cur.type == TK_ID && n->param_count < 16) {
				kstrcpy(n->params[n->param_count], p->lx.cur.text);
				n->param_count++;
				lexer_next(&p->lx);
				if (p->lx.cur.type == TK_COMMA) { lexer_next(&p->lx); continue; }
				break;
			}
			if (p->lx.cur.type == TK_RPAREN) lexer_next(&p->lx);
		}
		n->body = parse_block(p);
		return n;
	}
	if (t == TK_RETURN) {
		lexer_next(&p->lx);
		nd_node *n = ast_new(ND_RETURN);
		if (p->lx.cur.type != TK_SEMI && p->lx.cur.type != TK_RBRACE)
			n->right = parse_expression(p, 0);
		if (p->lx.cur.type == TK_SEMI) lexer_next(&p->lx);
		return n;
	}
	if (t == TK_LBRACE) return parse_block(p);
	nd_node *n = ast_new(ND_EXPR_STMT);
	n->right = parse_expression(p, 0);
	if (p->lx.cur.type == TK_SEMI) lexer_next(&p->lx);
	return n;
}

static nd_node *parse_block(js_parser *p) {
	lexer_next(&p->lx); /* { */
	nd_node *n = ast_new(ND_BLOCK);
	while (p->lx.cur.type != TK_RBRACE && p->lx.cur.type != TK_EOF) {
		nd_node *s = parse_statement(p);
		if (!s) break;
		if (n->arg_count < 16) n->args[n->arg_count++] = s;
	}
	if (p->lx.cur.type == TK_RBRACE) lexer_next(&p->lx);
	return n;
}

static nd_node *parse_program(js_parser *p) {
	nd_node *n = ast_new(ND_BLOCK);
	while (p->lx.cur.type != TK_EOF) {
		nd_node *s = parse_statement(p);
		if (!s) break;
		if (n->arg_count < 16) n->args[n->arg_count++] = s;
	}
	return n;
}

/* ========================================================================
 *  Interpreter
 * ======================================================================== */

static js_value interp_binop(const char *op, js_value a, js_value b) {
	/* String concatenation with "+". */
	if (kstrcmp(op, "+") == 0 && (a.type == JS_STRING || b.type == JS_STRING)) {
		char out[JS_MAX_STRING * 2]; out[0] = 0;
		if (a.type == JS_STRING) kstrcpy(out, a.string);
		else { char t[32]; kstrcpy(t, ""); /* number -> string (sederhana) */ }
		if (b.type == JS_STRING) kstrcpy(out + kstrlen(out), b.string);
		return js_string(out);
	}
	if (a.type != JS_NUMBER || b.type != JS_NUMBER) return js_null();
	double x = a.number, y = b.number, r = 0;
	if (kstrcmp(op, "+") == 0) r = x + y;
	else if (kstrcmp(op, "-") == 0) r = x - y;
	else if (kstrcmp(op, "*") == 0) r = x * y;
	else if (kstrcmp(op, "/") == 0) r = (y != 0) ? x / y : 0;
	else if (kstrcmp(op, "==") == 0) return js_boolean(x == y);
	else if (kstrcmp(op, "!=") == 0) return js_boolean(x != y);
	else if (kstrcmp(op, "<") == 0) return js_boolean(x < y);
	else if (kstrcmp(op, ">") == 0) return js_boolean(x > y);
	else if (kstrcmp(op, "<=") == 0) return js_boolean(x <= y);
	else if (kstrcmp(op, ">=") == 0) return js_boolean(x >= y);
	else if (kstrcmp(op, "&&") == 0) return js_boolean(js_is_truthy(&a) && js_is_truthy(&b));
	else if (kstrcmp(op, "||") == 0) return js_boolean(js_is_truthy(&a) || js_is_truthy(&b));
	return js_number(r);
}

static js_value interp_node(js_context *ctx, nd_node *n) {
	if (!n) return js_null();
	switch (n->type) {
		case ND_NULL: return js_null();
		case ND_NUM: return js_number(n->num);
		case ND_STR: return js_string(n->str);
		case ND_VAR: {
			js_value *v = env_get(ctx->current, n->name);
			return v ? *v : js_null();
		}
		case ND_ASSIGN: {
			js_value v = interp_node(ctx, n->right);
			env_set(ctx->current, n->name, v);
			return v;
		}
		case ND_DECL: {
			js_value v = n->right ? interp_node(ctx, n->right) : js_null();
			env_set(ctx->current, n->name, v);
			return v;
		}
		case ND_BINARY: {
			js_value a = interp_node(ctx, n->left);
			js_value b = interp_node(ctx, n->right);
			return interp_binop(n->op, a, b);
		}
		case ND_UNARY: {
			js_value v = interp_node(ctx, n->right);
			if (kstrcmp(n->op, "!") == 0) return js_boolean(!js_is_truthy(&v));
			if (kstrcmp(n->op, "-") == 0) return js_number(-v.number);
			return v;
		}
		case ND_BLOCK: {
			js_value last = js_null();
			for (int i = 0; i < n->arg_count; i++)
				last = interp_node(ctx, n->args[i]);
			return last;
		}
		case ND_EXPR_STMT: return interp_node(ctx, n->right);
		case ND_IF: {
			js_value c = interp_node(ctx, n->cond);
			if (js_is_truthy(&c)) return interp_node(ctx, n->then_branch);
			if (n->else_branch) return interp_node(ctx, n->else_branch);
			return js_null();
		}
		case ND_WHILE: {
			js_value last = js_null();
			js_value c = interp_node(ctx, n->cond);
			while (js_is_truthy(&c)) {
				last = interp_node(ctx, n->then_branch);
				c = interp_node(ctx, n->cond);
			}
			return last;
		}
		case ND_FOR: {
			if (n->init) interp_node(ctx, n->init);
			js_value last = js_null();
			js_value c = n->cond ? interp_node(ctx, n->cond) : js_boolean(1);
			while (js_is_truthy(&c)) {
				last = interp_node(ctx, n->then_branch);
				if (n->update) interp_node(ctx, n->update);
				c = n->cond ? interp_node(ctx, n->cond) : js_boolean(1);
			}
			return last;
		}
		case ND_FUNCTION: {
			/* Daftarkan fungsi ke global. */
			js_func f; kmemset(&f, 0, sizeof(f));
			kstrcpy(f.name, n->name);
			for (int i = 0; i < n->param_count; i++)
				kstrcpy(f.params[i], n->params[i]);
			f.param_count = n->param_count;
			f.body = n->body;
			f.closure = ctx->current;
			if (ctx->func_count < JS_MAX_FUNCS)
				ctx->funcs[ctx->func_count++] = f;
			env_set(ctx->global, n->name, js_null());
			return js_null();
		}
		case ND_CALL: return interp_call(ctx, n);
		case ND_RETURN: {
			js_value v = n->right ? interp_node(ctx, n->right) : js_null();
			ctx->last_result = v;
			return v;
		}
		case ND_GETELEM: {
			if (n->left && n->left->type == ND_VAR) {
				js_value base = interp_node(ctx, n->left);
				if (base.type == JS_OBJECT && base.object) {
					if (kstrcmp(n->str, "innerHTML") == 0)
						return js_string(base.object->inner_html);
				}
			}
			return js_null();
		}
		default: return js_null();
	}
	return js_null();
}

static js_value interp_call(js_context *ctx, nd_node *n) {
	if (ctx->call_depth >= JS_MAX_CALL_DEPTH) return js_null();

	/* Built-in: print */
	if (kstrcmp(n->name, "print") == 0) {
		js_value args[16];
		for (int i = 0; i < n->arg_count; i++) args[i] = interp_node(ctx, n->args[i]);
		return js_print(args, n->arg_count);
	}
	/* Built-in: getElementById */
	if (kstrcmp(n->name, "getElementById") == 0) {
		js_value args[16];
		for (int i = 0; i < n->arg_count; i++) args[i] = interp_node(ctx, n->args[i]);
		const char *id = (n->arg_count > 0 && args[0].type == JS_STRING) ? args[0].string : 0;
		js_object *el = js_dom_get_element_by_id(ctx, id);
		return el ? js_object_val(el) : js_null();
	}
	/* Built-in: setInnerHTML(el, html) */
	if (kstrcmp(n->name, "setInnerHTML") == 0) {
		js_value args[16];
		for (int i = 0; i < n->arg_count; i++) args[i] = interp_node(ctx, n->args[i]);
		return js_set_inner_html(args, n->arg_count);
	}
	/* Fungsi JS yang dideklarasikan. */
	for (int i = 0; i < ctx->func_count; i++) {
		js_func *f = &ctx->funcs[i];
		if (kstrcmp(f->name, n->name) == 0 && f->body) {
			if (ctx->call_depth >= JS_MAX_CALL_DEPTH) return js_null();
			ctx->call_depth++;
			js_env *local = env_new(f->closure);
			for (int j = 0; j < f->param_count && j < n->arg_count; j++) {
				js_value v = interp_node(ctx, n->args[j]);
				env_set(local, f->params[j], v);
			}
			js_env *saved = ctx->current;
			ctx->current = local;
			ctx->last_result = js_null();
			for (int k = 0; k < f->body->arg_count; k++) {
				js_value r = interp_node(ctx, f->body->args[k]);
				(void)r;
			}
			js_value result = ctx->last_result;
			ctx->current = saved;
			ctx->call_depth--;
			return result;
		}
	}
	return js_null();
}

/* ========================================================================
 *  API publik
 * ======================================================================== */

void js_register_builtins(js_context *ctx) {
	(void)ctx; /* print / getElementById ditangani dalam interp_call */
}

js_value js_eval(js_context *ctx, const char *source) {
	if (!ctx || !source) return js_null();
	ast_count = 0;
	js_parser p; parser_init(&p, source);
	nd_node *program = parse_program(&p);
	ctx->last_result = js_null();
	js_value r = interp_node(ctx, program);
	if (r.type == JS_NULL) r = ctx->last_result;
	return r;
}
