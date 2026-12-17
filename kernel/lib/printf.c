/*
 * zwOS - lib/printf.c
 * Tiny printf for kernel console output.
 */

#include "kernel.h"

static void print_char(char c) { kputc(c); }

static void print_string(const char *s) {
	while (*s) kputc(*s++);
}

static void print_hex(u32 v) {
	const char *digits = "0123456789abcdef";
	char buf[9];
	int i;
	for (i = 7; i >= 0; i--) {
		buf[i] = digits[v & 0xF];
		v >>= 4;
	}
	buf[8] = 0;
	print_string("0x");
	print_string(buf);
}

static void print_dec(u32 v) {
	char buf[12];
	int i = 0;
	if (v == 0) { kputc('0'); return; }
	while (v > 0) { buf[i++] = '0' + (v % 10); v /= 10; }
	while (i > 0) kputc(buf[--i]);
}

void kprintf(const char *fmt, ...) {
	/**/ __builtin_va_list args;
	__builtin_va_start(args, fmt);
	while (*fmt) {
		if (*fmt == '%') {
			fmt++;
			switch (*fmt) {
				case 'c': kputc((char)__builtin_va_arg(args, int)); break;
				case 's': print_string(__builtin_va_arg(args, char *)); break;
				case 'd': print_dec((u32)__builtin_va_arg(args, u32)); break;
				case 'u': print_dec((u32)__builtin_va_arg(args, u32)); break;
				case 'x': print_hex((u32)__builtin_va_arg(args, u32)); break;
				case '%': kputc('%'); break;
				default: kputc('?'); break;
			}
		} else {
			kputc(*fmt);
		}
		fmt++;
	}
	__builtin_va_end(args);
}
