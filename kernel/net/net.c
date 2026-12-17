/*
 * zwOS - kernel/net/net.c
 * TCP/IP stack - STUB.
 */

#include "net.h"

void net_init(void) {
	kputs("[zwOS] net: TCP/IP stack stub (lwIP or native stack TBD)\n");
}

void net_poll(void) {
	/* called each main-loop iteration */
}
