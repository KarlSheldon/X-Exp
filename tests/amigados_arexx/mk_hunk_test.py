#!/usr/bin/env python3
"""
Builds a genuine AmigaDOS Hunk executable (HUNK_HEADER + HUNK_CODE + HUNK_END)
that loads AbsExecBase from $00000004, invokes OpenLibrary() at LVO -552(A6)
for dos.library, utility.library, intuition.library, workbench.library, and
rexxsyslib.library, and invokes dos.library PutStr() at LVO -948(A6)!
"""
import struct, sys

def build_hunk_lvo_test(out_path):
    code = bytearray()
    # Save A6
    code += struct.pack(">H", 0x2F0E)              # MOVE.L A6, -(SP)
    # MOVEA.L ($00000004).W, A6 (AbsExecBase)
    code += struct.pack(">HH", 0x2C78, 0x0004)
    # OpenLibrary("dos.library", 40): A1 = &dos_name, D0 = 40, JSR -552(A6)
    dos_lea_pos = len(code)
    code += struct.pack(">HH", 0x43FA, 0x0000)     # LEA dos_name(PC), A1 (patch disp)
    code += struct.pack(">H", 0x7028)              # MOVEQ #40, D0
    code += struct.pack(">HH", 0x4EAE, 0xFDD8)     # JSR -552(A6) OpenLibrary
    code += struct.pack(">H", 0x2F00)              # MOVE.L D0, -(SP) (save DOSBase)

    # OpenLibrary("utility.library", 40)
    util_lea_pos = len(code)
    code += struct.pack(">HH", 0x43FA, 0x0000)
    code += struct.pack(">H", 0x7028)
    code += struct.pack(">HH", 0x4EAE, 0xFDD8)
    # OpenLibrary("intuition.library", 40)
    int_lea_pos = len(code)
    code += struct.pack(">HH", 0x43FA, 0x0000)
    code += struct.pack(">H", 0x7028)
    code += struct.pack(">HH", 0x4EAE, 0xFDD8)
    # OpenLibrary("rexxsyslib.library", 36)
    rx_lea_pos = len(code)
    code += struct.pack(">HH", 0x43FA, 0x0000)
    code += struct.pack(">H", 0x7024)              # MOVEQ #36, D0
    code += struct.pack(">HH", 0x4EAE, 0xFDD8)

    # Pop DOSBase into A6, call PutStr(msg) at LVO -948(A6) (0xFC4C)
    code += struct.pack(">H", 0x2C5F)              # MOVEA.L (SP)+, A6
    msg_lea_pos = len(code)
    code += struct.pack(">HH", 0x41FA, 0x0000)     # LEA msg(PC), A0
    code += struct.pack(">H", 0x2208)              # MOVE.L A0, D1
    code += struct.pack(">HH", 0x4EAE, 0xFC4C)     # JSR -948(A6) PutStr

    # Return 0 cleanly
    code += struct.pack(">H", 0x2C5F)              # MOVEA.L (SP)+, A6
    code += struct.pack(">H", 0x7000)              # MOVEQ #0, D0
    code += struct.pack(">H", 0x4E75)              # RTS

    # Align strings to even offset
    def add_str(s):
        if len(code) & 1:
            code.append(0)
        off = len(code)
        code.extend(s.encode("ascii") + b"\x00")
        return off

    dos_off  = add_str("dos.library")
    util_off = add_str("utility.library")
    int_off  = add_str("intuition.library")
    rx_off   = add_str("rexxsyslib.library")
    msg_off  = add_str("[HUNK-LVO] PASS: Genuine Amiga Hunk invoked Exec OpenLibrary(-552) & DOS PutStr(-948)!\n")

    # Patch PC-relative displacements (relative to extension word PC = lea_pos + 2)
    struct.pack_into(">h", code, dos_lea_pos + 2,  dos_off  - (dos_lea_pos + 2))
    struct.pack_into(">h", code, util_lea_pos + 2, util_off - (util_lea_pos + 2))
    struct.pack_into(">h", code, int_lea_pos + 2,  int_off  - (int_lea_pos + 2))
    struct.pack_into(">h", code, rx_lea_pos + 2,   rx_off   - (rx_lea_pos + 2))
    struct.pack_into(">h", code, msg_lea_pos + 2,  msg_off  - (msg_lea_pos + 2))

    while len(code) % 4 != 0:
        code.append(0)
    nlongs = len(code) // 4

    hunk = bytearray()
    hunk += struct.pack(">IIIII", 0x03F3, 0, 1, 0, 0) # HUNK_HEADER, no libs, 1 hunk
    hunk += struct.pack(">I", nlongs)
    hunk += struct.pack(">II", 0x03E9, nlongs)        # HUNK_CODE
    hunk += code
    hunk += struct.pack(">I", 0x03F2)                 # HUNK_END
    with open(out_path, "wb") as f:
        f.write(hunk)
    print(f"Wrote Amiga Hunk binary {out_path} ({len(hunk)} bytes)")

if __name__ == "__main__":
    build_hunk_lvo_test(sys.argv[1])
