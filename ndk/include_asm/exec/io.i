; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: exec/io.i
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)

IO_DEVICE       EQU     20
IO_UNIT         EQU     24
IO_COMMAND      EQU     28
IO_FLAGS        EQU     30
IO_ERROR        EQU     31
IO_ACTUAL       EQU     32
IO_LENGTH       EQU     36
IO_DATA         EQU     40
IO_OFFSET       EQU     44
IOSTD_SIZE      EQU     48

CMD_INVALID     EQU     0
CMD_RESET       EQU     1
CMD_READ        EQU     2
CMD_WRITE       EQU     3
CMD_UPDATE      EQU     4
CMD_CLEAR       EQU     5
CMD_STOP        EQU     6
CMD_START       EQU     7
CMD_FLUSH       EQU     8
CMD_NONSTD      EQU     9
IOF_QUICK       EQU     1
