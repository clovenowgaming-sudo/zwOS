/*
 * zwOS - kernel/e1000.c
 * Intel e1000 gigabit network driver - STUB.
 *
 * Real implementation: probe PCI, map BAR0 MMIO, initialize RX/TX descriptor
 * rings, set MAC address, link, and interrupt handling. Then feed packets
 * into the TCP/IP stack (kernel/net/).
 *
 * Status: interface only; packet I/O not implemented.
 */

#include "kernel.h"

struct e1000_dev {
	u32 *mmio;
	u8 mac[6];
	int present;
};

static struct e1000_dev e1000;

void e1000_init(void) {
	/* PCI probe + MMIO mapping would go here. */
	e1000.present = 0;
	kputs("[zwOS] e1000: stub (PCI probe not implemented)\n");
}

int e1000_send(const void *pkt, u32 len) {
	(void)pkt; (void)len;
	return -1; /* not implemented */
}

int e1000_poll(void *buf, u32 *len) {
	(void)buf; (void)len;
	return 0; /* no packets */
}
