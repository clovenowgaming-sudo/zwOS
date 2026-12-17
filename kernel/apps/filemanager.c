/*
 * zwOS - kernel/apps/filemanager.c
 * File manager bawaan zwOS.
 *
 * Menampilkan:
 *   - Drive penyimpanan terdeteksi (ATA/AHCI) dengan ukuran
 *   - Daftar file demo di "/"
 *   - Opsi baca sektor disk (diagnostik)
 *
 * Integrasi dengan driver ATA/AHCI di kernel/.
 */

#include "gui/gui.h"
#include "../ata.h"
#include "../ahci.h"
#include "kernel.h"

/* ---------- State ---------- */
static int fm_selected = 0;
static int fm_scroll = 0;

/* ---------- Disk info ---------- */
static char disk_lines[16][64];
static int disk_count = 0;

static void fm_scan_disks(void) {
	disk_count = 0;
	/* ATA drives. */
	for (int i = 0; i < 4; i++) {
		if (ata_drive_present(i)) {
			u32 sec = ata_drive_sectors(i);
			u32 mb = (sec * 512) / (1024 * 1024);
			kstrcpy(disk_lines[disk_count], "ATA ");
			char n[4]; n[0] = '0' + i; n[1] = 0;
			kstrncpy(disk_lines[disk_count] + 4, n, 60);
			kstrncpy(disk_lines[disk_count] + kstrlen(disk_lines[disk_count]), " - ", 60);
			kstrncpy(disk_lines[disk_count] + kstrlen(disk_lines[disk_count]), "MB:", 60);
			char mbstr[16];
			mbstr[0] = '0' + (mb / 100) % 10;
			mbstr[1] = '0' + (mb / 10) % 10;
			mbstr[2] = '0' + mb % 10;
			mbstr[3] = 0;
			kstrncpy(disk_lines[disk_count] + kstrlen(disk_lines[disk_count]), mbstr, 60);
			disk_count++;
		}
	}
	/* AHCI ports. */
	for (int i = 0; i < 32; i++) {
		if (disk_count >= 16) break;
		if (ahci_port_present(i)) {
			u32 sec = ahci_port_sectors(i);
			u32 mb = (sec * 512) / (1024 * 1024);
			kstrcpy(disk_lines[disk_count], "AHCI ");
			char n[4]; n[0] = '0' + i; n[1] = 0;
			kstrncpy(disk_lines[disk_count] + 5, n, 59);
			kstrncpy(disk_lines[disk_count] + kstrlen(disk_lines[disk_count]), " - ", 59);
			kstrncpy(disk_lines[disk_count] + kstrlen(disk_lines[disk_count]), "MB:", 59);
			char mbstr[16];
			mbstr[0] = '0' + (mb / 100) % 10;
			mbstr[1] = '0' + (mb / 10) % 10;
			mbstr[2] = '0' + mb % 10;
			mbstr[3] = 0;
			kstrncpy(disk_lines[disk_count] + kstrlen(disk_lines[disk_count]), mbstr, 59);
			disk_count++;
		}
	}
	if (disk_count == 0) {
		kstrcpy(disk_lines[0], "Tidak ada drive penyimpanan terdeteksi.");
		disk_count = 1;
	}
}

/* ---------- File list (demo) ---------- */
static const char *demo_files[] = {
	"/boot/kernel.elf",
	"/boot/multiboot_header.bin",
	"/etc/zwos.conf",
	"/etc/fstab",
	"/home/user/README.md",
	"/home/user/shell_history",
	"/usr/bin/shell",
	"/usr/bin/browser",
	"/usr/bin/filemanager",
	"/usr/bin/terminal",
	"/dev/ata0",
	"/dev/ata1",
	"/dev/ahci0",
	"/dev/keyboard",
	"/dev/mouse",
	"/dev/e1000",
	"/net/dhcp",
	"/net/dns",
	0
};

/* ---------- Render ---------- */
void filemanager_on_draw(struct window *w) {
	int ix = w->x + GUI_BORDER_WIDTH;
	int iy = w->y + GUI_BORDER_WIDTH + GUI_TITLE_HEIGHT + 4;
	int iw = w->w - 2 * GUI_BORDER_WIDTH;

	static int scanned = 0;
	if (!scanned) {
		fm_scan_disks();
		scanned = 1;
	}

	/* Header. */
	gui_draw_text(ix, iy, "zwFileManager - / (disk + demo)", C_TEXT, 1);
	gui_draw_line(ix, iy + 8, ix + iw - 8, iy + 8, C_BORDER);
	iy += 16;

	/* Disk drives. */
	gui_draw_text(ix, iy, "[Drive]", C_TEXT, 1);
	iy += 10;
	int start = fm_scroll < disk_count ? fm_scroll : 0;
	int show = (iw / 8); /* approximasi jumlah baris yang muat */
	for (int i = start; i < disk_count && i < start + 6; i++) {
		u32 color = (i == fm_selected) ? C_DOCK_BTN_ACT : C_TEXT;
		char line[72];
		kstrcpy(line, "  ");
		kstrncpy(line + 2, disk_lines[i], 68);
		gui_draw_text(ix, iy, line, color, 1);
		iy += 10;
	}
	iy += 6;

	/* File demo. */
	gui_draw_text(ix, iy, "[Berkas]", C_TEXT, 1);
	iy += 10;
	for (int i = 0; demo_files[i] && iy < w->y + w->h - 20; i++) {
		u32 color = (i == fm_selected) ? C_DOCK_BTN_ACT : C_TEXT;
		gui_draw_text(ix, iy, demo_files[i], color, 1);
		iy += 10;
	}

	/* Footer. */
	gui_draw_text(ix, iy + 6, "Klik drive untuk info detail (FILESYS: tersedia pada versi berikutnya).", C_TEXT, 1);
}
