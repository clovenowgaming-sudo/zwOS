/*
 * zwOS - kernel/pic.c
 * Programmable Interrupt Controller (8259) initialization.
 * Remap IRQs 0-15 to interrupt vectors 32-47.
 */

#include "kernel.h"

void pic_init(void) {
	u8 mask1 = inb(0x21);
	u8 mask2 = inb(0xA1);

	outb(0x20, 0x11);   /* ICW1: init, ICW4 needed */
	io_wait();
	outb(0xA0, 0x11);
	io_wait();

	outb(0x21, 0x20);   /* ICW2: IRQ0 -> vector 32 */
	io_wait();
	outb(0xA1, 0x28);   /* ICW2: IRQ8 -> vector 40 */
	io_wait();

	outb(0x21, 0x04);   /* ICW3: slave PIC on IRQ2 */
	io_wait();
	outb(0xA1, 0x02);   /* ICW3: slave identity */
	io_wait();

	outb(0x21, 0x01);   /* ICW4: 8086 mode */
	io_wait();
	outb(0xA1, 0x01);
	io_wait();

	outb(0x21, mask1);  /* restore masks (all masked for now) */
	outb(0xA1, mask2);
}

void pic_mask_irq(u8 irq) {
	u16 port;
	u8 val;
	if (irq < 8) {
		port = 0x21;
	} else {
		port = 0xA1;
		irq -= 8;
	}
	val = inb(port) | (1 << irq);
	outb(port, val);
}

void pic_unmask_irq(u8 irq) {
	u16 port;
	u8 val;
	if (irq < 8) {
		port = 0x21;
	} else {
		port = 0xA1;
		irq -= 8;
	}
	val = inb(port) & ~(1 << irq);
	outb(port, val);
}

void pic_eoi(u8 irq) {
	if (irq >= 8) outb(0xA0, 0x20);
	outb(0x20, 0x20);
}
