/*
 * zwOS - kernel/gui/font_render.c
 * Rendering teks TTF halus (anti-aliased) via stb_truetype (public domain, single header).
 *
 * Diubah font_mode ke FONT_TTF dan daftarkan data font melalui font_load_memory()
 * untuk mengaktifkan teks halus tanpa pixelasi sama sekali.
 */

#include "gui.h"
#include "font.h"
#include "fb.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"

#define FONT_MAX_SIZE 512

typedef struct {
	stbtt_fontinfo info;
	const u8 *data;
	u32 data_size;
	float scale;
	int ascent, descent, line_gap;
	int loaded;
} font_ctx;

static font_ctx g_font;

int font_load_memory(const u8 *ttf_data, u32 ttf_size, float pixel_height) {
	if (!ttf_data || ttf_size == 0) return -1;
	kmemset(&g_font, 0, sizeof(g_font));
	if (!stbtt_InitFont(&g_font.info, ttf_data, stbtt_GetFontOffsetForIndex(ttf_data, 0)))
		return -1;
	g_font.data = ttf_data;
	g_font.data_size = ttf_size;
	/* stbtt_ScaleForPixelHeight gives scale for vertical pixel height. */
	g_font.scale = stbtt_ScaleForPixelHeight(&g_font.info, pixel_height);
	int asc = 0, desc = 0, lineGap = 0;
	stbtt_GetFontVMetrics(&g_font.info, &asc, &desc, &lineGap);
	g_font.ascent = (int)(asc * g_font.scale);
	g_font.descent = (int)(desc * g_font.scale);
	g_font.line_gap = (int)(lineGap * g_font.scale);
	g_font.loaded = 1;
	return 0;
}

static void render_glyph_bitmap(int x, int y, const unsigned char *bitmap,
                                int w, int h, int stride, u32 color) {
	int r, c;
	u8 a;
	u32 inv_a;
	u32 base_r = (color >> 16) & 0xFF;
	u32 base_g = (color >> 8) & 0xFF;
	u32 base_b = color & 0xFF;
	u32 base_a = (color >> 24) & 0xFF;

	for (r = 0; r < h; r++) {
		int yy = y + r;
		if (yy < 0 || yy >= (int)fb_get()->height) continue;
		for (c = 0; c < w; c++) {
			int xx = x + c;
			if (xx < 0 || xx >= (int)fb_get()->width) continue;
			a = bitmap[r * stride + c];
			if (a == 0) continue;
			/* alpha-blend with existing framebuffer pixel */
			u32 existing = fb_get()->addr[(yy * fb_get()->pitch / 4) + xx];
			u32 e_r = (existing >> 16) & 0xFF;
			u32 e_g = (existing >> 8) & 0xFF;
			u32 e_b = existing & 0xFF;
			u32 out_r = (base_r * a + e_r * (255 - a)) / 255;
			u32 out_g = (base_g * a + e_g * (255 - a)) / 255;
			u32 out_b = (base_b * a + e_b * (255 - a)) / 255;
			fb_pixel(xx, yy, (base_a << 24) | (out_r << 16) | (out_g << 8) | out_b);
		}
	}
}

int font_render_ttf(int x, int y, const char *text, u32 color, int scale) {
	if (!g_font.loaded) return -1;
	if (!text) return -1;
	if (scale <= 0) scale = 1;

	int cursor_x = x;
	int baseline_y = y - g_font.ascent; /* stb_truetype y is baseline */

	while (*text) {
		if (*text == '\n') {
			cursor_x = x;
			baseline_y += (g_font.ascent - g_font.descent + g_font.line_gap);
			text++;
			continue;
		}
		int advance, lsb;
		int gx, gy;
		stbtt_GetGlyphHMetrics(&g_font.info, stbtt_FindGlyphIndex(&g_font.info, *text),
		                       &advance, &lsb);
		int bitmap_w, bitmap_h;
		const unsigned char *bm = stbtt_GetGlyphBitmap(&g_font.info, 0,
			stbtt_ScaleForPixelHeight(&g_font.info, (float)(16 * scale)),
			stbtt_FindGlyphIndex(&g_font.info, *text), &bitmap_w, &bitmap_h, &gx, &gy);
		if (bm) {
			render_glyph_bitmap(cursor_x + gx, baseline_y + gy, bm, bitmap_w, bitmap_h,
			                    bitmap_w, color);
			stbtt_FreeBitmap((unsigned char *)bm, 0);
		}
		cursor_x += (int)(advance * g_font.scale / 16.0f * scale);
		text++;
	}
	return 0;
}

int font_draw(int x, int y, const char *text, u32 color, int scale) {
	if (font_mode == FONT_TTF) {
		if (g_font.loaded)
			return font_render_ttf(x, y, text, color, scale);
	}
	return 0; /* builtin bitmap font handles drawing in gui_draw_text */
}
