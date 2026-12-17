/*
 * zwOS - kernel/kbd.c
 * PS/2 keyboard driver (IRQ1). Minimal scancode set 2 -> ASCII translation.
 */

#include "kernel.h"
#include "pic.h"

static volatile u8 kbd_last_scancode = 0;
static volatile int kbd_shift = 0;
static volatile int kbd_caps = 0;
static volatile char kbd_char = 0;
static volatile int kbd_char_ready = 0;

/* Scancode set 2 -> shifted/unshifted ASCII (make codes only).
 * Approximate stub table; each scancode appears once. */
static char shift_ascii(u8 sc, int shift) {
	switch (sc) {
		case 0x1C: return shift ? 'A' : 'a';
		case 0x32: return shift ? 'B' : 'b';
		case 0x21: return shift ? 'C' : 'c';
		case 0x23: return shift ? 'D' : 'd';
		case 0x24: return shift ? 'E' : 'e';
		case 0x2B: return shift ? 'F' : 'f';
		case 0x34: return shift ? 'G' : 'g';
		case 0x33: return shift ? 'H' : 'h';
		case 0x43: return shift ? 'I' : 'i';
		case 0x3B: return shift ? 'J' : 'j';
		case 0x42: return shift ? 'K' : 'k';
		case 0x4B: return shift ? 'L' : 'l';
		case 0x3A: return shift ? 'M' : 'm';
		case 0x31: return shift ? 'N' : 'n';
		case 0x44: return shift ? 'O' : 'o';
		case 0x4D: return shift ? 'P' : 'p';
		case 0x15: return shift ? 'Q' : 'q';
		case 0x2D: return shift ? 'R' : 'r';
		case 0x1D: return shift ? 'S' : 's';
		case 0x2C: return shift ? 'T' : 't';
		case 0x35: return shift ? 'U' : 'u';
		case 0x50: return shift ? 'V' : 'v';
		case 0x3C: return shift ? 'W' : 'w';
		case 0x1E: return shift ? 'X' : 'x';
		case 0x26: return shift ? 'Y' : 'y';
		case 0x25: return shift ? 'Z' : 'z';
		case 0x45: return shift ? ')' : '0';
		case 0x16: return shift ? '!' : '1';
		case 0x2E: return shift ? '%' : '5';
		case 0x36: return shift ? '^' : '6';
		case 0x3D: return shift ? '&' : '7';
		case 0x3E: return shift ? '*' : '8';
		case 0x46: return shift ? '(' : '9';
		case 0x41: return shift ? '<' : ',';
		case 0x49: return shift ? '>' : '.';
		case 0x4A: return shift ? '?' : '/';
		case 0x4E: return shift ? '_' : '-';
		case 0x55: return shift ? '+' : '=';
		case 0x4C: return shift ? ':' : ';';
		case 0x52: return shift ? '"' : '\'';
		case 0x54: return shift ? '{' : '[';
		case 0x5A: return shift ? '}' : ']';
		case 0x5D: return shift ? '|' : '\\';
		default: return 0;
	}
}

void kbd_handler(void) {
	u8 sc = inb(0x60);
	kbd_last_scancode = sc;

	int release = sc & 0x80;
	u8 code = sc & 0x7F;

	if (code == 0x12 || code == 0x59) { kbd_shift = release ? 0 : 1; pic_eoi(1); return; } /* l/r shift */
	if (code == 0x58) { if (!release) kbd_caps = !kbd_caps; pic_eoi(1); return; } /* caps lock */

	if (!release && code != 0x12 && code != 0x59 && code != 0x58) {
		char c = shift_ascii(code, kbd_shift ^ kbd_caps);
		if (c) {
			kbd_char = c;
			kbd_char_ready = 1;
		}
	}
	pic_eoi(1);
}

char kbd_getchar(void) {
	while (!kbd_char_ready) { asm volatile ("hlt" ::: "memory"); }
	kbd_char_ready = 0;
	return kbd_char;
}

int kbd_char_pending(void) {
	return kbd_char_ready;
}

u8 kbd_last(void) {
	return kbd_last_scancode;
}

void kbd_init(void) {
	pic_unmask_irq(1);
}
