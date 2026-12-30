; AmI x64 Asm 1.0 Example 4: MC68060 Integer + FPU + Control Register Demo
; Ideal for stepping in Debugger & inspecting hotspots in Profiler!
        INCLUDE "hardware/mc68060.i"

        SECTION math60,CODE

start:
        moveq   #9,d0
        moveq   #16,d1
        muls.l  d0,d0                   ; 9 * 9 = 81
        muls.l  d1,d1                   ; 16 * 16 = 256
        add.l   d1,d0                   ; 337
        fmove.l #144,fp0
        fsqrt.x fp0,fp1                 ; fp1 = 12.0
        fmove.l #3,fp2
        fmul.x  fp2,fp1                 ; fp1 = 36.0
        fadd.x  fp1,fp0                 ; fp0 = 180.0
        fmove.l fp0,d2                  ; d2 = 180
        move.l  #$12345678,d3
        bfextu  d3{8:8},d4              ; d4 = 0x34
        moveq   #5,d5
.spin:
        addq.l  #1,d4
        subq.l  #1,d5
        bne.s   .spin
        move.l  d2,d0                   ; return 180 in d0
        rts
        END
