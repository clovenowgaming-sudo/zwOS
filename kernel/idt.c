/*
 * zwOS - kernel/idt.c
 * IDT gate setup and default interrupt handler.
 */

#include "kernel.h"

#define IDT_ENTRIES 256

struct idt_gate {
	u16 offset_low;
	u16 selector;
	u8  ist;
	u8  type_attr;
	u16 offset_mid;
	u16 offset_hi;
} __attribute__((packed));

extern struct idt_gate idt_entries[IDT_ENTRIES];   /* defined in idt.S as bytes */
extern void idt_load(void);
extern void isr0(void), isr1(void), isr2(void), isr3(void), isr4(void), isr5(void), isr6(void), isr7(void);
extern void isr8(void), isr9(void), isr10(void), isr11(void), isr12(void), isr13(void), isr14(void), isr15(void);
extern void isr16(void), isr17(void), isr18(void), isr19(void), isr20(void), isr21(void), isr22(void), isr23(void);
extern void isr24(void), isr25(void), isr26(void), isr27(void), isr28(void), isr29(void), isr30(void), isr31(void);

/* IRQ stubs (32-47) filled by pic.c */
extern void irq0(void), irq1(void), irq2(void), irq3(void), irq4(void), irq5(void), irq6(void), irq7(void);
extern void irq8(void), irq9(void), irq10(void), irq11(void), irq12(void), irq13(void), irq14(void), irq15(void);

static void idt_set_gate(u32 n, void *handler, u16 selector, u8 type_attr) {
	struct idt_gate *g = &idt_entries[n];
	u32 addr = (u32)handler;
	g->offset_low  = addr & 0xFFFF;
	g->selector    = selector;
	g->ist         = 0;
	g->type_attr   = type_attr;
	g->offset_mid  = (addr >> 16) & 0xFFFF;
	g->offset_hi   = (addr >> 16) >> 16; /* top 16 bits */
}

static void (*irq_handlers[16])(void) = {0};

void irq_register_handler(u8 irq, void *handler) {
	irq_handlers[irq] = handler;
}

static void isr_handler(u32 n) {
	(void)n;
	/* Default: just acknowledge PIC if IRQ. */
	if (n >= 32 && n < 48) {
		outb(0x20, 0x20);
		if (n >= 40) outb(0xA0, 0x20);
	}
}

void idt_init(void) {
	/* Set all entries to a default fault handler first (isr0..31 exist). */
	void (*handlers[])(void) = { isr0, isr1, isr2, isr3, isr4, isr5, isr6, isr7,
	                             isr8, isr9, isr10, isr11, isr12, isr13, isr14, isr15,
	                             isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23,
	                             isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31 };
	int i;
	for (i = 0; i < 32; i++)
		idt_set_gate(i, (void *)(uintptr_t)handlers[i], 0x08, 0x8E);

	idt_load();
}
