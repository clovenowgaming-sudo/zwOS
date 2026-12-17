/*
 * zwOS - kernel/gui/wm.c
 * Window manager: desktop, windows, input handling.
 * Layout: vertical dock on the LEFT; windows float freely. No bottom
 * taskbar, no Windows-style start menu.
 */

#include "gui.h"
#include "fb.h"
#include "kbd.h"
#include "mouse.h"

struct gui gui;

static int next_window_id = 1;

static void default_window_draw(struct window *w) {
	struct fb_info *f = fb_get();
	if (!f->available) return;
	/* Border. */
	gui_draw_rect(w->x, w->y, w->w, w->h, C_BORDER);
	/* Inner shrink by border. */
	int ix = w->x + GUI_BORDER_WIDTH;
	int iy = w->y + GUI_BORDER_WIDTH;
	int iw = w->w - 2 * GUI_BORDER_WIDTH;
	int ih = w->h - 2 * GUI_BORDER_WIDTH;
	if (iw > 0 && ih > 0) {
		/* Title bar. */
		int th = GUI_TITLE_HEIGHT - 2 * GUI_BORDER_WIDTH;
		if (th > 0) {
			u32 tcol = w->focused ? C_TITLE_FOCUS : C_TITLE;
			gui_draw_rect(ix, iy, iw, th, tcol);
			gui_draw_text(ix + 8, iy + 4, w->title, C_TEXT, 1);
		}
		/* Body. */
		int by = iy + th + 4;
		int bh = ih - th - 4;
		if (bh > 0) gui_draw_rect(ix, by, iw, bh, C_BODY);
	}
	/* Let the app draw its content. */
	if (w->on_draw) w->on_draw(w);
}

void gui_init(void) {
	int i;
	kmemset(&gui, 0, sizeof(gui));
	gui.window_count = 0;
	gui.focused_index = -1;
	gui.mx = fb_get()->width / 2;
	gui.my = fb_get()->height / 2;
	for (i = 0; i < GUI_MAX_WINDOWS; i++) gui.windows[i].id = 0;
	gui.initialized = 1;
}

static int gui_find_free_slot(void) {
	int i;
	for (i = 0; i < GUI_MAX_WINDOWS; i++)
		if (!gui.windows[i].id) return i;
	return -1;
}

int gui_window_create(const char *title, int x, int y, int w, int h,
                      void (*on_draw)(struct window *)) {
	int slot = gui_find_free_slot();
	if (slot < 0) return -1;
	struct window *win = &gui.windows[slot];
	win->id = next_window_id++;
	win->x = x; win->y = y; win->w = w; win->h = h;
	win->visible = 1;
	win->focused = 0;
	win->buffer = 0;
	win->on_draw = on_draw;
	win->on_key = 0;
	win->on_click = 0;
	win->app_data = 0;
	kstrcpy(win->title, title);
	gui.window_count++;
	gui_window_focus(win->id);
	return win->id;
}

void gui_window_show(int id) {
	int i;
	for (i = 0; i < GUI_MAX_WINDOWS; i++)
		if (gui.windows[i].id == id) { gui.windows[i].visible = 1; break; }
}

void gui_window_hide(int id) {
	int i;
	for (i = 0; i < GUI_MAX_WINDOWS; i++)
		if (gui.windows[i].id == id) { gui.windows[i].visible = 0; break; }
}

void gui_window_focus(int id) {
	int i;
	for (i = 0; i < GUI_MAX_WINDOWS; i++) {
		gui.windows[i].focused = (gui.windows[i].id == id);
		if (gui.windows[i].id == id) gui.focused_index = i;
	}
}

void gui_window_close(int id) {
	int i;
	for (i = 0; i < GUI_MAX_WINDOWS; i++) {
		if (gui.windows[i].id == id) {
			kmemset(&gui.windows[i], 0, sizeof(struct window));
			gui.windows[i].id = 0;
			if (gui.focused_index == i) gui.focused_index = -1;
			gui.window_count--;
			break;
		}
	}
}

static int point_in_window(struct window *w, int mx, int my) {
	return w->visible && mx >= w->x && mx < w->x + w->w &&
	       my >= w->y && my < w->y + w->h;
}

