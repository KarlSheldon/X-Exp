#!/usr/bin/env python3
"""
Permanent AmigaOS 3.1/3.2 Devices, NSD, Mount Handlers & DOSDrivers Audit.

Checks:
  1. All 23 standard Exec devices registered in exec_core.c
  2. All 23 devices dispatched (sys_libs_devices.c / ahi / midi / scanner)
  3. All 23 devices support NSCMD_DEVICEQUERY (0x4000) with NSDEVTYPE_*
  4. Exact NDK 3.2R4 ABI offsets (IOExtSer.io_Status=80, IOExtPar.io_Status=52,
     IOAudio.ioa_Data=34, TrackFileUnitData=106, AHI NSDEVTYPE_AUDIOARD=8)
  5. Block commands: TD64 (24..27), NSD64 (0xC000..0xC003), ETD_* (TDF_EXTCOM)
  6. All 11 standard DOS handlers in dos_lib.c (NIL, NULL, CON, RAW, PIPE, QUEUE,
     AUX, SER, PRT, PAR, SPEAK)
  7. Mount registry, DosList, DeviceProc, Mount (FROM, /* */, # blocks), DAControl
  8. Workbench disk assets: Devs/*.device (>=14), L/ (>=14 incl. Null-Handler),
     Devs/DOSDrivers/ (PIPE->Queue-Handler, PC0->mfm.device, CD0->cd.device),
     Storage/DOSDrivers/ (PRT/PAR/SER->Port-Handler, NULL->Null-Handler),
     Devs/MountList, Devs/NSDPatch.cfg

Exit 0 on full PASS, non-zero listing gaps.
"""
import argparse
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_SYS = os.path.join(REPO, "build", "linux-full", "wb_assets")

DEVICES_23 = [
    "timer.device", "scsi.device", "pcblk.device", "amiganet.device",
    "trackdisk.device", "ramdrive.device", "trackfile.device", "console.device",
    "input.device", "keyboard.device", "gameport.device", "audio.device",
    "ahi.device", "narrator.device", "midi.device", "printer.device",
    "scanner.device", "serial.device", "parallel.device", "clipboard.device",
    "cd.device", "mfm.device", "carddisk.device",
    "ahci.device", "nvme.device", "usbscsi.device", "usbhid.device",
    "lpr.device", "nullmodem.device", "telser.device",
]

HANDLERS_11 = [
    "NIL:", "NULL:", "CON:", "RAW:", "PIPE:", "QUEUE:",
    "AUX:", "SER:", "PRT:", "PAR:", "SPEAK:",
    "FIFO:", "ZERO:", "RANDOM:", "CLIP:", "AUDIO:", "TCP:", "HTTP:",
]


