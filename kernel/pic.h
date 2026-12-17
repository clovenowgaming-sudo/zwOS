#ifndef ZWOS_PIC_H
#define ZWOS_PIC_H
#include "kernel.h"
void pic_init(void);
void pic_mask_irq(u8 irq);
void pic_unmask_irq(u8 irq);
void pic_eoi(u8 irq);
#endif