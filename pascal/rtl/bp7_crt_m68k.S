/* Clean-room MC68060 setjmp/longjmp for Borland Pascal 7 / Free Pascal runtime.
 * Works identically for freestanding AmigaDOS Hunk (-Tamiga) and POSIX ELF32 (-Tposix).
 * jb layout: 13 uint32_t words (52 bytes):
 *   [0..10] = d2..d7, a2..a6
 *   [11]    = sp at setjmp entry
 *   [12]    = return PC
 */
    .text
    .align 2

    .globl bp7_setjmp
    .type bp7_setjmp, @function
bp7_setjmp:
    move.l  4(%sp), %a0
    movem.l %d2-%d7/%a2-%a6, (%a0)
    move.l  %sp, 44(%a0)
    move.l  (%sp), 48(%a0)
    moveq   #0, %d0
    rts
    .size bp7_setjmp, .-bp7_setjmp

    .globl bp7_longjmp
    .type bp7_longjmp, @function
bp7_longjmp:
    move.l  4(%sp), %a0
    move.l  8(%sp), %d0
    bne.s   .Lnz
    moveq   #1, %d0
.Lnz:
    move.l  44(%a0), %sp
    addq.l  #4, %sp
    move.l  48(%a0), %a1
    movem.l (%a0), %d2-%d7/%a2-%a6
    jmp     (%a1)
    .size bp7_longjmp, .-bp7_longjmp

    .section .note.GNU-stack,"",@progbits
