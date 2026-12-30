; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: exec/tasks.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

TC_FLAGS        EQU     14
TC_STATE        EQU     15
TC_IDNESTCNT    EQU     16
TC_TDNESTCNT    EQU     17
TC_SIGALLOC     EQU     18
TC_SIGWAIT      EQU     22
TC_SIGRECVD     EQU     26
TC_SIGEXCEPT    EQU     30
TC_SPREG        EQU     54
TC_SPLOWER      EQU     58
TC_SPUPPER      EQU     62
TC_SIZE         EQU     92

TS_INVALID      EQU     0
TS_ADDED        EQU     1
TS_RUN          EQU     2
TS_READY        EQU     3
TS_WAIT         EQU     4
TS_EXCEPT       EQU     5
TS_REMOVED      EQU     6

SIGB_ABORT      EQU     0
SIGB_CHILD      EQU     1
SIGB_BLIT       EQU     4
SIGB_SINGLE     EQU     4
SIGB_INTUITION  EQU     5
SIGB_NET        EQU     7
SIGB_DOS        EQU     8
SIGF_CTRL_C     EQU     $1000
SIGF_CTRL_D     EQU     $2000
SIGF_CTRL_E     EQU     $4000
SIGF_CTRL_F     EQU     $8000
