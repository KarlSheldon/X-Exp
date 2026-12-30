/* Real-mode 16 -> 32 -> 64-bit SMP AP startup trampoline.
 * Copied verbatim by smp_init() to physical address 0x8000 (reserved by PMM).
 * Mailbox layout at physical 0x8F00:
 *   +0x00: uint32_t cr3_pa
 *   +0x08: uint64_t entry64   (void smp_ap_entry_c(uint32_t slot))
 *   +0x10: uint64_t stack_top (16-byte aligned)
 *   +0x18: uint32_t cpu_slot
 *   +0x1C: volatile uint32_t ap_ack
 */
.section .rodata
.align 16
.global ap_trampoline_start
.global ap_trampoline_end

.equ AP_BASE,    0x8000
.equ AP_MAILBOX, 0x8F00

ap_trampoline_start:
.code16
    cli
    cld
    xorw %ax, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss

    /* lgdt [AP_BASE + (ap_gdt32_ptr - ap_trampoline_start)] */
    lgdtw (AP_BASE + (ap_gdt32_ptr - ap_trampoline_start))

    movl %cr0, %eax
    orl  $0x00000001, %eax      /* CR0.PE */
    movl %eax, %cr0

    /* Far jump to 32-bit protected mode (CS = 0x08) */
    .byte 0x66, 0xEA
    .long (AP_BASE + (ap_pm32 - ap_trampoline_start))
    .word 0x0008

.align 16
ap_pm32:
.code32
    movw $0x0010, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    movw %ax, %ss

    /* Enable PAE */
    movl %cr4, %eax
    orl  $0x00000020, %eax      /* CR4.PAE */
    movl %eax, %cr4

    /* Load BSP PML4 physical address from mailbox +0x00 */
    movl AP_MAILBOX, %eax
    movl %eax, %cr3

    /* Enable Long Mode (IA32_EFER.LME) */
    movl $0xC0000080, %ecx
    rdmsr
    orl  $0x00000100, %eax      /* LME */
    wrmsr

    /* Enable paging + write-protect + monitor coprocessor (clear EM) */
    movl %cr0, %eax
    andl $0xFFFFFFFB, %eax      /* clear CR0.EM */
    orl  $0x80010002, %eax      /* PG | WP | MP */
    movl %eax, %cr0

    /* Far jump to 64-bit long mode (CS = 0x18) */
    .byte 0xEA
    .long (AP_BASE + (ap_lm64 - ap_trampoline_start))
    .word 0x0018

.align 16
ap_lm64:
.code64
    movw $0x0010, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    movw %ax, %ss

    /* Absolute 32-bit loads are valid in identity-mapped 0..4 GiB */
    movl $AP_MAILBOX, %ebx
    movq 0x10(%rbx), %rsp       /* stack_top */
    xorq %rbp, %rbp
    movl 0x18(%rbx), %edi       /* cpu_slot */
    movq 0x08(%rbx), %rax       /* entry64 */
    call *%rax

.ap_halt:
    cli
    hlt
    jmp .ap_halt

.align 8
ap_gdt32:
    .quad 0x0000000000000000    /* 0x00: null */
    .quad 0x00CF9A000000FFFF    /* 0x08: 32-bit flat code */
    .quad 0x00CF92000000FFFF    /* 0x10: 32/64-bit flat data */
    .quad 0x00AF9A000000FFFF    /* 0x18: 64-bit code */
ap_gdt32_end:

.align 4
ap_gdt32_ptr:
    .word (ap_gdt32_end - ap_gdt32 - 1)
    .long (AP_BASE + (ap_gdt32 - ap_trampoline_start))

ap_trampoline_end:
