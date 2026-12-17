/*
 * zwOS - lib/string.c
 * Minimal libc-style string utilities for the kernel.
 */

#include "kernel.h"

void kmemset(void *ptr, u8 val, u32 len) {
	u8 *p = (u8 *)ptr;
	while (len--) *p++ = val;
}

void kmemcpy(void *dst, const void *src, u32 len) {
	u8 *d = (u8 *)dst;
	const u8 *s = (const u8 *)src;
	while (len--) *d++ = *s++;
}

void kmemmove(void *dst, const void *src, u32 len) {
	u8 *d = (u8 *)dst;
	const u8 *s = (const u8 *)src;
	if (d < s) {
		while (len--) *d++ = *s++;
	} else {
		d += len; s += len;
		while (len--) *--d = *--s;
	}
}

int kstrcmp(const char *a, const char *b) {
	while (*a && *a == *b) { a++; b++; }
	return (u8)*a - (u8)*b;
}

size_t kstrlen(const char *s) {
	size_t n = 0;
	while (*s++) n++;
	return n;
}

char *kstrcpy(char *dst, const char *src) {
	char *d = dst;
	while ((*d++ = *src++));
	return dst;
}
