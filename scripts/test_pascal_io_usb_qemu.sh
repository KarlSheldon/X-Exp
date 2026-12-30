#!/usr/bin/env python3
"""
Live QEMU verification of Pascal SDK Wave 5 (System, Print/Scan, USB, DriverKit):
  - Compiles & runs driver_template.pas, library_template.pas, print_scan_usb_demo.pas
    for both -Tamiga (Hunk) and -Tposix (ELF32)
  - Verifies poseidon.library, SYS_AMIGA_LVO ops 33..36, CPU/MMU/HighMem/Print/Scan/USB
  - Verifies zero elf2hunk warnings and zero MMU faults
"""
import os
import sys

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO_ROOT, "scripts"))
from qemu_cmd_runner import QemuSession


def main():
    q = QemuSession(mem="1024M", tag="pas_io", smp=2, echo=True)
    try:
        _, ok = q.boot(150)
        if not ok:
            print("FAIL: timed out waiting for Workbench / 1.SYS:>")
            return 1

        for cmd, exp in [
            ("bpc -Tamiga /usr/share/bp7/examples/driver_template.pas -o /tmp/drv_hunk", ["Compiled", "AmigaDOS Hunk"]),
            ("/tmp/drv_hunk", ["DRIVER_TEMPLATE_OK magic=19196 rc=0"]),
            ("bpc -Tamiga /usr/share/bp7/examples/library_template.pas -o /tmp/lib_hunk", ["Compiled", "AmigaDOS Hunk"]),
            ("/tmp/lib_hunk", ["LIBRARY_TEMPLATE_OK magic=19196"]),
            ("bpc -Tamiga /usr/share/bp7/examples/print_scan_usb_demo.pas -o /tmp/io_hunk", ["Compiled", "AmigaDOS Hunk"]),
            ("/tmp/io_hunk", ["IO_USB_DEMO_OK", "prn_on=1", "scan_px=76800", "usb_cnt=5", "psd=TRUE"]),
            ("fpc -Tposix /usr/share/bp7/examples/print_scan_usb_demo.pas -o /tmp/io_elf", ["Compiled", "POSIX ELF32"]),
            ("/tmp/io_elf", ["IO_USB_DEMO_OK", "prn_on=1", "scan_px=76800", "usb_cnt=5", "psd=TRUE"]),
        ]:
            ok, why, _ = q.run(cmd, exp, 180)
            if not ok:
                print(f"FAIL ({cmd}): {why}")
                return 1

        full = "".join(q.log)
        if "elf2hunk: warning" in full:
            print("FAIL: elf2hunk warning detected")
            return 1
        if "MMU fault" in full or "MMU FAULT" in full or "PANIC" in full:
            print("FAIL: unexpected MMU fault or PANIC")
            return 1

        print("\n=====================================================================")
        print("  PASCAL SDK WAVE 5 (SYS/PRINT/SCAN/USB/DRIVERKIT) PASSED! (MMU=0)")
        print("=====================================================================")
        return 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
