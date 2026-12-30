; AmI x64 Asm 1.0 Example 2: Pure Position-Independent Code (PIC / Zero Relocs)
        OPT     PIC
        INCLUDE "exec/exec_lib.i"
        INCLUDE "dos/dos_lib.i"

        SECTION piccode,CODE

entry:
        movea.l 4.w,a6
        lea     dos_str,a1              ; Auto PC-relative in OPT PIC mode!
        moveq   #0,d0
        jsr     _LVOOpenLibrary(a6)
        tst.l   d0
        beq.s   .exit
        movea.l d0,a6
        lea     msg_str,a0              ; Auto PC-relative in OPT PIC mode!
        move.l  a0,d1
        jsr     _LVOPutStr(a6)
        movea.l a6,a1
        movea.l 4.w,a6
        jsr     _LVOCloseLibrary(a6)
.exit:
        moveq   #0,d0
        rts

dos_str:
        dc.b    "dos.library",0
msg_str:
        dc.b    "[PIC] Zero HUNK_RELOC32 position-independent 68060 code!",10,0
        even
        END
