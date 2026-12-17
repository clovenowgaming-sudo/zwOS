/*
 * zwOS - kernel/gdt.c
 */

#include "kernel.h"

extern void gdt_load(void);

void gdt_init(void) {
	gdt_load();
}
