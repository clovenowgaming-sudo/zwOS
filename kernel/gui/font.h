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

/* Load a TTF from memory (pixel_height in pixels). Returns 0 on success. */
int font_load_memory(const u8 *ttf_data, u32 ttf_size, float pixel_height);

/* Render smooth TTF text via stb_truetype. Returns 0 on success. */
int font_render_ttf(int x, int y, const char *text, u32 color, int scale);

/* Convenience wrapper used by gui_draw_text (TTF if loaded, else bitmap). */
int font_draw(int x, int y, const char *text, u32 color, int scale);

#endif /* ZWOS_FONT_H */
