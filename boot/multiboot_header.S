/*
 * zwOS - Multiboot2 header (GAS / AT&T syntax, assembled by gcc).
 * GRUB looks for this header inside the kernel image to know how to load us.
 */

	.set MAGIC, 0xE85250D6
	.set ARCH, 0                 /* 0 = i386 */

	.section .multiboot_header, "a"
	.align 8
header_start:
	.long MAGIC
	.long ARCH
	.long header_end - header_start
	/* checksum: (magic + arch + length + checksum) == 0 (mod 2^32) */
	.long 0x100000000 - (MAGIC + ARCH + (header_end - header_start))

	/* Request a 1024x768 32-bit framebuffer from GRUB (optional hint). */
	.align 8
	.long 6                      /* tag type = framebuffer */
	.long 0                      /* flags */
	.long 20                     /* size */
	.long 1024                   /* width */
	.long 768                    /* height */
	.long 32                     /* depth */

	/* Required end tag. */
	.align 8
	.long 0                      /* type */
	.long 0                      /* flags */
	.long 8                      /* size */
header_end:
