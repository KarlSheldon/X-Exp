#!/usr/bin/env python3
"""
Generates a genuine Amiga Hunk executable (amiga32_lvo_test) by assembling clean
MC68060 assembly with m68k-linux-gnu-as and packaging .text + R_68K_32 relocs into
HUNK_HEADER / HUNK_CODE / HUNK_RELOC32 / HUNK_END.

Exercises live JSR -LVO(A6) calls across:
  - Exec v47 (FindResident, AllocVec/FreeVec, Pools, Semaphores, RawDoFmt,
              SetFunction + CacheClearU, OldOpenLibrary, TaggedOpenLibrary)
  - dos.library v47.3 (Open/Write/Read/Close RAM:lvo32.tmp, Lock/Examine/UnLock,
                       SetVar/GetVar/DeleteVar, ParsePatternNoCase/MatchPatternNoCase,
                       FilePart/PathPart/AddPart, StrToLong, DateStamp, DeleteFile)
  - All 6 Math libraries (mathffp, mathtrans, mathieeesingbas, mathieeesingtrans,
                          mathieeedoubbas, mathieeedoubtrans including SPPow/IEEESPPow/IEEEDPPow)
  - utility.library (SDivMod32, UDivMod32, GetUniqueID, PackBoolTags)
  - colorwheel.library (NDK 2-arg HSB<->RGB round-trip)
  - locale, iffparse, icon, amigaguide, intuition, graphics, layers
  - expansion, lowlevel, nonvolatile, realtime, translator, bsdsocket
  - Devices: timer.device (TR_GETSYSTIME at NDK offset 32 + AddTime/CmpTime/ReadEClock),
             clipboard.device (CMD_WRITE/CMD_READ round-trip)
  - Resources: battclock, battmem, misc, potgo, ciaa, ciab, disk, filesysres, card
  - 6 OS 3.2 ReAction/BOOPSI class libraries (LVO -30 getter != NULL)
"""
import os, struct, subprocess, sys, tempfile

