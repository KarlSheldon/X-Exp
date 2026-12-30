; AmI x64 Asm 1.0 Example 3: Macros, Procedures, Local Labels, REPT & Conditionals
ENABLE_ADD      EQU     1

ADDVAL  MACRO
        add\0   #\1,\2
        ENDM

SUM_TO  MACRO
        moveq   #0,\2
        moveq   #\1,d7
.sl_\@:
        add.l   d7,\2
        subq.l  #1,d7
        bne.s   .sl_\@
        ENDM

        SECTION code,CODE

start:
        SUM_TO  10,d0                   ; d0 = 55
        IFNE    ENABLE_ADD
        ADDVAL.L 5,d0                   ; d0 = 60
        ENDC
        bsr.w   double_val              ; d0 = 120
        REPT    3
        addq.l  #1,d0                   ; d0 = 123
        ENDR
        rts

        PROC    double_val,d1-d2
        move.l  d0,d1
        move.l  d0,d2
.loop:
        add.l   d1,d0
        sub.l   d2,d2
        bne.s   .loop
        ENDP

        END
