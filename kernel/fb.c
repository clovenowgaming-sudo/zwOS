/*
 * zwOS - kernel/fb.c
 * Linear framebuffer support. Parses the multiboot2 framebuffer tag passed
 * by GRUB (we request 1024x768x32 in the multiboot header) and, as a
 * fallback, can be pointed at a VBE LFB address.
 */

#include "kernel.h"

static struct fb_info fb;

void fb_init(struct multiboot_info *mbi) {
	fb.addr = 0;
	fb.pitch = 0;
	fb.width = 0;
	fb.height = 0;
	fb.bpp = 0;
	fb.available = 0;

	if (!mbi) return;

	/* Walk multiboot2 tags. Tags are packed after the mbi struct. */
	u8 *tags = (u8 *)mbi + 8; /* skip total_size + reserved */
	u32 total = mbi->total_size;
	u32 off = 8;
	while (off + 8 <= total) {
		struct multiboot_tag *tag = (struct multiboot_tag *)(tags + off);
		if (tag->type == MULTIBOOT_TAG_END) break;
		if (tag->type == MULTIBOOT_TAG_FRAMEBUFFER) {
			struct multiboot_tag_framebuffer *ft =
				(struct multiboot_tag_framebuffer *)tag;
			fb.addr     = (u32 *)(u32)ft->framebuffer_addr;
			fb.pitch    = ft->framebuffer_pitch;
			fb.width    = ft->framebuffer_width;
			fb.height   = ft->framebuffer_height;
			fb.bpp      = ft->framebuffer_bpp;
			fb.available = 1;
			break;
		}
		off += tag->size ? tag->size : 8;
	}
}

struct fb_info *fb_get(void) {
	return &fb;
}

static inline u32 fb_make_color(u8 r, u8 g, u8 b) {
	return (0xFF << 24) | (r << 16) | (g << 8) | b; /* XRGB 8:8:8 */
}

void fb_pixel(u32 x, u32 y, u32 color) {
	if (!fb.available || !fb.addr) return;
	if (x >= fb.width || y >= fb.height) return;
	u32 *pixel = &fb.addr[(y * fb.pitch / 4) + x];
	*pixel = color;
}

void fb_rect(u32 x, u32 y, u32 w, u32 h, u32 color) {
	u32 i, j;
	for (j = 0; j < h; j++)
		for (i = 0; i < w; i++)
			fb_pixel(x + i, y + j, color);
}

void fb_clear(u32 color) {
	if (!fb.available) return;
	fb_rect(0, 0, fb.width, fb.height, color);
}

void fb_hline(u32 x, u32 y, u32 w, u32 color) { fb_rect(x, y, w, 1, color); }
void fb_vline(u32 x, u32 y, u32 h, u32 color) { fb_rect(x, y, 1, h, color); }
