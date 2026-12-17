/*
 * zwOS - kernel/net/net.h
 * TCP/IP stack interface.
 * Option A: write a minimal stack here (Ethernet, IPv4, TCP, UDP, DHCP).
 * Option B: integrate lwIP (contrib as submodule, adapt netif to e1000).
 *
 * Both are not implemented in this skeleton.
 */

#ifndef ZWOS_NET_H
#define ZWOS_NET_H

#include "kernel.h"

void net_init(void);
void net_poll(void);   /* called from main loop */

#endif /* ZWOS_NET_H */
