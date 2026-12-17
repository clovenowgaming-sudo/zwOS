#ifndef ZWOS_TIMER_H
#define ZWOS_TIMER_H
#include "kernel.h"
void timer_init(void);
void timer_phase(u32 hz);
void timer_handler(void);
u32 timer_get_ticks(void);
void timer_wait(u32 ticks);
#endif