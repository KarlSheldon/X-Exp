; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: exec/execbase.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

ABSEXECBASE     EQU     4
SoftVer         EQU     34
LowMemChkSum    EQU     36
ChkBase         EQU     38
ColdCapture     EQU     42
CoolCapture     EQU     46
WarmCapture     EQU     50
ThisTask        EQU     276
IdleCount       EQU     280
DispCount       EQU     284
AttnFlags       EQU     296
MemList         EQU     322
ResourceList    EQU     336
DeviceList      EQU     350
IntrList        EQU     364
LibList         EQU     378
PortList        EQU     392
TaskReady       EQU     406
TaskWait        EQU     420

AFF_68010       EQU     1
AFF_68020       EQU     2
AFF_68030       EQU     4
AFF_68040       EQU     8
AFF_68881       EQU     16
AFF_68882       EQU     32
AFF_FPU40       EQU     64
AFF_68060       EQU     128
