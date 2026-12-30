; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: hardware/custom.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

_custom         EQU     $DFF000
dmaconr         EQU     $002
vposr           EQU     $004
vhposr          EQU     $006
joy0dat         EQU     $00A
joy1dat         EQU     $00C
intenar         EQU     $01C
intreqr         EQU     $01E
bltcon0         EQU     $040
bltcon1         EQU     $042
bltafwm         EQU     $044
bltalwm         EQU     $046
bltcpt          EQU     $048
bltbpt          EQU     $04C
bltapt          EQU     $050
bltdpt          EQU     $054
bltsize         EQU     $058
cop1lc          EQU     $080
cop2lc          EQU     $084
copjmp1         EQU     $088
dmacon          EQU     $096
intena          EQU     $09A
intreq          EQU     $09C
adkcon          EQU     $09E
color00         EQU     $180
