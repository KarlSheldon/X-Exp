; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: dos/dostags.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

TAG_USER        EQU     $80000000
NP_Seglist      EQU     TAG_USER+1001
NP_Name         EQU     TAG_USER+1003
NP_StackSize    EQU     TAG_USER+1004
NP_Priority     EQU     TAG_USER+1005
NP_Entry        EQU     TAG_USER+1007
SYS_Input       EQU     TAG_USER+33
SYS_Output      EQU     TAG_USER+34
SYS_Asynch      EQU     TAG_USER+35
