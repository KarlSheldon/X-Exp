; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: exec/memory.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

MEMF_ANY        EQU     0
MEMF_PUBLIC     EQU     1
MEMF_CHIP       EQU     2
MEMF_FAST       EQU     4
MEMF_LOCAL      EQU     256
MEMF_24BITDMA   EQU     512
MEMF_KICK       EQU     1024
MEMF_CLEAR      EQU     65536
MEMF_LARGEST    EQU     131072
MEMF_REVERSE    EQU     262144
MEMF_TOTAL      EQU     524288
MEMF_NO_EXPUNGE EQU     $80000000
