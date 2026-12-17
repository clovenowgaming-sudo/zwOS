#ifndef ZWOS_FB_H
#define ZWOS_FB_H
#include "kernel.h"
struct fb_info;
void fb_init(struct multiboot_info *mbi);
struct fb_info *fb_get(void);
void fb_pixel(u32 x, u32 y, u32 color);
void fb_rect(u32 x, u32 y, u32 w, u32 h, u32 color);
void fb_clear(u32 color);
#endif