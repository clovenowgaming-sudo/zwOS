/*
 * zwOS - boot.S
 * Minimal multiboot2 entry. GRUB jumps here with:
 *   eax = magic, ebx = pointer to multiboot info structure.
 * We set up a stack and transfer control to the C kernel.
 */

	.section .text.boot
	.global boot_start
	.extern kernel_main

boot_start:
	/* Initialize a temporary stack. */
	movl $stack_top, %esp

	/* Arguments for kernel_main (cdecl, right-to-left): */
	pushl %ebx            /* 2nd arg: multiboot_info * */
	pushl %eax            /* 1st arg: magic */

	call kernel_main
	addl $8, %esp

	/* If kernel_main returns, halt. */
	cli
1:
	hlt
	jmp 1b

	.section .bss
	.align 16
stack_bottom:
	.skip 16384           /* 16 KiB kernel stack */
stack_top:
