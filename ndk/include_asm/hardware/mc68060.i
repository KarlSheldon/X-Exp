; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: hardware/mc68060.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

; MC68060 Control Registers & Bits
PCR_ESS         EQU     $00000001       ; Enable Superscalar Dispatch
PCR_DFP         EQU     $00000002       ; Disable Floating-Point Unit
PCR_DEBUG       EQU     $00000080       ; Debug mode
CACR_EI         EQU     $00008000       ; Enable Instruction Cache
CACR_FI         EQU     $00000008       ; Freeze/Clear I-Cache
CACR_ED         EQU     $80000000       ; Enable Data Cache
CACR_SB         EQU     $20000000       ; Enable Store Buffer
CACR_BC         EQU     $00800000       ; Enable Branch Cache
CACR_ESB        EQU     $20000000
TC_ENABLE       EQU     $8000           ; MMU Enable
TC_PAGE8K       EQU     $4000           ; 8 KiB page size
MC68060_ID      EQU     $0430           ; PCR[31:16] Rev 1 MC68060
