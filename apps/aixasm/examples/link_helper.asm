; AmI x64 Asm 1.0 Example 5b: Multi-Object Linker (helper module)
        INCLUDE "dos/dos_lib.i"
        XDEF    print_banner

        SECTION helper,CODE

print_banner:
        lea     banner_msg(pc),a0
        move.l  a0,d1
        jsr     _LVOPutStr(a6)
        rts

banner_msg:
        dc.b    "[LINKED] Two Hunk .o modules linked cleanly by AmI x64 Asm 1.0!",10,0
        even
        END
