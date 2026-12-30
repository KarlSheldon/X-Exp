#!/usr/bin/env python3
"""
Generates a genuine Amiga Hunk executable (bsdsocket_lvo_test) that opens
bsdsocket.library v4 via Exec OpenLibrary(-552), calls inet_addr(-198),
socket(-30), and CloseSocket(-120) via authentic negative LVO jumps, and
prints [BSDSOCKET-LVO] PASS!
"""
import struct, sys

def wbe16(v): return struct.pack(">H", v & 0xFFFF)
def wbe32(v): return struct.pack(">I", v & 0xFFFFFFFF)

def main():
    out = sys.argv[1]
    code = bytearray()
    relocs = []
    def emit(b): code.extend(b)
    def fix32(pos, val): code[pos:pos+4] = wbe32(val)

    emit(b"\x48\xE7\x3F\x3E")             # movem.l d2-d7/a2-a6, -(sp)
    emit(b"\x2C\x78\x00\x04")             # movea.l (4).w, a6  (SysBase)
    emit(b"\x2A\x4E")                     # movea.l a6, a5     (save SysBase)

    # OpenLibrary("bsdsocket.library", 4)
    emit(b"\x43\xF9"); bsd_rel = len(code); relocs.append(bsd_rel); emit(b"\x00\x00\x00\x00")
    emit(b"\x70\x04")                     # moveq #4, d0
    emit(b"\x4E\xAE\xFD\xD8")             # jsr -552(a6)
    emit(b"\x4A\x80")                     # tst.l d0
    emit(b"\x67\x00"); f1 = len(code); emit(b"\x00\x00")
    emit(b"\x2C\x40")                     # movea.l d0, a6 (SocketBase)

    # inet_addr("10.0.2.2") -> canonical LVO -180 (0xFF4C)
    emit(b"\x41\xF9"); ip_rel = len(code); relocs.append(ip_rel); emit(b"\x00\x00\x00\x00")
    emit(b"\x4E\xAE\xFF\x4C")             # jsr -180(a6)
    emit(b"\x0C\x80\x0A\x00\x02\x02")     # cmpi.l #0x0A000202, d0
    emit(b"\x66\x00"); f2 = len(code); emit(b"\x00\x00")

    # Inet_NtoA(0x0A000202) -> canonical LVO -174 (0xFF52)
    emit(b"\x20\x3C\x0A\x00\x02\x02")     # move.l #0x0A000202, d0
    emit(b"\x4E\xAE\xFF\x52")             # jsr -174(a6)
    emit(b"\x4A\x80")                     # tst.l d0
    emit(b"\x67\x00"); f4 = len(code); emit(b"\x00\x00")

    # socket(AF_INET=2, SOCK_STREAM=1, 0) -> LVO -30 (0xFFE2)
    emit(b"\x70\x02\x72\x01\x74\x00")     # moveq #2,d0; moveq #1,d1; moveq #0,d2
    emit(b"\x4E\xAE\xFF\xE2")             # jsr -30(a6)
    emit(b"\x4A\x80")                     # tst.l d0
    emit(b"\x6B\x00"); f3 = len(code); emit(b"\x00\x00") # bmi fail

    # CloseSocket(d0) -> LVO -120 (0xFF88)
    emit(b"\x4E\xAE\xFF\x88")             # jsr -120(a6)

    # CloseLibrary(SocketBase)
    emit(b"\x22\x4E")                     # movea.l a6, a1
    emit(b"\x2C\x4D")                     # movea.l a5, a6
    emit(b"\x4E\xAE\xFE\x62")             # jsr -414(a6)

    # Open dos.library and print pass message
    emit(b"\x43\xF9"); dos_rel = len(code); relocs.append(dos_rel); emit(b"\x00\x00\x00\x00")
    emit(b"\x70\x28")                     # moveq #40, d0
    emit(b"\x4E\xAE\xFD\xD8")             # jsr -552(a6)
    emit(b"\x2C\x40")                     # movea.l d0, a6
    emit(b"\x22\x3C"); ok_rel = len(code); relocs.append(ok_rel); emit(b"\x00\x00\x00\x00")
    emit(b"\x4E\xAE\xFC\x4C")             # jsr -948(a6) PutStr
    emit(b"\x70\x00")                     # moveq #0, d0
    emit(b"\x4C\xDF\x7C\xFC")             # movem.l (sp)+, d2-d7/a2-a6
    emit(b"\x4E\x75")                     # rts

    fail_pos = len(code)
    for fp in (f1, f2, f3, f4):
        code[fp:fp+2] = wbe16(fail_pos - fp)
    emit(b"\x70\x14")                     # moveq #20, d0
    emit(b"\x4C\xDF\x7C\xFC")
    emit(b"\x4E\x75")

    bsd_off = len(code); code.extend(b"bsdsocket.library\x00"); fix32(bsd_rel, bsd_off)
    ip_off  = len(code); code.extend(b"10.0.2.2\x00"); fix32(ip_rel, ip_off)
    dos_off = len(code); code.extend(b"dos.library\x00"); fix32(dos_rel, dos_off)
    ok_off  = len(code); code.extend(b"[BSDSOCKET-LVO] PASS (inet_addr/socket/CloseSocket via LVO!)\n\x00"); fix32(ok_rel, ok_off)
    while len(code) % 4 != 0: code.append(0)
    nlongs = len(code) // 4

    hunk = bytearray()
    hunk += wbe32(0x000003F3) + wbe32(0) + wbe32(1) + wbe32(0) + wbe32(0) + wbe32(nlongs)
    hunk += wbe32(0x000003E9) + wbe32(nlongs) + code
    hunk += wbe32(0x000003EC) + wbe32(len(relocs)) + wbe32(0)
    for r in relocs: hunk += wbe32(r)
    hunk += wbe32(0) + wbe32(0x000003F2)
    with open(out, "wb") as f: f.write(hunk)

if __name__ == "__main__":
    main()
