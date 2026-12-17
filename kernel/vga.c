/*
 * zwOS - kernel/vga.c
 * VGA text-mode console (fallback when no framebuffer is available).
 */

#include "kernel.h"

static size_t vga_row = 0;
static size_t vga_col = 0;
static enum vga_color vga_fg = VGAC_LIGHT_GREY;
static enum vga_color vga_bg = VGAC_BLACK;

static inline u16 vga_entry(unsigned char uc, enum vga_color fg, enum vga_color bg) {
	return (u16)uc | ((u16)((u8)fg | (u8)bg << 4)) << 8;
}

static void vga_put_entry(unsigned char uc, enum vga_color fg, enum vga_color bg,
                          size_t col, size_t row) {
	const size_t index = row * VGA_WIDTH + col;
	VGA_MEMORY[index] = vga_entry(uc, fg, bg);
}

static void vga_newline(void) {
	vga_col = 0;
	if (++vga_row >= VGA_HEIGHT) {
		/* Scroll up by one line. */
		kmemmove((void *)VGA_MEMORY, (void *)(VGA_MEMORY + VGA_WIDTH),
		         (VGA_HEIGHT - 1) * VGA_WIDTH * sizeof(u16));
		for (size_t c = 0; c < VGA_WIDTH; c++)
			VGA_MEMORY[(VGA_HEIGHT - 1) * VGA_WIDTH + c] =
				vga_entry(' ', vga_fg, vga_bg);
		vga_row = VGA_HEIGHT - 1;
	}
}

void vga_write(char c) {
	if (c == '\n') { vga_newline(); return; }
	if (c == '\r') { vga_col = 0; return; }
	vga_put_entry(c, vga_fg, vga_bg, vga_col, vga_row);
	if (++vga_col >= VGA_WIDTH) vga_newline();
}

void kputc(char c) {
	vga_write(c);
}

void kputs(const char *s) {
	while (*s) kputc(*s++);
}

void kclear(void) {
	for (size_t y = 0; y < VGA_HEIGHT; y++)
		for (size_t x = 0; x < VGA_WIDTH; x++)
			VGA_MEMORY[y * VGA_WIDTH + x] = vga_entry(' ', vga_fg, vga_bg);
	vga_row = 0;
	vga_col = 0;
}

void vga_set_color(enum vga_color fg, enum vga_color bg) {
	vga_fg = fg;
	vga_bg = bg;
}
