#!/usr/bin/env python3
"""
Live QEMU verification of Pascal SDK Wave 4 (Network, SANA-II, Internet & ARexx):
  - Compiles & runs net_sana2_demo.pas (-Tamiga & -Tposix)
  - Compiles & runs arexx_host_demo.pas (-Tamiga & -Tposix)
  - Verifies zero elf2hunk warnings and zero MMU faults
"""
import os
import sys

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO_ROOT, "scripts"))
from qemu_cmd_runner import QemuSession


def main():
    q = QemuSession(mem="1024M", tag="pas_net", smp=2, echo=True)
    try:
        _, ok = q.boot(150)
        if not ok:
            print("FAIL: timed out waiting for Workbench / 1.SYS:>")
            return 1

        for cmd, exp in [
            ("bpc -Tamiga /usr/share/bp7/examples/net_sana2_demo.pas -o /tmp/net_hunk", ["Compiled", "AmigaDOS Hunk"]),
            ("/tmp/net_hunk", ["NET_SANA2_OK ip=10.0.2.15 loop=24 mtu=1500 mac=52:54:00:12:34:56", "host=www.aminet.net port=443", "dns=2130706433"]),
            ("fpc -Tposix /usr/share/bp7/examples/net_sana2_demo.pas -o /tmp/net_elf", ["Compiled", "POSIX ELF32"]),
            ("/tmp/net_elf", ["NET_SANA2_OK ip=10.0.2.15 loop=24 mtu=1500 mac=52:54:00:12:34:56", "host=www.aminet.net port=443", "dns=2130706433"]),
            ("bpc -Tamiga /usr/share/bp7/examples/arexx_host_demo.pas -o /tmp/rx_hunk", ["Compiled", "AmigaDOS Hunk"]),
            ("/tmp/rx_hunk", ["AREXX_HOST_OK lib=TRUE port=PASCALHOST.1 rc=0 eval=42"]),
            ("fpc -Tposix /usr/share/bp7/examples/arexx_host_demo.pas -o /tmp/rx_elf", ["Compiled", "POSIX ELF32"]),
            ("/tmp/rx_elf", ["AREXX_HOST_OK lib=TRUE port=PASCALHOST", "rc=0 eval=42"]),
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
        print("  PASCAL SDK WAVE 4 (NET/SANA2/INTERNET/AREXX) PASSED! (MMU=0)")
        print("=====================================================================")
        return 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
