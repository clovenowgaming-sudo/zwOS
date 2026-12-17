/*
 * zwOS - kernel.h
 * Core types, multiboot structures, and public kernel declarations.
 */

#ifndef ZWOS_KERNEL_H
#define ZWOS_KERNEL_H

#include <stdint.h>
#include <stddef.h>

/* ---------- Basic types ---------- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;

/* ---------- Multiboot2 ---------- */
#define MULTIBOOT_MAGIC        0xE85250D6
#define MULTIBOOT_ARCH_I386    0
#define MULTIBOOT_HEADER_END   0
#define MULTIBOOT_TAG_FRAMEBUFFER  6
#define MULTIBOOT_TAG_END                 0

struct multiboot_tag {
	u16 type;
	u16 flags;
	u32 size;
} __attribute__((packed));

struct multiboot_tag_framebuffer {
	u16 type;
	u16 flags;
	u32 size;
	u64 framebuffer_addr;
	u32 framebuffer_pitch;
	u32 framebuffer_width;
	u32 framebuffer_height;
	u8  framebuffer_bpp;
	u8  framebuffer_type;
	u16 reserved;
} __attribute__((packed));

struct multiboot_info {
	u32 total_size;
	u32 reserved;
};

/* ---------- VGA text mode ---------- */
#define VGA_WIDTH  80
#define VGA_HEIGHT 25
#define VGA_MEMORY ((volatile u16 *)0xB8000)

enum vga_color {
	VGAC_BLACK, VGAC_BLUE, VGAC_GREEN, VGAC_CYAN,
	VGAC_RED, VGAC_MAGENTA, VGAC_BROWN, VGAC_LIGHT_GREY,
	VGAC_DARK_GREY, VGAC_LIGHT_BLUE, VGAC_LIGHT_GREEN,
	VGAC_LIGHT_CYAN, VGAC_LIGHT_RED, VGAC_LIGHT_MAGENTA,
	VGAC_LIGHT_BROWN, VGAC_WHITE
};

static inline u16 vga_entry(unsigned char uc, enum vga_color fg, enum vga_color bg);

/* ---------- Framebuffer (VESA) ---------- */
#define FB_WIDTH  1024
#define FB_HEIGHT 768
#define FB_BPP    32

struct fb_info {
	u32 *addr;
	u32 pitch;
	u32 width;
	u32 height;
	u32 bpp;
	int available;
};

/* ---------- Public API ---------- */
void kernel_main(u32 magic, struct multiboot_info *mbi);
void kprintf(const char *fmt, ...);
void kputc(char c);
void kputs(const char *s);
void kclear(void);
void kmemset(void *ptr, u8 val, u32 len);
void kmemcpy(void *dst, const void *src, u32 len);
void kmemmove(void *dst, const void *src, u32 len);
int  kstrcmp(const char *a, const char *b);
size_t kstrlen(const char *s);
char *kstrcpy(char *dst, const char *src);
char *kstrncpy(char *dst, const char *src, u32 n);
int kstrncmp(const char *a, const char *b, u32 n);
u32 kstrnlen(const char *s, u32 max);
double kstrtod(const char *s);
void kpanic(const char *msg);

/* Simple bump allocator (early boot, before paging). */
void *kalloc(u32 size);
void kfree(void *ptr);

/* libc-compatible functions */
void *memcpy(void *dst, const void *src, u32 len);
void *memmove(void *dst, const void *src, u32 len);
void *memset(void *dst, int c, u32 len);
u32 strlen(const char *s);
int strcmp(const char *a, const char *b);
void *malloc(u32 size);
void free(void *ptr);
void *calloc(u32 count, u32 size);
int snprintf(char *buf, u32 size, const char *fmt, ...);
int vsnprintf(char *buf, u32 size, const char *fmt, __builtin_va_list args);
int printf(const char *fmt, ...);
int memcmp(const void *a, const void *b, u32 len);
int gettimeofday(void *tv, void *tz);
/* Math stubs (untuk stb_truetype SDF rendering) */
double fabs(double x);
double sqrt(double x);
double acos(double x);
double cos(double x);
double pow(double base, double exp);
double floor(double x);
double ceil(double x);
double fmod(double x, double y);
void __assert_fail(const char *assertion, const char *file, unsigned int line, const char *function);

/* I/O ports */
static inline void outb(u16 port, u8 val) {
	asm volatile ("outb %0, %1" : : "a"(val), "d"(port));
}
static inline u8 inb(u16 port) {
	u8 v;
	asm volatile ("inb %1, %0" : "=a"(v) : "d"(port));
	return v;
}
static inline void outw(u16 port, u16 val) {
	asm volatile ("outw %0, %1" : : "a"(val), "d"(port));
}
static inline u16 inw(u16 port) {
	u16 v;
	asm volatile ("inw %1, %0" : "=a"(v) : "d"(port));
	return v;
}
static inline void outl(u16 port, u32 val) {
	asm volatile ("outl %0, %1" : : "a"(val), "d"(port));
}
static inline u32 inl(u16 port) {
	u32 v;
	asm volatile ("inl %1, %0" : "=a"(v) : "d"(port));
	return v;
}
static inline void io_wait(void) {
	asm volatile ("jmp 1f\n1: jmp 2f\n2:");
}

/* ---------- PCI config space ---------- */
#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC

static inline u32 pci_read_reg(u8 bus, u8 dev, u8 func, u8 reg) {
	u32 addr = 0x80000000 | ((u32)bus << 16) | ((u32)dev << 11) |
	           ((u32)func << 8) | (reg & 0xFC);
	outb(PCI_CONFIG_ADDR, (u8)(addr & 0xFF));
	outb(PCI_CONFIG_ADDR + 1, (u8)((addr >> 8) & 0xFF));
	outb(PCI_CONFIG_ADDR + 2, (u8)((addr >> 16) & 0xFF));
	outb(PCI_CONFIG_ADDR + 3, (u8)((addr >> 24) & 0xFF));
	return inl(PCI_CONFIG_DATA);
}
static inline void pci_write_reg(u8 bus, u8 dev, u8 func, u8 reg, u32 val) {
	u32 addr = 0x80000000 | ((u32)bus << 16) | ((u32)dev << 11) |
	           ((u32)func << 8) | (reg & 0xFC);
	outb(PCI_CONFIG_ADDR, (u8)(addr & 0xFF));
	outb(PCI_CONFIG_ADDR + 1, (u8)((addr >> 8) & 0xFF));
	outb(PCI_CONFIG_ADDR + 2, (u8)((addr >> 16) & 0xFF));
	outb(PCI_CONFIG_ADDR + 3, (u8)((addr >> 24) & 0xFF));
	outl(PCI_CONFIG_DATA, val);
}

#endif /* ZWOS_KERNEL_H */
