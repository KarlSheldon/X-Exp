; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: libraries/bsdsocket_lib.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

_LVOsocket              EQU     -30
_LVObind                EQU     -36
_LVOlisten              EQU     -42
_LVOaccept              EQU     -48
_LVOconnect             EQU     -54
_LVOsendto              EQU     -60
_LVOsend                EQU     -66
_LVOrecvfrom            EQU     -72
_LVOrecv                EQU     -78
_LVOshutdown            EQU     -84
_LVOsetsockopt          EQU     -90
_LVOgetsockopt          EQU     -96
_LVOgetsockname         EQU     -102
_LVOgetpeername         EQU     -108
_LVOIoctlSocket         EQU     -114
_LVOCloseSocket         EQU     -120
_LVOWaitSelect          EQU     -126
_LVOErrno               EQU     -162
