.section .text.entry
.global ukernel_entry
.extern ukernel_main
.extern _bss_start
.extern _bss_end

ukernel_entry:
    cli
    cld
    /* Preserve BootInfo* in r12 */
    mov %rdi, %r12

    /* Zero BSS */
    lea _bss_start(%rip), %rdi
    lea _bss_end(%rip), %rcx
    sub %rdi, %rcx
    xor %eax, %eax
    rep stosb

    /* Set up 64 KiB aligned kernel boot stack */
    lea boot_stack_top(%rip), %rsp
    and $-16, %rsp

    /* Enable x87 FPU and SSE: clear CR0.EM|TS, set CR0.MP|NE, CR4.OSFXSR|OSXMMEXCPT */
    mov %cr0, %rax
    and $~0x0C, %rax
    or  $0x22, %rax
    mov %rax, %cr0
    mov %cr4, %rax
    or  $0x600, %rax
    mov %rax, %cr4
    fninit

    /* Call ukernel_main(BootInfo *) */
    mov %r12, %rdi
    call ukernel_main

.hang:
    cli
    hlt
    jmp .hang

.section .bss
.align 16
boot_stack_bottom:
    .skip 65536
boot_stack_top:
