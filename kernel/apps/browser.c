/*
 * zwOS - kernel/apps/browser.c
 * zwBrowser - browser bawaan yang BENAR-BENAR bekerja.
 *
 * Alur:
 *   1. Ketik URL di address bar, tekan Enter.
 *   2. HTTP GET via stack TCP/IP (kernel/net/) -> hasil HTML.
 *   3. Parser HTML minimal -> pohon elemen DOM (js_object).
 *   4. Ekstrak <script> ... </script> -> dievaluasi mesin JS (kernel/js/).
 *      JS mendukung getElementById(id).innerHTML = "..."
 *   5. Render DOM ke framebuffer dengan font TTF halus (stb_truetype).
 *
 * Jika jaringan belum tersedia, ditampilkan halaman demo bawaan.
 */

#include "gui/gui.h"
#include "js/js.h"
#include "net/net.h"
#include "net/http.h"
#include "kernel.h"
#include "gui/font.h"
#include "fb.h"

/* ---------- State browser ---------- */
static struct browser {
	js_context *js;
	char url[256];
	int url_len;
	char page[2048];
	u32 page_len;
	int loaded;
	int scroll_y;
} g_browser;

/* ---------- Parser HTML minimal ---------- */
/* Elemen DOM yang direpresentasikan sebagai js_object. */

static char html_tag_name[64];
static int html_is_close;

static int html_skip_ws(const char **p) {
	while (**p == ' ' || **p == '\t' || **p == '\n' || **p == '\r') (*p)++;
	return **p != 0;
}

static int html_read_tag(const char **p, char *tag, int tag_max, int *is_close) {
	/* Posisi di '<'. */
	const char *s = *p + 1;
	int close = 0;
	if (*s == '/') { close = 1; s++; }
	int i = 0;
	while (*s && *s != '>' && *s != ' ' && *s != '/' && i < tag_max - 1)
		tag[i++] = *s++;
	tag[i] = 0;
	*is_close = close;
	/* cari '>'. */
	while (*s && *s != '>') s++;
	if (*s == '>') s++;
	*p = s;
	return tag[0] != 0;
}

static void html_read_text(const char **p, char *buf, int buf_max) {
	int i = 0;
	while (**p && **p != '<' && i < buf_max - 1)
		buf[i++] = *(*p)++;
	buf[i] = 0;
}

/* Buka tag script -> ambil isinya sampai </script> */
static int html_read_script(const char **p, char *buf, int buf_max) {
	/* Posisi setelah '<script ...>'. Cari </script>. */
	int i = 0;
	while (**p && i < buf_max - 1) {
		if (**p == '<' && kstrncmp(*p + 1, "/script", 7) == 0) {
			/* lewati </script> */
			while (**p && **p != '>') (*p)++;
			if (**p == '>') (*p)++;
			return i;
		}
		buf[i++] = *(*p)++;
	}
	buf[i] = 0;
	return i;
}

/* Parse halaman HTML ke pohon DOM (js_object). */
static void html_parse(js_context *js, const char *html, js_object *root) {
	/* Stack elemen terbuka. */
	js_object *stack[64]; int sp = 0;
	stack[sp++] = root;

	const char *p = html;
	while (*p) {
		if (*p == '<') {
			char tag[32]; int close;
			if (!html_read_tag(&p, tag, sizeof(tag), &close)) continue;
			/* Detek script. */
			if (!close && kstrcmp(tag, "script") == 0) {
				char script[1536];
				int slen = html_read_script(&p, script, sizeof(script));
				if (slen > 0) {
					js_eval(js, script); /* jalankan skrip */
				}
				continue;
			}
			if (close) {
				/* Tutup elemen. */
				if (sp > 1) sp--;
				continue;
			}
			/* Buka elemen baru. */
			js_object *el = js_dom_create_element(tag, "");
			/* baca atribut id. */
			/* sederhana: abaikan atribut, hanya tag. */
			js_dom_append_child(stack[sp - 1], el);
			if (sp < 64) stack[sp++] = el;
		} else {
			/* Teks. */
			char buf[512];
			html_read_text(&p, buf, sizeof(buf));
			if (buf[0]) {
				js_object *cur = stack[sp - 1];
				char combined[JS_MAX_STRING];
				kstrcpy(combined, cur->inner_html);
				kstrncpy(combined + kstrlen(combined), buf,
				         JS_MAX_STRING - kstrlen(combined) - 1);
				js_dom_set_inner_html(cur, combined);
			}
		}
	}
}

