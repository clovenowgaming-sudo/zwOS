/*
 * zwOS - kernel/apps/filemanager.c
 * Simple built-in file manager (demo listing; real ATA/AHCI FS comes later).
 */

#include "gui/gui.h"

static const char *demo_files[] = {
	"/boot/kernel.elf",
	"/etc/zwos.conf",
	"/home/user/README.md",
	"/usr/bin/shell",
	"/usr/bin/browser",
	"/dev/keyboard",
	"/dev/mouse",
	"/net/e1000",
	0
};

void filemanager_on_draw(struct window *w) {
	int ix = w->x + GUI_BORDER_WIDTH;
	int iy = w->y + GUI_BORDER_WIDTH + GUI_TITLE_HEIGHT + 4;
	int i;
	gui_draw_text(ix, iy - 12, "zwFileManager - / (demo)", C_TEXT, 1);
	gui_draw_line(ix, iy - 4, ix + 200, iy - 4, C_BORDER);
	for (i = 0; demo_files[i]; i++) {
		char entry[64];
		kstrcpy(entry, "  ");
		kstrcpy(entry + 2, demo_files[i]);
		gui_draw_text(ix, iy + i * 10, entry, C_TEXT, 1);
	}
	gui_draw_text(ix, iy + (i + 1) * 10 + 4, "Storage drivers: ATA/AHCI stubs.", C_TEXT, 1);
}
