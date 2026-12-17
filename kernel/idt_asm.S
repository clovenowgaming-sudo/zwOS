/*
 * zwOS - kernel/idt.S
 * Interrupt Descriptor Table setup and common ISR stubs.
 */

	.section .data
	.align 8
	.global idt_entries
idt_entries:
	.skip 256 * 8           /* 256 entries x 8 bytes */

	.global idt_descriptor
idt_descriptor:
	.word 256 * 8 - 1
	.long idt_entries

	.section .text
	.global idt_load
	.global idt_set_gate
	.extern idt_entries
	.extern isr_common_stub

	/* ISR stubs 0-31: push error code (0 = none), jump to common handler. */
	.align 4
	.globl isr0
	.type isr0, @function
isr0:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr1
	.type isr1, @function
isr1:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr2
	.type isr2, @function
isr2:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr3
	.type isr3, @function
isr3:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr4
	.type isr4, @function
isr4:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr5
	.type isr5, @function
isr5:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr6
	.type isr6, @function
isr6:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr7
	.type isr7, @function
isr7:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr8
	.type isr8, @function
isr8:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr9
	.type isr9, @function
isr9:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr10
	.type isr10, @function
isr10:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr11
	.type isr11, @function
isr11:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr12
	.type isr12, @function
isr12:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr13
	.type isr13, @function
isr13:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr14
	.type isr14, @function
isr14:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr15
	.type isr15, @function
isr15:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr16
	.type isr16, @function
isr16:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr17
	.type isr17, @function
isr17:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr18
	.type isr18, @function
isr18:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr19
	.type isr19, @function
isr19:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr20
	.type isr20, @function
isr20:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr21
	.type isr21, @function
isr21:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr22
	.type isr22, @function
isr22:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr23
	.type isr23, @function
isr23:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr24
	.type isr24, @function
isr24:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr25
	.type isr25, @function
isr25:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr26
	.type isr26, @function
isr26:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr27
	.type isr27, @function
isr27:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr28
	.type isr28, @function
isr28:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr29
	.type isr29, @function
isr29:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr30
	.type isr30, @function
isr30:
	pushl $0
	pushl $0
	jmp isr_common_stub
	.align 4
	.globl isr31
	.type isr31, @function
isr31:
	pushl $0
	pushl $0
	jmp isr_common_stub

idt_load:
	lidt (idt_descriptor)
	ret

	/* Common stub: push interrupt number, call C handler, iret. */
	.global isr_common_stub
isr_common_stub:
	/* Save general registers. */
	pushal
	/* Call C handler with interrupt number in eax. */
	movl %esp, %eax        /* placeholder; real arg set by idt_set_gate wrappers */
	call isr_handler
	popal
	addl $8, %esp          /* pop the two pushed dwords */
	iret

	.section .bss
	.align 4
isr_num:
	.skip 4
