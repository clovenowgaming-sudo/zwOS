#ifndef ZWOS_KBD_H
#define ZWOS_KBD_H
#include "kernel.h"
void kbd_init(void);
void kbd_handler(void);
int kbd_char_pending(void);
char kbd_getchar(void);
u8 kbd_last(void);
#endif