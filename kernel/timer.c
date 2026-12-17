/*
 * zwOS - kernel/timer.c
 * PIT (8253/8254) channel 0, ~100 Hz ticks.
 */

#include "kernel.h"
#include "pic.h"

static volatile u32 timer_ticks = 0;

void timer_phase(u32 hz) {
	u32 divisor = 1193180 / hz;
	outb(0x43, 0x36);
	io_wait();
	outb(0x40, divisor & 0xFF);
	io_wait();
	outb(0x40, (divisor >> 8) & 0xFF);
}

void timer_handler(void) {
	timer_ticks++;
}

u32 timer_get_ticks(void) {
	return timer_ticks;
}

void timer_wait(u32 ticks) {
	u32 start = timer_ticks;
	while (timer_ticks - start < ticks) {
		asm volatile ("hlt" ::: "memory");
	}
}

void timer_init(void) {
	timer_phase(100);
	pic_unmask_irq(0);
}
