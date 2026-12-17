/*
 * zwOS - kernel/isr.c
 * Default ISR / fault handlers (minimal).
 */

#include "kernel.h"

static const char *exceptions[] = {
	"Divide by zero", "Debug", "Non-maskable interrupt", "Breakpoint",
	"Overflow", "Bound range exceeded", "Invalid opcode", "Device not available",
	"Double fault", "Coprocessor segment overrun", "Invalid TSS",
	"Segment not present", "Stack-segment fault", "General protection fault",
	"Page fault", "x87 floating-point exception", "Alignment check",
	"Machine check", "SIMD floating-point exception", "Virtualization exception",
	"Reserved", "Reserved", "Reserved", "Reserved", "Reserved", "Reserved",
	"Reserved", "Reserved", "Reserved", "Reserved"
};

void isr_handler(u32 n) {
	if (n < 32) {
		kprintf("\n[zwOS] Exception: ");
		if (n < 32 && exceptions[n]) kputs((char *)exceptions[n]);
		else kprintf("unknown %u", n);
		kputs("\n[zwOS] Halting.\n");
		asm volatile ("cli");
		for (;;) asm volatile ("hlt");
	}
	if (n >= 32 && n < 48) {
		outb(0x20, 0x20);
		if (n >= 40) outb(0xA0, 0x20);
	}
}
