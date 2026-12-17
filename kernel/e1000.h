#ifndef ZWOS_E1000_H
#define ZWOS_E1000_H
#include "kernel.h"
void e1000_init(void);
int e1000_send(const void *pkt, u32 len);
int e1000_poll(void *buf, u32 *len);
int e1000_link_up(void);
void e1000_handler(void);
#endif