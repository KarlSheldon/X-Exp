; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: exec/nodes.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

LN_SUCC         EQU     0
LN_PRED         EQU     4
LN_TYPE         EQU     8
LN_PRI          EQU     9
LN_NAME         EQU     10
LN_SIZE         EQU     14

NT_UNKNOWN      EQU     0
NT_TASK         EQU     1
NT_INTERRUPT    EQU     2
NT_DEVICE       EQU     3
NT_MSGPORT      EQU     4
NT_MESSAGE      EQU     5
NT_FREEMSG      EQU     6
NT_REPLYMSG     EQU     7
NT_RESOURCE     EQU     8
NT_LIBRARY      EQU     9
NT_MEMORY       EQU     10
NT_FONT         EQU     12
NT_PROCESS      EQU     13
NT_SEMAPHORE    EQU     14
NT_SIGNALSEM    EQU     15
