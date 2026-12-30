; AmI x64 Asm 1.0 Example 5a: Multi-Object Linker (main module)
        INCLUDE "exec/exec_lib.i"
        INCLUDE "dos/dos_lib.i"
        XREF    print_banner

        SECTION main,CODE

start:
        movea.l 4.w,a6
        lea     dos_name(pc),a1
        moveq   #0,d0
        jsr     _LVOOpenLibrary(a6)
        tst.l   d0
        beq.s   .err
        movea.l d0,a6                   ; a6 = DOSBase
        jsr     print_banner
        movea.l a6,a1
        movea.l 4.w,a6
        jsr     _LVOCloseLibrary(a6)
        moveq   #0,d0
        rts
.err:
        moveq   #20,d0
        rts

dos_name:
        dc.b    "dos.library",0
        even
        END
