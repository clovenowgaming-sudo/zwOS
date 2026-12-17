/*
 * zwOS - kernel/kernel.c
 * Main kernel: initialize subsystems, launch GUI, run main loop.
 */

#include "kernel.h"
#include "gdt.h"
#include "idt.h"
#include "pic.h"
#include "timer.h"
#include "kbd.h"
#include "mouse.h"
#include "fb.h"
#include "gui/gui.h"
#include "e1000.h"
#include "net/net.h"
#include "gui/font.h"
#include "ata.h"
#include "ahci.h"

/* Simbol font TTF yang disematkan (dihasilkan oleh objcopy dari font.ttf). */
extern u8 _binary_kernel_gui_fonts_font_ttf_start[];
extern u8 _binary_kernel_gui_fonts_font_ttf_end[];
extern u8 _binary_kernel_gui_fonts_font_ttf_size[];

/* Forward declarations for app draw/key handlers (defined in apps/). */
extern void terminal_on_draw(struct window *);
extern void terminal_on_key(struct window *, char);
extern void filemanager_on_draw(struct window *);
extern void browser_on_draw(struct window *);
extern void browser_on_key(struct window *, char);

void kernel_main(u32 magic, struct multiboot_info *mbi) {
	(void)magic;

	/* 1. Early console (VGA text). */
	kclear();
	kputs("== zwOS boot ==\n");
	kputs("Initializing hardware...\n");

	/* 2. CPU / interrupts. */
	gdt_init();
	idt_init();
	pic_init();
	timer_init();
	__asm__ __volatile__ ("sti");  /* enable interrupts */

	/* 3. Input. */
	kbd_init();
	mouse_init();

	/* 4. Framebuffer (requested 1024x768 via multiboot header). */
	fb_init(mbi);
	if (fb_get()->available) {
		kprintf("Framebuffer: %ux%u %ubpp at %p\n",
			fb_get()->width, fb_get()->height, fb_get()->bpp, fb_get()->addr);
		/* Muat font TTF yang disematkan untuk rendering teks halus. */
		u32 font_size = (u32)(_binary_kernel_gui_fonts_font_ttf_end -
				      _binary_kernel_gui_fonts_font_ttf_start);
		if (font_load_memory(_binary_kernel_gui_fonts_font_ttf_start, font_size, 16.0f) == 0)
			kputs("Font TTF dimuat (rendering halus aktif).\n");
		else
			kputs("Font TTF gagal dimuat; fallback font bitmap.\n");
	} else {
		kputs("No framebuffer; using VGA text mode only.\n");
	}

	/* 5. Drivers. */
	e1000_init();
	net_init();
	ata_init();
	ahci_init();

	/* 5b. Jaringan: mulai DHCP untuk mendapatkan IP. */
	net_dhcp_start();

	/* 6. GUI. */
	gui_init();
	gui_draw_desktop();

	/* 7. Launch built-in apps from the dock (demo). */
	app_launch_terminal();
	app_launch_filemanager();
	app_launch_browser();

	kputs("Entering main loop...\n");

	/* 8. Main loop. */
	for (;;) {
		gui_poll();        /* keyboard + mouse + window drag/focus */
		gui_draw();        /* redraw desktop, windows, dock, cursor */
		net_poll();        /* network stack polling */
		timer_wait(2);     /* ~50 Hz UI refresh */
	}
}
