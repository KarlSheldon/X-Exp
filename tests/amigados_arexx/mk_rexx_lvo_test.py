#!/usr/bin/env python3
"""
Generates a genuine Amiga Hunk executable (rexx_lvo_test) testing:
  - OpenLibrary("rexxsyslib.library", 36)
  - CreateArgstring(-126), LengthArgstring(-138), DeleteArgstring(-132)
  - CreateRexxMsg(-144), IsRexxMsg(-168), FillRexxMsg(-162), ClearRexxMsg(-156), DeleteRexxMsg(-150)
  - LockRexxBase(-450), UnlockRexxBase(-456)
  - Live Exec PutMsg(FindPort("REXX"), rm) executing "RETURN 6*7" with RXCOMM | RXFF_RESULT
    and asserting rm_Result1 == 0 and rm_Result2 argstring == "42".

Remember: %fp IS %a6 on m68k, so NEVER use link.w %fp; use lea -N(%sp), %sp!
"""
import os, struct, subprocess, sys, tempfile

ASM_SRC = r"""
    .text
    .even
    .globl _start
_start:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    lea     -256(%sp), %sp
    movea.l (4).w, %a5              /* %a5 = SysBase */

    .macro FAIL step
    move.l  #\step, %d7
    bra     .Lfail
    .endm

    /* OpenLibrary("dos.library", 36) -> store at 0(%sp) */
    movea.l %a5, %a6
    lea     s_dos_lib, %a1
    move.l  #36, %d0
    jsr     -552(%a6)
    move.l  %d0, 0(%sp)
    bne.s   1f
    FAIL    0x01
1:
    /* OpenLibrary("rexxsyslib.library", 36) -> %a4 */
    movea.l %a5, %a6
    lea     s_rexx_lib, %a1
    move.l  #36, %d0
    jsr     -552(%a6)
    movea.l %d0, %a4
    tst.l   %d0
    bne.s   1f
    FAIL    0x02
1:
    /* CreateArgstring("hello", 5) -> LengthArgstring == 5 -> DeleteArgstring */
    movea.l %a4, %a6
    lea     s_hello, %a0
    move.l  #5, %d0
    jsr     -126(%a6)
    movea.l %d0, %a3
    tst.l   %d0
    bne.s   1f
    FAIL    0x03
1:  movea.l %a3, %a0
    jsr     -138(%a6)
    cmp.l   #5, %d0
    beq.s   1f
    FAIL    0x04
1:  movea.l %a3, %a0
    jsr     -132(%a6)

    /* CreateMsgPort() -> %a2 */
    movea.l %a5, %a6
    jsr     -666(%a6)
    movea.l %d0, %a2
    tst.l   %d0
    bne.s   1f
    FAIL    0x05
1:
    /* CreateRexxMsg(reply_mp, "rexx", "REXX") -> %a3 */
    movea.l %a4, %a6
    movea.l %a2, %a0
    lea     s_ext, %a1
    lea     s_rexx_port, %a0
    move.l  %a0, %d0
    movea.l %a2, %a0
    jsr     -144(%a6)
    movea.l %d0, %a3
    tst.l   %d0
    bne.s   1f
    FAIL    0x06
1:
    /* IsRexxMsg(rm) != 0 */
    movea.l %a3, %a0
    jsr     -168(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x07
1:
    /* IsRexxMsg(fake zeroed buffer at 64(%sp)) == 0 */
    lea     64(%sp), %a0
    clr.l   (%a0)
    clr.l   20(%a0)
    clr.l   24(%a0)
    jsr     -168(%a6)
    tst.l   %d0
    beq.s   1f
    FAIL    0x08
1:
    /* FillRexxMsg(rm, count=2, mask=2): slot0=string "hello", slot1=int 1234 */
    lea     s_hello, %a0
    move.l  %a0, 40(%a3)            /* rm_Args[0] = "hello" */
    move.l  #1234, 44(%a3)          /* rm_Args[1] = 1234 */
    movea.l %a3, %a0
    move.l  #2, %d0
    move.l  #2, %d1
    jsr     -162(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x09
1:
    /* Check slot 0 length == 5 and first byte 'h' */
    movea.l 40(%a3), %a0
    jsr     -138(%a6)
    cmp.l   #5, %d0
    beq.s   1f
    FAIL    0x0A
1:  movea.l 40(%a3), %a0
    cmpi.b  #'h', (%a0)
    beq.s   1f
    FAIL    0x0B
1:
    /* Check slot 1 == "1234" */
    movea.l 44(%a3), %a0
    jsr     -138(%a6)
    cmp.l   #4, %d0
    beq.s   1f
    FAIL    0x0C
1:  movea.l 44(%a3), %a0
    cmpi.b  #'1', 0(%a0)
    bne.s   .Lf0d
    cmpi.b  #'2', 1(%a0)
    bne.s   .Lf0d
    cmpi.b  #'3', 2(%a0)
    bne.s   .Lf0d
    cmpi.b  #'4', 3(%a0)
    beq.s   1f
.Lf0d:
    FAIL    0x0D
1:
    /* ClearRexxMsg(rm, 2) -> both slots NULL */
    movea.l %a3, %a0
    move.l  #2, %d0
    jsr     -156(%a6)
    tst.l   40(%a3)
    bne.s   .Lf0e
    tst.l   44(%a3)
    beq.s   1f
.Lf0e:
    FAIL    0x0E
1:
    /* LockRexxBase(0) >= 1, UnlockRexxBase(0) */
    move.l  #0, %d0
    jsr     -450(%a6)
    tst.l   %d0
    bne.s   1f
    FAIL    0x0F
1:  move.l  #0, %d0
    jsr     -456(%a6)

    /* Live IPC: PutMsg(FindPort("REXX"), rm) running "RETURN 6*7" with RXCOMM | RXFF_RESULT */
    lea     s_cmd, %a0
    move.l  #10, %d0
    jsr     -126(%a6)               /* CreateArgstring("RETURN 6*7", 10) */
    tst.l   %d0
    bne.s   1f
    FAIL    0x10
1:  move.l  %d0, 40(%a3)            /* rm_Args[0] */
    move.l  #0x01020000, 28(%a3)    /* rm_Action = RXCOMM | RXFF_RESULT */
    clr.l   32(%a3)                 /* rm_Result1 */
    clr.l   36(%a3)                 /* rm_Result2 */

    movea.l %a5, %a6
    lea     s_rexx_port, %a1
    jsr     -390(%a6)               /* FindPort("REXX") */
    tst.l   %d0
    bne.s   1f
    FAIL    0x11
1:  movea.l %d0, %a0
    movea.l %a3, %a1
    jsr     -366(%a6)               /* PutMsg(port, rm) */

    movea.l %a2, %a0
    jsr     -372(%a6)               /* GetMsg(reply_mp) */
    tst.l   %d0
    bne.s   1f
    FAIL    0x12
1:
    /* Verify rm_Result1 == 0 and rm_Result2 == "42" */
    tst.l   32(%a3)
    beq.s   1f
    FAIL    0x13
1:  move.l  36(%a3), %d0
    bne.s   1f
    FAIL    0x14
1:  movea.l %d0, %a0
    cmpi.b  #'4', 0(%a0)
    bne.s   .Lf15
    cmpi.b  #'2', 1(%a0)
    bne.s   .Lf15
    tst.b   2(%a0)
    beq.s   1f
.Lf15:
    FAIL    0x15
1:
    /* Cleanup */
    movea.l %a4, %a6
    movea.l 36(%a3), %a0
    jsr     -132(%a6)               /* DeleteArgstring(rm_Result2) */
    movea.l %a3, %a0
    move.l  #1, %d0
    jsr     -156(%a6)               /* ClearRexxMsg(rm, 1) */
    movea.l %a3, %a0
    jsr     -150(%a6)               /* DeleteRexxMsg(rm) */

    movea.l %a5, %a6
    movea.l %a2, %a0
    jsr     -672(%a6)               /* DeleteMsgPort(reply_mp) */
    movea.l %a4, %a1
    jsr     -414(%a6)               /* CloseLibrary(RexxSysBase) */

    /* Print "[REXX-LVO] PASS\n" */
    movea.l 0(%sp), %a6
    jsr     -60(%a6)                /* Output() */
    move.l  %d0, %d1
    lea     s_pass, %a0
    move.l  %a0, %d2
    move.l  #16, %d3
    jsr     -48(%a6)                /* Write() */

    movea.l %a5, %a6
    movea.l 0(%sp), %a1
    jsr     -414(%a6)               /* CloseLibrary(DOSBase) */
    moveq   #0, %d0
    bra     .Ldone

.Lfail:
    movea.l 0(%sp), %a6
    tst.l   0(%sp)
    beq.s   .Lret_fail
    lea     s_fail, %a0
    /* Patch hex step ID into s_fail+16..17 */
    move.l  %d7, %d0
    lsr.l   #4, %d0
    and.l   #15, %d0
    cmp.l   #10, %d0
    blt.s   2f
    add.l   #7, %d0
2:  add.l   #'0', %d0
    move.b  %d0, 16(%a0)
    move.l  %d7, %d0
    and.l   #15, %d0
    cmp.l   #10, %d0
    blt.s   3f
    add.l   #7, %d0
3:  add.l   #'0', %d0
    move.b  %d0, 17(%a0)
    jsr     -60(%a6)
    move.l  %d0, %d1
    lea     s_fail, %a0
    move.l  %a0, %d2
    move.l  #19, %d3
    jsr     -48(%a6)
.Lret_fail:
    moveq   #20, %d0

.Ldone:
    lea     256(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

s_dos_lib:   .asciz "dos.library"
s_rexx_lib:  .asciz "rexxsyslib.library"
s_rexx_port: .asciz "REXX"
s_ext:       .asciz "rexx"
s_hello:     .asciz "hello"
s_cmd:       .asciz "RETURN 6*7"
s_pass:      .ascii "[REXX-LVO] PASS\n"
s_fail:      .ascii "[REXX-LVO] FAIL XX\n"
"""

