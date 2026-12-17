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

#define IDT_ENTRY(handler)                                              \
	.align 4                                                            \
	.globl handler                                                      \
	.type handler, @function                                            \
handler:                                                                \
	pushl $0                                                            \
	pushl $0                                                            \
	jmp isr_common_stub

	.section .text
	.global idt_load
	.global idt_set_gate
	.extern idt_entries
	.extern isr_common_stub

	/* Define a few ISR stubs (0-31) as examples; rest point to common. */
	IDT_ENTRY(isr0)
	IDT_ENTRY(isr1)
	IDT_ENTRY(isr2)
	IDT_ENTRY(isr3)
	IDT_ENTRY(isr4)
	IDT_ENTRY(isr5)
	IDT_ENTRY(isr6)
	IDT_ENTRY(isr7)
	IDT_ENTRY(isr8)
	IDT_ENTRY(isr9)
	IDT_ENTRY(isr10)
	IDT_ENTRY(isr11)
	IDT_ENTRY(isr12)
	IDT_ENTRY(isr13)
	IDT_ENTRY(isr14)
	IDT_ENTRY(isr15)
	IDT_ENTRY(isr16)
	IDT_ENTRY(isr17)
	IDT_ENTRY(isr18)
	IDT_ENTRY(isr19)
	IDT_ENTRY(isr20)
	IDT_ENTRY(isr21)
	IDT_ENTRY(isr22)
	IDT_ENTRY(isr23)
	IDT_ENTRY(isr24)
	IDT_ENTRY(isr25)
	IDT_ENTRY(isr26)
	IDT_ENTRY(isr27)
	IDT_ENTRY(isr28)
	IDT_ENTRY(isr29)
	IDT_ENTRY(isr30)
	IDT_ENTRY(isr31)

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
