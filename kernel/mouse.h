#ifndef ZWOS_MOUSE_H
#define ZWOS_MOUSE_H
#include "kernel.h"

struct mouse_state {
	s8 x, y;
	u8 buttons;
	int left, right, middle;
};

void mouse_init(void);
void mouse_handler(void);
struct mouse_state *mouse_get(void);
#endif