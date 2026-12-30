; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: aix/macros60.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

CALLSYS MACRO
        jsr     _LVO(a6)
        ENDM

PUSHM   MACRO
        movem.l ,-(sp)
        ENDM

POPM    MACRO
        movem.l (sp)+,
        ENDM

PROLOGUE MACRO
        movem.l d2-d7/a2-a6,-(sp)
        ENDM

EPILOGUE MACRO
        movem.l (sp)+,d2-d7/a2-a6
        rts
        ENDM
