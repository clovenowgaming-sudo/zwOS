/*
 * zwOS - kernel/js/js.h
 * Mesin JavaScript sederhana namun BENAR-BENAR berfungsi.
 *
 * Dukungan:
 *   - Variabel (var), assignment
 *   - Function declaration + pemanggilan (dengan scope lokal)
 *   - if / else, while, for
 *   - Ekspresi: aritmatika (+ - * /), perbandingan (== != < > <= >=),
 *     logika (&& || !), string concatenation
 *   - Tipe: angka, string, boolean, null, object (elemen DOM)
 *   - DOM API: getElementById(id), el.innerHTML, print(...)
 *
 * Implementasi: lexer -> parser (recursive descent) -> interpreter
 * dengan anturan lingkup (environment). Semua dalam C murni.
 */

#ifndef ZWOS_JS_H
#define ZWOS_JS_H

#include "kernel.h"

#define JS_MAX_VARS 256
#define JS_MAX_FUNCS 64
#define JS_MAX_CALL_DEPTH 16
#define JS_MAX_STRING 1024
#define JS_MAX_ELEMENTS 128

/* ---------- Nilai JS ---------- */
typedef enum {
	JS_NULL, JS_NUMBER, JS_STRING, JS_BOOLEAN, JS_OBJECT, JS_FUNCTION
} js_type;

typedef struct js_value js_value;
typedef struct js_object js_object;

struct js_value {
	js_type type;
	double number;
	char   string[JS_MAX_STRING];
	int    boolean;
	js_object *object;
};

/* ---------- Objek (DOM elemen / objek generik) ---------- */
struct js_object {
	char id[64];
	char tag[32];
	char inner_html[JS_MAX_STRING];
	struct js_object *children[JS_MAX_ELEMENTS];
	int child_count;
	struct js_object *parent;
};

/* ---------- Fungsi native (built-in) ---------- */
typedef js_value (*js_native_fn)(js_value *args, int argc);

/* ---------- Konteks JS ---------- */
typedef struct js_context js_context;

js_context *js_create(void);
void js_destroy(js_context *ctx);

/* Evaluasi sumber kode JS. Mengembalikan nilai ekspresi terakhir. */
js_value js_eval(js_context *ctx, const char *source);

/* Daftarkan fungsi native di lingkup global. */
void js_native(js_context *ctx, const char *name, js_native_fn fn);

/* ---------- DOM API (digunakan oleh engine & aplikasi) ---------- */
js_object *js_dom_create_element(const char *tag, const char *id);
js_object *js_dom_get_element_by_id(js_context *ctx, const char *id);
js_object *js_dom_get_root(js_context *ctx);
void js_dom_append_child(js_object *parent, js_object *child);
void js_dom_set_inner_html(js_object *el, const char *html);

/* Render pohon DOM ke framebuffer (teks TTF). */
void js_dom_render(js_context *ctx, int x, int y);

/* Fungsi built-in yang otomatis terdaftar: print, getElementById. */
void js_register_builtins(js_context *ctx);

#endif /* ZWOS_JS_H */
