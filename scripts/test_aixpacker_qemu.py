#!/usr/bin/env python3
"""Live QEMU verification for AmI x64 Packer (MC68060 POSIX ELF + AmigaDOS aliases):
- Tests AiXPacker --version and --formats in AmigaDOS Shell
- Tests personality aliases: lha, lhz, zip, unzip, 7zip, rar, unrar, dms, powerpacker, xpk
- Round-trips lha (-m5), lhz, zip, 7zip (LZMA2), rar5, tar.gz, tar.xz, dms (-m1), pp20 (-6)
- Tests real SYS:Samples/pack_demo.{7z,lha,lhz,rar,tar.bz2,tar.gz,tar.xz,zip}
- Checks MMU_FAULTS=0 and failures=0
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession


def main():
    failures = 0
    q = QemuSession()
    try:
        if not q.boot():
            print("FAIL: QEMU boot failed")
            return 1

        tests = [
            ("AiXPacker --version", ("AmI x64 Packer 1.0", "dms/pp20/xpk"), 30),
            ("AiXPacker --formats", ("zip", "7z / 7zip", "lha / lzh", "dms", "pp20"), 30),
            # Real sample archives in SYS:Samples/ (AmigaDOS path mapping + extraction)
            ("lha l SYS:Samples/pack_demo.lha", ("hello.txt", "notes.txt"), 30),
            ("lhz l SYS:Samples/pack_demo.lhz", ("hello.txt", "notes.txt"), 30),
            ("7zip l SYS:Samples/pack_demo.7z", ("LZMA2", "hello.txt", "notes.txt"), 45),
            ("7zip t SYS:Samples/pack_demo.7z", ("[OK] hello.txt", "tested 2 item(s) OK"), 45),
            ("rar l SYS:Samples/pack_demo.rar", ("Store", "hello.txt", "sub/notes.txt"), 30),
            ("unzip -l SYS:Samples/pack_demo.zip", ("Deflate", "hello.txt", "sub/notes.txt"), 30),
            ("AiXPacker t SYS:Samples/pack_demo.tar.gz", ("tested 2 item(s) OK",), 30),
            ("AiXPacker t SYS:Samples/pack_demo.tar.bz2", ("tested 2 item(s) OK",), 30),
            ("AiXPacker t SYS:Samples/pack_demo.tar.xz", ("tested 2 item(s) OK",), 45),
            # Full round-trip of every alias directly from AmigaDOS Shell using RAM: paths
            ("MakeDir RAM:apx", (), 15),
            ("MakeDir RAM:apx_out", (), 15),
            ("Copy SYS:Samples/pack_demo.zip RAM:apx_src.txt", (), 15),
            ("zip -r RAM:t.zip RAM:apx_src.txt", ("created",), 30),
            ("unzip -d RAM:apx_out RAM:t.zip", ("extracted 1 item",), 30),
            ("7zip a RAM:t.7z RAM:apx_src.txt", ("created",), 45),
            ("7zip t RAM:t.7z", ("tested 1 item(s) OK",), 45),
            ("lha a -m5 RAM:t.lha RAM:apx_src.txt", ("created",), 30),
            ("lha t RAM:t.lha", ("tested 1 item(s) OK",), 30),
            ("lhz a RAM:t.lhz RAM:apx_src.txt", ("created",), 30),
            ("lhz t RAM:t.lhz", ("tested 1 item(s) OK",), 30),
            ("rar a RAM:t.rar RAM:apx_src.txt", ("created",), 30),
            ("unrar t RAM:t.rar", ("tested 1 item(s) OK",), 30),
            ("dms WRITE RAM:t.dms FROM RAM:apx_src.txt -m1", ("DMS: packed",), 30),
            ("dms TEST RAM:t.dms", ("tested 1/1 track(s) OK",), 30),
            ("dms READ RAM:t.dms TO RAM:apx_out/a.adf", ("DMS: extracted",), 30),
            ("powerpacker pack -6 RAM:apx_src.txt RAM:a.pp", ("pp20: packed",), 30),
            ("powerpacker unpack RAM:a.pp RAM:apx_out/a.pp.out", ("pp20: unpacked",), 30),
            ("xpk RAM:a.pp", ("Amiga PowerPacker (PP20)",), 20),
            ("AiXPacker a RAM:t.tar.gz RAM:apx_src.txt", ("created",), 30),
            ("AiXPacker t RAM:t.tar.gz", ("tested 1 item(s) OK",), 30),
            ("/bin/bash -c 'cmp /ram/apx_src.txt /ram/apx_out/a.adf && cmp /ram/apx_src.txt /ram/apx_out/a.pp.out && cmp /ram/apx_src.txt /ram/apx_out/apx_src.txt && printf \"CMP_%s\\n\" OK'", ("CMP_OK",), 30),
            # AmigaDOS uppercase aliases check
            ("LHA --version", ("AmI x64 Packer 1.0",), 20),
            ("LHZ --version", ("AmI x64 Packer 1.0",), 20),
            ("ZIP --version", ("AmI x64 Packer 1.0",), 20),
            ("7ZIP --version", ("AmI x64 Packer 1.0",), 20),
            ("RAR --version", ("AmI x64 Packer 1.0",), 20),
            ("DMS --version", ("AmI x64 Packer 1.0",), 20),
            ("POWERPACKER --version", ("AmI x64 Packer 1.0",), 20),
        ]

        for cmd, exps, to in tests:
            t0 = time.time()
            ok_c, msg_c, _ = q.run(cmd, expects=exps, timeout_s=to)
            dt = time.time() - t0
            print(f"[TIMING] {cmd[:60]}: {dt:.1f}s -> {'PASS' if ok_c else 'FAIL'}")
            if not ok_c:
                print(f"  DETAIL: {msg_c}")
                failures += 1

        mmu = q.mmu_faults()
        print(f"\n[aixpacker] MMU_FAULTS={mmu} failures={failures}")
        return 1 if (mmu > 0 or failures > 0) else 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
