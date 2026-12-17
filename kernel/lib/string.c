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

char *kstrncpy(char *dst, const char *src, u32 n) {
	u32 i;
	for (i = 0; i < n && src[i]; i++) dst[i] = src[i];
	for (; i < n; i++) dst[i] = 0;
	return dst;
}

int kstrncmp(const char *a, const char *b, u32 n) {
	u32 i;
	for (i = 0; i < n; i++) {
		if (a[i] != b[i]) return (u8)a[i] - (u8)b[i];
		if (a[i] == 0) return 0;
	}
	return 0;
}

u32 kstrnlen(const char *s, u32 max) {
	u32 i = 0;
	while (i < max && s[i]) i++;
	return i;
}

double kstrtod(const char *s) {
	double result = 0.0;
	double frac = 0.0;
	int sign = 1;
	int decimals = 0;
	double mult = 1.0;
	while (*s == ' ' || *s == '\t') s++;
	if (*s == '-') { sign = -1; s++; }
	while (*s >= '0' && *s <= '9') { result = result * 10 + (*s - '0'); s++; }
	if (*s == '.') {
		s++;
		while (*s >= '0' && *s <= '9') {
			mult *= 0.1;
			frac += (*s - '0') * mult;
			s++;
		}
	}
	return sign * (result + frac);
}

/* ---------- Bump allocator (awal boot, sebelum paging) ---------- */
#define KHEAP_START 0x200000   /* 2 MiB, setelah kernel */
#define KHEAP_SIZE  0x400000   /* 4 MiB */
static volatile u32 kheap_ptr = KHEAP_START;
static volatile u32 kheap_end = KHEAP_START + KHEAP_SIZE;

void *kalloc(u32 size) {
	/* Align ke 4 byte. */
	size = (size + 3) & ~3;
	if (kheap_ptr + size > kheap_end) return 0;
	void *ptr = (void *)(u32)kheap_ptr;
	kheap_ptr += size;
	return ptr;
}

void kfree(void *ptr) {
	(void)ptr; /* bump allocator tidak mendukung free individual */
}

/* ---------- libc-compatible functions (dibutuhkan oleh mbedTLS) ---------- */
void *memcpy(void *dst, const void *src, u32 len) {
	return kmemcpy(dst, src, len);
}
void *memmove(void *dst, const void *src, u32 len) {
	kmemmove(dst, src, len);
	return dst;
}
void *memset(void *dst, int c, u32 len) {
	kmemset(dst, (u8)c, len);
	return dst;
}
u32 strlen(const char *s) {
	return kstrlen(s);
}
int strcmp(const char *a, const char *b) {
	return kstrcmp(a, b);
}

/* Minimal malloc/free/calloc wrapper di atas bump allocator. */
void *malloc(u32 size) {
	return kalloc(size);
}
void free(void *ptr) {
	kfree(ptr);
}
void *calloc(u32 count, u32 size) {
	u32 total = count * size;
	void *p = kalloc(total);
	if (p) memset(p, 0, total);
	return p;
}

/* ---------- Minimal snprintf stub ---------- */
int snprintf(char *buf, u32 size, const char *fmt, ...) {
	/**/ __builtin_va_list args;
	__builtin_va_start(args, fmt);
	u32 len = 0;
	while (*fmt && len < size - 1) {
		if (*fmt == '%') {
			fmt++;
			switch (*fmt) {
				case 'd': case 'i': {
					int v = __builtin_va_arg(args, int);
					char tmp[12];
					int tlen = 0, neg = 0;
					if (v < 0) { neg = 1; v = -v; }
					do { tmp[tlen++] = '0' + v % 10; v /= 10; } while (v);
					if (neg) tmp[tlen++] = '-';
					while (tlen > 0 && len < size - 1) buf[len++] = tmp[--tlen];
					break;
				}
				case 'u': {
					unsigned int v = __builtin_va_arg(args, unsigned int);
					char tmp[12];
					int tlen = 0;
					do { tmp[tlen++] = '0' + v % 10; v /= 10; } while (v);
					while (tlen > 0 && len < size - 1) buf[len++] = tmp[--tlen];
					break;
				}
				case 's': {
					const char *s = __builtin_va_arg(args, const char *);
					while (*s && len < size - 1) buf[len++] = *s++;
					break;
				}
				case 'c': {
					char c = (char)__builtin_va_arg(args, int);
					if (len < size - 1) buf[len++] = c;
					break;
				}
				case 'x': {
					unsigned int v = __builtin_va_arg(args, unsigned int);
					char tmp[12];
					int tlen = 0;
					do { tmp[tlen++] = "0123456789abcdef"[v % 16]; v /= 16; } while (v);
					while (tlen > 0 && len < size - 1) buf[len++] = tmp[--tlen];
					break;
				}
				case '%':
					if (len < size - 1) buf[len++] = '%';
					break;
			}
		} else {
			buf[len++] = *fmt;
		}
		fmt++;
	}
	if (len < size) buf[len] = 0;
	__builtin_va_end(args);
	return len;
}

/* ---------- Minimal time stub ---------- */
int gettimeofday(void *tv, void *tz) {
	(void)tv; (void)tz;
	return 0;
}
