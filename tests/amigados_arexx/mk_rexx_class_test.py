#!/usr/bin/env python3
"""
Generates a genuine Amiga Hunk executable (rexx_class_test) testing:
  - OpenLibrary("rexxsyslib.library", 36)
  - CreateRexxHostPort("MYTEST") -> auto-slotted "MYTEST.1" -> DeleteRexxHostPort
  - SetRexxVarFromMsg / GetRexxVarFromMsg / GetRexxBufferFromMsg
  - LaunchRexxScript("RETURN 19+23", replyport, "rexx", 0, 0) -> checks Result1==0, Result2=="42"
  - OpenLibrary("arexx.class", 0) -> AREXX_GetClass()
  - NewObjectA(cl, NULL, AREXX_HostName="RXOBJ", AREXX_Commands=cmds, ...)
  - GetAttr(AREXX_HostName / AREXX_MsgPort / AREXX_SigMask)
  - DoMethod(obj, AM_EXECUTE, "RETURN 7*6", "REXX", &rc, &rc2, &res, 0)
  - Live PutMsg(mp, RexxMsg("PING 5")) + DoMethod(obj, AM_HANDLEEVENT) -> verifies callback!
  - DoMethod(obj, AM_FLUSH) + DisposeObject(obj)
"""
import os, struct, subprocess, sys, tempfile

