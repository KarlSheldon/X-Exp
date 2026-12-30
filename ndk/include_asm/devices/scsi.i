; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: devices/scsi.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

HD_SCSICMD EQU 28
SCSIF_WRITE EQU 0
SCSIF_READ EQU 1
SCSIB_READ_WRITE EQU 0
SCSIF_NOSENSE EQU 0
SCSIF_AUTOSENSE EQU 2
SCSIF_OLDAUTOSENSE EQU 6
SCSIB_AUTOSENSE EQU 1
SCSIB_OLDAUTOSENSE EQU 2
HFERR_SelfUnit EQU 40
HFERR_DMA EQU 41
HFERR_Phase EQU 42
HFERR_Parity EQU 43
HFERR_SelTimeout EQU 44
HFERR_BadStatus EQU 45
HFERR_NoBoard EQU 50
scsi_Data EQU 0
scsi_Length EQU 4
scsi_Actual EQU 8
scsi_Command EQU 12
scsi_CmdLength EQU 16
scsi_CmdActual EQU 18
scsi_Flags EQU 20
scsi_Status EQU 21
scsi_SenseData EQU 22
scsi_SenseLength EQU 26
scsi_SenseActual EQU 28
scsi_SIZEOF EQU 30
