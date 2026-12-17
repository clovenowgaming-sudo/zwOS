/*
 * zwOS - kernel/gui/gui.h
 * Window manager / UI definitions.
 * Design: neo-brutalist / retro-futurist. Thick black borders, bold neon
 * accents, a vertical dock on the LEFT (not a bottom Windows taskbar),
 * radial/blob-ish desktop background. Nothing resembles Windows.
 */

#ifndef ZWOS_GUI_H
#define ZWOS_GUI_H

#include "kernel.h"

#define GUI_MAX_WINDOWS 8
#define GUI_TITLE_HEIGHT 30
#define GUI_BORDER_WIDTH 6          /* thick neo-brutalist border */
#define GUI_DOCK_WIDTH 86
#define GUI_DOCK_BTN_SIZE 64

/* UI colors (XRGB 8:8:8). Distinct from Windows. */
#define C_DESKTOP     0xFF1a0a2a   /* deep purple background */
#define C_BORDER      0xFF000000   /* thick black outline */
#define C_TITLE       0xFFff00ff   /* magenta title bar (unfocused) */
#define C_TITLE_FOCUS 0xFF00ffff   /* cyan title bar (focused) */
#define C_BODY        0xFFe6e6e6   /* off-white window body */
#define C_TEXT        0xFF000000   /* black text */
#define C_DOCK_BG     0xFF0c0c1c   /* dark navy dock */
#define C_DOCK_BTN    0xFF00ff88   /* neon green dock button */
#define C_DOCK_BTN_ACT 0xFFffff00  /* yellow active button */

struct window {
	int id;
	int x, y;
	int w, h;
	char title[32];
	int visible;
	int focused;
	u32 *buffer;           /* offscreen window buffer (optional) */
	void (*on_draw)(struct window *w);
	void (*on_key)(struct window *w, char c);
	void (*on_click)(struct window *w, int mx, int my);
	void *app_data;
};

struct gui {
	struct window windows[GUI_MAX_WINDOWS];
	int window_count;
	int focused_index;
	int mx, my;
	int drag_window;
	int drag_offset_x, drag_offset_y;
	int initialized;
};

extern struct gui gui;

void gui_init(void);
void gui_poll(void);            /* process keyboard/mouse input */
void gui_draw(void);            /* draw desktop + all windows + dock */
void gui_shutdown(void);

/* Window management */
int gui_window_create(const char *title, int x, int y, int w, int h,
                      void (*on_draw)(struct window *));
void gui_window_show(int id);
void gui_window_hide(int id);
void gui_window_focus(int id);
void gui_window_close(int id);

/* Drawing primitives */
void gui_draw_rect(int x, int y, int w, int h, u32 color);
void gui_draw_line(int x1, int y1, int x2, int y2, u32 color);
void gui_draw_text(int x, int y, const char *text, u32 color, int scale);

/* Desktop background (blob / radial pattern, not Windows). */
void gui_draw_desktop(void);

/* Dock (vertical, left side) */
void gui_draw_dock(void);
int  dock_hit(int mx, int my);

/* App launchers from the dock */
void app_launch_terminal(void);
void app_launch_filemanager(void);
void app_launch_browser(void);

#endif /* ZWOS_GUI_H */