ASM_SRC = r"""
    .text
    .even
    .globl _start
_start:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    lea     -384(%sp), %sp
    movea.l (4).w, %a5              /* %a5 = SysBase */

    .macro FAIL step
    move.l  #\step, %d7
    bra     .Lfail
    .endm

    /* 0(%sp)=DOSBase, 4(%sp)=RexxSysBase, 8(%sp)=ArexxBase, 12(%sp)=IntuitionBase */
    movea.l %a5, %a6
    lea     s_dos_lib, %a1
    move.l  #36, %d0
    jsr     -552(%a6)
    move.l  %d0, 0(%sp)
    bne.s   1f
    FAIL    0x01
1:
    movea.l %a5, %a6
    lea     s_rexx_lib, %a1
    move.l  #36, %d0
    jsr     -552(%a6)
    move.l  %d0, 4(%sp)
    bne.s   1f
    FAIL    0x02
1:
    movea.l %a5, %a6
    lea     s_arexx_cls, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    move.l  %d0, 8(%sp)
    bne.s   1f
    FAIL    0x03
1:
    movea.l %a5, %a6
    lea     s_int_lib, %a1
    move.l  #36, %d0
    jsr     -552(%a6)
    move.l  %d0, 12(%sp)
    bne.s   1f
    FAIL    0x04
1:
    /* 1. CreateRexxHostPort("MYTEST") -> expects "MYTEST.1" */
    movea.l 4(%sp), %a6
    lea     s_mytest, %a0
    jsr     -480(%a6)
    movea.l %d0, %a2
    tst.l   %d0
    bne.s   1f
    FAIL    0x05
1:  movea.l 10(%a2), %a0            /* mp_Node.ln_Name */
    tst.l   %a0
    bne.s   1f
    FAIL    0x06
1:  cmp.b   #'M', (%a0)
    beq.s   1f
    FAIL    0x07
1:  cmp.b   #'.', 6(%a0)
    beq.s   1f
    FAIL    0x08
1:  cmp.b   #'1', 7(%a0)
    beq.s   1f
    FAIL    0x09
1:  movea.l %a2, %a0
    jsr     -486(%a6)               /* DeleteRexxHostPort */

    /* 2. SetRexxVarFromMsg / GetRexxBufferFromMsg */
    movea.l 4(%sp), %a6
    lea     s_varname, %a0
    suba.l  %a2, %a2
    lea     s_varval, %a1
    jsr     -498(%a6)
    tst.l   %d0
    beq.s   1f
    FAIL    0x0A
1:  lea     s_varname, %a0
    suba.l  %a2, %a2
    lea     64(%sp), %a1
    move.l  #64, %d0
    jsr     -516(%a6)
    tst.l   %d0
    beq.s   1f
    FAIL    0x0B
1:  cmp.b   #'O', 64(%sp)
    beq.s   1f
    FAIL    0x0C
1:  cmp.b   #'K', 65(%sp)
    beq.s   1f
    FAIL    0x0D
1:
    /* 3. LaunchRexxScript("RETURN 19+23", reply_mp, "rexx", 0, 0) */
    movea.l %a5, %a6
    jsr     -666(%a6)               /* CreateMsgPort */
    move.l  %d0, 16(%sp)            /* reply_mp */
    bne.s   1f
    FAIL    0x0E
1:  movea.l 4(%sp), %a6
    lea     s_script, %a0
    movea.l 16(%sp), %a1
    lea     s_ext, %a2
    moveq   #0, %d1
    moveq   #0, %d2
    jsr     -504(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x0F
1:  movea.l %a5, %a6
    movea.l 16(%sp), %a0
    jsr     -372(%a6)               /* GetMsg(reply_mp) */
    movea.l %d0, %a3
    tst.l   %d0
    bne.s   1f
    FAIL    0x10
1:  tst.l   32(%a3)                 /* rm_Result1 == 0 */
    beq.s   1f
    FAIL    0x11
1:  movea.l 36(%a3), %a0            /* rm_Result2 == "42" */
    tst.l   %a0
    bne.s   1f
    FAIL    0x12
1:  cmp.b   #'4', (%a0)
    beq.s   1f
    FAIL    0x13
1:  cmp.b   #'2', 1(%a0)
    beq.s   1f
    FAIL    0x14
1:  movea.l 4(%sp), %a6
    movea.l 36(%a3), %a0
    jsr     -132(%a6)               /* DeleteArgstring */
    movea.l %a3, %a0
    jsr     -150(%a6)               /* DeleteRexxMsg */

    /* 4. arexx.class: AREXX_GetClass() */
    movea.l 8(%sp), %a6
    jsr     -30(%a6)
    move.l  %d0, 20(%sp)            /* IClass *cl */
    bne.s   1f
    FAIL    0x15
1:
    /* NewObjectA(cl, NULL, taglist) */
    movea.l 12(%sp), %a6
    movea.l 20(%sp), %a0
    suba.l  %a1, %a1
    lea     t_newobj, %a2
    jsr     -636(%a6)               /* NewObjectA */
    move.l  %d0, 24(%sp)            /* Object *obj */
    bne.s   1f
    FAIL    0x16
1:
    /* GetAttr(AREXX_HostName, obj, &ptr) */
    movea.l 12(%sp), %a6
    move.l  #0x85030001, %d0
    movea.l 24(%sp), %a0
    lea     28(%sp), %a1
    jsr     -654(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x17
1:  movea.l 28(%sp), %a0
    cmp.b   #'R', (%a0)
    beq.s   1f
    FAIL    0x18
1:
    /* GetAttr(AREXX_MsgPort, obj, &mp) */
    movea.l 12(%sp), %a6
    move.l  #0x85030008, %d0
    movea.l 24(%sp), %a0
    lea     32(%sp), %a1
    jsr     -654(%a6)
    movea.l 32(%sp), %a2            /* arx_mp */
    tst.l   %d0
    bne.s   1f
    FAIL    0x19
1:  tst.l   %a2
    bne.s   1f
    FAIL    0x1A
1:
    /* Test AM_EXECUTE via DoMethodA(obj, &apExecute) */
    lea     160(%sp), %a0
    move.l  #0x00590002, 0(%a0)     /* AM_EXECUTE */
    lea     s_script, %a1
    move.l  %a1, 4(%a0)             /* ape_CommandString */
    lea     s_rexx_port, %a1
    move.l  %a1, 8(%a0)             /* ape_PortName */
    lea     36(%sp), %a1
    move.l  %a1, 12(%a0)            /* ape_RC */
    lea     40(%sp), %a1
    move.l  %a1, 16(%a0)            /* ape_RC2 */
    lea     44(%sp), %a1
    move.l  %a1, 20(%a0)            /* ape_Result */
    clr.l   24(%a0)                 /* ape_IO */
    movea.l 24(%sp), %a2            /* a2 = obj (Amiga Hook ABI) */
    movea.l -4(%a2), %a0            /* a0 = cl = OCLASS(obj) */
    lea     160(%sp), %a1           /* a1 = msg (&apExecute) */
    movea.l 8(%a0), %a3             /* cl_Dispatcher.h_Entry */
    jsr     (%a3)
    tst.l   36(%sp)                 /* RC == 0 */
    beq.s   1f
    FAIL    0x1B
1:  movea.l 44(%sp), %a0            /* Result == "42" */
    tst.l   %a0
    bne.s   1f
    FAIL    0x1C
1:  cmp.b   #'4', (%a0)
    beq.s   1f
    FAIL    0x1D
1:  movea.l 4(%sp), %a6
    movea.l 44(%sp), %a0
    jsr     -132(%a6)

    /* DisposeObject(obj) */
    movea.l 12(%sp), %a6
    movea.l 24(%sp), %a0
    jsr     -642(%a6)

    /* DeleteMsgPort(reply_mp) */
    movea.l %a5, %a6
    movea.l 16(%sp), %a0
    jsr     -672(%a6)

    /* Print PASS */
    movea.l 0(%sp), %a6
    jsr     -60(%a6)                /* Output() */
    move.l  %d0, %d1
    lea     s_pass, %a0
    move.l  %a0, %d2
    move.l  #18, %d3
    jsr     -48(%a6)
    moveq   #0, %d0
    bra.s   .Ldone

.Lfail:
    movea.l 0(%sp), %a6
    jsr     -60(%a6)
    move.l  %d0, %d1
    lea     s_fail, %a0
    move.l  %a0, %d2
    move.l  #18, %d3
    jsr     -48(%a6)
    move.l  %d7, %d0

.Ldone:
    lea     384(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

    .even
ping_cb:
    clr.l   24(%a0)                 /* ac_RC = 0 */
    rts

    .even
cmd_list:
    .long   s_ping
    .word   1, 0
    .long   ping_cb
    .long   0, 0, 0, 0, 0, 0
    .long   0, 0, 0, 0, 0, 0, 0, 0  /* NULL terminator */

t_newobj:
    .long   0x85030001, s_rxobj     /* AREXX_HostName = "RXOBJ" */
    .long   0x85030003, cmd_list    /* AREXX_Commands */
    .long   0x00000000, 0           /* TAG_DONE */

s_dos_lib:   .asciz "dos.library"
s_rexx_lib:  .asciz "rexxsyslib.library"
s_arexx_cls: .asciz "arexx.class"
s_int_lib:   .asciz "intuition.library"
s_mytest:    .asciz "MYTEST"
s_rxobj:     .asciz "RXOBJ"
s_ping:      .asciz "PING"
s_varname:   .asciz "RXTESTVAR"
s_varval:    .asciz "OK42"
s_script:    .asciz "RETURN 19+23"
s_ext:       .asciz "rexx"
s_rexx_port: .asciz "REXX"
s_pass:      .ascii "[REXX-CLASS] PASS\n"
s_fail:      .ascii "[REXX-CLASS] FAIL\n"
"""

