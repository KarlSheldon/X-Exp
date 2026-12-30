; AmI x64 Asm 1.0 Example 1: Hello World via dos.library (Fixed/Relocatable Hunk)
        INCLUDE "exec/exec_lib.i"
        INCLUDE "dos/dos_lib.i"

        SECTION text,CODE

start:
        movea.l 4.w,a6                  ; ExecBase
        lea     dos_name(pc),a1
        moveq   #0,d0
        jsr     _LVOOpenLibrary(a6)
        tst.l   d0
        beq.s   .fail
        move.l  d0,a6                   ; DOSBase

        lea     hello_msg(pc),a0
        move.l  a0,d1
        jsr     _LVOPutStr(a6)

        movea.l a6,a1
        movea.l 4.w,a6
        jsr     _LVOCloseLibrary(a6)
        moveq   #0,d0
        rts

.fail:
        moveq   #20,d0
        rts

dos_name:
        dc.b    "dos.library",0
hello_msg:
        dc.b    "Hello from AmI x64 Asm 1.0 MC68060 Assembler!",10,0
        even
        END
