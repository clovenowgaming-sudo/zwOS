/*
 * zwOS - kernel/apps/terminal.c
 * Built-in terminal/console application.
 */

#include "gui/gui.h"

#define TERM_COLS 38
#define TERM_ROWS 12

static char term_buf[TERM_ROWS][TERM_COLS + 1];
static int term_row = 0, term_col = 0;

static void term_putc(char c) {
	if (c == '\n') { term_col = 0; if (++term_row >= TERM_ROWS) term_row = TERM_ROWS - 1; return; }
	if (c == '\b') { if (term_col > 0) { term_col--; term_buf[term_row][term_col] = ' '; } return; }
	if (term_col < TERM_COLS) {
		term_buf[term_row][term_col++] = c;
		if (term_col >= TERM_COLS) { term_col = 0; if (++term_row >= TERM_ROWS) term_row = TERM_ROWS - 1; }
	}
}

static void term_scroll(void) {
	int r;
	for (r = 1; r < TERM_ROWS; r++)
		kstrcpy(term_buf[r - 1], term_buf[r]);
	kmemset(term_buf[TERM_ROWS - 1], ' ', TERM_COLS);
	term_buf[TERM_ROWS - 1][TERM_COLS] = 0;
	term_row = TERM_ROWS - 1;
}

void terminal_on_draw(struct window *w) {
	int ix = w->x + GUI_BORDER_WIDTH;
	int iy = w->y + GUI_BORDER_WIDTH + GUI_TITLE_HEIGHT + 4;
	int r;
	char line[TERM_COLS + 2];
	/* Draw prompt + buffer. */
	for (r = 0; r < TERM_ROWS; r++) {
		kmemset(line, ' ', TERM_COLS);
		if (term_buf[r][0]) kstrcpy(line, term_buf[r]);
		line[TERM_COLS] = 0;
		gui_draw_text(ix, iy + r * 9, line, C_TEXT, 1);
	}
	gui_draw_text(ix, iy + TERM_ROWS * 9, "> zw$ ", C_TEXT, 1);
}

void terminal_on_key(struct window *w, char c) {
	(void)w;
	if (c == '\n') {
		term_putc('\n');
		term_scroll();
		term_col = 0;
	} else if (c == '\b') {
		term_putc('\b');
	} else if (c >= 32 && c < 127) {
		term_putc(c);
		if (term_col >= TERM_COLS) { term_scroll(); term_col = 0; }
	}
}
