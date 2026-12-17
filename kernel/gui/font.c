/*
 * zwOS - kernel/gui/font.c
 * Text rendering entry point. TTF rendering via stb_truetype (font_render.c).
 */

#include "gui.h"
#include "font.h"

enum font_mode font_mode = FONT_TTF;  /* default ke TTF saat data font tersedia */

int font_draw(int x, int y, const char *text, u32 color, int scale) {
	if (font_mode == FONT_TTF) {
		/* font_render_ttf mengembalikan -1 jika font belum dimuat, 0 jika berhasil. */
		if (font_render_ttf(x, y, text, color, scale) == 0)
			return 1; /* TTF telah menggambar */
		/* fall through ke builtin jika TTF belum dimuat / gagal */
	}
	return 0; /* fallback: builtin bitmap font menggambar di gui_draw_text */
}
