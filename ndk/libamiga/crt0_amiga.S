/* Clean-room AmigaOS68k Hunk startup & generic MC68060 LVO trampoline.
 * Compatible with upstream m68k-linux-gnu-gcc 13.3.0 (no Bebbo reg-asm casts). */

    .section .text._start, "ax", @progbits
    .global _start
_start:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  (0x00000004).w, %a2
    move.l  %a2, SysBase
    move.l  %d0, -(%sp)          /* arg_len */
    move.l  %a0, -(%sp)          /* arg_ptr */
    jsr     __amiga_crt_start
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

/* unsigned long __amiga_lvo_call(void *base, long neg_lvo, const unsigned long *regs14)
 * regs14 layout: [0..7] = D0..D7, [8..13] = A0..A5; A6 = base */
    .section .text, "ax", @progbits
    .global __amiga_lvo_call
__amiga_lvo_call:
    movem.l %d2-%d7/%a2-%a6, -(%sp)   /* 44 bytes; args at 48/52/56(sp) */
    move.l  48(%sp), %a6              /* base */
    move.l  %a6, %a0
    add.l   52(%sp), %a0              /* a0 = base + neg_lvo */
    move.l  56(%sp), %a1              /* a1 = regs14 */
    pea     .Lret(%pc)                /* push return address */
    move.l  %a0, -(%sp)               /* push target LVO */
    movem.l (%a1), %d0-%d7/%a0-%a5    /* load all 14 Amiga regs */
    rts                               /* jump to LVO; LVO's RTS returns to .Lret */
.Lret:
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

/* unsigned long __amiga_call_hook(void *hook, void *obj, void *msg)
 * Loads A0=hook, A2=obj, A1=msg and also pushes (hook, obj, msg) for C hooks. */
    .global __amiga_call_hook
__amiga_call_hook:
    movem.l %d2-%d7/%a2-%a6, -(%sp)   /* 44 bytes; args at 48/52/56(sp) */
    move.l  48(%sp), %a0
    move.l  52(%sp), %a2
    move.l  56(%sp), %a1
    move.l  8(%a0), %a3               /* h_Entry */
    move.l  %a1, -(%sp)
    move.l  %a2, -(%sp)
    move.l  %a0, -(%sp)
    jsr     (%a3)
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.section .note.GNU-stack,"",@progbits
