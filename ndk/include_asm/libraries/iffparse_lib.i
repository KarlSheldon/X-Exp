; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: libraries/iffparse_lib.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

_LVOAllocIFF            EQU     -30
_LVOOpenIFF             EQU     -36
_LVOParseIFF            EQU     -42
_LVOCloseIFF            EQU     -48
_LVOFreeIFF             EQU     -54
_LVOReadChunkBytes      EQU     -60
_LVOWriteChunkBytes     EQU     -66
_LVOPushChunk           EQU     -78
_LVOPopChunk            EQU     -84
_LVOEntryHandler        EQU     -102
_LVOCurrentChunk        EQU     -174
