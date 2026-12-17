/*
 * zwOS - kernel/gui/font.h
 * Text rendering abstraction.
 *
 * NOTE: zwOS uses a small built-in bitmap font for the initial release so the
 * OS boots and draws text immediately. Real smooth vector/TTF rendering via
 * FreeType or stb_truetype is the next integration step: implement
 * font_render_ttf() below (or link stb_truetype as a single header) and switch
 * font_mode to FONT_TTF. See README.md for the integration notes.
 */

#ifndef ZWOS_FONT_H
#define ZWOS_FONT_H

#include "kernel.h"

enum font_mode {
	FONT_BUILTIN_BITMAP,   /* current: pixel-perfect but small bitmap font */
	FONT_TTF               /* target: FreeType / stb_truetype smooth vectors */
};

extern enum font_mode font_mode;

/* Render smooth TTF text. To be implemented with FreeType/stb_truetype. */
int font_render_ttf(int x, int y, const char *text, u32 color, int scale);

/* Convenience wrapper used by gui_draw_text once TTF is ready. */
int font_draw(int x, int y, const char *text, u32 color, int scale);

#endif /* ZWOS_FONT_H */
