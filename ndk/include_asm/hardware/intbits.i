; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: hardware/intbits.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

INTF_SETCLR     EQU     $8000
INTF_INTEN      EQU     $4000
INTF_EXTER      EQU     $2000
INTF_VERTB      EQU     $0020
INTF_COPER      EQU     $0010
INTF_PORTS      EQU     $0008
INTF_SOFTINT    EQU     $0004
INTF_TBE        EQU     $0001