def wbe32(v):
    return struct.pack(">I", v & 0xFFFFFFFF)

def extract_text_and_relocs(elf_path):
    with open(elf_path, "rb") as f:
        data = f.read()
    e_shoff = struct.unpack_from(">I", data, 32)[0]
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from(">HHH", data, 46)
    shdrs = [struct.unpack_from(">10I", data, e_shoff + i * e_shentsize) for i in range(e_shnum)]
    shstr_off = shdrs[e_shstrndx][4]
    def shname(idx):
        return data[shstr_off + idx:data.index(b"\x00", shstr_off + idx)].decode("ascii", "ignore")

    text_data = None
    rela_secs = []
    for sh in shdrs:
        nm = shname(sh[0])
        if nm == ".text":
            text_data = bytearray(data[sh[4]:sh[4] + sh[5]])
        elif sh[1] == 4 and nm == ".rela.text":
            rela_secs.append(sh)
    assert text_data is not None
    relocs = []
    for sh in rela_secs:
        off, sz, ent = sh[4], sh[5], sh[9]
        for pos in range(off, off + sz, ent):
            r_offset, r_info, r_addend = struct.unpack_from(">IIi", data, pos)
            r_type = r_info & 0xFF
            if r_type == 1:
                struct.pack_into(">I", text_data, r_offset, r_addend & 0xFFFFFFFF)
                relocs.append(r_offset)
            else:
                raise RuntimeError(f"Unsupported reloc {r_type} at {r_offset:#x}")
    return text_data, relocs

def main():
    out = sys.argv[1]
    with tempfile.TemporaryDirectory() as td:
        s_path = os.path.join(td, "rexx_lvo_test.S")
        o_path = os.path.join(td, "rexx_lvo_test.o")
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