ASM_SRC = r"""
    .text
    .even
    .globl _start
_start:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    lea     -1024(%sp), %sp
    movea.l (4).w, %a5              /* %a5 = SysBase */

    /* Helper macro: fail with unique step ID (0x01..0xFF) */
    .macro FAIL step
    move.l  #\step, %d7
    bra     .Lfail
    .endm

    /* ==================== 1. Exec v47 ==================== */
    movea.l %a5, %a6
    lea     s_dos_lib, %a1
    jsr     -96(%a6)                /* FindResident("dos.library") */
    tst.l   %d0
    bne.s   1f
    FAIL    0x01
1:
    move.l  #128, %d0
    move.l  #0x10001, %d1           /* MEMF_PUBLIC | MEMF_CLEAR */
    jsr     -684(%a6)               /* AllocVec */
    tst.l   %d0
    bne.s   1f
    FAIL    0x02
1:  movea.l %d0, %a1
    jsr     -690(%a6)               /* FreeVec */

    move.l  #0x10001, %d0
    move.l  #512, %d1
    move.l  #256, %d2
    jsr     -696(%a6)               /* CreatePool */
    tst.l   %d0
    bne.s   1f
    FAIL    0x03
1:  movea.l %d0, %a3
    movea.l %a3, %a0
    moveq   #64, %d0
    jsr     -708(%a6)               /* AllocPooled */
    tst.l   %d0
    bne.s   1f
    FAIL    0x04
1:  movea.l %a3, %a0
    movea.l %d0, %a1
    moveq   #64, %d0
    jsr     -714(%a6)               /* FreePooled */
    movea.l %a3, %a0
    jsr     -702(%a6)               /* DeletePool */

    /* SignalSemaphore at 896(%sp) */
    lea     896(%sp), %a0
    jsr     -558(%a6)               /* InitSemaphore */
    lea     896(%sp), %a0
    jsr     -564(%a6)               /* ObtainSemaphore */
    lea     896(%sp), %a0
    jsr     -570(%a6)               /* ReleaseSemaphore */

    /* RawDoFmt("A=%ld %s", {42, "OK"}, PutChProc, buf) -> buf = "A=42 OK\0" */
    lea     768(%sp), %a0          /* dataStream */
    move.l  #42, (%a0)
    lea     s_ok, %a1
    move.l  %a1, 4(%a0)
    movea.l %a0, %a1                /* A1 = dataStream */
    lea     s_rdf_fmt, %a0          /* A0 = fmt */
    lea     .Lputch, %a2            /* A2 = PutChProc */
    lea     800(%sp), %a3          /* A3 = outbuf */
    jsr     -522(%a6)               /* RawDoFmt */
    lea     800(%sp), %a0
    lea     s_rdf_exp, %a1
.Lcmp_rdf:
    move.b  (%a0)+, %d0
    cmp.b   (%a1)+, %d0
    beq.s   2f
    FAIL    0x05
2:  tst.b   %d0
    bne.s   .Lcmp_rdf

    /* SetFunction(SysBase, -120, .Lmy_noop) -> call -120 -> restore -> CacheClearU */
    movea.l %a5, %a1
    lea     -120, %a0
    lea     .Lmy_noop, %a2
    move.l  %a2, %d0
    jsr     -420(%a6)               /* SetFunction */
    tst.l   %d0
    bne.s   1f
    FAIL    0x06
1:  move.l  %d0, 1020(%sp)            /* save old vector */
    jsr     -120(%a6)
    cmp.l   #0x1357, %d0
    beq.s   1f
    FAIL    0x07
1:  movea.l %a5, %a1
    lea     -120, %a0
    move.l  1020(%sp), %d0
    jsr     -420(%a6)               /* restore */
    jsr     -636(%a6)               /* CacheClearU */

    /* OldOpenLibrary("utility.library") */
    lea     s_util_lib, %a1
    jsr     -408(%a6)               /* OldOpenLibrary */
    tst.l   %d0
    bne.s   1f
    FAIL    0x08
1:  movea.l %d0, %a1
    jsr     -414(%a6)               /* CloseLibrary */

    /* TaggedOpenLibrary(4) = dos.library */
    moveq   #4, %d0
    jsr     -810(%a6)               /* TaggedOpenLibrary */
    tst.l   %d0
    bne.s   1f
    FAIL    0x09
1:  movea.l %d0, %a4               /* %a4 = DOSBase (kept open until end) */

    /* ==================== 2. dos.library v47.3 ==================== */
    movea.l %a4, %a6
    lea     s_tmpfile, %a0
    move.l  %a0, %d1
    move.l  #1006, %d2              /* MODE_NEWFILE */
    jsr     -30(%a6)                /* Open */
    tst.l   %d0
    bne.s   1f
    FAIL    0x10
1:  move.l  %d0, %d4                /* fh */
    move.l  %d4, %d1
    lea     s_payload, %a0
    move.l  %a0, %d2
    moveq   #8, %d3
    jsr     -48(%a6)                /* Write */
    cmp.l   #8, %d0
    beq.s   1f
    FAIL    0x11
1:  move.l  %d4, %d1
    jsr     -36(%a6)                /* Close */

    lea     s_tmpfile, %a0
    move.l  %a0, %d1
    move.l  #1005, %d2              /* MODE_OLDFILE */
    jsr     -30(%a6)                /* Open */
    tst.l   %d0
    bne.s   1f
    FAIL    0x12
1:  move.l  %d0, %d4
    move.l  %d4, %d1
    lea     704(%sp), %a0
    move.l  %a0, %d2
    moveq   #8, %d3
    jsr     -42(%a6)                /* Read */
    cmp.l   #8, %d0
    beq.s   1f
    FAIL    0x13
1:  move.l  %d4, %d1
    jsr     -36(%a6)                /* Close */
    lea     704(%sp), %a0
    lea     s_payload, %a1
    move.l  (%a0), %d0
    cmp.l   (%a1), %d0
    beq.s   1f
    FAIL    0x14
1:  move.l  4(%a0), %d0
    cmp.l   4(%a1), %d0
    beq.s   1f
    FAIL    0x14
1:
    /* Lock + Examine + UnLock */
    lea     s_tmpfile, %a0
    move.l  %a0, %d1
    moveq   #-2, %d2                /* SHARED_LOCK */
    jsr     -84(%a6)                /* Lock */
    tst.l   %d0
    bne.s   1f
    FAIL    0x15
1:  move.l  %d0, %d4
    move.l  %d4, %d1
    lea     384(%sp), %a0          /* FileInfoBlock (260 bytes) */
    move.l  %a0, %d2
    jsr     -102(%a6)               /* Examine */
    tst.l   %d0
    bne.s   1f
    FAIL    0x16
1:  move.l  %d4, %d1
    jsr     -90(%a6)                /* UnLock */

    /* SetVar / GetVar / DeleteVar */
    lea     s_varname, %a0
    move.l  %a0, %d1
    lea     s_varval, %a0
    move.l  %a0, %d2
    moveq   #-1, %d3
    moveq   #0, %d4
    jsr     -900(%a6)               /* SetVar */
    lea     s_varname, %a0
    move.l  %a0, %d1
    lea     704(%sp), %a0
    move.l  %a0, %d2
    moveq   #32, %d3
    moveq   #0, %d4
    jsr     -906(%a6)               /* GetVar */
    cmp.l   #5, %d0                 /* "HELLO" */
    beq.s   1f
    FAIL    0x17
1:  lea     s_varname, %a0
    move.l  %a0, %d1
    moveq   #0, %d2
    jsr     -912(%a6)               /* DeleteVar */

    /* ParsePatternNoCase / MatchPatternNoCase */
    lea     s_pat, %a0
    move.l  %a0, %d1
    lea     704(%sp), %a0
    move.l  %a0, %d2
    moveq   #64, %d3
    jsr     -966(%a6)               /* ParsePatternNoCase */
    tst.l   %d0
    bpl.s   1f
    FAIL    0x18
1:  lea     704(%sp), %a0
    move.l  %a0, %d1
    lea     s_patstr, %a0
    move.l  %a0, %d2
    jsr     -972(%a6)               /* MatchPatternNoCase */
    tst.l   %d0
    bne.s   1f
    FAIL    0x19
1:
    /* FilePart / PathPart / AddPart */
    lea     s_path, %a0
    move.l  %a0, %d1
    jsr     -870(%a6)               /* FilePart("SYS:Tests/foo") -> "foo" */
    movea.l %d0, %a0
    cmp.b   #'f', (%a0)
    beq.s   1f
    FAIL    0x1A
1:  lea     s_path, %a0
    move.l  %a0, %d1
    jsr     -876(%a6)               /* PathPart */
    tst.l   %d0
    bne.s   1f
    FAIL    0x1B
1:  lea     704(%sp), %a0
    move.l  #0x5359533A, (%a0)      /* "SYS:" */
    clr.b   4(%a0)
    move.l  %a0, %d1
    lea     s_ok, %a1
    move.l  %a1, %d2
    moveq   #32, %d3
    jsr     -882(%a6)               /* AddPart */
    tst.l   %d0
    bne.s   1f
    FAIL    0x1C
1:
    /* StrToLong("-1234", &val) */
    lea     s_num, %a0
    move.l  %a0, %d1
    lea     704(%sp), %a0
    move.l  %a0, %d2
    jsr     -816(%a6)               /* StrToLong */
    cmp.l   #-1234, 704(%sp)
    beq.s   1f
    FAIL    0x1D
1:
    /* DateStamp */
    lea     704(%sp), %a0
    move.l  %a0, %d1
    jsr     -192(%a6)               /* DateStamp */
    tst.l   %d0
    bne.s   1f
    FAIL    0x1E
1:
    /* DeleteFile("RAM:lvo32.tmp") */
    lea     s_tmpfile, %a0
    move.l  %a0, %d1
    jsr     -72(%a6)                /* DeleteFile */
    tst.l   %d0
    bne.s   1f
    FAIL    0x1F
1:

    /* ==================== 3. All 6 Math Libraries ==================== */
    /* mathffp.library */
    movea.l %a5, %a6
    lea     s_mathffp, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x20
1:  movea.l %d0, %a6
    moveq   #2, %d0
    jsr     -36(%a6)                /* SPFlt(2) */
    move.l  %d0, %d4
    moveq   #3, %d0
    jsr     -36(%a6)                /* SPFlt(3) */
    move.l  %d0, %d5
    move.l  %d4, %d0
    move.l  %d5, %d1
    jsr     -66(%a6)                /* SPAdd(2,3)=5 */
    jsr     -30(%a6)                /* SPFix */
    cmp.l   #5, %d0
    beq.s   1f
    FAIL    0x21
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* mathtrans.library: SPSqrt(9)=3, SPPow(exp=D1=2, base=D0=3)=9 */
    lea     s_mathtrans, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x22
1:  movea.l %d0, %a6
    move.l  #0x90000044, %d0        /* FFP 9.0 = 0x90000044 */
    jsr     -96(%a6)                /* SPSqrt */
    move.l  %d0, %d2                /* FFP 3.0 */
    move.l  #0x80000042, %d1        /* FFP 2.0 (exp) */
    move.l  %d2, %d0                /* FFP 3.0 (base) */
    jsr     -90(%a6)                /* SPPow(D1=2, D0=3) = 9 */
    jsr     -102(%a6)               /* SPTieee -> IEEE 9.0f = 0x41100000 */
    cmp.l   #0x41100000, %d0
    beq.s   1f
    FAIL    0x23
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* mathieeesingbas.library */
    lea     s_isb, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x24
1:  movea.l %d0, %a6
    moveq   #4, %d0
    jsr     -36(%a6)                /* IEEESPFlt(4) */
    move.l  %d0, %d4
    moveq   #7, %d0
    jsr     -36(%a6)                /* IEEESPFlt(7) */
    move.l  %d4, %d1
    jsr     -66(%a6)                /* IEEESPAdd(7,4)=11 */
    jsr     -30(%a6)                /* IEEESPFix */
    cmp.l   #11, %d0
    beq.s   1f
    FAIL    0x25
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* mathieeesingtrans.library: IEEESPSqrt(16)=4, IEEESPPow(D1=3.0f, D0=2.0f)=8.0f */
    lea     s_ist, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x26
1:  movea.l %d0, %a6
    move.l  #0x41800000, %d0        /* 16.0f */
    jsr     -96(%a6)                /* IEEESPSqrt */
    cmp.l   #0x40800000, %d0        /* 4.0f */
    beq.s   1f
    FAIL    0x27
1:  move.l  #0x40000000, %d0        /* 2.0f (base) */
    move.l  #0x40400000, %d1        /* 3.0f (exp) */
    jsr     -90(%a6)                /* IEEESPPow(D1=3, D0=2) = 8.0f */
    cmp.l   #0x41000000, %d0        /* 8.0f */
    beq.s   1f
    FAIL    0x28
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* mathieeedoubbas.library */
    lea     s_idb, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x29
1:  movea.l %d0, %a6
    moveq   #5, %d0
    jsr     -36(%a6)                /* IEEEDPFlt(5) -> D0:D1 */
    move.l  %d0, %d2
    move.l  %d1, %d3
    moveq   #6, %d0
    jsr     -36(%a6)                /* IEEEDPFlt(6) -> D0:D1 */
    jsr     -66(%a6)                /* IEEEDPAdd(6,5)=11 */
    jsr     -30(%a6)                /* IEEEDPFix */
    cmp.l   #11, %d0
    beq.s   1f
    FAIL    0x2A
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* mathieeedoubtrans.library: IEEEDPSqrt(16.0)=4.0, IEEEDPPow(D2:D3=3.0, D0:D1=2.0)=8.0 */
    lea     s_idt, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x2B
1:  movea.l %d0, %a6
    move.l  #0x40300000, %d0        /* 16.0 */
    clr.l   %d1
    jsr     -96(%a6)                /* IEEEDPSqrt */
    cmp.l   #0x40100000, %d0        /* 4.0 */
    beq.s   1f
    FAIL    0x2C
1:  move.l  #0x40000000, %d0        /* 2.0 (base) */
    clr.l   %d1
    move.l  #0x40080000, %d2        /* 3.0 (exp) */
    clr.l   %d3
    jsr     -90(%a6)                /* IEEEDPPow(D2:D3=3, D0:D1=2) = 8.0 */
    cmp.l   #0x40200000, %d0        /* 8.0 */
    beq.s   1f
    FAIL    0x2D
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* ==================== 4. utility.library ==================== */
    lea     s_util_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x30
1:  movea.l %d0, %a6
    move.l  #-47, %d0
    moveq   #5, %d1
    jsr     -150(%a6)               /* SDivMod32(-47, 5) -> D0=-9, D1=-2 */
    cmp.l   #-9, %d0
    beq.s   1f
    FAIL    0x31
1:  cmp.l   #-2, %d1
    beq.s   1f
    FAIL    0x32
1:  moveq   #47, %d0
    moveq   #5, %d1
    jsr     -156(%a6)               /* UDivMod32(47, 5) -> D0=9, D1=2 */
    cmp.l   #9, %d0
    beq.s   1f
    FAIL    0x33
1:  cmp.l   #2, %d1
    beq.s   1f
    FAIL    0x34
1:  jsr     -270(%a6)               /* GetUniqueID */
    move.l  %d0, %d4
    jsr     -270(%a6)
    cmp.l   %d4, %d0
    bhi.s   1f
    FAIL    0x35
1:  /* PackBoolTags(2, {{10,1},{11,0},{0,0}}, {{10,1},{11,2},{0,0}}) == 1 */
    lea     704(%sp), %a0
    move.l  #10, 0(%a0)
    move.l  #1, 4(%a0)
    move.l  #11, 8(%a0)
    move.l  #0, 12(%a0)
    clr.l   16(%a0)
    clr.l   20(%a0)
    lea     744(%sp), %a1
    move.l  #10, 0(%a1)
    move.l  #1, 4(%a1)
    move.l  #11, 8(%a1)
    move.l  #2, 12(%a1)
    clr.l   16(%a1)
    clr.l   20(%a1)
    moveq   #2, %d0
    jsr     -42(%a6)                /* PackBoolTags */
    cmp.l   #1, %d0
    beq.s   1f
    FAIL    0x36
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* ==================== 5. colorwheel.library (NDK 2-arg) ==================== */
    lea     s_cw_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x40
1:  movea.l %d0, %a6
    lea     704(%sp), %a0          /* HSB: hue=0, sat=max, bri=max */
    clr.l   0(%a0)
    move.l  #0xFFFFFFFF, 4(%a0)
    move.l  #0xFFFFFFFF, 8(%a0)
    lea     724(%sp), %a1          /* RGB out */
    jsr     -30(%a6)                /* ConvertHSBToRGB */
    cmp.l   #0xFFFFFFFF, 724(%sp)
    beq.s   1f
    FAIL    0x41
1:  lea     724(%sp), %a0
    lea     744(%sp), %a1
    jsr     -36(%a6)                /* ConvertRGBToHSB */
    cmp.l   #0xFFFFFFFF, 748(%sp)  /* sat */
    beq.s   1f
    FAIL    0x42
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* ==================== 6. locale, iffparse, icon, amigaguide, intuition, gfx, layers ==================== */
    lea     s_loc_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x50
1:  movea.l %d0, %a6
    suba.l  %a0, %a0
    moveq   #'a', %d0
    jsr     -54(%a6)                /* ConvToUpper */
    cmp.l   #'A', %d0
    beq.s   1f
    FAIL    0x51
1:  suba.l  %a0, %a0
    moveq   #'Z', %d0
    jsr     -90(%a6)                /* IsAlpha (LVO1 %d0) */
    tst.l   %d0
    bne.s   1f
    FAIL    0x52
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_iff_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x53
1:  movea.l %d0, %a6
    move.l  #0x494C424D, %d0        /* 'ILBM' */
    jsr     -258(%a6)               /* GoodID */
    tst.l   %d0
    bne.s   1f
    FAIL    0x54
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_icon_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x55
1:  movea.l %d0, %a6
    moveq   #2, %d0                 /* WBDRAWER */
    jsr     -174(%a6)               /* NewDiskObject */
    tst.l   %d0
    bne.s   1f
    FAIL    0x56
1:  movea.l %d0, %a0
    jsr     -90(%a6)                /* FreeDiskObject */
    movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_ag_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x57
1:  movea.l %d0, %a6
    moveq   #1, %d0
    jsr     -210(%a6)               /* GetAmigaGuideString */
    tst.l   %d0
    bne.s   1f
    FAIL    0x58
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_int_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x59
1:  movea.l %d0, %a6
    suba.l  %a0, %a0
    jsr     -510(%a6)               /* LockPubScreen(NULL) */
    movea.l %d0, %a3
    tst.l   %d0
    beq.s   2f                      /* OK if headless without WB screen */
    movea.l %a3, %a0
    jsr     -690(%a6)               /* GetScreenDrawInfo */
    tst.l   %d0
    beq.s   3f
    movea.l %a3, %a0
    movea.l %d0, %a1
    jsr     -696(%a6)               /* FreeScreenDrawInfo */
3:  suba.l  %a0, %a0
    movea.l %a3, %a1
    jsr     -516(%a6)               /* UnlockPubScreen */
2:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_gfx_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x5A
1:  movea.l %d0, %a6
    lea     704(%sp), %a0
    clr.l   (%a0)
    jsr     -1050(%a6)              /* BestModeIDA */
    movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_lay_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x5B
1:  movea.l %d0, %a6
    jsr     -144(%a6)               /* NewLayerInfo */
    tst.l   %d0
    bne.s   1f
    FAIL    0x5C
1:  movea.l %d0, %a3
    movea.l %a3, %a0
    jsr     -120(%a6)               /* LockLayerInfo */
    movea.l %a3, %a0
    jsr     -138(%a6)               /* UnlockLayerInfo */
    movea.l %a3, %a0
    jsr     -150(%a6)               /* DisposeLayerInfo */
    movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* ==================== 7. System Libraries ==================== */
    lea     s_exp_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x60
1:  movea.l %d0, %a6
    suba.l  %a0, %a0
    moveq   #-1, %d0
    moveq   #-1, %d1
    jsr     -72(%a6)                /* FindConfigDev */
    tst.l   %d0
    bne.s   1f
    FAIL    0x61
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_ll_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x62
1:  movea.l %d0, %a6
    jsr     -36(%a6)                /* GetLanguageSelection */
    lea     704(%sp), %a0
    clr.l   0(%a0)
    clr.l   4(%a0)
    jsr     -102(%a6)               /* ElapsedTime */
    movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_nv_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x63
1:  movea.l %d0, %a6
    lea     s_nvapp, %a0
    lea     s_nvitem, %a1
    lea     s_payload, %a2
    moveq   #1, %d0
    moveq   #1, %d1
    jsr     -42(%a6)                /* StoreNV */
    tst.w   %d0
    beq.s   1f
    FAIL    0x64
1:  lea     s_nvapp, %a0
    lea     s_nvitem, %a1
    moveq   #1, %d1
    jsr     -30(%a6)                /* GetCopyNV */
    tst.l   %d0
    bne.s   1f
    FAIL    0x65
1:  movea.l %d0, %a3
    lea     s_payload, %a1
    move.l  (%a3), %d0
    cmp.l   (%a1), %d0
    beq.s   1f
    FAIL    0x66
1:  movea.l %a3, %a0
    jsr     -36(%a6)                /* FreeNVData */
    lea     s_nvapp, %a0
    lea     s_nvitem, %a1
    moveq   #1, %d1
    jsr     -48(%a6)                /* DeleteNV */
    movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_rt_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x67
1:  movea.l %d0, %a6
    moveq   #0, %d0
    jsr     -30(%a6)                /* LockRealTime */
    tst.l   %d0
    bne.s   1f
    FAIL    0x68
1:  movea.l %d0, %a0
    jsr     -36(%a6)                /* UnlockRealTime */
    movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_tr_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x69
1:  movea.l %d0, %a6
    lea     s_ok, %a0
    moveq   #2, %d0
    lea     704(%sp), %a1
    moveq   #32, %d1
    jsr     -30(%a6)                /* Translate */
    tst.l   %d0
    beq.s   1f
    FAIL    0x6A
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_bsd_lib, %a1
    moveq   #4, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x6B
1:  movea.l %d0, %a6
    jsr     -138(%a6)               /* getdtablesize */
    tst.l   %d0
    bgt.s   1f
    FAIL    0x6C
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* ==================== 8. Devices: timer.device + clipboard.device ==================== */
    jsr     -666(%a6)               /* CreateMsgPort */
    tst.l   %d0
    bne.s   1f
    FAIL    0x70
1:  movea.l %d0, %a3                /* %a3 = port */

    movea.l %a3, %a0
    moveq   #40, %d0                /* sizeof(struct timerequest) = 40 */
    jsr     -654(%a6)               /* CreateIORequest */
    tst.l   %d0
    bne.s   1f
    FAIL    0x71
1:  movea.l %d0, %a2                /* %a2 = timerequest */

    lea     s_timer_dev, %a0
    moveq   #0, %d0
    movea.l %a2, %a1
    moveq   #0, %d1
    jsr     -444(%a6)               /* OpenDevice */
    tst.l   %d0
    beq.s   1f
    FAIL    0x72
1:  move.w  #10, 28(%a2)            /* TR_GETSYSTIME */
    clr.l   32(%a2)                 /* tr_time.tv_secs at exact NDK offset 32! */
    clr.l   36(%a2)                 /* tr_time.tv_micro */
    movea.l %a2, %a1
    jsr     -456(%a6)               /* DoIO */
    tst.l   %d0
    beq.s   1f
    FAIL    0x73
1:  tst.l   32(%a2)                 /* verify tv_secs > 0 */
    bne.s   1f
    FAIL    0x74
1:  /* timer.device LVOs: AddTime(-42), CmpTime(-54), ReadEClock(-60) */
    movea.l 20(%a2), %a6            /* io_Device -> TimerBase */
    lea     704(%sp), %a0
    move.l  #1, 0(%a0)
    move.l  #600000, 4(%a0)
    lea     724(%sp), %a1
    move.l  #2, 0(%a1)
    move.l  #500000, 4(%a1)
    jsr     -42(%a6)                /* AddTime -> 4s 100000us */
    cmp.l   #4, 704(%sp)
    beq.s   1f
    FAIL    0x75
1:  lea     704(%sp), %a0
    lea     724(%sp), %a1
    jsr     -54(%a6)                /* CmpTime(4.1, 2.5) -> -1 */
    cmp.l   #-1, %d0
    beq.s   1f
    FAIL    0x76
1:  lea     704(%sp), %a0
    jsr     -60(%a6)                /* ReadEClock -> 715909 */
    cmp.l   #715909, %d0
    beq.s   1f
    FAIL    0x77
1:  movea.l %a5, %a6
    movea.l %a2, %a1
    jsr     -450(%a6)               /* CloseDevice */
    movea.l %a2, %a0
    jsr     -660(%a6)               /* DeleteIORequest */

    /* clipboard.device (IOClipReq size = 52) */
    movea.l %a3, %a0
    moveq   #52, %d0
    jsr     -654(%a6)               /* CreateIORequest */
    tst.l   %d0
    bne.s   1f
    FAIL    0x78
1:  movea.l %d0, %a2
    lea     s_clip_dev, %a0
    moveq   #0, %d0
    movea.l %a2, %a1
    moveq   #0, %d1
    jsr     -444(%a6)               /* OpenDevice */
    tst.l   %d0
    beq.s   1f
    FAIL    0x79
1:  move.w  #3, 28(%a2)             /* CMD_WRITE */
    move.l  #8, 36(%a2)             /* io_Length */
    lea     s_payload, %a0
    move.l  %a0, 40(%a2)            /* io_Data */
    clr.l   44(%a2)                 /* io_Offset */
    movea.l %a2, %a1
    jsr     -456(%a6)               /* DoIO */
    cmp.l   #8, 32(%a2)             /* io_Actual */
    beq.s   1f
    FAIL    0x7A
1:  move.w  #2, 28(%a2)             /* CMD_READ */
    move.l  #8, 36(%a2)
    lea     704(%sp), %a0
    move.l  %a0, 40(%a2)
    clr.l   44(%a2)
    clr.l   704(%sp)
    clr.l   708(%sp)
    movea.l %a2, %a1
    jsr     -456(%a6)
    cmp.l   #8, 32(%a2)
    beq.s   1f
    FAIL    0x7B
1:  lea     704(%sp), %a0
    lea     s_payload, %a1
    move.l  (%a0), %d0
    cmp.l   (%a1), %d0
    beq.s   1f
    FAIL    0x7C
1:  movea.l %a2, %a1
    jsr     -450(%a6)               /* CloseDevice */
    movea.l %a2, %a0
    jsr     -660(%a6)               /* DeleteIORequest */
    movea.l %a3, %a0
    jsr     -672(%a6)               /* DeleteMsgPort */

    /* ==================== 9. Resources ==================== */
    lea     s_res_bc, %a1
    jsr     -498(%a6)               /* OpenResource("battclock.resource") */
    tst.l   %d0
    bne.s   1f
    FAIL    0x80
1:  movea.l %d0, %a6
    jsr     -12(%a6)                /* ReadBattClock */
    tst.l   %d0
    bne.s   1f
    FAIL    0x81
1:  movea.l %a5, %a6

    lea     s_res_bm, %a1
    jsr     -498(%a6)               /* OpenResource("battmem.resource") */
    tst.l   %d0
    bne.s   1f
    FAIL    0x82
1:  movea.l %d0, %a6
    jsr     -6(%a6)                 /* ObtainSemaphore */
    lea     704(%sp), %a0
    move.b  #0x5A, (%a0)
    moveq   #0, %d0
    moveq   #8, %d1
    jsr     -24(%a6)                /* WriteBattMem */
    clr.b   704(%sp)
    lea     704(%sp), %a0
    moveq   #0, %d0
    moveq   #8, %d1
    jsr     -18(%a6)                /* ReadBattMem */
    cmp.b   #0x5A, 704(%sp)
    beq.s   1f
    FAIL    0x83
1:  jsr     -12(%a6)                /* ReleaseSemaphore */
    movea.l %a5, %a6

    lea     s_res_tbl, %a3
.Lres_loop:
    movea.l (%a3)+, %a1
    move.l  %a1, %d0
    beq.s   .Lres_done
    jsr     -498(%a6)
    tst.l   %d0
    bne.s   .Lres_loop
    FAIL    0x84
.Lres_done:

    /* ==================== 10. OS 3.2 ReAction/BOOPSI Classes ==================== */
    lea     s_rx_tbl, %a3
.Lrx_loop:
    movea.l (%a3)+, %a1
    move.l  %a1, %d0
    beq.s   .Lrx_done
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x90
1:  movea.l %d0, %a6
    jsr     -30(%a6)                /* GetClass() */
    tst.l   %d0
    bne.s   1f
    FAIL    0x91
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)
    bra.s   .Lrx_loop
.Lrx_done:

    /* ==================== Font Subsystem LVOs (graphics / diskfont / bullet) ==================== */
    /* graphics.library font LVOs */
    movea.l %a5, %a6
    lea     s_gfx_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)               /* OpenLibrary("graphics.library") */
    tst.l   %d0
    bne.s   1f
    FAIL    0xA0
1:  movea.l %d0, %a3                /* %a3 = GfxBase */
    movea.l %a3, %a6
    lea     64(%sp), %a1            /* struct RastPort scratch (~350B w/ AreaInfo) */
    moveq   #111, %d0
2:  clr.l   (%a1)+
    dbra    %d0, 2b
    lea     64(%sp), %a1
    jsr     -198(%a6)               /* InitRastPort(rp) */
    lea     64(%sp), %a1
    jsr     -84(%a6)                /* AskSoftStyle(rp) */
    tst.l   %d0
    bne.s   1f
    FAIL    0xA1
1:  lea     64(%sp), %a1
    moveq   #6, %d0                 /* FSF_BOLD | FSF_ITALIC */
    moveq   #6, %d1
    jsr     -90(%a6)                /* SetSoftStyle(rp, style, enable) */
    cmp.l   #6, %d0
    beq.s   1f
    FAIL    0xA2
1:  /* TextExtent(rp, "Hello", 5, te) -> te at 520(%sp) */
    lea     64(%sp), %a1
    lea     s_font_txt, %a0
    moveq   #5, %d0
    lea     520(%sp), %a2
    jsr     -690(%a6)               /* TextExtent */
    tst.w   520(%sp)                /* te_Width > 0 */
    bne.s   1f
    FAIL    0xA3
1:  /* TextFit(rp, "Hello", 5, te, NULL, 1, 24, 16) */
    lea     64(%sp), %a1
    lea     s_font_txt, %a0
    moveq   #5, %d0
    lea     520(%sp), %a2
    move.l  %a6, 560(%sp)           /* save GfxBase */
    suba.l  %a3, %a3                /* constrainingExtent = NULL */
    moveq   #1, %d1
    moveq   #24, %d2
    moveq   #16, %d3
    jsr     -696(%a6)               /* TextFit */
    movea.l 560(%sp), %a3           /* restore %a3 = GfxBase */
    tst.l   %d0
    bne.s   1f
    FAIL    0xA4
1:  /* Close graphics.library */
    movea.l %a3, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* diskfont.library V36-V47 LVOs */
    movea.l %a5, %a6
    lea     s_df_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)               /* OpenLibrary("diskfont.library") */
    tst.l   %d0
    bne.s   1f
    FAIL    0xA5
1:  movea.l %d0, %a3                /* %a3 = DiskfontBase */
    movea.l %a3, %a6
    move.l  #0x8B000001, %d0        /* DFCTRL_XDPI = TAG_USER + 0x0B000001 */
    jsr     -60(%a6)                /* GetDiskFontCtrl */
    tst.l   %d0
    bne.s   1f
    FAIL    0xA6
1:  moveq   #1, %d0                 /* DFCS_NUMBER */
    moveq   #4, %d1                 /* ISO-8859-1 MIBenum */
    moveq   #3, %d2                 /* DFCS_MIMENAME */
    jsr     -126(%a6)               /* ObtainCharsetInfo */
    tst.l   %d0
    bne.s   1f
    FAIL    0xA7
1:  movea.l %a3, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* bullet.library LVOs */
    movea.l %a5, %a6
    lea     s_bul_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)               /* OpenLibrary("bullet.library") */
    tst.l   %d0
    bne.s   1f
    FAIL    0xA8
1:  movea.l %d0, %a3                /* %a3 = BulletBase */
    movea.l %a3, %a6
    jsr     -30(%a6)                /* OpenEngine() */
    tst.l   %d0
    bne.s   1f
    FAIL    0xA9
1:  movea.l %d0, %a2                /* %a2 = GlyphEngine */
    movea.l %a2, %a0
    lea     s_tag_done, %a1
    jsr     -42(%a6)                /* SetInfoA(ge, [TAG_DONE]) */
    movea.l %a2, %a0
    jsr     -36(%a6)                /* CloseEngine(ge) */
    movea.l %a3, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    /* ==================== 10. DisplayInfo / MonitorSpec LVOs (0xB0..0xB5) ==================== */
    lea     s_gfx_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)               /* OpenLibrary("graphics.library", 0) */
    tst.l   %d0
    bne.s   1f
    FAIL    0xB0
1:  movea.l %d0, %a6
    moveq   #-1, %d0                /* INVALID_ID */
    jsr     -732(%a6)               /* NextDisplayInfo */
    cmp.l   #-1, %d0
    bne.s   1f
    FAIL    0xB1
1:  move.l  %d0, %d4                /* first valid mode ID */
    jsr     -726(%a6)               /* FindDisplayInfo(%d0) */
    tst.l   %d0
    bne.s   1f
    FAIL    0xB2
1:  movea.l %d0, %a0                /* handle */
    lea     256(%sp), %a1           /* NameInfo buffer */
    moveq   #48, %d0                /* sizeof(NameInfo) */
    move.l  #0x80003000, %d1        /* DTAG_NAME */
    move.l  %d4, %d2
    jsr     -756(%a6)               /* GetDisplayInfoData */
    tst.l   %d0
    bne.s   1f
    FAIL    0xB3
1:  suba.l  %a1, %a1                /* monitorName = NULL */
    move.l  %d4, %d0
    jsr     -714(%a6)               /* OpenMonitor */
    tst.l   %d0
    bne.s   1f
    FAIL    0xB4
1:  movea.l %d0, %a0
    jsr     -720(%a6)               /* CloseMonitor */
    move.l  %d4, %d0
    jsr     -798(%a6)               /* ModeNotAvailable(valid) == 0 */
    tst.l   %d0
    beq.s   1f
    FAIL    0xB5
1:  move.l  #0xDEAD1234, %d0
    jsr     -798(%a6)               /* ModeNotAvailable(invalid) != 0 */
    tst.l   %d0
    bne.s   1f
    FAIL    0xB5
1:  suba.l  %a0, %a0
    jsr     -792(%a6)               /* GetVPModeID(NULL) */
    lea     s_tag_done, %a0
    jsr     -1050(%a6)              /* BestModeIDA([TAG_DONE]) */
    movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)               /* CloseLibrary(GfxBase) */

    /* ==================== 12. OS 3.2 v47 Complete LVO Verification ==================== */
    /* 12a. utility.library v47: Strncpy, Strncat, VSNPrintf, UDivMod64, SDivMod64 */
    movea.l %a5, %a6
    lea     s_util_lib, %a1
    moveq   #47, %d0
    jsr     -552(%a6)               /* OpenLibrary("utility.library", 47) */
    tst.l   %d0
    bne.s   1f
    FAIL    0xC0
1:  movea.l %d0, %a6
    lea     s_os32_a, %a0
    lea     256(%sp), %a1
    moveq   #32, %d0
    jsr     -438(%a6)               /* Strncpy(a1=dst, a0=src, d0=32) */
    lea     s_os32_b, %a0
    lea     256(%sp), %a1
    moveq   #32, %d0
    jsr     -444(%a6)               /* Strncat(a1=dst, a0=src, d0=32) */
    lea     256(%sp), %a0
    lea     s_os32_ab, %a1
    jsr     -162(%a6)               /* Stricmp */
    tst.l   %d0
    beq.s   1f
    FAIL    0xC1
1:  lea     288(%sp), %a0           /* buf */
    moveq   #32, %d0                /* bufsize */
    lea     s_vsn_fmt, %a1          /* fmt: "Q=%ld" */
    lea     s_vsn_arg, %a2          /* data: LONG 77 */
    jsr     -312(%a6)               /* VSNPrintf(a0, d0, a1, a2) */
    cmp.l   #4, %d0
    beq.s   1f
    FAIL    0xC2
1:  lea     288(%sp), %a0
    lea     s_vsn_exp, %a1
    jsr     -162(%a6)
    tst.l   %d0
    beq.s   1f
    FAIL    0xC3
1:  moveq   #1, %d1                 /* hi = 1 */
    moveq   #5, %d0                 /* lo = 5 -> 0x1_0000_0005 */
    move.l  #0x10000, %d2           /* div = 0x10000 */
    jsr     -456(%a6)               /* UDivMod64 -> Q=0x10000 (d0), R=5 (d1) */
    cmp.l   #0x10000, %d0
    bne.s   2f
    cmp.l   #5, %d1
    beq.s   1f
2:  FAIL    0xC4
1:  moveq   #-1, %d1                /* hi = -1 */
    move.l  #-25, %d0               /* lo = -25 -> -25 */
    moveq   #4, %d2                 /* div = 4 */
    jsr     -450(%a6)               /* SDivMod64 -> Q=-6 (d0), R=-1 (d1) */
    cmp.l   #-6, %d0
    bne.s   2f
    cmp.l   #-1, %d1
    beq.s   1f
2:  FAIL    0xC5
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)               /* CloseLibrary(UtilityBase) */

    /* 12b. exec.library: GetCC(-528), CachePreDMA(-762), Supervisor(-30) */
    movea.l %a5, %a6
    jsr     -528(%a6)               /* GetCC */
    lea     256(%sp), %a0
    suba.l  %a1, %a1
    moveq   #0, %d0
    jsr     -762(%a6)               /* CachePreDMA(addr, NULL, 0) -> addr */
    lea     256(%sp), %a0
    cmp.l   %a0, %d0
    beq.s   1f
    FAIL    0xC6
1:  move.l  %a5, -(%sp)
    lea     .Lsup_fn, %a5
    jsr     -30(%a6)                /* Supervisor(a5=.Lsup_fn) -> 42 */
    movea.l (%sp)+, %a5
    cmp.l   #42, %d0
    beq.s   1f
    FAIL    0xC7

    /* 12c. graphics.library v47: GetBitMapAttr(-960, a0/d1), ScalerDiv(-684) */
1:  movea.l %a5, %a6
    lea     s_gfx_lib, %a1
    moveq   #47, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0xC8
1:  movea.l %d0, %a6
    moveq   #16, %d0
    moveq   #12, %d1
    moveq   #8, %d2
    moveq   #0, %d3
    suba.l  %a0, %a0
    jsr     -918(%a6)               /* AllocBitMap(16, 12, 8, 0, NULL) */
    tst.l   %d0
    bne.s   1f
    FAIL    0xC9
1:  movea.l %d0, %a2
    movea.l %a2, %a0
    moveq   #8, %d1                 /* BMA_WIDTH in D1 per NDK 3.2R4! */
    jsr     -960(%a6)               /* GetBitMapAttr(bm, BMA_WIDTH) */
    cmp.l   #16, %d0
    beq.s   1f
    FAIL    0xCA
1:  movea.l %a2, %a0
    jsr     -924(%a6)               /* FreeBitMap */
    moveq   #100, %d0
    moveq   #3, %d1
    moveq   #2, %d2
    jsr     -684(%a6)               /* ScalerDiv(100, 3, 2) -> 150 */
    cmp.l   #150, %d0
    beq.s   1f
    FAIL    0xCB
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)               /* CloseLibrary(GfxBase) */

    /* 12d. intuition.library v47: IntuitionControlA(-1212), LockPubScreenList/Unlock */
    movea.l %a5, %a6
    lea     s_int_lib, %a1
    moveq   #47, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0xCC
1:  movea.l %d0, %a6
    suba.l  %a0, %a0
    lea     s_tag_done, %a1
    jsr     -1212(%a6)              /* IntuitionControlA(NULL, TAG_DONE) */
    jsr     -522(%a6)               /* LockPubScreenList */
    tst.l   %d0
    bne.s   1f
    FAIL    0xCD
1:  jsr     -528(%a6)               /* UnlockPubScreenList */
    movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)               /* CloseLibrary(IntuitionBase) */

    /* 12e. dos.library v47: AddSegment(-774)/FindSegment(-780)/RemSegment(-786)/ScanStackToken(-1158) */
    movea.l %a4, %a6
    lea     s_segname, %a0
    move.l  %a0, %d1
    moveq   #1, %d2                 /* dummy non-zero seg */
    moveq   #0, %d3
    jsr     -774(%a6)               /* AddSegment */
    tst.l   %d0
    bne.s   1f
    FAIL    0xCE
1:  lea     s_segname, %a0
    move.l  %a0, %d1
    moveq   #0, %d2
    moveq   #0, %d3
    jsr     -780(%a6)               /* FindSegment */
    tst.l   %d0
    bne.s   1f
    FAIL    0xCF
1:  move.l  %d0, %d1
    jsr     -786(%a6)               /* RemSegment */
    moveq   #0, %d1
    move.l  #8192, %d2
    jsr     -1158(%a6)              /* ScanStackToken(0, 8192) -> 8192 */
    cmp.l   #8192, %d0
    beq.s   1f
    FAIL    0xD0

    /* 12f. New OS 3.2 ReAction classes: datebrowser + virtual/drawlist/getcolor/palette/sketchboard */
1:  movea.l %a5, %a6
    lea     s_rx_datebrowser, %a1
    moveq   #47, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0xD1
1:  movea.l %d0, %a6
    jsr     -30(%a6)                /* DATEBROWSER_GetClass */
    tst.l   %d0
    bne.s   1f
    FAIL    0xD2
1:  move.l  #2024, %d0
    jsr     -48(%a6)                /* JulianLeapYear(2024) == 1 */
    cmp.l   #1, %d0
    beq.s   1f
    FAIL    0xD3
1:  move.l  #1900, %d0
    jsr     -48(%a6)                /* JulianLeapYear(1900) == 0 */
    tst.l   %d0
    beq.s   1f
    FAIL    0xD4
1:  moveq   #26, %d0
    moveq   #12, %d1
    move.l  #2026, %d2
    jsr     -36(%a6)                /* JulianWeekDay(26, 12, 2026) == 6 */
    cmp.l   #6, %d0
    beq.s   1f
    FAIL    0xD5
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_rx_new_tbl, %a2
.Lrx_new_loop:
    move.l  (%a2)+, %d0
    beq.s   .Lrx_new_done
    movea.l %d0, %a1
    moveq   #47, %d0
    movea.l %a5, %a6
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0xD6
1:  movea.l %d0, %a6
    jsr     -30(%a6)                /* *_GetClass */
    tst.l   %d0
    bne.s   1f
    FAIL    0xD7
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)
    bra.s   .Lrx_new_loop
.Lrx_new_done:

    /* 12g. trackfile.device: OpenDevice + TFExamineFileSize(-84) */
    movea.l %a5, %a6
    lea     320(%sp), %a1           /* IORequest scratch */
    move.l  %a1, %a2
    moveq   #63, %d0
1:  clr.b   (%a2)+
    dbra    %d0, 1b
    lea     s_trackfile, %a0
    moveq   #0, %d0
    moveq   #0, %d1
    jsr     -444(%a6)               /* OpenDevice("trackfile.device", 0, ior, 0) */
    tst.l   %d0
    beq.s   1f
    FAIL    0xD8
1:  movea.l 340(%sp), %a6           /* io_Device */
    move.l  #901120, %d0
    jsr     -84(%a6)                /* TFExamineFileSize(901120) -> 1 (DD ADF) */
    cmp.l   #1, %d0
    beq.s   1f
    FAIL    0xD9
1:  lea     320(%sp), %a1
    movea.l %a5, %a6
    jsr     -450(%a6)               /* CloseDevice */

    /* 12h. 680x0.library (CPUType==6) & mmu.library (GetPageSize==4096) */
    lea     s_680x0_lib, %a1
    moveq   #0, %d0
    movea.l %a5, %a6
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0xDA
1:  movea.l %d0, %a6
    jsr     -30(%a6)                /* CPUType() == 6 */
    cmp.l   #6, %d0
    beq.s   1f
    FAIL    0xDB
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)

    lea     s_mmu_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0xDC
1:  movea.l %d0, %a6
    suba.l  %a0, %a0
    jsr     -48(%a6)                /* GetPageSize(NULL) == 4096 */
    cmp.l   #4096, %d0
    beq.s   1f
    FAIL    0xDD
1:  movea.l %a6, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)
    /* ==================== PASS ==================== */
    movea.l %a4, %a6
    lea     s_pass, %a0
    move.l  %a0, %d1
    jsr     -948(%a6)               /* PutStr */
    movea.l %a4, %a1
    movea.l %a5, %a6
    jsr     -414(%a6)               /* CloseLibrary(DOSBase) */
    moveq   #0, %d0
    lea     1024(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.Lfail:
    movea.l %a5, %a6
    lea     s_dos_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    tst.l   %d0
    beq.s   .Lfail_ret
    movea.l %d0, %a6
    /* Copy "[AMIGA32-LVO] FAIL step=XX\n\0" onto 124(%sp) */
    lea     s_fail_msg, %a0
    lea     124(%sp), %a1
1:  move.b  (%a0)+, (%a1)+
    bne.s   1b
    lea     124(%sp), %a1
    lea     s_hex, %a0
    move.l  %d7, %d0
    lsr.l   #4, %d0
    and.l   #15, %d0
    move.b  (%a0,%d0.l), 24(%a1)
    move.l  %d7, %d0
    and.l   #15, %d0
    move.b  (%a0,%d0.l), 25(%a1)
    move.l  %a1, %d1
    jsr     -948(%a6)
.Lfail_ret:
    moveq   #20, %d0
    lea     1024(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.Lputch:
    move.b  %d0, (%a3)+
    rts

.Lmy_noop:
    move.l  #0x1357, %d0
    rts

.Lsup_fn:
    moveq   #42, %d0
    rte

    .even
s_dos_lib:   .asciz "dos.library"
s_util_lib:  .asciz "utility.library"
s_mathffp:   .asciz "mathffp.library"
s_mathtrans: .asciz "mathtrans.library"
s_isb:       .asciz "mathieeesingbas.library"
s_ist:       .asciz "mathieeesingtrans.library"
s_idb:       .asciz "mathieeedoubbas.library"
s_idt:       .asciz "mathieeedoubtrans.library"
s_cw_lib:    .asciz "colorwheel.library"
s_loc_lib:   .asciz "locale.library"
s_iff_lib:   .asciz "iffparse.library"
s_icon_lib:  .asciz "icon.library"
s_ag_lib:    .asciz "amigaguide.library"
s_int_lib:   .asciz "intuition.library"
s_gfx_lib:   .asciz "graphics.library"
s_df_lib:    .asciz "diskfont.library"
s_bul_lib:   .asciz "bullet.library"
s_lay_lib:   .asciz "layers.library"
s_exp_lib:   .asciz "expansion.library"
s_ll_lib:    .asciz "lowlevel.library"
s_nv_lib:    .asciz "nonvolatile.library"
s_rt_lib:    .asciz "realtime.library"
s_tr_lib:    .asciz "translator.library"
s_bsd_lib:   .asciz "bsdsocket.library"
s_timer_dev: .asciz "timer.device"
s_clip_dev:  .asciz "clipboard.device"
s_res_bc:    .asciz "battclock.resource"
s_res_bm:    .asciz "battmem.resource"
s_res_misc:  .asciz "misc.resource"
s_res_potgo: .asciz "potgo.resource"
s_res_ciaa:  .asciz "ciaa.resource"
s_res_ciab:  .asciz "ciab.resource"
s_res_disk:  .asciz "disk.resource"
s_res_fsr:   .asciz "filesysres.resource"
s_res_card:  .asciz "card.resource"
s_rx_win:    .asciz "window.class"
s_rx_req:    .asciz "requester.class"
s_rx_lay:    .asciz "gadgets/layout.gadget"
s_rx_btn:    .asciz "gadgets/button.gadget"
s_rx_lb:     .asciz "gadgets/listbrowser.gadget"
s_rx_bev:    .asciz "images/bevel.image"
s_ok:        .asciz "OK"
s_font_txt:  .asciz "Hello"
s_rdf_fmt:   .asciz "A=%ld %s"
s_rdf_exp:   .asciz "A=42 OK"
s_tmpfile:   .asciz "RAM:lvo32.tmp"
s_payload:   .asciz "AMIGA32!"
s_varname:   .asciz "LVO32VAR"
s_varval:    .asciz "HELLO"
s_pat:       .asciz "#?.info"
s_patstr:    .asciz "Disk.INFO"
s_path:      .asciz "SYS:Tests/foo"
s_num:       .asciz "-1234"
s_nvapp:     .asciz "LVO32"
s_nvitem:    .asciz "Cfg"
s_hex:       .ascii "0123456789ABCDEF"
s_fail_msg:  .asciz "[AMIGA32-LVO] FAIL step=00\n"
s_pass:      .asciz "[AMIGA32-LVO] PASS (Exec v47 + DOS + 6 Math + Sys/Dev/Res + 6 ReAction + Font LVOs!)\n"
    .even
s_tag_done:
    .long 0, 0

    .even
s_res_tbl:
    .long s_res_misc, s_res_potgo, s_res_ciaa, s_res_ciab
    .long s_res_disk, s_res_fsr, s_res_card, 0

s_rx_tbl:
    .long s_rx_win, s_rx_req, s_rx_lay, s_rx_btn, s_rx_lb, s_rx_bev, 0

s_os32_a:         .asciz "Amiga"
s_os32_b:         .asciz "OS3.2"
s_os32_ab:        .asciz "AmigaOS3.2"
s_vsn_fmt:        .asciz "Q=%ld"
s_vsn_exp:        .asciz "Q=77"
    .even
s_vsn_arg:        .long 77
s_segname:        .asciz "OS32TESTSEG"
s_rx_datebrowser: .asciz "gadgets/datebrowser.gadget"
s_rx_virtual:     .asciz "gadgets/virtual.gadget"
s_rx_drawlist:    .asciz "images/drawlist.image"
s_rx_getcolor:    .asciz "gadgets/getcolor.gadget"
s_rx_palette:     .asciz "gadgets/palette.gadget"
s_rx_sketchboard: .asciz "gadgets/sketchboard.gadget"
s_trackfile:      .asciz "trackfile.device"
s_680x0_lib:      .asciz "680x0.library"
s_mmu_lib:        .asciz "mmu.library"
    .even
s_rx_new_tbl:
    .long s_rx_virtual, s_rx_drawlist, s_rx_getcolor, s_rx_palette, s_rx_sketchboard, 0
"""

