/*
 * zwOS - kernel/gui/font.c
 * Text rendering. Currently uses the built-in 5x7 bitmap font (draw.c).
 * FreeType / stb_truetype integration point is here.
 */

#include "gui.h"
#include "font.h"

enum font_mode font_mode = FONT_BUILTIN_BITMAP;

/* TODO: implement with FreeType or stb_truetype.
 *
 * With stb_truetype (single header, no external build):
 *   #include "stb_truetype.h"
 *   load TTF into memory, stbtt_InitFont(), stbtt_GetCodepointBitmap(),
 *   blit the antialiased alpha bitmap to the framebuffer with color.
 *
 * With FreeType:
 *   FT_Library ft; FT_Face face;
 *   FT_Init_FreeType(&ft); FT_New_Face(ft, "path.ttf", 0, &face);
 *   FT_Set_Pixel_Sizes(face, 0, size);
 *   FT_Load_Char + FT_Render_Glyph, then blit the gray bitmap.
 *
 * Return 0 on success, -1 on not-implemented / error.
 */
int font_render_ttf(int x, int y, const char *text, u32 color, int scale) {
	(void)x; (void)y; (void)text; (void)color; (void)scale;
	return -1; /* not yet implemented */
}

int font_draw(int x, int y, const char *text, u32 color, int scale) {
	if (font_mode == FONT_TTF) {
		if (font_render_ttf(x, y, text, color, scale) == 0)
			return 0;
		/* fall back to builtin if TTF not available */
	}
	return 0; /* builtin bitmap font handles drawing in gui_draw_text */
}
