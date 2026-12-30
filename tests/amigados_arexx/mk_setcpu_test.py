#!/usr/bin/env python3
"""
Generates a genuine Amiga Hunk executable (setcpu_test) verifying:
  - MOVE SR, D0 succeeds (under SetCPU 68000 MOVESR)
  - 24-bit masked address access *(uint32_t *)0xAA000004 == *(uint32_t *)0x00000004
    (under SetCPU ... ADDR24)
  - OpenLibrary("680x0.library", 0): CPUType(-30), FPUType(-36), MMUType(-42)
  - OpenLibrary("68060.library", 0): FPUControl(-222)
  - OpenLibrary("mmu.library", 0): GetPageSize(-48) == 4096, DefaultContext(-150)

Remember: %fp IS %a6 on m68k, so NEVER use link.w %fp; use lea -N(%sp), %sp!
"""
import os, struct, subprocess, sys, tempfile

ASM_SRC = r"""
    .text
    .even
    .globl _start
_start:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    lea     -64(%sp), %sp
    movea.l (4).w, %a5              /* %a5 = SysBase */

    .macro FAIL step
    move.l  #\step, %d7
    bra     .Lfail
    .endm

    /* OpenLibrary("dos.library", 36) -> 0(%sp) */
    movea.l %a5, %a6
    lea     s_dos_lib, %a1
    move.l  #36, %d0
    jsr     -552(%a6)
    move.l  %d0, 0(%sp)
    bne.s   1f
    FAIL    0x01
1:
    /* Test 1: MOVE SR, D0 must succeed without priv violation */
    moveq   #0, %d0
    move.w  %sr, %d0
    /* Keep D0 touched so it's live; we don't care about S-bit vs CCR-only */

    /* Test 2: 24-bit tagged pointer read *(uint32_t *)0xAA000004 == SysBase */
    movea.l #0xAA000004, %a0
    move.l  (%a0), %d0
    cmp.l   %a5, %d0
    beq.s   1f
    FAIL    0x02
1:
    /* Test 3: OpenLibrary("680x0.library", 0) -> CPUType/FPUType/MMUType */
    movea.l %a5, %a6
    lea     s_680x0_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    movea.l %d0, %a4
    tst.l   %d0
    bne.s   1f
    FAIL    0x03
1:
    movea.l %a4, %a6
    jsr     -30(%a6)                /* MC680x0_CPUType() -> expect 0 (68000 profile) or <=6 */
    cmp.l   #6, %d0
    bls.s   1f
    FAIL    0x04
1:
    jsr     -36(%a6)                /* MC680x0_FPUType() */
    cmp.l   #6, %d0
    bls.s   1f
    FAIL    0x05
1:
    jsr     -42(%a6)                /* MC680x0_MMUType() */
    cmp.l   #6, %d0
    bls.s   1f
    FAIL    0x06
1:
    movea.l %a5, %a6
    movea.l %a4, %a1
    jsr     -414(%a6)               /* CloseLibrary(680x0.library) */

    /* Test 4: OpenLibrary("68060.library", 0) -> FPUControl(-222) */
    movea.l %a5, %a6
    lea     s_68060_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    movea.l %d0, %a4
    tst.l   %d0
    bne.s   1f
    FAIL    0x07
1:
    movea.l %a4, %a6
    moveq   #0, %d0
    moveq   #0, %d1
    jsr     -222(%a6)               /* MC68060_FPUControl(0, 0) */
    movea.l %a5, %a6
    movea.l %a4, %a1
    jsr     -414(%a6)               /* CloseLibrary(68060.library) */

    /* Test 5: OpenLibrary("mmu.library", 0) -> GetPageSize(-48) == 4096 */
    movea.l %a5, %a6
    lea     s_mmu_lib, %a1
    moveq   #0, %d0
    jsr     -552(%a6)
    movea.l %d0, %a4
    tst.l   %d0
    bne.s   1f
    FAIL    0x08
1:
    movea.l %a4, %a6
    jsr     -150(%a6)               /* MMU_DefaultContext() -> %d0 */
    movea.l %d0, %a0
    tst.l   %d0
    bne.s   1f
    FAIL    0x09
1:
    jsr     -48(%a6)                /* MMU_GetPageSize(ctx) -> 4096 */
    cmp.l   #4096, %d0
    beq.s   1f
    FAIL    0x0A
1:
    movea.l %a5, %a6
    movea.l %a4, %a1
    jsr     -414(%a6)               /* CloseLibrary(mmu.library) */

    /* Print "[SETCPU-TEST] PASS\n" */
    movea.l 0(%sp), %a6
    jsr     -60(%a6)                /* Output() */
    move.l  %d0, %d1
    lea     s_pass, %a0
    move.l  %a0, %d2
    move.l  #19, %d3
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
    move.l  %d7, %d0
    lsr.l   #4, %d0
    and.l   #15, %d0
    cmp.l   #10, %d0
    blt.s   2f
    add.l   #7, %d0
2:  add.l   #'0', %d0
    move.b  %d0, 19(%a0)
    move.l  %d7, %d0
    and.l   #15, %d0
    cmp.l   #10, %d0
    blt.s   3f
    add.l   #7, %d0
3:  add.l   #'0', %d0
    move.b  %d0, 20(%a0)
    jsr     -60(%a6)
    move.l  %d0, %d1
    lea     s_fail, %a0
    move.l  %a0, %d2
    move.l  #22, %d3
    jsr     -48(%a6)
.Lret_fail:
    moveq   #20, %d0

.Ldone:
    lea     64(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

s_dos_lib:   .asciz "dos.library"
s_680x0_lib: .asciz "680x0.library"
s_68060_lib: .asciz "68060.library"
s_mmu_lib:   .asciz "mmu.library"
s_pass:      .ascii "[SETCPU-TEST] PASS\n"
s_fail:      .ascii "[SETCPU-TEST] FAIL XX\n"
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
        s_path = os.path.join(td, "setcpu_test.S")
        o_path = os.path.join(td, "setcpu_test.o")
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
