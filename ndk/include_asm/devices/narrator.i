; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: devices/narrator.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

ND_NoMem EQU -2
ND_NoAudLib EQU -3
ND_MakeBad EQU -4
ND_UnitErr EQU -5
ND_CantAlloc EQU -6
ND_Unimpl EQU -7
ND_NoWrite EQU -8
ND_Expunged EQU -9
ND_PhonErr EQU -20
ND_RateErr EQU -21
ND_PitchErr EQU -22
ND_SexErr EQU -23
ND_ModeErr EQU -24
ND_FreqErr EQU -25
ND_VolErr EQU -26
ND_DCentErr EQU -27
ND_CentPhonErr EQU -28
DEFPITCH EQU 110
DEFRATE EQU 150
DEFVOL EQU 64
DEFFREQ EQU 22200
DEFSEX EQU 0
DEFMODE EQU 0
DEFARTIC EQU 100
DEFCENTRAL EQU 0
DEFF0ENTHUS EQU 32
DEFPRIORITY EQU 100
nrb_rate EQU 48
nrb_pitch EQU 50
nrb_mode EQU 52
nrb_sex EQU 54
nrb_volume EQU 62
nrb_sampfreq EQU 64
nrb_flags EQU 69
nrb_F0enthusiasm EQU 70
nrb_articulate EQU 78
nrb_priority EQU 86
NARRATOR_RB_SIZEOF EQU 88
mrb_width EQU 88
mrb_height EQU 89
mrb_shape EQU 90
mrb_sync EQU 91
MOUTH_RB_SIZEOF EQU 92
