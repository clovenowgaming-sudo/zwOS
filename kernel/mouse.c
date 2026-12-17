/*
 * zwOS - kernel/mouse.c
 * PS/2 mouse driver (IRQ12). Basic packet parsing.
 */

#include "kernel.h"
#include "pic.h"

struct mouse_state {
	s8 x, y;
	u8 buttons;
	int left, right, middle;
} mouse;

static u8 mouse_packet[3];
static int mouse_idx = 0;

static void mouse_write(u8 val) {
	/* Wait for input buffer empty. */
	for (volatile int i = 0; i < 10000; i++) {
		if (!(inb(0x64) & 0x02)) break;
	}
	outb(0x60, val);
}

static u8 mouse_read(void) {
	while (inb(0x64) & 0x20) {}
	return inb(0x60);
}

void mouse_handler(void) {
	u8 val = inb(0x60);
	mouse_packet[mouse_idx++] = val;
	if (mouse_idx >= 3) {
		mouse_idx = 0;
		mouse.buttons = mouse_packet[0];
		mouse.left   = mouse.buttons & 0x1;
		mouse.right  = (mouse.buttons >> 1) & 0x1;
		mouse.middle = (mouse.buttons >> 2) & 0x1;
		mouse.x = (s8)mouse_packet[1];
		mouse.y = (s8)mouse_packet[2];
	}
	pic_eoi(12);
}

void mouse_init(void) {
	/* Enable auxiliary device. */
	outb(0x64, 0xA8);
	io_wait();
	/* Flush output. */
	while (inb(0x64) & 0x01) inb(0x60);
	/* Set mouse sampling / stream mode defaults. */
	mouse_write(0xD4); outb(0x60, 0xF4); io_wait(); mouse_read(); /* enable mouse */
	pic_unmask_irq(12);
}

struct mouse_state *mouse_get(void) {
	return &mouse;
}