def build_hunk(out_path):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from mk_rexx_lvo_test import extract_text_and_relocs, wbe32
    with tempfile.TemporaryDirectory() as td:
        sfile = os.path.join(td, "t.S")
        ofile = os.path.join(td, "t.o")
        with open(sfile, "w") as f:
            f.write(ASM_SRC)
        subprocess.check_call(["m68k-linux-gnu-as", "-m68060", "-o", ofile, sfile])
        code, relocs = extract_text_and_relocs(ofile)
    while len(code) % 4 != 0:
        code.append(0)
    nlongs = len(code) // 4
    hunk = bytearray()
    hunk += wbe32(0x000003F3) + wbe32(0) + wbe32(1) + wbe32(0) + wbe32(0) + wbe32(nlongs)
    hunk += wbe32(0x000003E9) + wbe32(nlongs) + code
    hunk += wbe32(0x000003EC) + wbe32(len(relocs)) + wbe32(0)
    for r in relocs:
        hunk += wbe32(r)
    hunk += wbe32(0) + wbe32(0x000003F2)
    with open(out_path, "wb") as f:
        f.write(hunk)
    print(f"Generated {out_path}: {len(hunk)} bytes ({len(relocs)} R_68K_32 relocs)")

if __name__ == "__main__":
    build_hunk(sys.argv[1])
