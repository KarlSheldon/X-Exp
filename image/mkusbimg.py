#!/usr/bin/env python3
r"""
Assembles AmigaOS68k-AmigaDOS-USB.img (GPT UEFI bootable USB image):
  Partition 1 (64 MiB, FAT32 ESP, EF00):
    \EFI\BOOT\BOOTX64.EFI
    \boot\ukernel.elf
    \boot\kickstart31.rom
    \boot\kickstart31_ext.rom
    \boot\kmods\sample_drv.kmod
  Partition 2 (64 MiB, Amiga PFS3 'AmigaSys' SYS:/ /):
    S/Startup-Sequence, S/User-Startup, C/, LIBS/, DEVS/, L/,
    Plugins/*.plugin, REXX/*.rexx, Tests/{hunk_lvo_test, posix_test.elf}, ENVARC/
"""
import argparse, math, os, shutil, subprocess, sys, tempfile

def dir_size_mb(path):
    total = 0
    for root, dirs, files in os.walk(path, followlinks=False):
        for fn in files:
            fp = os.path.join(root, fn)
            if not os.path.islink(fp):
                try:
                    total += os.path.getsize(fp)
                except OSError:
                    pass
    return total / (1024.0 * 1024.0)

def copy_tree_symlinks(src, dst):
    for root, dirs, files in os.walk(src, followlinks=False):
        rel = os.path.relpath(root, src)
        droot = dst if rel == "." else os.path.join(dst, rel)
        os.makedirs(droot, exist_ok=True)
        for d in dirs:
            sp = os.path.join(root, d)
            dp = os.path.join(droot, d)
            if os.path.islink(sp):
                if os.path.lexists(dp):
                    os.unlink(dp)
                os.symlink(os.readlink(sp), dp)
        for fn in files:
            if rel == "." and fn.startswith(".stamp_"):
                continue
            sp = os.path.join(root, fn)
            dp = os.path.join(droot, fn)
            if os.path.lexists(dp):
                if os.path.isdir(dp) and not os.path.islink(dp):
                    shutil.rmtree(dp)
                else:
                    os.unlink(dp)
            if os.path.islink(sp):
                os.symlink(os.readlink(sp), dp)
            else:
                shutil.copy2(sp, dp)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("build_dir")
    ap.add_argument("out_img")
    ap.add_argument("--sysroot", default=None)
    args = ap.parse_args()

    build_dir = args.build_dir
    out_img   = args.out_img
    sysroot   = args.sysroot
    fs_tool   = os.path.join(build_dir, "fs_host_tool")

    esp_mb = 64
    esp_lba = 2048
    esp_secs = esp_mb * 2048
    sys_lba = esp_lba + esp_secs

    with tempfile.TemporaryDirectory() as td:
        # 1. Build FAT32 ESP
        esp_img = os.path.join(td, "esp.img")
        with open(esp_img, "wb") as f:
            f.truncate(esp_mb * 1024 * 1024)
        subprocess.check_call(["mkfs.vfat", "-F", "32", "-n", "ESP", esp_img], stdout=subprocess.DEVNULL)
        for sub in ["::/EFI", "::/EFI/BOOT", "::/boot", "::/boot/kmods"]:
            subprocess.check_call(["mmd", "-i", esp_img, sub])
        subprocess.check_call(["mcopy", "-i", esp_img, os.path.join(build_dir, "BOOTX64.EFI"), "::/EFI/BOOT/BOOTX64.EFI"])
        subprocess.check_call(["mcopy", "-i", esp_img, os.path.join(build_dir, "ukernel.elf"), "::/boot/ukernel.elf"])
        subprocess.check_call(["mcopy", "-i", esp_img, os.path.join(build_dir, "kickstart31.rom"), "::/boot/kickstart31.rom"])
        subprocess.check_call(["mcopy", "-i", esp_img, os.path.join(build_dir, "kickstart31_ext.rom"), "::/boot/kickstart31_ext.rom"])
        for km in ["sample_drv.kmod", "gfx_rtg.kmod", "gpu_intel.kmod", "gpu_amd.kmod", "gpu_nvidia.kmod", "audio_ac97.kmod", "printer_spool.kmod"]:
            kmp = os.path.join(build_dir, km)
            if os.path.isfile(kmp):
                subprocess.check_call(["mcopy", "-i", esp_img, kmp, f"::/boot/kmods/{km}"])
        startup_nsh = os.path.join(td, "startup.nsh")
        with open(startup_nsh, "wb") as nf:
            nf.write(b"\\EFI\\BOOT\\BOOTX64.EFI\r\n")
        subprocess.check_call(["mcopy", "-i", esp_img, startup_nsh, "::/startup.nsh"])

        # 2. Populate PFS3 AmigaSys rootfs skeleton (canonical mixed-case AmigaOS 3.1/3.2 layout)
        sys_dir = os.path.join(td, "sys")
        for d in [
            "S", "C", "Libs", "Devs", "L", "Plugins", "REXX", "Rexxc", "Tests",
            "Classes", "Locale", "Storage", "Expansion", "System", "Tools",
            "Development", "Apps", "Utilities", "Prefs", "WBStartup", "Fonts", "MUI", "MUI/Libs",
            "MUI/Libs/mui", "MUI/Demos", "MUI/Docs", "Demos", "NDK", "bin", "etc",
            "tmp", "root", "usr/local/bin"
        ]:
            os.makedirs(os.path.join(sys_dir, d), exist_ok=True)

        if sysroot and os.path.isdir(sysroot):
            copy_tree_symlinks(sysroot, sys_dir)
            ca_full = os.path.join(sys_dir, "etc", "ssl", "certs", "ca-certificates.crt")
            ca_fast = os.path.join(sys_dir, "etc", "ssl", "certs", "ca-fast.crt")
            if os.path.isfile(ca_full):
                import re as _re
                pem = open(ca_full, "r", encoding="utf-8", errors="replace").read()
                certs = _re.findall(r"-----BEGIN CERTIFICATE-----.*?-----END CERTIFICATE-----", pem, _re.S)
                wanted_kw = (
                    "ISRG Root X1", "ISRG Root X2",
                    "GTS Root R1", "GTS Root R2", "GTS Root R3", "GTS Root R4",
                    "GlobalSign Root CA", "GlobalSign Root R46", "GlobalSign Root E46",
                    "DigiCert Global Root CA", "DigiCert Global Root G2", "DigiCert Global Root G3",
                    "AAA Certificate Services",
                    "SSL.com TLS ECC Root CA 2022", "SSL.com TLS RSA Root CA 2022", "SSL.com Root Certification Authority",
                    "USERTrust RSA", "USERTrust ECC",
                    "Amazon Root CA 1", "Amazon Root CA 2", "Amazon Root CA 3", "Amazon Root CA 4",
                    "COMODO", "Sectigo", "DigiCert TLS",
                    "Starfield Services Root", "Go Daddy Root Certificate Authority - G2",
                    "Baltimore CyberTrust Root",
                    "Microsoft RSA Root Certificate Authority 2017",
                )
                fast_certs = []
                for cert_pem in certs:
                    pr = subprocess.run(["openssl", "x509", "-noout", "-subject"],
                                        input=cert_pem.encode("utf-8"), capture_output=True)
                    subj = pr.stdout.decode("utf-8", errors="replace")
                    if any(k in subj for k in wanted_kw):
                        fast_certs.append(cert_pem)
                if len(fast_certs) >= 10:
                    payload = "\n".join(fast_certs) + "\n"
                    with open(ca_fast, "w", encoding="utf-8") as cf:
                        cf.write(payload)
                    print(f"[mkusbimg] Generated /etc/ssl/certs/ca-fast.crt ({len(fast_certs)} roots, {len(payload) // 1024} KiB)")

        with open(os.path.join(sys_dir, "S", "Startup-Sequence"), "w") as f:
            f.write(
                "; AmI x64 v0.7 / AmI x64 Rom v.07 Startup-Sequence (Kickstart/Workbench 3.1/3.2 + AmigaDOS compatible)\n"
                "SetPatch QUIET\n"
                "If NOT EXISTS RAM:T\n  MakeDir RAM:T\nEndIf\n"
                "If NOT EXISTS RAM:Clipboards\n  MakeDir RAM:Clipboards\nEndIf\n"
                "If NOT EXISTS RAM:ENV\n  MakeDir RAM:ENV\nEndIf\n"
                "If NOT EXISTS RAM:ENV/Sys\n  MakeDir RAM:ENV/Sys\nEndIf\n"
                "Copy >NIL: ENVARC: RAM:ENV ALL NOREQ\n"
                "Assign MUI: SYS:MUI\n"
                "Assign LIBS: SYS:Classes ADD\n"
                "Assign LIBS: MUI:Libs ADD\n"
                "Assign AmiTCP: SYS:AmiTCP\n"
                "Assign Miami: SYS:Miami\n"
                "Assign AmiSSL: SYS:AmiSSL\n"
                "Assign LIBS: SYS:Libs/AmiSSL ADD\n"
                "Assign NDK: SYS:NDK\n"
                "Assign INCLUDE: NDK:Include_H\n"
                "Assign INCLUDE_I: NDK:Include_I\n"
                "Assign AUTODOCS: NDK:Autodocs\n"
                "BindDrivers\n"
                "LoadMonDrvs\n"
                "Mount >NIL: DEVS:DOSDrivers/#?\n"
                "AddBuffers >NIL: DH0: 30\n"
                "AddDataTypes REFRESH QUIET\n"
                "IPrefs\n"
                "ConClip\n"
                "Path SYS:C SYS:System SYS:Utilities SYS:Tools SYS:Development SYS:Prefs SYS:Rexxc SYS:REXX SYS:Tests SYS:S NDK:Tools ADD\n"
                "If EXISTS S:User-Startup\n"
                "  Execute S:User-Startup\n"
                "EndIf\n"
                "LoadWB\n"
            )
        with open(os.path.join(sys_dir, "S", "User-Startup"), "w") as f:
            f.write(
                "; User-Startup\n"
                "If EXISTS SYS:AminetApps/ABank/AGUI\n  Assign AGUI: SYS:AminetApps/ABank/AGUI\nEndIf\n"
                "If EXISTS SYS:AminetApps/BlitzBank\n  Assign BlitzBank: SYS:AminetApps/BlitzBank\nEndIf\n"
                "If EXISTS SYS:AminetApps/DOpus4\n  Assign DOpus: SYS:AminetApps/DOpus4\nEndIf\n"
                "If EXISTS SYS:AminetApps/HomeBank\n  Assign HomeBank: SYS:AminetApps/HomeBank\nEndIf\n"
                "If EXISTS SYS:AminetApps/AmiCash\n  Assign AmiCash: SYS:AminetApps/AmiCash\n  Assign \"AmiCash v1.0:\" SYS:AminetApps/AmiCash\nEndIf\n"
                "If EXISTS SYS:AminetApps/AmiFire\n  Assign AmiFire: SYS:AminetApps/AmiFire\nEndIf\n"
            )
        with open(os.path.join(sys_dir, "S", "Shell-Startup"), "w") as f:
            f.write("; AmI x64 Shell Startup Script\nPrompt \"%N.%S> \"\nAlias ll List ALL\nAlias cls Echo \"*E[2J*E[H\" NOLINE\n")
        with open(os.path.join(sys_dir, "S", "Ed-Startup"), "w") as f:
            f.write("; AmigaOS68k Ed Startup\n")
        os.makedirs(os.path.join(sys_dir, "ENVARC", "Sys"), exist_ok=True)
        os.makedirs(os.path.join(sys_dir, "Prefs", "Env-Archive", "Sys"), exist_ok=True)
        with open(os.path.join(sys_dir, "S", "AmIx64-Version"), "w") as f:
            f.write("AmI x64 v0.7.4\n")
        with open(os.path.join(sys_dir, "ENVARC", "Sys", "amix64_version.cfg"), "w") as f:
            f.write("version=0.7.4\nname=AmI x64\n")
        with open(os.path.join(sys_dir, "Prefs", "Env-Archive", "Sys", "amix64_version.cfg"), "w") as f:
            f.write("version=0.7.4\nname=AmI x64\n")
        for sname, sbody in [
            ("SPat", ".key com/a,pat/a,opt1,opt2\n.bra {\n.ket }\nList {pat} FILES NOHEAD LFORMAT \"{com} *\"%s%s*\" {opt1} {opt2}\" TO T:spat_{$$}.tmp\nExecute T:spat_{$$}.tmp\nDelete >NIL: T:spat_{$$}.tmp\n"),
            ("DPat", ".key com/a,pat/a,opt1,opt2\n.bra {\n.ket }\nList {pat} DIRS NOHEAD LFORMAT \"{com} *\"%s%s*\" {opt1} {opt2}\" TO T:dpat_{$$}.tmp\nExecute T:dpat_{$$}.tmp\nDelete >NIL: T:dpat_{$$}.tmp\n"),
            ("PCD",  ".key dir\n.bra {\n.ket }\nSet _pcd_cur \"`CD`\"\nIf \"{dir}\" EQ \"\"\n  If EXISTS ENV:OLDCD\n    CD \"$OLDCD\"\n  EndIf\nElse\n  CD \"{dir}\"\nEndIf\nSetEnv OLDCD \"$_pcd_cur\"\nUnSet _pcd_cur\n"),
        ]:
            sp = os.path.join(sys_dir, "S", sname)
            with open(sp, "w") as f:
                f.write(sbody)
            os.chmod(sp, 0o755)
        with open(os.path.join(sys_dir, "etc", "hostname"), "w") as f:
            f.write("amiga060\n")
        with open(os.path.join(sys_dir, "etc", "os-release"), "w") as f:
            f.write("NAME=\"AmigaOS68k POSIX+Exec\"\nVERSION=\"3.2.47\"\nID=amigaos68k\nARCH=m68k\n")
        with open(os.path.join(sys_dir, "etc", "profile"), "w") as f:
            f.write(
                "export NDK=/sys/NDK\n"
                "export INCLUDE=/sys/NDK/Include_H\n"
                "export PATH=/usr/local/bin:/usr/bin:/bin:/sbin:/usr/sbin:/sys/NDK/Tools:$PATH\n"
                "export HOME=/root\n"
                "export TMPDIR=/tmp\n"
                "export TERM=vt100\n"
                "export SHELL=/bin/bash\n"
                "export LC_ALL=C\n"
            )

        # Populate clean-room Workbench 3.1/3.2 Fonts (Bitmap/Intellifont/TTF/OTF), GlowIcons, DataTypes, Samples & Apps!
        wb_script = os.path.join(os.path.dirname(os.path.abspath(__file__)), "build_wb_assets.py")
        subprocess.check_call([sys.executable, wb_script, sys_dir])

        # Populate GNU-adapted SYS:NDK and install FlexCat/elf2hunk/ndk-gcc into C: and /usr/local/bin
        ndk_stage = os.path.join(build_dir, "ndk_stage")
        if os.path.isdir(ndk_stage):
            copy_tree_symlinks(ndk_stage, os.path.join(sys_dir, "NDK"))
            for tname in ["FlexCat", "elf2hunk", "ndk-gcc"]:
                tp = os.path.join(ndk_stage, "Tools", tname)
                if os.path.isfile(tp):
                    for dst_dir in [os.path.join(sys_dir, "C"), os.path.join(sys_dir, "usr", "local", "bin")]:
                        dp = os.path.join(dst_dir, tname)
                        shutil.copy2(tp, dp)
                        os.chmod(dp, 0o755)
            print(f"[mkusbimg] Staged SYS:NDK ({dir_size_mb(ndk_stage):.1f} MiB)")
            ex_dir = os.path.join(ndk_stage, "Examples", "AmigaOS68k")
            for src_rel, dst_rel, mode in [
                ("DemoGauge.mcc", "MUI/Libs/mui/DemoGauge.mcc", 0o644),
                ("11_mui_showcase", "MUI/Demos/MUIShowcase", 0o755),
                ("13_amiga_wb_reaction_app", "Tools/ReActionDemo", 0o755),
            ]:
                sp = os.path.join(ex_dir, src_rel)
                if os.path.isfile(sp):
                    dp = os.path.join(sys_dir, dst_rel)
                    os.makedirs(os.path.dirname(dp), exist_ok=True)
                    shutil.copy2(sp, dp)
                    os.chmod(dp, mode)
            mg = os.path.join(ndk_stage, "Docs", "MUI.guide")
            if os.path.isfile(mg):
                dp = os.path.join(sys_dir, "MUI", "Docs", "MUI.guide")
                os.makedirs(os.path.dirname(dp), exist_ok=True)
                shutil.copy2(mg, dp)

        # 3 Sample AMPL OS Plugins
        with open(os.path.join(sys_dir, "Plugins", "hello_cmd.plugin"), "w") as f:
            f.write("AMPL\nNAME=HelloCmd\nVERSION=1.0\nKIND=DOS\nCMD=HelloPlug\nEXEC=Echo \"[Plugin HelloCmd] Dynamic AMPL DOS plugin active!\"\n")
        with open(os.path.join(sys_dir, "Plugins", "iff_meta.plugin"), "w") as f:
            f.write("AMPL\nNAME=IFFMeta\nVERSION=2.0\nKIND=DATATYPE\nCMD=IFFInfo\nEXEC=/usr/bin/iffinfo\n")
        with open(os.path.join(sys_dir, "Plugins", "rexx_math.plugin"), "w") as f:
            f.write("AMPL\nNAME=RexxMath\nVERSION=1.0\nKIND=AREXX\nCMD=RxSquare\nEXEC=SAY 'ARexx Plugin OK! 12*12=' || 12*12\n")
        with open(os.path.join(sys_dir, "Plugins", "web_accel.plugin"), "w") as f:
            f.write("AMPL\nNAME=WebAccel\nVERSION=1.2\nKIND=WEB\nCMD=WebCacheInfo\nEXEC=Echo \"[Plugin WebAccel] AmigaWeb 1.2 DataTypes+GlyphCache+RAD active!\"\n")

        # Sample ARexx scripts
        with open(os.path.join(sys_dir, "REXX", "test_ipc.rexx"), "w") as f:
            f.write(
                "/* ARexx Exec MsgPort IPC & BIF test */\n"
                "SAY 'ARexx Ports: ' || SHOW('P')\n"
                "SAY 'ARexx Libs: ' || SHOW('L')\n"
                "A = 10 + 32\n"
                "SAY 'ARexx Math: 10+32=' || A || ' HEX=' || D2X(A)\n"
                "SAY 'ARexx UPPER: ' || UPPER('amigaos68k')\n"
                "ADDRESS COMMAND 'Echo [AREXX-IPC] Sent via Exec MsgPort to COMMAND!'\n"
                "SAY '[AREXX] PASS!'\n"
            )
        rexx_scripts = {
            "sysinfo.rexx": (
                "/* Query live AmigaOS 68k subsystems via ARexx */\n"
                "OPTIONS RESULTS\n"
                "ADDRESS WORKBENCH 'VERSION'; SAY 'WB=' || RESULT\n"
                "ADDRESS WORKBENCH 'GETATTR PORTS.COUNT'; SAY 'PORTS=' || RESULT\n"
                "ADDRESS HIGHMEM 'INFO'; SAY 'HMEM=' || RESULT\n"
                "ADDRESS DATATYPES 'COUNT'; SAY 'DT=' || RESULT\n"
                "ADDRESS COMMODITIES 'COUNT'; SAY 'CX=' || RESULT\n"
                "ADDRESS AUDIO 'STATUS'; SAY 'AUDIO=' || RESULT\n"
                "ADDRESS MIDI 'STATUS'; SAY 'MIDI=' || RESULT\n"
                "ADDRESS SCANNER 'STATUS'; SAY 'SCAN=' || RESULT\n"
                "ADDRESS PRINTER 'GET'; SAY 'PRN=' || RESULT\n"
                "SAY '[SYSINFO] PASS'\n"
            ),
            "theme_switch.rexx": (
                "/* Live Workbench theme switcher via ARexx */\n"
                "OPTIONS RESULTS\n"
                "PARSE ARG preset\n"
                "IF preset = '' THEN preset = 'OS32'\n"
                "ADDRESS PREFS 'THEME ' || preset\n"
                "SAY 'THEME=' || RESULT\n"
                "ADDRESS WORKBENCH 'GETATTR THEME.STYLE'\n"
                "SAY 'STYLE=' || RESULT\n"
            ),
            "commodity_ctl.rexx": (
                "/* Query and toggle Commodities via ARexx */\n"
                "OPTIONS RESULTS\n"
                "ADDRESS COMMODITIES 'COUNT'; SAY 'CX_COUNT=' || RESULT\n"
                "ADDRESS COMMODITIES 'LIST'; SAY 'CX_LIST=' || RESULT\n"
                "SAY '[CXCTL] PASS'\n"
            ),
            "browser_open.rexx": (
                "/* Control AmigaWeb 1.5 via AMIGAWEB.1 ARexx port */\n"
                "OPTIONS RESULTS\n"
                "PARSE ARG url\n"
                "IF url ~= '' THEN ADDRESS AMIGAWEB.1 'OPENURL ' || url\n"
                "ADDRESS AMIGAWEB.1 'VERSION'; SAY 'AW_VER=' || RESULT\n"
                "ADDRESS AMIGAWEB.1 'GETURL'; SAY 'AW_URL=' || RESULT\n"
            ),
            "helper_math.rexx": (
                "/* External ARexx function helper: helper_math(a, b) -> a * b */\n"
                "PARSE ARG a, b\n"
                "IF a = '' THEN a = 0\n"
                "IF b = '' THEN b = 1\n"
                "RETURN a * b\n"
            ),
            "net_diag.rexx": (
                "/* Query NET, CLOCK.1, STORAGE ports and rexxdossupport/rexxreqtools BIFs */\n"
                "OPTIONS RESULTS\n"
                "ADDRESS NET 'STATUS'; SAY 'NET=' || RESULT\n"
                "ADDRESS CLOCK.1 'DATE'; c_dt = RESULT\n"
                "ADDRESS CLOCK.1 'TIME'; c_tm = RESULT\n"
                "ADDRESS CLOCK.1 'TIMESTAMP'; c_ts = RESULT\n"
                "SAY 'CLOCK=' || c_dt c_tm c_ts\n"
                "ADDRESS STORAGE 'VOLUMES'; SAY 'VOLS=' || RESULT\n"
                "ADDRESS STORAGE 'ASSIGNS'; SAY 'ASGN=' || RESULT\n"
                "sv = SETVAR('RX_DIAG_TMP', 'hello_rexx')\n"
                "gv = GETVAR('RX_DIAG_TMP')\n"
                "dv = DELETEVAR('RX_DIAG_TMP')\n"
                "ap = ADDPART('SYS:REXX', 'sysinfo.rexx')\n"
                "pp = PATHPART(ap); fp = FILEPART(ap)\n"
                "mp = MATCHPATTERN('#?.rexx', fp)\n"
                "SAY 'DOSBIF=' || sv gv dv pp fp mp\n"
                "rq = RTEZREQUEST('ARexx diag check', 'OK', 'Diag', 'NOUI')\n"
                "rs = RTGETSTRING('amiga_def')\n"
                "rl = RTGETLONG(42)\n"
                "rf = RTFILEREQUEST('SYS:REXX', 'net_diag.rexx', 'Pick', 'NOUI')\n"
                "SAY 'RTBIF=' || rq rs rl rf\n"
                "SAY 'LIBS=' || SHOW('L')\n"
                "IF gv = 'hello_rexx' & dv = 1 & mp = 1 & rq = 1 & rs = 'amiga_def' & rl = 42 THEN SAY '[NETDIAG] PASS'\n"
            ),
            "amigawork_ctl.rexx": (
                "/* Inspect live AmigaWork / BP7IDE / AmigaWeb ARexx ports */\n"
                "OPTIONS RESULTS\n"
                "PARSE ARG target\n"
                "IF target ~= '' THEN DO\n"
                "  IF SHOW('P', target) THEN DO\n"
                "    ADDRESS VALUE target\n"
                "    'VERSION'; SAY target || ' VER=' || RESULT\n"
                "    'HELP'; SAY target || ' HELP=' || RESULT\n"
                "  END\n"
                "  ELSE SAY target || ' NOT RUNNING'\n"
                "  EXIT 0\n"
                "END\n"
                "ports = 'AMIGAWEB.1 AMIWORK.1 AMIGAJSON.1 AMIGAPDF.1 AMIGAMD.1 AMITELNET.1 AMIGAFTP.1 AMIGAWEBIRC.1 BPIDE.1'\n"
                "found = 0\n"
                "DO i = 1 TO WORDS(ports)\n"
                "  p = WORD(ports, i)\n"
                "  IF SHOW('P', p) THEN DO\n"
                "    ADDRESS VALUE p; 'VERSION'\n"
                "    SAY p || '=' || RESULT\n"
                "    found = found + 1\n"
                "  END\n"
                "END\n"
                "SAY 'ACTIVE_APPS=' || found\n"
            ),
        }
        for sname, sbody in rexx_scripts.items():
            with open(os.path.join(sys_dir, "REXX", sname), "w") as f:
                f.write(sbody)

        # Copy Amiga Hunk LVO test & m68k POSIX ELF test binaries
        shutil.copy2(os.path.join(build_dir, "hunk_lvo_test"), os.path.join(sys_dir, "Tests", "hunk_lvo_test"))
        for extra_t in ["wb_lvo_test", "bsdsocket_lvo_test", "amiga32_lvo_test", "rexx_lvo_test", "rexx_class_test", "setcpu_test", "aminet_libs_test", "aminet_libs_wave3_test", "wave3_dev_test", "port_redir_test", "aminet_dev_handler_test"]:
            tp = os.path.join(build_dir, extra_t)
            if os.path.exists(tp):
                shutil.copy2(tp, os.path.join(sys_dir, "Tests", extra_t))
        # Stage clean-room on-disk Aminet Hunk shared libraries (0 B ROM cost)
        al_dir = os.path.join(build_dir, "aminet_libs")
        if os.path.isdir(al_dir):
            os.makedirs(os.path.join(sys_dir, "Libs", "Compressors"), exist_ok=True)
            copied_al = 0
            for root_d, _, files in os.walk(al_dir):
                for fn in files:
                    if not fn.endswith(".library"):
                        continue
                    sp = os.path.join(root_d, fn)
                    rel = os.path.relpath(sp, al_dir)
                    dp = os.path.join(sys_dir, "Libs", rel)
                    os.makedirs(os.path.dirname(dp), exist_ok=True)
                    shutil.copy2(sp, dp)
                    os.chmod(dp, 0o644)
                    copied_al += 1
            print(f"[mkusbimg] Staged {copied_al} on-disk Aminet Hunk .library files in SYS:Libs/")
        # Stage custom 68k Hunk redirection & SANA-II .device drivers (0 B ROM cost)
        rd_dir = os.path.join(build_dir, "redir_devs")
        if os.path.isdir(rd_dir):
            os.makedirs(os.path.join(sys_dir, "Devs", "Networks"), exist_ok=True)
            copied_rd = 0
            for root_r, _, files in os.walk(rd_dir):
                for fn in sorted(files):
                    if not fn.endswith(".device"):
                        continue
                    sp = os.path.join(root_r, fn)
                    rel = os.path.relpath(sp, rd_dir)
                    dp = os.path.join(sys_dir, "Devs", rel)
                    os.makedirs(os.path.dirname(dp), exist_ok=True)
                    shutil.copy2(sp, dp)
                    os.chmod(dp, 0o644)
                    copied_rd += 1
            print(f"[mkusbimg] Staged {copied_rd} on-disk 68k Hunk .device driver(s) in SYS:Devs/")
        # Stage Roadshow / AmiTCP / Miami / AmiSSL directories, configs, CA bundle, and DOSDrivers
        inet_dir = os.path.join(sys_dir, "Devs", "Internet")
        ni_dir = os.path.join(sys_dir, "Devs", "NetInterfaces")
        atcp_db = os.path.join(sys_dir, "AmiTCP", "db")
        miami_dir = os.path.join(sys_dir, "Miami")
        amissl_certs = os.path.join(sys_dir, "AmiSSL", "Certs")
        dd_dir = os.path.join(sys_dir, "Devs", "DOSDrivers")
        for d in (inet_dir, ni_dir, atcp_db, miami_dir, amissl_certs, dd_dir,
                  os.path.join(sys_dir, "Libs", "AmiSSL"),
                  os.path.join(sys_dir, "AmiSSL", "Libs")):
            os.makedirs(d, exist_ok=True)
        hosts_txt = "127.0.0.1 localhost\n10.0.2.15 amiga060 amiga060.localdomain\n10.0.2.2 gateway\n10.0.2.3 dns\n"
        services_txt = (
            "echo 7/tcp\necho 7/udp\nftp-data 20/tcp\nftp 21/tcp\nssh 22/tcp\n"
            "telnet 23/tcp\nsmtp 25/tcp\ndomain 53/udp\ndomain 53/tcp\n"
            "http 80/tcp www\npop3 110/tcp\nnntp 119/tcp\nntp 123/udp\n"
            "imap 143/tcp\nhttps 443/tcp\nsmtps 465/tcp\nldaps 636/tcp\n"
            "imaps 993/tcp\npop3s 995/tcp\nirc 6667/tcp\nircs 6697/tcp\n"
        )
        protos_txt = "ip 0 IP\nicmp 1 ICMP\nigmp 2 IGMP\ntcp 6 TCP\nudp 17 UDP\nipv6 41 IPv6\nraw 255 RAW\n"
        nets_txt = "loopback 127\nlocalnet 10.0.2\n"
        passwd_txt = "root:*:0:0:Superuser:SYS::SYS:C/Shell\namiga:*:1000:100:Amiga User:SYS::SYS:C/Shell\nnobody:*:65534:65534:Unprivileged:RAM::\n"
        group_txt = "wheel:*:0:root\nusers:*:100:amiga\nnogroup:*:65534:nobody\n"
        for base_d in (inet_dir, atcp_db):
            with open(os.path.join(base_d, "hosts"), "w") as f: f.write(hosts_txt)
            with open(os.path.join(base_d, "services"), "w") as f: f.write(services_txt)
            with open(os.path.join(base_d, "protocols"), "w") as f: f.write(protos_txt)
            with open(os.path.join(base_d, "networks"), "w") as f: f.write(nets_txt)
        with open(os.path.join(inet_dir, "name_resolution"), "w") as f:
            f.write("nameserver 10.0.2.3\nnameserver 8.8.8.8\ndomain localdomain\n")
        with open(os.path.join(inet_dir, "routes"), "w") as f:
            f.write("default 10.0.2.2\n")
        with open(os.path.join(inet_dir, "servers"), "w") as f:
            f.write("; Roadshow internet superserver table\n")
        with open(os.path.join(inet_dir, "users"), "w") as f: f.write(passwd_txt)
        with open(os.path.join(inet_dir, "groups"), "w") as f: f.write(group_txt)
        with open(os.path.join(atcp_db, "passwd"), "w") as f: f.write(passwd_txt)
        with open(os.path.join(atcp_db, "group"), "w") as f: f.write(group_txt)
        with open(os.path.join(atcp_db, "resolv.conf"), "w") as f:
            f.write("nameserver 10.0.2.3\nnameserver 8.8.8.8\n")
        with open(os.path.join(atcp_db, "inet.access"), "w") as f:
            f.write("* * allow\n")
        with open(os.path.join(ni_dir, "eth0"), "w") as f:
            f.write("device=Networks/e1000e.device\nunit=0\nconfigure=dhcp\n")
        with open(os.path.join(miami_dir, "Miami.default"), "w") as f:
            f.write("# MiamiDX default config (AmI x64 compat)\nINTERFACE=eth0\nDEVICE=DEVS:Networks/e1000e.device\nUNIT=0\nIP=10.0.2.15\nNETMASK=255.255.255.0\nGATEWAY=10.0.2.2\nDNS=10.0.2.3\n")
        ca_src = "/etc/ssl/certs/ca-certificates.crt"
        if os.path.isfile(ca_src):
            shutil.copy2(ca_src, os.path.join(amissl_certs, "ca-bundle.crt"))
        else:
            with open(os.path.join(amissl_certs, "ca-bundle.crt"), "w") as f:
                f.write("")
        for drv_name, drv_handler in [("TCP", "L:TCP-Handler"), ("INET", "L:Inet-Handler"),
                                      ("SSL", "L:SSL-Handler"), ("TLS", "L:TLS-Handler"),
                                      ("UDP", "L:UDP-Handler"), ("PROC", "L:Proc-Handler"),
                                      ("SYSLOG", "L:Syslog-Handler"), ("DBG", "L:Debug-Handler"),
                                      ("HASH", "L:Hash-Handler"), ("B64", "L:Base64-Handler"),
                                      ("SORT", "L:Sort-Handler"), ("CRYPT", "L:Crypt-Handler"),
                                      ("XFH", "L:XFH-Handler"), ("GZ", "L:GZip-Handler"),
                                      ("ARC", "L:ARC-Handler"), ("TAR", "L:TAR-Handler"),
                                      ("TAPE", "L:Tape-Handler"), ("TEE", "L:Tee-Handler"),
                                      ("BLA", "L:BLA-Handler"), ("CMD", "L:CMD-Handler"),
                                      ("TIME", "L:Time-Handler"), ("EMPTY", "L:Empty-Handler"),
                                      ("NULL", "L:Null-Handler"), ("NPAR", "L:NPAR-Handler"),
                                      ("WEBDAV", "L:WebDAV-Handler"), ("PLAY", "L:Play-Handler"),
                                      ("PLOT", "L:Plot-Handler"), ("PSPRT", "L:PsPrt-Handler"),
                                      ("TTY", "L:TTY-Handler"), ("STDIO", "L:StdIO-Handler"),
                                      ("RAWDISK", "L:RawDisk-Handler"), ("DBOX", "L:DropBox-Handler")]:
            with open(os.path.join(dd_dir, drv_name), "w") as f:
                f.write(f"Handler = {drv_handler}\nStackSize = 16384\nPriority = 5\nGlobVec = -1\n")
        shutil.copy2(os.path.join(build_dir, "posix_test.elf"), os.path.join(sys_dir, "Tests", "posix_test.elf"))
        for gt in ["glibc_compliance_test_static", "glibc_compliance_test_dyn", "libglt_plugin.so",
                   "test_libstdcxx", "test_libcxx", "test_compression",
                   "test_openssl", "test_libressl", "test_gnutls", "test_libxml2", "test_ncurses",
                   "test_mesa3d", "test_x11_wayland"]:
            gp = os.path.join(build_dir, gt)
            if os.path.exists(gp):
                shutil.copy2(gp, os.path.join(sys_dir, "Tests", gt))
        os.makedirs(os.path.join(sys_dir, "tmp", ".X11-unix"), exist_ok=True)
        os.chmod(os.path.join(sys_dir, "tmp", ".X11-unix"), 0o777)
        aw_bin = os.path.join(build_dir, "amigaweb")
        if os.path.isfile(aw_bin):
            aw_dst = os.path.join(sys_dir, "usr", "bin", "amigaweb")
            os.makedirs(os.path.dirname(aw_dst), exist_ok=True)
            shutil.copy2(aw_bin, aw_dst)
            os.chmod(aw_dst, 0o755)
            print(f"[mkusbimg] Staged /usr/bin/amigaweb ({os.path.getsize(aw_dst) // 1024} KiB)")
        for aw_app in ("amigawebirc", "amitelnet", "amigaftp60", "amijs", "amiwork",
                       "amigamarkdown", "amigajson", "amigapdf", "aixhelp", "amidock", "sysspeed",
                       "aminetsearch", "aixdev", "amigaconv", "aixasm", "aipyide", "rustc", "cargo", "airustide",
                       "boingball", "bobsdemo", "pascalsprites", "memacs", "wbmenuedit",
                       "amigithub", "mesa3ddemo", "aixpacker", "aixopus", "iffcheck", "aerion", "clipman", "clipprefs"):
            sp = os.path.join(build_dir, aw_app)
            if os.path.isfile(sp):
                dp = os.path.join(sys_dir, "usr", "bin", aw_app)
                os.makedirs(os.path.dirname(dp), exist_ok=True)
                shutil.copy2(sp, dp)
                os.chmod(dp, 0o755)
                print(f"[mkusbimg] Staged /usr/bin/{aw_app} ({os.path.getsize(dp) // 1024} KiB)")
        _pas_spr_src = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                    "pascal", "examples", "pascal_sprite_demo.pas")
        if os.path.isfile(_pas_spr_src):
            _demo_dir = os.path.join(sys_dir, "Demos")
            os.makedirs(_demo_dir, exist_ok=True)
            shutil.copy2(_pas_spr_src, os.path.join(_demo_dir, "pascal_sprite_demo.pas"))
            print("[mkusbimg] Staged SYS:Demos/pascal_sprite_demo.pas")
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "aixasm")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("asm60", "disasm60", "aixmon", "hunkview"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("aixasm", sp)
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "aipyide")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("PyIDE", "pyide", "pythonide", "aipyide3"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("aipyide", sp)
            _py_ex_src = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                      "apps", "aipyide", "examples")
            if os.path.isdir(_py_ex_src):
                _py_ex_dst = os.path.join(sys_dir, "Examples", "Python")
                os.makedirs(_py_ex_dst, exist_ok=True)
                copy_tree_symlinks(_py_ex_src, _py_ex_dst)
                print("[mkusbimg] Staged SYS:Examples/Python/")
            _rexx_dir_py = os.path.join(sys_dir, "REXX")
            os.makedirs(_rexx_dir_py, exist_ok=True)
            with open(os.path.join(_rexx_dir_py, "pyide_demo.rexx"), "w", encoding="utf-8", newline="\n") as rf:
                rf.write(
                    "/* AmI x64 PyIDE ARexx Automation Demo */\n"
                    "OPTIONS RESULTS\n"
                    "IF SHOW('P', 'PYIDE.1') THEN DO\n"
                    "  ADDRESS 'PYIDE.1'\n"
                    "  STATUS; SAY 'STATUS:' RESULT\n"
                    "  CHECK; SAY 'CHECK:' RESULT\n"
                    "  RUN; SAY 'RUN:' RESULT\n"
                    "  HELP arexx; SAY 'HELP:' RESULT\n"
                    "  PIP LIST; SAY 'PIP:' RESULT\n"
                    "  GIT STATUS; SAY 'GIT:' RESULT\n"
                    "END\n"
                    "ELSE DO\n"
                    "  ADDRESS COMMAND\n"
                    "  '/usr/bin/aipyide --rexx-cmd \"STATUS\"'\n"
                    "  '/usr/bin/aipyide --rexx-cmd \"CHECK\"'\n"
                    "  '/usr/bin/aipyide --rexx-cmd \"HELP arexx\"'\n"
                    "END\n"
                )
        _repo_aw = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        _bridge_so = os.path.join(build_dir, "libamiga_bridge.so")
        if os.path.isfile(_bridge_so):
            os.makedirs(os.path.join(sys_dir, "usr", "lib"), exist_ok=True)
            shutil.copy2(_bridge_so, os.path.join(sys_dir, "usr", "lib", "libamiga_bridge.so"))
            print("[mkusbimg] Staged /usr/lib/libamiga_bridge.so")
        _bw_py = os.path.join(_repo_aw, "python", "amiga_wheels", "build_wheels.py")
        _py_sp = os.path.join(sys_dir, "usr", "lib", "python3.12", "site-packages")
        _py_wh = os.path.join(sys_dir, "usr", "share", "python-wheels")
        if os.path.isfile(_bw_py) and os.path.isdir(_py_sp):
            subprocess.check_call([
                sys.executable, _bw_py,
                "--wheelhouse", _py_wh,
                "--site-packages", _py_sp,
                "--install-arexx",
            ])
            print("[mkusbimg] Staged 4 Amiga 68060 Python wheels (amiga_sys, amiga_gfx, amiga_sound, amiga)")
        _py_native_so = os.path.join(build_dir, "_amiga_native.cpython-312-m68k-linux-gnu.so")
        _py_asys_dir = os.path.join(_py_sp, "amiga_sys")
        if os.path.isfile(_py_native_so) and os.path.isdir(_py_asys_dir):
            shutil.copy2(_py_native_so, os.path.join(_py_asys_dir, "_amiga_native.cpython-312-m68k-linux-gnu.so"))
            print("[mkusbimg] Staged amiga_sys/_amiga_native.cpython-312-m68k-linux-gnu.so")
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "rustc")):
            _repo_rs = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("rustfmt", "rustdoc"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("rustc", sp)
            _rs_lib_dst = os.path.join(sys_dir, "usr", "lib", "rust")
            _rs_cr_dst = os.path.join(_rs_lib_dst, "crates")
            _rs_inc_dst = os.path.join(sys_dir, "usr", "include", "rust")
            os.makedirs(_rs_cr_dst, exist_ok=True)
            os.makedirs(_rs_inc_dst, exist_ok=True)
            _rs_a = os.path.join(build_dir, "librust_std.a")
            if os.path.isfile(_rs_a):
                shutil.copy2(_rs_a, os.path.join(_rs_lib_dst, "librust_std.a"))
            _rs_h = os.path.join(_repo_rs, "rust", "runtime", "rust_std.h")
            if os.path.isfile(_rs_h):
                shutil.copy2(_rs_h, os.path.join(_rs_inc_dst, "rust_std.h"))
            _rs_mf = os.path.join(_repo_rs, "rust", "crates", "crates_manifest.txt")
            if os.path.isfile(_rs_mf):
                shutil.copy2(_rs_mf, os.path.join(_rs_cr_dst, "crates_manifest.txt"))
            _amiga_elf_a = os.path.join(build_dir, "ndk", "libamiga_elf.a")
            if not os.path.isfile(_amiga_elf_a):
                _amiga_elf_a = os.path.join(build_dir, "libamiga_elf.a")
            if os.path.isfile(_amiga_elf_a):
                shutil.copy2(_amiga_elf_a, os.path.join(sys_dir, "usr", "lib", "libamiga_elf.a"))
            print("[mkusbimg] Staged Rust 2021 runtime (librust_std.a + headers + crates + rustfmt/rustdoc)")
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "airustide")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("RustIDE", "rustide"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("airustide", sp)
            _rs_ex_src = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                      "apps", "airustide", "examples")
            if os.path.isdir(_rs_ex_src):
                _rs_ex_dst = os.path.join(sys_dir, "Examples", "Rust")
                os.makedirs(_rs_ex_dst, exist_ok=True)
                copy_tree_symlinks(_rs_ex_src, _rs_ex_dst)
                print("[mkusbimg] Staged SYS:Examples/Rust/")
            _rexx_dir_rs = os.path.join(sys_dir, "REXX")
            os.makedirs(_rexx_dir_rs, exist_ok=True)
            with open(os.path.join(_rexx_dir_rs, "rustide_demo.rexx"), "w", encoding="utf-8", newline="\n") as rf:
                rf.write(
                    "/* AmI x64 RustIDE ARexx Automation Demo */\n"
                    "OPTIONS RESULTS\n"
                    "IF SHOW('P', 'RUSTIDE.1') THEN DO\n"
                    "  ADDRESS 'RUSTIDE.1'\n"
                    "  STATUS; SAY 'STATUS:' RESULT\n"
                    "  CHECK; SAY 'CHECK:' RESULT\n"
                    "  TEST; SAY 'TEST:' RESULT\n"
                    "  CRATES; SAY 'CRATES:' RESULT\n"
                    "  HELP ownership; SAY 'HELP:' RESULT\n"
                    "END\n"
                    "ELSE DO\n"
                    "  ADDRESS COMMAND\n"
                    "  '/usr/bin/airustide --rexx-cmd \"STATUS\"'\n"
                    "  '/usr/bin/airustide --rexx-cmd \"CHECK\"'\n"
                    "  '/usr/bin/airustide --rexx-cmd \"HELP ownership\"'\n"
                    "END\n"
                )
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "memacs")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("MEmacs", "emacs", "uemacs"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("memacs", sp)
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "wbmenuedit")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("WBMenuPrefs", "MenuEditor"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("wbmenuedit", sp)
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "amigithub")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("GitHub", "AiXGitHub", "AmiGitHub", "ghgui"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("amigithub", sp)
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "mesa3ddemo")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("Mesa3DDemo", "gldemo", "vkdemo"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("mesa3ddemo", sp)
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "aixpacker")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("AiXPacker", "lha", "lhz", "lzh", "zip", "unzip",
                           "7zip", "7z", "rar", "unrar", "dms", "powerpacker",
                           "pp", "pp20", "xpk"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("aixpacker", sp)
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "aixopus")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("AiXOpus", "dopus", "DOpus", "opus", "filemanager"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("aixopus", sp)
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "iffcheck")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("IFFCheck", "IFFInfo", "iffinfo"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("iffcheck", sp)
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "aerion")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("Aerion", "mail", "email"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("aerion", sp)
        rexx_dir_ae = os.path.join(sys_dir, "REXX")
        os.makedirs(rexx_dir_ae, exist_ok=True)
        with open(os.path.join(rexx_dir_ae, "aerion_demo.rexx"), "w", encoding="utf-8", newline="\n") as rf:
            rf.write(
                "/* Aerion Email Client ARexx Automation Demo */\n"
                "OPTIONS RESULTS\n"
                "IF SHOW('P', 'AERION.1') THEN DO\n"
                "  ADDRESS 'AERION.1'\n"
                "  GETSTATUS; SAY 'STATUS:' RESULT\n"
                "  LIST_ACCOUNTS; SAY 'ACCOUNTS:' RESULT\n"
                "  LIST_FOLDERS; SAY 'FOLDERS:' RESULT\n"
                "  GET_CONTACTS; SAY 'CONTACTS:' RESULT\n"
                "  ATTACH_PREVIEW 0; SAY 'DT_PREVIEW:' RESULT\n"
                "END\n"
                "ELSE SAY 'Aerion is not running (launch SYS:Tools/Aerion first).'\n"
            )
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "clipman")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("ClipManager", "clip", "pbcopy"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("clipman", sp)
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "clipprefs")):
            ub = os.path.join(sys_dir, "usr", "bin")
            for sym_nm in ("ClipboardPrefs", "ClipPrefs"):
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("clipprefs", sp)
        with open(os.path.join(rexx_dir_ae, "clipboard_demo.rexx"), "w", encoding="utf-8", newline="\n") as rf:
            rf.write(
                "/* AmI x64 Enhanced Clipboard Manager ARexx Demo */\n"
                "OPTIONS RESULTS\n"
                "IF SHOW('P', 'CLIPMAN.1') THEN DO\n"
                "  ADDRESS 'CLIPMAN.1'\n"
                "  LIST; SAY 'LIST:' RESULT\n"
                "  INFO; SAY 'INFO:' RESULT\n"
                "  PUT 'Hello from ARexx CLIPMAN.1!'\n"
                "  GET; SAY 'GET:' RESULT\n"
                "END\n"
                "ELSE SAY 'ClipManager is not running (launch SYS:Tools/ClipManager first).'\n"
            )
        if os.path.isfile(os.path.join(sys_dir, "usr", "bin", "git")):
            c_dir = os.path.join(sys_dir, "C")
            os.makedirs(c_dir, exist_ok=True)
            git_c = os.path.join(c_dir, "git")
            if os.path.lexists(git_c):
                os.unlink(git_c)
            os.symlink("/usr/bin/git", git_c)
        # Stage 68060 assembly system includes (.i) and example sources
        _repo_root_asm = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        asm_inc_src = os.path.join(_repo_root_asm, "ndk", "include_asm")
        if os.path.isdir(asm_inc_src):
            for rel_dst in (("NDK", "Include_I"), ("Include", "Asm")):
                dst_inc = os.path.join(sys_dir, *rel_dst)
                copy_tree_symlinks(asm_inc_src, dst_inc)
            print("[mkusbimg] Staged 68060 assembly includes -> SYS:NDK/Include_I/ & SYS:Include/Asm/")
        asm_ex_src = os.path.join(_repo_root_asm, "apps", "aixasm", "examples")
        if os.path.isdir(asm_ex_src):
            dst_ex = os.path.join(sys_dir, "Examples", "Asm")
            copy_tree_symlinks(asm_ex_src, dst_ex)
            print("[mkusbimg] Staged 68060 assembly examples -> SYS:Examples/Asm/")
        # Stage KarlSheldon MC68060 Application Suite in dedicated SYS:Apps/<Repo>/ or SYS:Development/<Repo>/ folders
        _suite_specs = [
            ("Apps", "AiWriter", "AiWriter", "suite_AiWriter", (55, 115, 195),
             ["aiwriter", "AiWriter", "aiwiter"]),
            ("Apps", "AiProText", "AiProText", "suite_AiProText", (60, 150, 215),
             ["aiprotext", "AiProText"]),
            ("Development", "AmigaBasic", "AmigaBasic", "suite_AmigaBasic", (60, 155, 115),
             ["amigabasic", "AmigaBasic"]),
            ("Apps", "AiSheet", "AiSheet", "suite_AiSheet", (50, 145, 85),
             ["aisheet", "AiSheet"]),
            ("Apps", "AiPage", "AiPage", "suite_AiPage", (155, 85, 175),
             ["aipage", "AiPage"]),
            ("Development", "Ai-Basic", "ABasiC", "suite_ABasiC", (45, 140, 165),
             ["abasic", "ABasiC", "ai-basic", "aibasic"]),
            ("Apps", "AmiGimp", "AmiGimp", "suite_AmiGimp", (205, 120, 55),
             ["amigimp", "AmiGimp"]),
        ]
        _img_dir = os.path.dirname(os.path.abspath(__file__))
        if _img_dir not in sys.path:
            sys.path.insert(0, _img_dir)
        from build_wb_assets import build_info_bytes as _build_info_bytes
        _suite_root = os.path.join(_repo_root_asm, "apps", "suite")
        _ub_dir = os.path.join(sys_dir, "usr", "bin")
        os.makedirs(_ub_dir, exist_ok=True)
        _apps_root = os.path.join(sys_dir, "Apps")
        _dev_root = os.path.join(sys_dir, "Development")
        os.makedirs(_apps_root, exist_ok=True)
        os.makedirs(_dev_root, exist_ok=True)
        if not os.path.isfile(os.path.join(sys_dir, "Apps.info")):
            with open(os.path.join(sys_dir, "Apps.info"), "wb") as _f:
                _f.write(_build_info_bytes(2, (55, 130, 210), drawer_pos=(90, 60, 560, 340)))
        if not os.path.isfile(os.path.join(sys_dir, "Development.info")):
            with open(os.path.join(sys_dir, "Development.info"), "wb") as _f:
                _f.write(_build_info_bytes(2, (55, 105, 195), drawer_pos=(100, 70, 560, 340)))
        _staged_apps = 0
        _staged_docs = 0
        for _parent_dir, _repo, _bin_name, _build_name, _col, _syms in _suite_specs:
            _src_repo = os.path.join(_suite_root, _repo)
            _src_bin = os.path.join(build_dir, _build_name)
            if not os.path.isdir(_src_repo) or not os.path.isfile(_src_bin):
                continue
            _parent_root = os.path.join(sys_dir, _parent_dir)
            _dst_app = os.path.join(_parent_root, _repo)
            os.makedirs(_dst_app, exist_ok=True)
            with open(os.path.join(_parent_root, f"{_repo}.info"), "wb") as _f:
                _f.write(_build_info_bytes(2, _col, drawer_pos=(110, 75, 560, 340)))
            _dst_bin = os.path.join(_dst_app, _bin_name)
            shutil.copy2(_src_bin, _dst_bin)
            os.chmod(_dst_bin, 0o755)
            with open(f"{_dst_bin}.info", "wb") as _f:
                _f.write(_build_info_bytes(3, _col))
            for _top_doc in ("README.md", "LICENSE"):
                _sd = os.path.join(_src_repo, _top_doc)
                if os.path.isfile(_sd):
                    _dd = os.path.join(_dst_app, _top_doc)
                    shutil.copy2(_sd, _dd)
                    with open(f"{_dd}.info", "wb") as _f:
                        _f.write(_build_info_bytes(4, (195, 165, 85), default_tool="MultiView"))
                    _staged_docs += 1
            for _sub, _sub_col in (("docs", (210, 165, 55)), ("examples", (75, 155, 120)), ("support", (110, 130, 185))):
                _sd = os.path.join(_src_repo, _sub)
                if not os.path.isdir(_sd):
                    continue
                _dd = os.path.join(_dst_app, _sub)
                copy_tree_symlinks(_sd, _dd)
                with open(f"{_dd}.info", "wb") as _f:
                    _f.write(_build_info_bytes(2, _sub_col, drawer_pos=(130, 90, 520, 320)))
                if _sub == "docs":
                    for _dr, _, _dfs in os.walk(_dd):
                        for _fn in _dfs:
                            if _fn.endswith(".info"):
                                continue
                            _fp = os.path.join(_dr, _fn)
                            _dt = "AmigaGuide" if _fn.lower().endswith(".guide") else "MultiView"
                            _dc = (210, 160, 50) if _dt == "AmigaGuide" else (180, 150, 85)
                            with open(f"{_fp}.info", "wb") as _f:
                                _f.write(_build_info_bytes(4, _dc, default_tool=_dt))
                            _staged_docs += 1
                elif _sub == "examples":
                    for _fn in os.listdir(_dd):
                        _fp = os.path.join(_dd, _fn)
                        if os.path.isfile(_fp) and not _fn.endswith(".info"):
                            with open(f"{_fp}.info", "wb") as _f:
                                _f.write(_build_info_bytes(4, (85, 170, 120), default_tool="MultiView"))
                            _staged_docs += 1
                elif _sub == "support":
                    for _sn in os.listdir(_dd):
                        _sp = os.path.join(_dd, _sn)
                        if os.path.isdir(_sp):
                            with open(f"{_sp}.info", "wb") as _f:
                                _f.write(_build_info_bytes(2, (125, 140, 195), drawer_pos=(140, 95, 500, 300)))
                            if _sn.lower() == "docs":
                                for _fn in os.listdir(_sp):
                                    _fp = os.path.join(_sp, _fn)
                                    if os.path.isfile(_fp) and not _fn.endswith(".info"):
                                        _dt = "AmigaGuide" if _fn.lower().endswith(".guide") else "MultiView"
                                        with open(f"{_fp}.info", "wb") as _f:
                                            _f.write(_build_info_bytes(4, (200, 160, 60), default_tool=_dt))
                                        _staged_docs += 1
            for _sym in _syms:
                _sp = os.path.join(_ub_dir, _sym)
                if os.path.lexists(_sp):
                    os.unlink(_sp)
                os.symlink(f"/sys/{_parent_dir}/{_repo}/{_bin_name}", _sp)
            _staged_apps += 1
        _up_json = os.path.join(_suite_root, "UPSTREAM_APPS.json")
        if os.path.isfile(_up_json):
            shutil.copy2(_up_json, os.path.join(_apps_root, "UPSTREAM_APPS.json"))
        if _staged_apps:
            print(f"[mkusbimg] Staged {_staged_apps} KarlSheldon apps -> SYS:Apps/ & SYS:Development/ ({_staged_docs} docs/manuals/examples with icons)")
        # Stage 12 full larger m68k Aminet applications in their own SYS:AminetApps/<App>/ folders (on HD, 0 B in ROM)
        _aminet_candidates = [
            os.environ.get("AMINET_APPS_DIR", ""),
            os.path.join(build_dir, "..", "aminet_apps"),
            os.path.join(_repo_root_asm, "build", "aminet_apps"),
        ]
        _aminet_src = next((p for p in _aminet_candidates if p and os.path.isdir(p)), None)
        if _aminet_src:
            _aminet_meta = [
                ("AddBase",     "AddBase",          (95, 130, 170)),
                ("AmigaBase",   "AmigaBase",        (135, 95, 175)),
                ("AnalytiCalc", "Analy",            (60, 150, 80)),
                ("FileX",       "FileX.68060",      (115, 130, 175)),
                ("JanoEditor",  "JanoEditor",       (195, 145, 65)),
                ("MCAmiga",     "MCAmiga",          (75, 125, 170)),
                ("Scout",       "Scout.os3",        (165, 80, 80)),
                ("AmigaMARK",   "AmigaMARK",        (185, 95, 85)),
                ("MysticView",  "MysticView",       (150, 85, 165)),
                ("AmiDraw",     "AmiDraw",          (140, 110, 190)),
                ("HippoPlayer", "HippoPlayer/HiP",  (195, 105, 55)),
                ("AmiFire",     "AmiFire",          (200, 90, 60)),
            ]
            _aminet_dst_root = os.path.join(sys_dir, "AminetApps")
            os.makedirs(_aminet_dst_root, exist_ok=True)
            if not os.path.isfile(os.path.join(sys_dir, "AminetApps.info")):
                with open(os.path.join(sys_dir, "AminetApps.info"), "wb") as _f:
                    _f.write(_build_info_bytes(2, (165, 110, 65), drawer_pos=(120, 80, 560, 340)))
            _sys_libs = os.path.join(sys_dir, "Libs")
            _sys_mui = os.path.join(sys_dir, "MUI", "Libs", "mui")
            _sys_fonts = os.path.join(sys_dir, "Fonts")
            os.makedirs(_sys_libs, exist_ok=True)
            os.makedirs(_sys_mui, exist_ok=True)
            os.makedirs(_sys_fonts, exist_ok=True)
            _existing_libs = {f.lower() for f in os.listdir(_sys_libs)}
            _existing_mui = {f.lower() for f in os.listdir(_sys_mui)}
            _existing_fonts = {f.lower() for f in os.listdir(_sys_fonts)}
            _am_cnt = 0
            _am_libs = 0
            _am_mui = 0
            _am_fonts = 0
            for _app_name, _exe_rel, _col in _aminet_meta:
                _sdir = os.path.join(_aminet_src, _app_name)
                if not os.path.isdir(_sdir):
                    continue
                _ddir = os.path.join(_aminet_dst_root, _app_name)
                copy_tree_symlinks(_sdir, _ddir)
                _dicon = os.path.join(_aminet_dst_root, f"{_app_name}.info")
                if not os.path.isfile(_dicon):
                    with open(_dicon, "wb") as _f:
                        _f.write(_build_info_bytes(2, _col, drawer_pos=(130, 85, 520, 320)))
                _exe_path = os.path.join(_ddir, _exe_rel)
                if os.path.isfile(_exe_path):
                    os.chmod(_exe_path, 0o755)
                    if not os.path.isfile(f"{_exe_path}.info"):
                        with open(f"{_exe_path}.info", "wb") as _f:
                            _f.write(_build_info_bytes(3, _col))
                # Copy any bundled helper .library (OS2+/non-1.3, plus gadget.library v39 from AmigaBase/libs13)
                # and MUI .mcc/.mcp without overwriting system files
                for _dr, _, _fns in os.walk(_ddir):
                    _rel_dr = os.path.relpath(_dr, _ddir).replace("\\", "/").lower()
                    _is_13 = ("libs13" in _rel_dr or "/13" in _rel_dr or _rel_dr.endswith("13"))
                    for _fn in _fns:
                        _fp = os.path.join(_dr, _fn)
                        _fl = _fn.lower()
                        if _is_13 and _fl != "gadget.library":
                            continue
                        if _fl.endswith(".library"):
                            if _fl not in _existing_libs:
                                shutil.copy2(_fp, os.path.join(_sys_libs, _fn))
                                _existing_libs.add(_fl)
                                _am_libs += 1
                        elif _fl.endswith((".mcc", ".mcp")):
                            if _fl not in _existing_mui:
                                shutil.copy2(_fp, os.path.join(_sys_mui, _fn))
                                _existing_mui.add(_fl)
                                _am_mui += 1
                # Copy any bundled Fonts/ directory contents (non-clobbering) into SYS:Fonts/
                for _froot in os.listdir(_ddir):
                    if _froot.lower() == "fonts":
                        _fdir = os.path.join(_ddir, _froot)
                        if os.path.isdir(_fdir):
                            for _fe in os.listdir(_fdir):
                                if _fe.lower() in _existing_fonts:
                                    continue
                                _fsrc = os.path.join(_fdir, _fe)
                                _fdst = os.path.join(_sys_fonts, _fe)
                                if os.path.isdir(_fsrc):
                                    copy_tree_symlinks(_fsrc, _fdst)
                                    _existing_fonts.add(_fe.lower())
                                    _am_fonts += 1
                                elif os.path.isfile(_fsrc):
                                    shutil.copy2(_fsrc, _fdst)
                                    _existing_fonts.add(_fe.lower())
                                    _am_fonts += 1
                _am_cnt += 1
            if _am_cnt:
                print(f"[mkusbimg] Staged {_am_cnt} Aminet apps -> SYS:AminetApps/ (+{_am_libs} libs, +{_am_mui} MUI classes, +{_am_fonts} font entries, 0 B in ROM)")
        rexx_dir = os.path.join(sys_dir, "REXX")
        os.makedirs(rexx_dir, exist_ok=True)
        with open(os.path.join(rexx_dir, "aixasm_demo.rexx"), "w", encoding="utf-8", newline="\n") as rf:
            rf.write(
                "/* AmI x64 Asm 1.0 ARexx Automation Demo */\n"
                "OPTIONS RESULTS\n"
                "IF SHOW('P', 'AIXASM.1') THEN DO\n"
                "  ADDRESS 'AIXASM.1'\n"
                "  'STATUS'; SAY 'AmI x64 Asm status:' RESULT\n"
                "  'ASSEMBLE'; SAY 'Assemble:' RESULT\n"
                "  'PROFILE'; SAY 'Profile:' RESULT\n"
                "  'AISEARCH 68060 pOEP pairing'; SAY 'AI:' RESULT\n"
                "END\n"
                "ELSE DO\n"
                "  ADDRESS COMMAND\n"
                "  '/usr/bin/aixasm --rexx-cmd \"STATUS\"'; SAY 'AmI x64 Asm status:' RESULT\n"
                "  '/usr/bin/aixasm --rexx-cmd \"ASSEMBLE\"'; SAY 'Assemble:' RESULT\n"
                "  '/usr/bin/aixasm --rexx-cmd \"PROFILE\"'; SAY 'Profile:' RESULT\n"
                "  '/usr/bin/aixasm --rexx-cmd \"AISEARCH 68060 pOEP pairing\"'; SAY 'AI:' RESULT\n"
                "END\n"
                "EXIT 0\n"
            )
        # Stage all 10 PDF manuals + catalog.txt for AmI x64 Help & AmigaPDF
        _repo_root_pdf = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        pdf_src_dir = os.path.join(_repo_root_pdf, "docs", "pdf")
        if os.path.isdir(pdf_src_dir):
            pdf_dst_dir = os.path.join(sys_dir, "Documentation", "PDF")
            os.makedirs(pdf_dst_dir, exist_ok=True)
            pdf_cnt = 0
            for pfn in sorted(os.listdir(pdf_src_dir)):
                if pfn.endswith(".pdf") or pfn == "catalog.txt":
                    shutil.copy2(os.path.join(pdf_src_dir, pfn), os.path.join(pdf_dst_dir, pfn))
                    if pfn.endswith(".pdf"):
                        pdf_cnt += 1
            print(f"[mkusbimg] Staged {pdf_cnt} PDF manuals + catalog.txt -> SYS:Documentation/PDF/")
        gd_bin = os.path.join(build_dir, "gdrived")
        if os.path.isfile(gd_bin):
            gd_dst = os.path.join(sys_dir, "usr", "sbin", "gdrived")
            os.makedirs(os.path.dirname(gd_dst), exist_ok=True)
            shutil.copy2(gd_bin, gd_dst)
            os.chmod(gd_dst, 0o755)
            print(f"[mkusbimg] Staged /usr/sbin/gdrived ({os.path.getsize(gd_bin) // 1024} KiB)")

        repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        bpc_bin = os.path.join(build_dir, "bpc")
        bp_ide_bin = os.path.join(build_dir, "bp")
        if os.path.isfile(bpc_bin):
            ub = os.path.join(sys_dir, "usr", "bin")
            os.makedirs(ub, exist_ok=True)
            shutil.copy2(bpc_bin, os.path.join(ub, "bpc"))
            os.chmod(os.path.join(ub, "bpc"), 0o755)
            for sym_nm in ["tpc", "fpc"]:
                sp = os.path.join(ub, sym_nm)
                if os.path.lexists(sp):
                    os.unlink(sp)
                os.symlink("bpc", sp)
            print(f"[mkusbimg] Staged /usr/bin/bpc (+ tpc, fpc symlinks, {os.path.getsize(bpc_bin) // 1024} KiB)")
        if os.path.isfile(bp_ide_bin):
            ub = os.path.join(sys_dir, "usr", "bin")
            os.makedirs(ub, exist_ok=True)
            shutil.copy2(bp_ide_bin, os.path.join(ub, "bp"))
            os.chmod(os.path.join(ub, "bp"), 0o755)
            fp_sym = os.path.join(ub, "fp")
            if os.path.lexists(fp_sym):
                os.unlink(fp_sym)
            os.symlink("bp", fp_sym)
            print(f"[mkusbimg] Staged /usr/bin/bp (+ fp symlink, {os.path.getsize(bp_ide_bin) // 1024} KiB)")
        bp7_dst = os.path.join(sys_dir, "usr", "share", "bp7")
        bp7_lib_dst = os.path.join(bp7_dst, "lib")
        os.makedirs(bp7_lib_dst, exist_ok=True)
        for lib_nm in ["libbp7rtl_amiga.a", "libbp7rtl_posix.a", "libbp7sdk_amiga.a", "libbp7sdk_posix.a"]:
            lp = os.path.join(build_dir, lib_nm)
            if os.path.isfile(lp):
                shutil.copy2(lp, os.path.join(bp7_lib_dst, lib_nm))
        for sub_nm in ["include", "units", "examples"]:
            sd = os.path.join(repo_root, "pascal", sub_nm)
            if os.path.isdir(sd):
                copy_tree_symlinks(sd, os.path.join(bp7_dst, sub_nm))

        # Size PFS3 partition AFTER populating sys_dir (sysroot + wb_assets + SYS:NDK)
        sr_mb = dir_size_mb(sys_dir)
        raw_mb = max(96, int(math.ceil(sr_mb * 1.45)) + 64)
        sys_mb = ((raw_mb + 15) // 16) * 16
        sys_secs = sys_mb * 2048
        total_mb = 2 + esp_mb + sys_mb + 2
        print(f"[mkusbimg] Total populated sys_dir: {sr_mb:.1f} MiB -> PFS3 partition {sys_mb} MiB (image {total_mb} MiB)")

        # 3. Assemble final GPT USB disk image
        with open(out_img, "wb") as f:
            f.truncate(total_mb * 1024 * 1024)
        subprocess.check_call([
            "sgdisk", "-o",
            "-n", f"1:{esp_lba}:+{esp_mb}M", "-t", "1:EF00", "-c", "1:ESP",
            "-n", f"2:{sys_lba}:+{sys_mb}M", "-t", "2:8300", "-c", "2:AmigaSys",
            out_img
        ], stdout=subprocess.DEVNULL)
        with open(out_img, "r+b") as out, open(esp_img, "rb") as src:
            out.seek(esp_lba * 512)
            out.write(src.read())

        # Format & populate PFS3 partition 2 directly inside the GPT disk image!
        mk_res = subprocess.run([
            fs_tool, "mkpfs3", out_img, str(sys_lba), str(sys_secs), "AmigaSys", sys_dir
        ], capture_output=True, text=True)
        if mk_res.stdout:
            print(mk_res.stdout, end="")
        if mk_res.stderr:
            print(mk_res.stderr, end="")
        if mk_res.returncode != 0 or "error: create failed" in (mk_res.stdout + mk_res.stderr):
            raise RuntimeError("mkpfs3 failed or ran out of inodes!")
    print(f"Built bootable GPT UEFI USB image: {out_img} ({os.path.getsize(out_img) // (1024*1024)} MiB)")

if __name__ == "__main__":
    main()
