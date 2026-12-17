/*
 * zwOS - kernel/gui/dock.c
 * Vertical application dock on the LEFT side of the screen.
 * Intentional design departure from Windows: no bottom taskbar, no start
 * menu; instead a slim vertical launcher strip with neon buttons.
 */

#include "gui.h"
#include "fb.h"

struct dock_item {
	int id;
	const char *label;
	void (*launch)(void);
	int x, y;
};

static struct dock_item dock_items[] = {
	{ 1, "Terminal",  app_launch_terminal, 0, 0 },
	{ 2, "Files",     app_launch_filemanager, 0, 0 },
	{ 3, "Browser",   app_launch_browser, 0, 0 },
	{ 4, "Shutdown",  0, 0, 0 },
};
#define DOCK_COUNT (sizeof(dock_items) / sizeof(dock_items[0]))

void gui_draw_dock(void) {
	size_t i;
	int x = 0;
	int w = GUI_DOCK_WIDTH;
	int start_y = 80;
	int step = 90;
	/* Dock background. */
	gui_draw_rect(0, 0, w, (int)fb_get()->height, C_DOCK_BG);
	/* Top accent strip. */
	gui_draw_rect(0, 0, w, 4, C_DOCK_BTN);
	for (i = 0; i < DOCK_COUNT; i++) {
		int cy = start_y + i * step;
		dock_items[i].x = x;
		dock_items[i].y = cy;
		u32 btn = C_DOCK_BTN;
		gui_draw_rect(x + 12, cy - 26, w - 24, 52, btn);
		gui_draw_text(x + 12 + 14, cy - 26 + 18, dock_items[i].label, C_TEXT, 1);
	}
}

int dock_hit(int mx, int my) {
	size_t i;
	for (i = 0; i < DOCK_COUNT; i++) {
		if (mx >= dock_items[i].x && mx < dock_items[i].x + GUI_DOCK_WIDTH &&
		    my >= dock_items[i].y - 26 && my < dock_items[i].y + 26) {
			return dock_items[i].id;
		}
	}
	return 0;
}

/* ---------- App launchers ---------- */

static int win_terminal = 0;
static int win_files    = 0;
static int win_browser = 0;

void app_launch_terminal(void) {
	if (!win_terminal) {
		extern void terminal_on_draw(struct window *);
		extern void terminal_on_key(struct window *, char);
		win_terminal = gui_window_create("Terminal", 200, 100, 320, 240,
		                                 terminal_on_draw);
		gui.windows[gui.focused_index].on_key = terminal_on_key;
	} else {
		gui_window_show(win_terminal);
		gui_window_focus(win_terminal);
	}
}

void app_launch_filemanager(void) {
	if (!win_files) {
		extern void filemanager_on_draw(struct window *);
		win_files = gui_window_create("Files", 260, 160, 340, 260,
		                              filemanager_on_draw);
	} else {
		gui_window_show(win_files);
		gui_window_focus(win_files);
	}
}

void app_launch_browser(void) {
	if (!win_browser) {
		extern void browser_on_draw(struct window *);
		extern void browser_on_key(struct window *, char);
		win_browser = gui_window_create("zwBrowser", 320, 220, 560, 400,
		                                browser_on_draw);
		gui.windows[gui.focused_index].on_key = browser_on_key;
	} else {
		gui_window_show(win_browser);
		gui_window_focus(win_browser);
	}
}