def wbe32(v):
    return struct.pack(">I", v & 0xFFFFFFFF)

def extract_text_and_relocs(elf_path):
    with open(elf_path, "rb") as f:
        data = f.read()
    assert data[:4] == b"\x7fELF" and data[4] == 1 and data[5] == 2, "Expected ELF32 big-endian"
    e_shoff = struct.unpack_from(">I", data, 32)[0]
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from(">HHH", data, 46)
    shdrs = []
    for i in range(e_shnum):
        sh = struct.unpack_from(">10I", data, e_shoff + i * e_shentsize)
        shdrs.append(sh)
    shstr_off = shdrs[e_shstrndx][4]
    def shname(idx):
        end = data.index(b"\x00", shstr_off + idx)
        return data[shstr_off + idx:end].decode("ascii", errors="ignore")

    text_idx = None
    text_data = None
    rela_secs = []
    for i, sh in enumerate(shdrs):
        nm = shname(sh[0])
        if nm == ".text":
            text_idx = i
            text_data = bytearray(data[sh[4]:sh[4] + sh[5]])
        elif sh[1] == 4 and nm == ".rela.text":  # SHT_RELA
            rela_secs.append(sh)
    assert text_data is not None, "Missing .text section"

    relocs = []
    for sh in rela_secs:
        off, sz, ent = sh[4], sh[5], sh[9]
        for pos in range(off, off + sz, ent):
            r_offset, r_info, r_addend = struct.unpack_from(">IIi", data, pos)
            r_type = r_info & 0xFF
            if r_type == 1:  # R_68K_32
                struct.pack_into(">I", text_data, r_offset, r_addend & 0xFFFFFFFF)
                relocs.append(r_offset)
            else:
                raise RuntimeError(f"Unsupported m68k relocation type {r_type} at {r_offset:#x}")
    return text_data, relocs

def main():
    out = sys.argv[1]
    with tempfile.TemporaryDirectory() as td:
        s_path = os.path.join(td, "amiga32_lvo_test.S")
        o_path = os.path.join(td, "amiga32_lvo_test.o")
        with open(s_path, "w") as f:
            f.write(ASM_SRC)
        subprocess.check_call(["m68k-linux-gnu-as", "-m68060", "-o", o_path, s_path])
        code, relocs = extract_text_and_relocs(o_path)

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
    with open(out, "wb") as f:
        f.write(hunk)
    print(f"Generated {out}: {len(hunk)} bytes ({len(relocs)} R_68K_32 relocs)")

if __name__ == "__main__":
    main()