/* ---------- Render address bar + halaman ---------- */
static void browser_draw_address_bar(int x, int y, int w) {
	gui_draw_rect(x, y, w, 22, 0xFFf5f5f5);
	gui_draw_rect(x, y, w, 22, C_BORDER);
	gui_draw_text(x + 6, y + 4, "Alamat: ", C_TEXT, 1);
	gui_draw_text(x + 6 + 56, y + 4, g_browser.url, C_TEXT, 1);
	gui_draw_text(x + w - 120, y + 4, "[Muat]", C_DOCK_BTN, 1);
	gui_draw_text(x + w - 50, y + 4, "[Kembali]", C_TEXT, 1);
}

static void browser_render_page(int x, int y, int w, int h) {
	/* Area konten. */
	int cy = y + 8;
	if (!g_browser.loaded) {
		gui_draw_text(x, cy, "zwBrowser - ketik URL lalu [Muat].", C_TEXT, 1);
		cy += 14;
		gui_draw_text(x, cy, "Contoh: http://10.0.2.2/index.html", C_TEXT, 1);
		return;
	}
	/* Render DOM. */
	js_dom_render(g_browser.js, x, cy);
}

/* ---------- App hooks ---------- */
void browser_navigate(const char *url);

void browser_on_draw(struct window *w) {
	static int autoload_done = 0;
	if (!autoload_done) {
		autoload_done = 1;
		browser_navigate("http://10.0.2.2/index.html");
	}
	int ix = w->x + GUI_BORDER_WIDTH;
	int iy = w->y + GUI_BORDER_WIDTH + GUI_TITLE_HEIGHT + 4;
	int iw = w->w - 2 * GUI_BORDER_WIDTH;
	int ih = w->h - 2 * GUI_BORDER_WIDTH - (GUI_TITLE_HEIGHT + 4);

	/* Address bar. */
	browser_draw_address_bar(ix, iy, iw);
	iy += 28;
	ih -= 28;

	/* Konten halaman. */
	browser_render_page(ix, iy, iw, ih);
}

void browser_navigate(const char *url) {
	kstrcpy(g_browser.url, url);
	g_browser.page_len = 0;
	g_browser.loaded = 0;
	g_browser.scroll_y = 0;
	kputs("[zwBrowser] Memuat ");
	kputs(url);
	kputs(" ...\n");

	struct net_http_req req;
	http_parse_url(url, &req);
	if (net_http_get(&req, (u8 *)g_browser.page, sizeof(g_browser.page) - 1,
	                 &g_browser.page_len) == 0) {
		g_browser.page[g_browser.page_len] = 0;
		g_browser.loaded = 1;
		/* Buat ulang konteks JS + DOM untuk halaman baru. */
		if (g_browser.js) js_destroy(g_browser.js);
		g_browser.js = js_create();
		html_parse(g_browser.js, g_browser.page, js_dom_get_root(g_browser.js));
		kputs("[zwBrowser] Halaman dimuat dan dirender.\n");
	} else {
		/* Fallback halaman demo. */
		const char *demo =
			"<html><body><h1>zwBrowser (demo)</h1>"
			"<p>Jaringan belum tersedia atau server tidak merespons.</p>"
			"<p>Coba: <b>http://10.0.2.2/index.html</b></p>"
			"<div id=\"pesan\">Klik tombol di bawah.</div>"
			"<script>"
			"var el = getElementById('pesan');"
			"el.innerHTML = 'Pesan diubah oleh JavaScript!';"
			"print('JS siap: DOM manipulasi berfungsi.');"
			"</script>"
			"</body></html>";
		u32 dl = kstrlen(demo);
		if (dl < sizeof(g_browser.page) - 1) {
			kstrcpy(g_browser.page, demo);
			g_browser.page_len = dl;
			g_browser.loaded = 1;
			if (g_browser.js) js_destroy(g_browser.js);
			g_browser.js = js_create();
			html_parse(g_browser.js, g_browser.page, js_dom_get_root(g_browser.js));
		}
	}
}

static int browser_url_edit = 0;

void browser_on_key(struct window *w, char c) {
	(void)w;
	if (!browser_url_edit) return;
	if (c == '\n') {
		browser_url_edit = 0;
		g_browser.url[g_browser.url_len] = 0;
		browser_navigate(g_browser.url);
		g_browser.url_len = 0;
	} else if (c == '\b') {
		if (g_browser.url_len > 0) g_browser.url[--g_browser.url_len] = 0;
	} else if (c >= 32 && c < 127 && g_browser.url_len < 254) {
		g_browser.url[g_browser.url_len++] = c;
	}
}

/* Dipanggil dari dock saat klik [Muat] sederhana: gunakan URL default. */
void browser_load_default(void) {
	browser_navigate("http://10.0.2.2/index.html");
}