static int point_in_title(struct window *w, int mx, int my) {
	return point_in_window(w, mx, my) &&
	       my >= w->y && my < w->y + GUI_TITLE_HEIGHT;
}

void gui_poll(void) {
	/* Keyboard: route to focused window. */
	struct window *fw = 0;
	int i;
	if (gui.focused_index >= 0 && gui.focused_index < GUI_MAX_WINDOWS)
		fw = &gui.windows[gui.focused_index];

	if (kbd_char_pending() && fw && fw->on_key) {
		fw->on_key(fw, kbd_getchar());
	}

	/* Mouse click handling (simplified: treat movement + state as click). */
	struct mouse_state *ms = mouse_get();
	int lmb = ms->left;

	/* If left button pressed, check title-bar drag / focus / dock. */
	if (lmb) {
		int clicked = 0;
		/* Focus topmost window under cursor. */
		for (i = GUI_MAX_WINDOWS - 1; i >= 0; i--) {
			struct window *w = &gui.windows[i];
			if (!w->id || !w->visible) continue;
			if (point_in_title(w, gui.mx, gui.my)) {
				gui_window_focus(w->id);
				gui.drag_window = w->id;
				gui.drag_offset_x = w->x - gui.mx;
				gui.drag_offset_y = w->y - gui.my;
				clicked = 1;
				break;
			} else if (point_in_window(w, gui.mx, gui.my)) {
				gui_window_focus(w->id);
				if (w->on_click) w->on_click(w, gui.mx - w->x, gui.my - w->y);
				clicked = 1;
				break;
			}
		}
		if (!clicked) {
			/* Maybe clicked the dock. */
			if (dock_hit(gui.mx, gui.my)) {
				/* dock action handled in gui_draw via app launch on click */
			}
		}
	}

	/* Drag. */
	if (gui.drag_window > 0) {
		for (i = 0; i < GUI_MAX_WINDOWS; i++) {
			if (gui.windows[i].id == gui.drag_window) {
				gui.windows[i].x = gui.mx + gui.drag_offset_x;
				gui.windows[i].y = gui.my + gui.drag_offset_y;
				break;
			}
		}
	}

	/* Update cursor position from mouse delta. */
	gui.mx += ms->x;
	gui.my -= ms->y;  /* screen y increases downward */
	if (gui.mx < 0) gui.mx = 0;
	if (gui.mx >= (int)fb_get()->width) gui.mx = fb_get()->width - 1;
	if (gui.my < 0) gui.my = 0;
	if (gui.my >= (int)fb_get()->height) gui.my = fb_get()->height - 1;
}

void gui_draw(void) {
	int i;
	gui_draw_desktop();
	gui_draw_dock();
	/* Draw windows back to front (lowest id first). */
	for (i = 0; i < GUI_MAX_WINDOWS; i++) {
		struct window *w = &gui.windows[i];
		if (w->id && w->visible) default_window_draw(w);
	}
	/* Draw mouse cursor (simple arrow/cross). */
	int cx = gui.mx, cy = gui.my;
	gui_draw_line(cx, cy, cx + 10, cy + 10, 0xFFffffff);
	gui_draw_line(cx + 10, cy + 10, cx, cy + 20, 0xFFffffff);
	gui_draw_rect(cx, cy, 3, 3, 0xFF000000);
}

void gui_draw_desktop(void) {
	struct fb_info *f = fb_get();
	if (!f->available) return;
	/* Latar belakang deep-purple dengan pola blob/radial (bukan Windows). */
	u32 base = C_DESKTOP;
	int cx = (int)f->width / 2;
	int cy = (int)f->height / 2;
	int maxr = (int)f->width > (int)f->height ? (int)f->width : (int)f->height;
	maxr /= 2;
	for (int y = 0; y < (int)f->height; y += 4) {
		for (int x = 0; x < (int)f->width; x += 4) {
			int dx = x - cx;
			int dy = y - cy;
			int r = dx * dx + dy * dy;
			u32 c = base;
			if (r < maxr * maxr / 4) {
				/* Blob di tengah - sedikit lebih terang. */
				c = 0xFF2a104a;
			} else if ((x / 64 + y / 64) % 2 == 0) {
				c = 0xFF1a0a2a;
			}
			gui_draw_rect(x, y, 4, 4, c);
		}
	}
}
