#ifndef ZWOS_IDT_H
#define ZWOS_IDT_H
#include "kernel.h"
void idt_init(void);
void isr_handler(u32 n);
#endif