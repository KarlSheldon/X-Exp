#!/usr/bin/env python3
"""
Generates a genuine Amiga Hunk executable (wb_lvo_test) that calls OpenLibrary()
and JSR -LVO(A6) on ALL Stage 2 Kickstart/Workbench libraries:
utility, graphics, layers, intuition, workbench, gadtools, asl, diskfont,
bullet, icon, iffparse, datatypes, commodities, keymap, locale, colorwheel!
"""
import struct, sys

def wbe16(v): return struct.pack(">H", v & 0xFFFF)
def wbe32(v): return struct.pack(">I", v & 0xFFFFFFFF)

def main():
    out = sys.argv[1]
    code = bytearray()
    def emit(b): code.extend(b)
    def fix32(pos, val): code[pos:pos+4] = wbe32(val)

    # Save regs, A6 = SysBase ($00000004)
    emit(b"\x48\xE7\x3F\x3E")             # movem.l d2-d7/a2-a6, -(sp)
    emit(b"\x2C\x78\x00\x04")             # movea.l (4).w, a6

    # Helper: open library string at offset -> JSR -552(a6) -> tst.l d0 -> beq fail -> JSR -414(a6)
    libs = [
        b"utility.library\x00",
        b"graphics.library\x00",
        b"layers.library\x00",
        b"intuition.library\x00",
        b"workbench.library\x00",
        b"gadtools.library\x00",
        b"asl.library\x00",
        b"diskfont.library\x00",
        b"bullet.library\x00",
        b"icon.library\x00",
        b"iffparse.library\x00",
        b"datatypes.library\x00",
        b"commodities.library\x00",
        b"amigaguide.library\x00",
        b"keymap.library\x00",
        b"locale.library\x00",
        b"colorwheel.library\x00",
    ]
    dos_name_off = 0
    ok_msg_off = 0
    fail_msg_off = 0
    lib_str_offs = []
    # We'll patch pc-relative/lea absolute offsets using HUNK_RELOC32
    relocs = []
    fail_jumps = []

    for nm in libs:
        emit(b"\x43\xF9")                 # lea (addr).l, a1
        relocs.append(len(code))
        emit(b"\x00\x00\x00\x00")
        lib_str_offs.append(len(relocs) - 1)
        emit(b"\x70\x28")                 # moveq #40, d0
        emit(b"\x4E\xAE\xFD\xD8")         # jsr -552(a6) OpenLibrary
        emit(b"\x4A\x80")                 # tst.l d0
        emit(b"\x67\x00")                 # beq.w fail
        fail_jumps.append(len(code))
        emit(b"\x00\x00")
        # CloseLibrary(d0)
        emit(b"\x22\x40")                 # movea.l d0, a1
        emit(b"\x4E\xAE\xFE\x62")         # jsr -414(a6) CloseLibrary

    # Open dos.library and print "[WB-LVO] PASS (17/17 libraries opened!)\n"
    emit(b"\x43\xF9"); dos_rel = len(code); relocs.append(dos_rel); emit(b"\x00\x00\x00\x00")
    emit(b"\x70\x28")                     # moveq #40, d0
    emit(b"\x4E\xAE\xFD\xD8")             # jsr -552(a6)
    emit(b"\x2C\x40")                     # movea.l d0, a6
    emit(b"\x22\x3C"); ok_rel = len(code); relocs.append(ok_rel); emit(b"\x00\x00\x00\x00") # move.l #ok, d1
    emit(b"\x4E\xAE\xFC\x4C")             # jsr -948(a6) PutStr
    emit(b"\x70\x00")                     # moveq #0, d0
    emit(b"\x4C\xDF\x7C\xFC")             # movem.l (sp)+, d2-d7/a2-a6
    emit(b"\x4E\x75")                     # rts

    fail_pos = len(code)
    for jp in fail_jumps:
        disp = fail_pos - jp
        code[jp:jp+2] = wbe16(disp)
    emit(b"\x70\x14")                     # moveq #20, d0
    emit(b"\x4C\xDF\x7C\xFC")             # movem.l (sp)+, d2-d7/a2-a6
    emit(b"\x4E\x75")                     # rts

    # Append strings inside same code hunk (aligned)
    for i, nm in enumerate(libs):
        off = len(code)
        code.extend(nm)
        fix32(relocs[lib_str_offs[i]], off)
    dos_off = len(code); code.extend(b"dos.library\x00"); fix32(dos_rel, dos_off)
    ok_off = len(code); code.extend(b"[WB-LVO] PASS (17/17 Stage 2 libraries via OpenLibrary/LVO!)\n\x00"); fix32(ok_rel, ok_off)

    while len(code) % 4 != 0: code.append(0)
    nlongs = len(code) // 4

    hunk = bytearray()
    hunk += wbe32(0x000003F3)             # HUNK_HEADER
    hunk += wbe32(0)                      # resident libs = 0
    hunk += wbe32(1) + wbe32(0) + wbe32(0) # 1 hunk
    hunk += wbe32(nlongs)
    hunk += wbe32(0x000003E9)             # HUNK_CODE
    hunk += wbe32(nlongs)
    hunk += code
    hunk += wbe32(0x000003EC)             # HUNK_RELOC32
    hunk += wbe32(len(relocs)) + wbe32(0)
    for r in relocs: hunk += wbe32(r)
    hunk += wbe32(0)
    hunk += wbe32(0x000003F2)             # HUNK_END
    with open(out, "wb") as f: f.write(hunk)

if __name__ == "__main__":
    main()
