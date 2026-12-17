/*
 * zwOS - kernel/gdt.S
 * Global Descriptor Table (flat model for kernel).
 */

	.section .data
	.align 8
gdt_start:
	/* Null descriptor. */
	.long 0
	.long 0

	/* Code descriptor: base=0, limit=0xFFFFF, 4KiB granularity, 32-bit, present, ring0, exec/read. */
	.long 0x0000FFFF
	.long 0x00CF9A00

	/* Data descriptor: base=0, limit=0xFFFFF, 4KiB granularity, 32-bit, present, ring0, read/write. */
	.long 0x0000FFFF
	.long 0x00CF9200

gdt_end:

gdt_descriptor:
	.word gdt_end - gdt_start - 1
	.long gdt_start

#define GDT_CODE (0x08)
#define GDT_DATA (0x10)

	.section .text
	.global gdt_load
	.extern gdt_descriptor

gdt_load:
	lgdt (gdt_descriptor)
	/* Far jump to refresh CS and enter flat model. */
	jmp $GDT_CODE, $.flush
.flush:
	ret