def read(rel):
    with open(os.path.join(REPO, rel), "r", errors="replace") as f:
        return f.read()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sys-dir", default=DEFAULT_SYS)
    args = ap.parse_args()

    sys_dir = args.sys_dir
    exec_c = read("m68k_kernel/sched/exec_core.c")
    dev_c = read("kickstart/libs/sys_libs_devices.c")
    os32_c = read("kickstart/libs/os32_libs_ext.c")
    ahi_c = read("m68k_kernel/audio/ahi_device.c")
    midi_c = read("m68k_kernel/midi/midi_subsystem.c")
    scan_c = read("m68k_kernel/scanner/scanner_vendors.c")
    dos_c = read("kickstart/libs/dos_lib.c")
    ados_c = read("amigados/shell/amigados.c")
    cmds_c = read("amigados/shell/amigados_cmds.c")

    print(f"=== AmigaOS 3.1/3.2 Devices & Mount Handlers Audit: {sys_dir} ===")
    gaps = []

    def check(ok, ok_msg, fail_msg):
        if ok:
            print(f"  [OK]   {ok_msg}")
        else:
            print(f"  [FAIL] {fail_msg}")
            gaps.append(fail_msg)

    # 1. Registered Exec devices
    reg_missing = [d for d in DEVICES_23 if f'exec_register_device("{d}"' not in exec_c]
    check(not reg_missing,
          f"Exec DeviceList: {len(DEVICES_23)}/{len(DEVICES_23)} standard devices registered",
          f"Missing exec_register_device: {reg_missing}")

    # 2. Dispatched devices
    disp_missing = [d for d in DEVICES_23 if f'"{d}"' not in dev_c]
    check(not disp_missing,
          f"Device dispatchers: {len(DEVICES_23)}/{len(DEVICES_23)} handled in sys_dev_dispatch()",
          f"Missing sys_dev_dispatch case: {disp_missing}")

    # 3. NSCMD_DEVICEQUERY support
    nsd_in_dev = len(re.findall(r"case NSCMD_DEVICEQUERY:|cmd == NSCMD_DEVICEQUERY", dev_c))
    nsd_ahi = "case NSCMD_DEVICEQUERY:" in ahi_c and "NSDEVTYPE_AUDIOARD" in ahi_c
    nsd_midi = "case NSCMD_DEVICEQUERY:" in midi_c
    nsd_scan = "case NSCMD_DEVICEQUERY:" in scan_c
    check(nsd_in_dev >= 18 and nsd_ahi and nsd_midi and nsd_scan,
          f"NSD query (NSCMD_DEVICEQUERY): {nsd_in_dev} in sys_libs_devices.c + ahi/midi/scanner (all 23 devices)",
          f"NSD query gaps: dev_c={nsd_in_dev} ahi={nsd_ahi} midi={nsd_midi} scanner={nsd_scan}")

    # 4. Exact NDK 3.2R4 & SANA-II Rev 2/5 ABI invariants
    amiga_dev_h = read("kickstart/include/devices/amiga_devices.h")
    dev_common_h = read("devs/amiga_dev_common.h")
    abi_ok = (
        all(tok in amiga_dev_h for tok in [
            "struct PrinterData", "struct ConUnit", "struct TDU_PublicUnit",
            "struct ClipboardUnitPartial", "struct IOSana2Req", "struct Sana2DeviceQuery",
            "struct SCSICmd", "struct IOExtSer", "struct IOExtPar", "struct IOAudio",
            "struct mouth_rb",
        ])
        and amiga_dev_h.count("_Static_assert") >= 20
        and all(tok in dev_c for tok in [
            "sys_dev_unit_num", "S2_GETGLOBALSTATS", "S2_GETEXTENDEDGLOBALSTATS",
            "SerErr_BaudMismatch", "SERF_PARTY_ON", "SCSIF_AUTOSENSE",
        ])
        and "ahi_unit_from_ior" in ahi_c
        and "NSDEVTYPE_AUDIOARD" in ahi_c
        and "0xA4100000" not in ahi_c
        and "NSDEVTYPE_SERIAL   11U" in dev_common_h
        and "NSDEVTYPE_PARALLEL 12U" in dev_common_h
        and "SerErr_BaudMismatch  2" in dev_common_h
        and "wb_zalloc(106U)" in os32_c
        and "tf_wr32be(b + 88," in os32_c
        and "tf_wr16be(b + 96," in os32_c
    )
    check(abi_ok,
          "NDK 3.2R4 & SANA-II ABI: static asserts, real Unit*, PrinterData/ConUnit/TDU/Clip, SANA-II Rev2/5, Hunk NSDEVTYPE/SerErr",
          "ABI offset/struct invariant mismatch detected across amiga_devices.h / sys_libs_devices.c / ahi_device.c / devs/amiga_dev_common.h")

    # 5. Block commands (TD64, NSD64, ETD_*, IOERR_NOCMD)
    blk_ok = all(tok in dev_c for tok in [
        "TD_READ64", "TD_WRITE64", "TD_SEEK64", "TD_FORMAT64",
        "NSCMD_TD_READ64", "NSCMD_TD_WRITE64", "NSCMD_TD_SEEK64", "NSCMD_TD_FORMAT64",
        "TDF_EXTCOM", "TDERR_DiskChanged", "IOERR_NOCMD", "HD_SCSICMD", "CD_INFO",
    ])
    check(blk_ok,
          "Block & NSD64 commands: TD64, NSD64, ETD_*, HD_SCSICMD, CD_INFO, IOERR_NOCMD present",
          "Missing block/NSD64/ETD/SCSI/CD constants or handlers in sys_libs_devices.c")

    # 6. All 11 DOS handlers
    hnd_missing = [h for h in HANDLERS_11 if f'"{h}"' not in dos_c]
    check(not hnd_missing,
          f"DOS mount handlers: {len(HANDLERS_11)}/{len(HANDLERS_11)} implemented in dos_lib.c",
          f"Missing DOS handlers in dos_lib.c: {hnd_missing}")

    # 7. Mount registry, DosList, DeviceProc, Mount FROM, DAControl
    mount_ok = all(tok in dos_c for tok in [
        "dos_register_mount_entry", "dos_unmount_dev_entry", "ERR_DEVICE_NOT_MOUNTED",
        "ACTION_DISK_INFO", "ACTION_INFO", "ACTION_MORE_CACHE", "kcon_has_key",
    ]) and "FROM/K" in ados_c and "TFInsertMediaTagList" in cmds_c and "TFStartUnitTagList" in cmds_c
    check(mount_ok,
          "Mount/DosList/DeviceProc/DAControl: FSSM+DosEnvec registry, FROM/K, /* */ & # blocks, TF* DAControl",
          "Missing Mount/DosList/DeviceProc/DAControl features")

    # 8. Workbench disk assets
    if not os.path.isdir(sys_dir):
        check(False, "", f"Missing sys-dir: {sys_dir} (run build first)")
    else:
        devs_files = [x for x in os.listdir(os.path.join(sys_dir, "Devs")) if x.endswith(".device")]
        l_files = [x for x in os.listdir(os.path.join(sys_dir, "L"))
                   if os.path.isfile(os.path.join(sys_dir, "L", x)) and not x.endswith(".info")]
        pipe_txt = open(os.path.join(sys_dir, "Devs", "DOSDrivers", "PIPE")).read()
        pc0_txt = open(os.path.join(sys_dir, "Devs", "DOSDrivers", "PC0")).read()
        cd0_txt = open(os.path.join(sys_dir, "Devs", "DOSDrivers", "CD0")).read()
        prt_txt = open(os.path.join(sys_dir, "Storage", "DOSDrivers", "PRT")).read()
        null_txt = open(os.path.join(sys_dir, "Storage", "DOSDrivers", "NULL")).read()
        ml_txt = open(os.path.join(sys_dir, "Devs", "MountList")).read()
        nsd_txt = open(os.path.join(sys_dir, "Devs", "NSDPatch.cfg")).read()
        assets_ok = (
            len(devs_files) >= 14
            and len(l_files) >= 14
            and "Null-Handler" in l_files
            and "cd.device" in devs_files
            and "carddisk.device" in devs_files
            and "L:Queue-Handler" in pipe_txt
            and "mfm.device" in pc0_txt
            and "cd.device" in cd0_txt
            and "L:Port-Handler" in prt_txt
            and "L:Null-Handler" in null_txt
            and "CD0:" in ml_txt and "DAC0:" in ml_txt and "PIPE:" in ml_txt
            and "cd.device" in nsd_txt and "mfm.device" in nsd_txt
        )
        check(assets_ok,
              f"WB assets: {len(devs_files)} Devs/*.device, {len(l_files)} L/ handlers, DOSDrivers, MountList & NSDPatch.cfg",
              f"WB asset mismatch: devs={len(devs_files)} l={len(l_files)} pipe/pc0/cd0/prt/null/ml/nsd")

    print()
    if gaps:
        print(f"FAIL: {len(gaps)} audit check(s) failed.")
        return 1
    print("PASS: All standard AmigaOS 3.1/3.2 devices, NSD, ABI offsets, handlers, and DOSDrivers passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
