/*
 * zwOS - linker script.
 * The multiboot header is placed first so GRUB finds it within the first
 * 8 KiB of the kernel image. The kernel is loaded at 1 MiB.
 */

OUTPUT_FORMAT(elf32-i386)
ENTRY(boot_start)

SECTIONS
{
	/* Start at 1 MiB - classic kernel load address. */
	. = 1M;

	/* Multiboot2 header must be early in the file. */
	. = ALIGN(4096);
	.multiboot_header : {
		. = ALIGN(8);
		KERNEL_MULTIBOOT_HEADER_START = .;
		*(.multiboot_header)
		KERNEL_MULTIBOOT_HEADER_END = .;
	}

	/* Read-only code. */
	. = ALIGN(4096);
	.text : {
		. = ALIGN(4);
		*(.text.boot)
		*(.text)
		*(.text.*)
		. = ALIGN(4);
		etext = .;
	}

	/* Read-only data. */
	.rodata : {
		. = ALIGN(4);
		*(.rodata)
		*(.rodata.*)
		. = ALIGN(4);
		erodata = .;
	}

	/* Read-write data. */
	. = ALIGN(4096);
	.data : {
		. = ALIGN(4);
		*(.data)
		*(.data.*)
		. = ALIGN(4);
		edata = .;
	}

	/* Zero-initialized data. */
	. = ALIGN(4096);
	.bss : {
		. = ALIGN(4);
		*(.bss)
		*(.bss.*)
		*(COMMON)
		. = ALIGN(4);
		end = .;
	}

	/DISCARD/ : {
		*(.note.*)
		*(.comment)
	}
}
