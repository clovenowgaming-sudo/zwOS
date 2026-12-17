/*
 * zwOS - kernel/apps/browser.c
 * zwBrowser - built-in browser skeleton.
 *
 * Planned (not yet implemented):
 *   - HTTP/HTTPS client (mbedTLS for TLS)
 *   - Basic HTML renderer
 *   - Minimal JS engine (variables, functions, loops, getElementById/innerHTML)
 *   - Smooth TTF text via FreeType / stb_truetype
 *
 * This stub renders a placeholder page so the browser window is real and
 * focusable. Fill in the network + render + JS layers per README.md.
 */

#include "gui/gui.h"

static const char *demo_page[] = {
	"zwBrowser (preview)",
	"====================",
	"HTTP/HTTPS + TTF + JS: coming soon.",
	"",
	"To enable:",
	"  1. Port lwIP or write a TCP/IP stack in kernel/net/.",
	"  2. Integrate mbedTLS for TLS 1.2/1.3.",
	"  3. Write a tiny HTML parser + CSS box model.",
	"  4. Implement JS engine: vars, functions, loops,",
	"     getElementById, innerHTML.",
	"  5. Hook FreeType/stb_truetype into kernel/gui/font.c.",
	"",
	"Current address: about:zwos",
	"Status: skeleton (UI + window only)",
	0
};

static int browser_scroll = 0;

void browser_on_draw(struct window *w) {
	int ix = w->x + GUI_BORDER_WIDTH;
	int iy = w->y + GUI_BORDER_WIDTH + GUI_TITLE_HEIGHT + 8;
	int i;
	gui_draw_text(ix, iy - 14, "[zwBrowser]", C_TEXT, 1);
	gui_draw_line(ix, iy - 6, ix + 300, iy - 6, C_BORDER);
	/* Address bar (mock). */
	gui_draw_rect(ix, iy, 260, 20, 0xFFffffff);
	gui_draw_rect(ix, iy, 260, 20, C_BORDER); /* outline only-ish (overdraw) */
	gui_draw_text(ix + 4, iy + 4, "about:zwos", C_TEXT, 1);
	iy += 30;
	int start = browser_scroll;
	int count = 0;
	while (demo_page[count]) count++;
	for (i = 0; demo_page[i]; i++) {
		if (i < start) continue;
		gui_draw_text(ix, iy + (i - start) * 12, demo_page[i], C_TEXT, 1);
	}
	gui_draw_text(ix, iy + (count - start) * 12 + 8, "Scroll: not wired yet (mouse wheel TODO)", C_TEXT, 1);
}

void browser_on_key(struct window *w, char c) {
	(void)w; (void)c;
}
