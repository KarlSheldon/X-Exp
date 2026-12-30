#!/usr/bin/env python3
"""
Builds and adapts SYS:NDK into <out_stage_dir> from:
  - Cached Google Drive DevKits (NDK3.2R4.lha, NDK39.lha, Warp3D-4.2a.lha,
    Installer-43_3.lha, NSDPatch43_20.lha) in <repo>/build/ndk_sources/
    (copied from /tmp/devkits_inspect/ if present, downloaded via gdrive only if missing)
  - AmigaSDK-gcc (all 35 flexcat/*.sd templates, SDI_*.h, extra OS3 SDK headers/FDs/SFDs)
  - Clean-room AmigaOS68k extension headers (ndk/include_ext/)
  - Clean-room tools & runtime (FlexCat, elf2hunk, ndk-gcc, crt0_amiga.o, libamiga.a,
    libamiga_elf.a, amiga_hunk.ld)
  - Regenerates ALL Include_H/inline/*.h, Include_H/proto/*.h, and Include_I/lvo/*_lib.i
    from SFD/*.sfd calling __amiga_lvo_call() for upstream GNU GCC 13.3.0 compatibility!
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile

DEVKITS_DRIVE_IDS = {
    "NDK3.2R4.lha":       "17Ps5iaOJaSvAtPCPqErffQ1KlJ_6RCUP",
    "NDK39.lha":          "1ob7-MTUT2BHyZah0IvsZsT8VQuo6C6r6",
    "Warp3D-4.2a.lha":    "1MfUZxGpM9MLCnsjIlYw4zrDQnHbufN1S",
    "Installer-43_3.lha": "1Yheo3WZ6QGynpKBm0gW2T3nwrxnYU1p0",
    "NSDPatch43_20.lha":  "1FHf4kOktrCE3IaOxX283o6U_bmpasm_K",
}

REG_MAP = {
    "d0": 0, "d1": 1, "d2": 2, "d3": 3, "d4": 4, "d5": 5, "d6": 6, "d7": 7,
    "a0": 8, "a1": 9, "a2": 10, "a3": 11, "a4": 12, "a5": 13,
}

REG_TOKEN_RE = re.compile(r"^[dDaA][0-7](?:[-/][dDaA][0-7])?$")
FUNC_SIG_RE = re.compile(r"^(.*?)\b([A-Za-z_][A-Za-z0-9_]*)\s*\((.*)\)\s*\(([^)]*)\)\s*$")
C_KEYWORDS = {"void", "const", "struct", "unsigned", "signed", "long", "short", "char", "int", "float", "double", "static", "inline", "extern"}


def copy_missing_tree(src, dst):
    if not os.path.isdir(src):
        return
    for root, dirs, files in os.walk(src):
        rel = os.path.relpath(root, src)
        droot = dst if rel == "." else os.path.join(dst, rel)
        os.makedirs(droot, exist_ok=True)
        for fn in files:
            sp = os.path.join(root, fn)
            dp = os.path.join(droot, fn)
            if not os.path.exists(dp):
                shutil.copy2(sp, dp)


def copy_overwrite_tree(src, dst):
    if not os.path.isdir(src):
        return
    for root, dirs, files in os.walk(src):
        rel = os.path.relpath(root, src)
        droot = dst if rel == "." else os.path.join(dst, rel)
        os.makedirs(droot, exist_ok=True)
        for fn in files:
            shutil.copy2(os.path.join(root, fn), os.path.join(droot, fn))


def ensure_sources(cache_dir):
    os.makedirs(cache_dir, exist_ok=True)
    tmp_cache = "/tmp/devkits_inspect"
    for name, file_id in DEVKITS_DRIVE_IDS.items():
        dst = os.path.join(cache_dir, name)
        if os.path.isfile(dst) and os.path.getsize(dst) > 1000:
            continue
        src_tmp = os.path.join(tmp_cache, name)
        if os.path.isfile(src_tmp) and os.path.getsize(src_tmp) > 1000:
            print(f"[build_ndk] Caching {name} from {src_tmp}")
            shutil.copy2(src_tmp, dst)
        else:
            print(f"[build_ndk] Downloading {name} from Google Drive...")
            subprocess.check_call(["gdrive", "readonly", "download", file_id, "--out", dst])

    amigasdk_dir = os.path.join(cache_dir, "amigasdk_extract")
    marker = os.path.join(amigasdk_dir, "amigaos3", "sdk", "lib", "flexcat", "C_h.sd")
    if not os.path.isfile(marker):
        os.makedirs(amigasdk_dir, exist_ok=True)
        tmp_repo = "/tmp/amigasdk_inspect"
        if not os.path.isdir(os.path.join(tmp_repo, ".git")):
            print("[build_ndk] Cloning AmigaSDK-gcc (shallow, --no-checkout)...")
            subprocess.check_call([
                "git", "clone", "--depth", "1", "--no-checkout",
                "https://github.com/sacredbanana/AmigaSDK-gcc.git", tmp_repo
            ])
        print("[build_ndk] Extracting FlexCat templates and OS3 SDK headers from AmigaSDK-gcc...")
        tar_p = os.path.join(cache_dir, "amigasdk_subset.tar")
        with open(tar_p, "wb") as tf:
            subprocess.check_call([
                "git", "-C", tmp_repo, "archive", "HEAD",
                "amigaos3/sdk/lib/flexcat",
                "amigaos3/sdk/m68k-amigaos/include",
                "amigaos3/sdk/m68k-amigaos/fd",
                "amigaos3/sdk/m68k-amigaos/sfd",
            ], stdout=tf)
        with tarfile.open(tar_p, "r") as tr:
            tr.extractall(amigasdk_dir)
        os.remove(tar_p)


def extract_lha(lha_path, out_dir):
    if os.path.isdir(out_dir) and any(os.scandir(out_dir)):
        return
    os.makedirs(out_dir, exist_ok=True)
    subprocess.check_call(["7z", "x", "-y", f"-o{out_dir}", lha_path], stdout=subprocess.DEVNULL)


def split_top_level_commas(s):
    parts = []
    cur = []
    depth = 0
    for ch in s:
        if ch == "(":
            depth += 1
        elif ch == ")" and depth > 0:
            depth -= 1
        elif ch == "," and depth == 0:
            parts.append("".join(cur).strip())
            cur = []
            continue
        cur.append(ch)
    tail = "".join(cur).strip()
    if tail:
        parts.append(tail)
    return parts


def sanitize_param(p, idx):
    p = p.strip()
    if p == "...":
        return ("...", "...", True)
    if not p or p.lower() == "void":
        return None
    # Function pointer parameter: Ret (*name)(...)
    m_fp = re.match(r"^(.*\(\s*\*\s*)([A-Za-z_][A-Za-z0-9_]*)(\s*\)\s*\(.*\))$", p)
    if m_fp:
        nm = m_fp.group(2)
        if nm in C_KEYWORDS:
            nm = f"_fp{idx}"
            p = f"{m_fp.group(1)}{nm}{m_fp.group(3)}"
        return (p, nm, False)
    m_fp_anon = re.match(r"^(.*\(\s*\*\s*)(\)\s*\(.*\))$", p)
    if m_fp_anon:
        nm = f"_fp{idx}"
        return (f"{m_fp_anon.group(1)}{nm}{m_fp_anon.group(2)}", nm, False)
    # Normal parameter: strip trailing array [] if present for name
    m = re.match(r"^(.*\b)([A-Za-z_][A-Za-z0-9_]*)\s*(\[[^\]]*\])?$", p)
    if m:
        nm = m.group(2)
        if nm in C_KEYWORDS:
            nm = f"_a{idx}"
            return (f"{p} {nm}", nm, False)
        return (p, nm, False)
    nm = f"_a{idx}"
    return (f"{p} {nm}", nm, False)


def parse_sfd(sfd_path):
    with open(sfd_path, "r", encoding="latin-1", errors="replace") as f:
        raw_lines = f.read().splitlines()

    base_name = None
    base_type = "struct Library *"
    lib_name = ""
    includes = []
    bias = 30
    is_private = False
    is_varargs = False
    is_alias = False
    entries = []  # list of dicts

    i = 0
    while i < len(raw_lines):
        line = raw_lines[i].strip()
        i += 1
        if not line or line.startswith("*") or line.startswith(";"):
            continue
        if line.startswith("=="):
            toks = line.split(None, 1)
            cmd = toks[0].lower()
            arg = toks[1].strip() if len(toks) > 1 else ""
            if cmd == "==base":
                base_name = arg.lstrip("_").strip()
            elif cmd == "==basetype":
                base_type = arg.strip()
            elif cmd == "==libname":
                lib_name = arg.strip()
            elif cmd == "==include":
                includes.append(arg.strip())
            elif cmd == "==bias":
                try:
                    bias = int(arg, 0)
                except ValueError:
                    pass
            elif cmd == "==reserve":
                try:
                    bias += 6 * int(arg, 0)
                except ValueError:
                    pass
            elif cmd == "==private":
                is_private = True
            elif cmd == "==public":
                is_private = False
            elif cmd == "==varargs":
                is_varargs = True
            elif cmd == "==alias":
                is_alias = True
            elif cmd == "==end":
                break
            continue

        # Accumulate multi-line function signature until it ends with register list (...)
        sig = line
        while i < len(raw_lines):
            m_end = FUNC_SIG_RE.match(sig)
            if m_end:
                rlist = m_end.group(4).strip()
                rtoks = [t.strip() for t in rlist.split(",") if t.strip()]
                if not rlist or all(REG_TOKEN_RE.match(t) for t in rtoks):
                    break
            nxt = raw_lines[i].strip()
            i += 1
            if not nxt or nxt.startswith("*") or nxt.startswith(";"):
                continue
            if nxt.startswith("=="):
                i -= 1
                break
            sig += " " + nxt

        m = FUNC_SIG_RE.match(sig)
        if not m:
            is_varargs = False
            is_alias = False
            continue
        ret_type = m.group(1).strip()
        fname = m.group(2).strip()
        raw_params = m.group(3).strip()
        raw_regs = m.group(4).strip()

        reg_list = [r.strip().lower() for r in raw_regs.split(",") if r.strip()]
        if any(not REG_TOKEN_RE.match(r) for r in reg_list):
            is_varargs = False
            is_alias = False
            continue

        if is_varargs:
            lvo = bias - 6 if entries else -bias
            if entries:
                lvo = entries[-1]["lvo"]
            entries.append({
                "name": fname, "ret": ret_type, "params": raw_params,
                "regs": reg_list, "lvo": lvo, "private": is_private,
                "varargs": True, "alias": False,
            })
            is_varargs = False
            is_alias = False
        elif is_alias:
            lvo = entries[-1]["lvo"] if entries else -bias
            entries.append({
                "name": fname, "ret": ret_type, "params": raw_params,
                "regs": reg_list, "lvo": lvo, "private": is_private,
                "varargs": False, "alias": True,
            })
            is_alias = False
        else:
            lvo = -bias
            bias += 6
            entries.append({
                "name": fname, "ret": ret_type, "params": raw_params,
                "regs": reg_list, "lvo": lvo, "private": is_private,
                "varargs": False, "alias": False,
            })

    if not base_name:
        stem = os.path.basename(sfd_path).replace("_lib.sfd", "").replace(".sfd", "")
        base_name = stem.capitalize() + "Base"
    return {
        "base": base_name,
        "basetype": base_type,
        "libname": lib_name,
        "includes": includes,
        "entries": entries,
    }


def gen_headers_for_sfd(stem, sfd_info, inline_dir, proto_dir, lvo_dir):
    guard = re.sub(r"[^A-Z0-9]", "_", stem.upper())
    base = sfd_info["base"]
    basetype = sfd_info["basetype"]
    includes = sfd_info["includes"]
    entries = sfd_info["entries"]

    # 1. Include_I/lvo/<stem>_lib.i
    os.makedirs(lvo_dir, exist_ok=True)
    with open(os.path.join(lvo_dir, f"{stem}_lib.i"), "w") as lf:
        lf.write(f"; Auto-generated GCC/ASM LVO equates for {sfd_info['libname'] or stem}\n")
        for e in entries:
            if not e["varargs"]:
                lf.write(f"_LVO{e['name']:<32} EQU {e['lvo']}\n")

    # 2. Include_H/inline/<stem>.h
    os.makedirs(inline_dir, exist_ok=True)
    base_macro = f"{guard}_BASE_NAME"
    inc_lines = []
    for inc in includes:
        if inc.startswith("<") or inc.startswith("\""):
            inc_lines.append(f"#include {inc}")
        else:
            inc_lines.append(f"#include <{inc}>")

    hdr = [
        f"#ifndef _INLINE_{guard}_H",
        f"#define _INLINE_{guard}_H",
        "",
        "#ifndef __EXEC_TYPES_H",
        "#include <exec/types.h>",
        "#endif",
        "#include <stdarg.h>",
        "#include <stdint.h>",
        "#include <amigaos68k/amiga_lvo.h>",
        "",
    ] + inc_lines + [
        "",
        f"#ifndef {base_macro}",
        f"#define {base_macro} {base}",
        "#endif",
        "",
    ]

    emitted = set()
    for e in entries:
        if e["private"]:
            continue
        fn = e["name"]
        if fn in emitted:
            continue
        emitted.add(fn)
        ret = e["ret"].strip()
        is_void = (ret.upper() == "VOID")
        params_raw = split_top_level_commas(e["params"])
        regs = e["regs"]
        lvo = e["lvo"]

        parsed_params = []
        has_dots = False
        for idx, pr in enumerate(params_raw):
            sp = sanitize_param(pr, idx)
            if sp is None:
                continue
            if sp[2]:
                has_dots = True
                parsed_params.append(("...", "...", True))
            else:
                parsed_params.append(sp)

        if has_dots and len(parsed_params) >= 2 and len(regs) >= len(parsed_params) - 1:
            # Build inline varargs trampoline preserving tag1 / first variadic argument
            sig_str = ", ".join(p[0] for p in parsed_params)
            last_decl, last_named, _ = parsed_params[-2]
            last_reg = regs[len(parsed_params) - 2] if len(regs) >= len(parsed_params) - 1 else regs[-1]
            is_tag_va = (
                "tag" in last_decl.lower()
                or "tag" in fn.lower()
                or fn in (
                    "BestModeID", "AHI_AllocAudio", "AHI_ControlAudio",
                    "AHI_GetAudioAttrs", "AHI_BestAudioID",
                    "AHI_AllocAudioRequest", "AHI_AudioRequest", "AHI_Play",
                )
            )
            if not is_tag_va and last_named != "dummy":
                hdr.append(f"static __attribute__((noinline)) {ret} {fn}({sig_str}) {{")
            else:
                hdr.append(f"static inline {ret} {fn}({sig_str}) {{")
            hdr.append("    unsigned long _r[14] = {0};")
            for pi in range(len(parsed_params) - 2):
                if pi >= len(regs):
                    break
                pname = parsed_params[pi][1]
                rspec = regs[pi]
                if rspec in REG_MAP:
                    hdr.append(f"    _r[{REG_MAP[rspec]}] = (unsigned long)(uintptr_t)({pname});")
            if is_tag_va:
                hdr.append("    unsigned long _tv[258];")
                hdr.append("    unsigned long _ti = 0;")
                hdr.append("    va_list _va;")
                hdr.append(f"    va_start(_va, {last_named});")
                hdr.append(f"    unsigned long _t = (unsigned long)({last_named});")
                hdr.append("    while (_ti < 256UL) {")
                hdr.append("        _tv[_ti++] = _t;")
                hdr.append("        if (_t == 0UL) break;")
                hdr.append("        _tv[_ti++] = va_arg(_va, unsigned long);")
                hdr.append("        if (_t == 2UL) break;")
                hdr.append("        _t = va_arg(_va, unsigned long);")
                hdr.append("    }")
                hdr.append("    _tv[256] = 0UL; _tv[257] = 0UL;")
                hdr.append("    va_end(_va);")
                if last_reg in REG_MAP:
                    hdr.append(f"    _r[{REG_MAP[last_reg]}] = (unsigned long)(uintptr_t)_tv;")
                if is_void:
                    hdr.append(f"    (void)__amiga_lvo_call((void *)({base_macro}), {lvo}L, _r);")
                else:
                    hdr.append(f"    unsigned long _rv = __amiga_lvo_call((void *)({base_macro}), {lvo}L, _r);")
                    if "*" in ret or ret in ("APTR", "STRPTR", "CONST_STRPTR", "Object", "Class"):
                        hdr.append(f"    return ({ret})(uintptr_t)_rv;")
                    else:
                        hdr.append(f"    return ({ret})_rv;")
            elif len(regs) == len(parsed_params) and last_named != "dummy":
                # Named params occupy regs[0..n-2]; the trailing '...' array/va_list goes in regs[-1]
                # (e.g. MUI_MakeObject(type, ...) (d0,a0) and MUI_Request(..., format, ...) (...,a2,a3))
                prev_pname = parsed_params[-2][1]
                if regs[len(parsed_params) - 2] in REG_MAP:
                    hdr.append(f"    _r[{REG_MAP[regs[len(parsed_params) - 2]]}] = (unsigned long)(uintptr_t)({prev_pname});")
                hdr.append("    va_list _va;")
                hdr.append(f"    va_start(_va, {last_named});")
                if regs[-1] in REG_MAP:
                    hdr.append(f"    _r[{REG_MAP[regs[-1]]}] = (unsigned long)(uintptr_t)_va;")
                if is_void:
                    hdr.append(f"    (void)__amiga_lvo_call((void *)({base_macro}), {lvo}L, _r);")
                    hdr.append("    va_end(_va);")
                else:
                    hdr.append(f"    unsigned long _rv = __amiga_lvo_call((void *)({base_macro}), {lvo}L, _r);")
                    hdr.append("    va_end(_va);")
                    if "*" in ret or ret in ("APTR", "STRPTR", "CONST_STRPTR", "Object", "Class"):
                        hdr.append(f"    return ({ret})(uintptr_t)_rv;")
                    else:
                        hdr.append(f"    return ({ret})_rv;")
            elif last_named != "dummy":
                if last_reg in REG_MAP:
                    hdr.append(f"    _r[{REG_MAP[last_reg]}] = (unsigned long)(uintptr_t)(&{last_named});")
                if is_void:
                    hdr.append(f"    (void)__amiga_lvo_call((void *)({base_macro}), {lvo}L, _r);")
                else:
                    hdr.append(f"    unsigned long _rv = __amiga_lvo_call((void *)({base_macro}), {lvo}L, _r);")
                    if "*" in ret or ret in ("APTR", "STRPTR", "CONST_STRPTR", "Object", "Class"):
                        hdr.append(f"    return ({ret})(uintptr_t)_rv;")
                    else:
                        hdr.append(f"    return ({ret})_rv;")
            else:
                hdr.append("    va_list _va;")
                hdr.append(f"    va_start(_va, {last_named});")
                if last_reg in REG_MAP:
                    hdr.append(f"    _r[{REG_MAP[last_reg]}] = (unsigned long)(uintptr_t)_va;")
                if is_void:
                    hdr.append(f"    (void)__amiga_lvo_call((void *)({base_macro}), {lvo}L, _r);")
                    hdr.append("    va_end(_va);")
                else:
                    hdr.append(f"    unsigned long _rv = __amiga_lvo_call((void *)({base_macro}), {lvo}L, _r);")
                    hdr.append("    va_end(_va);")
                    if "*" in ret or ret in ("APTR", "STRPTR", "CONST_STRPTR", "Object", "Class"):
                        hdr.append(f"    return ({ret})(uintptr_t)_rv;")
                    else:
                        hdr.append(f"    return ({ret})_rv;")
            hdr.append("}")
            hdr.append("")
            continue

        if has_dots:
            continue

        # Standard fixed-arity call
        if len(parsed_params) != len(regs) and not (len(parsed_params) == 0 and len(regs) == 0):
            continue
        sig_str = ", ".join(p[0] for p in parsed_params) if parsed_params else "void"
        hdr.append(f"static inline {ret} {fn}({sig_str}) {{")
        hdr.append("    unsigned long _r[14] = {0};")
        for pi, (pdecl, pname, _) in enumerate(parsed_params):
            rspec = regs[pi]
            if ("-" in rspec or "/" in rspec) and "double" in pdecl.lower():
                sep = "-" if "-" in rspec else "/"
                ra, rb = rspec.split(sep, 1)
                if ra in REG_MAP and rb in REG_MAP:
                    hdr.append(f"    union {{ double _d; unsigned long _u[2]; }} _du{pi}; _du{pi}._d = ({pname});")
                    hdr.append(f"    _r[{REG_MAP[ra]}] = _du{pi}._u[0]; _r[{REG_MAP[rb]}] = _du{pi}._u[1];")
            elif ("-" in rspec or "/" in rspec):
                sep = "-" if "-" in rspec else "/"
                ra, rb = rspec.split(sep, 1)
                if ra in REG_MAP and rb in REG_MAP:
                    hdr.append(f"    _r[{REG_MAP[ra]}] = (unsigned long)(uintptr_t)({pname});")
            elif rspec in REG_MAP:
                if "float" in pdecl.lower() and "*" not in pdecl:
                    hdr.append(f"    union {{ float _f; unsigned long _u; }} _fu{pi}; _fu{pi}._f = ({pname}); _r[{REG_MAP[rspec]}] = _fu{pi}._u;")
                else:
                    hdr.append(f"    _r[{REG_MAP[rspec]}] = (unsigned long)(uintptr_t)({pname});")
        if is_void:
            hdr.append(f"    (void)__amiga_lvo_call((void *)({base_macro}), {lvo}L, _r);")
        else:
            hdr.append(f"    unsigned long _rv = __amiga_lvo_call((void *)({base_macro}), {lvo}L, _r);")
            if ret.lower() == "double":
                hdr.append("    union { unsigned long _u[2]; double _d; } _dr; _dr._u[0] = _rv; _dr._u[1] = 0; return _dr._d;")
            elif ret.lower() == "float":
                hdr.append("    union { unsigned long _u; float _f; } _fr; _fr._u = _rv; return _fr._f;")
            elif "*" in ret or ret in ("APTR", "STRPTR", "CONST_STRPTR"):
                hdr.append(f"    return ({ret})(uintptr_t)_rv;")
            else:
                hdr.append(f"    return ({ret})_rv;")
        hdr.append("}")
        hdr.append("")

    hdr.append(f"#endif /* _INLINE_{guard}_H */")
    with open(os.path.join(inline_dir, f"{stem}.h"), "w") as hf:
        hf.write("\n".join(hdr) + "\n")

    # 3. Include_H/proto/<stem>.h
    os.makedirs(proto_dir, exist_ok=True)
    # Forward-declare struct type in basetype if pointer to struct
    fwd = ""
    ms = re.match(r"^\s*(struct\s+[A-Za-z_][A-Za-z0-9_]*)\s*\*$", basetype)
    if ms:
        fwd = f"{ms.group(1)};\n"
    proto_txt = (
        f"#ifndef PROTO_{guard}_H\n"
        f"#define PROTO_{guard}_H\n\n"
        "#ifndef EXEC_TYPES_H\n"
        "#include <exec/types.h>\n"
        "#endif\n\n"
        "#ifndef __NOLIBBASE__\n"
        f"{fwd}"
        f"extern {basetype} {base};\n"
        "#endif\n\n"
        "#if defined(_NO_INLINE)\n"
        f"#include <clib/{stem}_protos.h>\n"
        "#else\n"
        f"#include <inline/{stem}.h>\n"
        "#endif\n\n"
        f"#endif /* PROTO_{guard}_H */\n"
    )
    with open(os.path.join(proto_dir, f"{stem}.h"), "w") as pf:
        pf.write(proto_txt)


def patch_core_headers(inc_h):
    # 1. Patch exec/types.h for upstream GCC 13.3.0 & POSIX hybrid builds
    types_p = os.path.join(inc_h, "exec", "types.h")
    if os.path.isfile(types_p):
        txt = open(types_p, "r", encoding="latin-1", errors="replace").read()
        marker = "/* AMIGAOS68K_GCC13_PATCH */"
        if marker not in txt:
            patch = (
                f"\n{marker}\n"
                "#ifndef TRUE\n#define TRUE 1\n#endif\n"
                "#ifndef FALSE\n#define FALSE 0\n#endif\n"
                "#ifndef VOID\n#define VOID void\n#endif\n"
                "#ifndef CONST\n#define CONST const\n#endif\n"
                "#ifndef __stdargs\n#define __stdargs\n#endif\n"
                "#ifndef __saveds\n#define __saveds\n#endif\n"
                "#ifndef __regargs\n#define __regargs\n#endif\n"
                "#ifndef IPTR\n#define IPTR ULONG\n#endif\n"
            )
            idx = txt.rfind("#endif")
            if idx != -1:
                txt = txt[:idx] + patch + "\n" + txt[idx:]
            else:
                txt += patch
            with open(types_p, "w", encoding="latin-1") as f:
                f.write(txt)

    # 2. Patch datatypes/datatypes.h to include AmigaOS68k DataTypes v47.2 extensions
    dt_p = os.path.join(inc_h, "datatypes", "datatypes.h")
    if os.path.isfile(dt_p):
        txt = open(dt_p, "r", encoding="latin-1", errors="replace").read()
        inc_ext = "#include <amigaos68k/datatypes_ext.h>"
        if inc_ext not in txt:
            idx = txt.rfind("#endif")
            if idx != -1:
                txt = txt[:idx] + f"\n{inc_ext}\n\n" + txt[idx:]
            else:
                txt += f"\n{inc_ext}\n"
            with open(dt_p, "w", encoding="latin-1") as f:
                f.write(txt)

    # 3. Create bsdsocket inline/proto stub if missing from SFD set
    bsdsock_proto = os.path.join(inc_h, "proto", "bsdsocket.h")
    if not os.path.isfile(bsdsock_proto):
        with open(bsdsock_proto, "w") as f:
            f.write(
                "#ifndef PROTO_BSDSOCKET_H\n#define PROTO_BSDSOCKET_H\n"
                "#include <exec/types.h>\n#include <amigaos68k/amiga_lvo.h>\n"
                "#ifndef __NOLIBBASE__\nextern struct Library *SocketBase;\n#endif\n"
                "#endif\n"
            )


def run_header_selftest(stage_dir, m68k_gcc):
    if not m68k_gcc or not shutil.which(m68k_gcc):
        print(f"[build_ndk] Skipping GCC self-test ({m68k_gcc} not found)")
        return
    test_headers = [
        "exec", "dos", "intuition", "graphics", "utility", "datatypes",
        "icon", "diskfont", "gadtools", "asl", "commodities", "amigaguide",
        "locale", "keymap", "iffparse", "layers", "workbench", "rexxsyslib",
        "bullet", "expansion", "timer", "mathieeedoubbas", "bsdsocket",
        "cybergraphics", "Picasso96", "Picasso96API", "ahi", "ahi_sub", "camd",
        "scanner", "colorwheel", "arexx", "muimaster", "highmem", "ribbon",
    ]
    inc_h = os.path.join(stage_dir, "Include_H")
    lines = ["#include <amiga_compiler.h>"]
    for h in test_headers:
        if os.path.isfile(os.path.join(inc_h, "proto", f"{h}.h")):
            lines.append(f"#include <proto/{h}.h>")
    lines += [
        "#include <cybergraphx/cybergraphics.h>",
        "#include <libraries/Picasso96.h>",
        "#include <libraries/ribbon.h>",
        "#include <devices/ahi.h>",
        "#include <libraries/ahi_sub.h>",
        "#include <libraries/mui.h>",
        "#include <mui/NList_mcc.h>",
        "#include <mui/TextEditor_mcc.h>",
        "#include <mui/TheBar_mcc.h>",
        "#include <mui/BetterString_mcc.h>",
        "#include <mui/Busy_mcc.h>",
        "#include <mui/Lamp_mcc.h>",
        "#include <mui/Urltext_mcc.h>",
        "#include <mui/Aboutbox_mcc.h>",
        "#include <amigaos68k/highmem.h>",
        "#include <amigaos68k/amiga_lvo.h>",
        "#include <amigaos68k/datatypes_ext.h>",
        "#include <amigaos68k/mount_container.h>",
        "#include <amigaos68k/printer_pdf.h>",
        "#include <amigaos68k/printer_vendors.h>",
        "#include <amigaos68k/scanner_vendors.h>",
        "#include <amigaos68k/midi_usb.h>",
        "#include <amigaos68k/plugin.h>",
        "#include <amigaos68k/kmod.h>",
        "#include <amigaos68k/vesa.h>",
        "#include <amigaos68k/posix_bridge.h>",
        "int _ndk_selftest(void) { return (int)GID_DISKIMAGE; }",
    ]
    with tempfile.NamedTemporaryFile("w", suffix=".c", delete=False) as tf:
        tf.write("\n".join(lines) + "\n")
        tc = tf.name
    try:
        cmd = [
            m68k_gcc, "-m68060", "-std=gnu11", "-Wall", "-Wextra",
            "-Wno-unused-function", "-Wno-unused-parameter", "-Wno-incompatible-pointer-types",
            "-fsyntax-only", f"-I{inc_h}", tc
        ]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            print("[build_ndk] GCC header self-test FAILED!\n" + res.stderr, file=sys.stderr)
            sys.exit(1)
        print(f"[build_ndk] GCC 13.3.0 header self-test PASSED ({len(test_headers)}+ core proto headers, 0 errors)")
    finally:
        os.unlink(tc)


def md_to_amigaguide(md_text, db_name, title, back_link="INDEX.guide/MAIN"):
    out = [
        f"@database {db_name}",
        f"@node MAIN \"{title}\"",
        f"  @{{\"Back to NDK Index\" link {back_link}}}",
        "",
    ]
    for line in md_text.splitlines():
        if line.startswith("# "):
            out.append(line[2:].upper())
            out.append("=" * len(line[2:]))
        elif line.startswith("## "):
            out.append("")
            out.append(line[3:])
            out.append("-" * len(line[3:]))
        elif line.startswith("### "):
            out.append(f"[{line[4:]}]")
        else:
            out.append(line.replace("@", "@@"))
    out.append("")
    out.append("@endnode")
    return "\n".join(out) + "\n"


def stage_docs(repo_root, stage_dir):
    docs_out = os.path.join(stage_dir, "Docs")
    os.makedirs(docs_out, exist_ok=True)
    doc_map = [
        ("DEVELOPER_GUIDE.md",       "DeveloperGuide.guide",       "AmigaOS68k Developer Guide"),
        ("API_REFERENCE.md",         "APIReference.guide",         "AmigaOS68k API Reference"),
        ("DRIVERS_AND_PLUGINS.md",   "DriversAndPlugins.guide",    "Drivers, Plugins & Filesystems"),
        ("PRINTER_DRIVERS.md",       "PrinterDrivers.guide",       "Epson/HP/Canon Printers & Preview"),
        ("MIDI_DRIVER.md",           "MidiDriver.guide",           "USB-MIDI 1.0, CAMD & MIDI DataType"),
        ("SCANNER_DRIVERS.md",       "ScannerDrivers.guide",       "Canon/HP/Epson USB & WiFi Scanners"),
        ("MUI_GUIDE.md",             "MUI.guide",                  "MUI 3.8/5 Clean-Room Guide"),
        ("HIGH_MEMORY.md",           "HighMemory.guide",           "Extended PC Memory, Banks & RAD"),
        ("GDRIVE_CONNECTOR.md",      "GDriveConnector.guide",      "Google Drive System Disk Connector"),
        ("PASCAL_GUIDE.md",          "PascalGuide.guide",          "Borland Pascal 7 & Free Pascal Guide"),
        ("WEB_BROWSER_AND_SCRIPTING.md", "WebBrowser.guide",       "AmigaWeb, AmigaWork & Web DataTypes"),
        ("TOOLCHAIN_AND_TESTING.md", "ToolchainAndTesting.guide",  "Toolchain, FlexCat & Testing"),
    ]
    present = []
    for md_name, ag_name, title in doc_map:
        src = os.path.join(repo_root, "docs", md_name)
        if os.path.isfile(src):
            shutil.copy2(src, os.path.join(docs_out, md_name))
            with open(src, "r", encoding="utf-8", errors="replace") as f:
                md_txt = f.read()
            with open(os.path.join(docs_out, ag_name), "w", encoding="utf-8") as gf:
                gf.write(md_to_amigaguide(md_txt, ag_name, title))
            present.append((ag_name, title))

    idx_lines = [
        "@database INDEX.guide",
        "@node MAIN \"AmigaOS68k Native Development Kit (NDK 3.2R4 + GNU GCC 13.3.0)\"",
        "AmigaOS68k Clean-Room MC68060 OS — Native & Cross Development Kit",
        "================================================================",
        "",
        "Assigns: NDK: (SYS:NDK), INCLUDE: (NDK:Include_H), AUTODOCS: (NDK:Autodocs)",
        "Tools:   ndk-gcc (Hunk & --posix ELF), elf2hunk, FlexCat",
        "",
        "OS Developer Documentation:",
    ]
    for ag_name, title in present:
        idx_lines.append(f"  @{{\"{title}\" link {ag_name}/MAIN}}")
    idx_lines += [
        "",
        "SDK Reference & Examples:",
        "  NDK:Include_H/          GNU GCC 13.3.0 adapted headers & inline/*.h",
        "  NDK:Include_I/lvo/      MC68060 assembly _LVO equates",
        "  NDK:Autodocs/AG/        AmigaOS 3.2R4 Autodocs (AmigaGuide)",
        "  NDK:FlexCat/            35 FlexCat .sd source description templates",
        "  NDK:Examples/AmigaOS68k/ 13 compilable Hunk & POSIX-hybrid examples",
        "  NDK:Docs/DevKits/       Warp3D, Installer & NSDPatch documentation",
        "@endnode",
    ]
    with open(os.path.join(docs_out, "INDEX.guide"), "w", encoding="utf-8") as f:
        f.write("\n".join(idx_lines) + "\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo-root", required=True)
    ap.add_argument("--stage-dir", required=True)
    ap.add_argument("--build-dir", default="")
    ap.add_argument("--m68k-gcc", default="m68k-linux-gnu-gcc")
    ap.add_argument("--skip-selftest", action="store_true")
    args = ap.parse_args()

    repo = os.path.abspath(args.repo_root)
    stage = os.path.abspath(args.stage_dir)
    cache = os.path.join(repo, "build", "ndk_sources")
    ensure_sources(cache)

    ex_root = os.path.join(cache, "extracted")
    n32 = os.path.join(ex_root, "ndk32")
    n39 = os.path.join(ex_root, "ndk39")
    w3d = os.path.join(ex_root, "warp3d")
    inst = os.path.join(ex_root, "installer")
    nsd = os.path.join(ex_root, "nsdpatch")
    extract_lha(os.path.join(cache, "NDK3.2R4.lha"), n32)
    extract_lha(os.path.join(cache, "NDK39.lha"), n39)
    extract_lha(os.path.join(cache, "Warp3D-4.2a.lha"), w3d)
    extract_lha(os.path.join(cache, "Installer-43_3.lha"), inst)
    extract_lha(os.path.join(cache, "NSDPatch43_20.lha"), nsd)

    if os.path.isdir(stage):
        shutil.rmtree(stage)
    for sub in ["Include_H", "Include_I", "Autodocs", "FD", "SFD", "Lib", "Tools",
                "FlexCat", "Docs/DevKits", "Examples/AmigaOS68k"]:
        os.makedirs(os.path.join(stage, sub), exist_ok=True)

    # 1. Core NDK 3.2R4
    for sub in ["Include_H", "Include_I", "Autodocs", "FD", "SFD"]:
        copy_overwrite_tree(os.path.join(n32, sub), os.path.join(stage, sub))
    if os.path.isdir(os.path.join(n32, "Examples")):
        copy_missing_tree(os.path.join(n32, "Examples"), os.path.join(stage, "Examples", "NDK32"))
    # SANA / Roadshow TCP-IP headers & docs if present
    for d in os.listdir(n32):
        if "sana" in d.lower() or "roadshow" in d.lower() or "tcp" in d.lower():
            dp = os.path.join(n32, d)
            if os.path.isdir(dp):
                copy_missing_tree(dp, os.path.join(stage, "Docs", "DevKits", d))

    # 2. NDK 3.9 Tutorials & missing docs/headers
    for root, dirs, _ in os.walk(n39):
        for dn in dirs:
            if dn.lower() == "tutorials":
                copy_missing_tree(os.path.join(root, dn), os.path.join(stage, "Docs", "DevKits", "NDK39_Tutorials"))

    # 3. Warp3D / Installer / NSDPatch docs & headers (no legacy binaries)
    for root, _, files in os.walk(w3d):
        rel = os.path.relpath(root, w3d)
        if "include" in rel.lower():
            for fn in files:
                if fn.endswith(".h"):
                    copy_missing_tree(root, os.path.join(stage, "Include_H"))
                    break
        for fn in files:
            if fn.endswith((".doc", ".guide", ".txt", ".readme")):
                dst = os.path.join(stage, "Docs", "DevKits", "Warp3D")
                os.makedirs(dst, exist_ok=True)
                shutil.copy2(os.path.join(root, fn), os.path.join(dst, fn))
    for label, src_d in [("Installer", inst), ("NSDPatch", nsd)]:
        dst = os.path.join(stage, "Docs", "DevKits", label)
        os.makedirs(dst, exist_ok=True)
        for root, _, files in os.walk(src_d):
            for fn in files:
                if fn.endswith((".guide", ".doc", ".txt", ".readme")):
                    shutil.copy2(os.path.join(root, fn), os.path.join(dst, fn))

    # 4. AmigaSDK-gcc: ALL 35 FlexCat templates + SDI_*.h + extra OS3 headers/FDs/SFDs
    asdk = os.path.join(cache, "amigasdk_extract", "amigaos3", "sdk")
    fc_src = os.path.join(asdk, "lib", "flexcat")
    copy_overwrite_tree(fc_src, os.path.join(stage, "FlexCat"))
    copy_overwrite_tree(fc_src, os.path.join(stage, "Lib", "flexcat"))
    asdk_inc = os.path.join(asdk, "m68k-amigaos", "include")
    for extra_dir in ["SDI_compiler.h", "SDI_hook.h", "SDI_interrupt.h", "SDI_lib.h",
                      "SDI_misc.h", "SDI_stdarg.h", "cybergraphx", "cybergraphics",
                      "mui", "guigfx", "render", "mmu", "warp3d"]:
        sp = os.path.join(asdk_inc, extra_dir)
        dp = os.path.join(stage, "Include_H", extra_dir)
        if os.path.isfile(sp):
            shutil.copy2(sp, dp)
        elif os.path.isdir(sp):
            copy_missing_tree(sp, dp)
    tt_hdr = os.path.join(asdk_inc, "libraries", "ttengine.h")
    if os.path.isfile(tt_hdr):
        os.makedirs(os.path.join(stage, "Include_H", "libraries"), exist_ok=True)
        shutil.copy2(tt_hdr, os.path.join(stage, "Include_H", "libraries", "ttengine.h"))
    for rel_hdr in [
        ("devices", "ahi.h"),
        ("libraries", "ahi_sub.h"),
        ("clib", "ahi_protos.h"),
        ("clib", "ahi_sub_protos.h"),
        ("clib", "cybergraphics_protos.h"),
        ("clib", "Picasso96_protos.h"),
        ("clib", "camd_protos.h"),
        ("midi", "camd.h"),
        ("midi", "camdbase.h"),
        ("midi", "mididefs.h"),
        ("midi", "midiprefs.h"),
        ("libraries", "mui.h"),
        ("clib", "muimaster_protos.h"),
    ]:
        sp = os.path.join(asdk_inc, *rel_hdr)
        dp = os.path.join(stage, "Include_H", *rel_hdr)
        if os.path.isfile(sp):
            os.makedirs(os.path.dirname(dp), exist_ok=True)
            shutil.copy2(sp, dp)
    copy_missing_tree(os.path.join(asdk, "m68k-amigaos", "fd"), os.path.join(stage, "FD"))
    copy_missing_tree(os.path.join(asdk, "m68k-amigaos", "sfd"), os.path.join(stage, "SFD"))

    # 5. Clean-room AmigaOS68k extension headers & SFDs (overlay on top)
    copy_overwrite_tree(os.path.join(repo, "ndk", "include_ext"), os.path.join(stage, "Include_H"))
    sfd_ext_dir = os.path.join(repo, "ndk", "sfd_ext")
    if os.path.isdir(sfd_ext_dir):
        dst_sfd_dir = os.path.join(stage, "SFD")
        os.makedirs(dst_sfd_dir, exist_ok=True)
        for fn in sorted(os.listdir(sfd_ext_dir)):
            if not fn.lower().endswith(".sfd"):
                continue
            ext_stem = fn[:-4]
            if ext_stem.lower().endswith("_lib"):
                ext_stem = ext_stem[:-4]
            for existing in list(os.listdir(dst_sfd_dir)):
                if not existing.lower().endswith(".sfd"):
                    continue
                ex_stem = existing[:-4]
                if ex_stem.lower().endswith("_lib"):
                    ex_stem = ex_stem[:-4]
                if ex_stem.lower() == ext_stem.lower():
                    os.unlink(os.path.join(dst_sfd_dir, existing))
            shutil.copy2(os.path.join(sfd_ext_dir, fn), os.path.join(dst_sfd_dir, fn))

    # 6. Regenerate GCC 13.3.0-compatible inline/*.h, proto/*.h, Include_I/lvo/*_lib.i from ALL SFDs
    sfd_dir = os.path.join(stage, "SFD")
    inline_dir = os.path.join(stage, "Include_H", "inline")
    proto_dir = os.path.join(stage, "Include_H", "proto")
    lvo_dir = os.path.join(stage, "Include_I", "lvo")
    # Remove legacy Bebbo reg-asm inline headers before regenerating
    if os.path.isdir(inline_dir):
        shutil.rmtree(inline_dir)
    os.makedirs(inline_dir, exist_ok=True)

    sfd_count = 0
    for fn in sorted(os.listdir(sfd_dir)):
        if not fn.lower().endswith(".sfd"):
            continue
        stem = fn[:-4]
        if stem.lower().endswith("_lib"):
            stem = stem[:-4]
        info = parse_sfd(os.path.join(sfd_dir, fn))
        gen_headers_for_sfd(stem, info, inline_dir, proto_dir, lvo_dir)
        sfd_count += 1
    patch_core_headers(os.path.join(stage, "Include_H"))
    print(f"[build_ndk] Generated GCC 13.3.0 inline/proto/lvo headers for {sfd_count} SFD files")

    # 7. Copy clean-room tools, linker script, libraries, examples & docs
    shutil.copy2(os.path.join(repo, "ndk", "libamiga", "amiga_hunk.ld"), os.path.join(stage, "Lib", "amiga_hunk.ld"))
    ndk_gcc_src = os.path.join(repo, "ndk", "tools", "ndk-gcc")
    if os.path.isfile(ndk_gcc_src):
        shutil.copy2(ndk_gcc_src, os.path.join(stage, "Tools", "ndk-gcc"))
        os.chmod(os.path.join(stage, "Tools", "ndk-gcc"), 0o755)
    if args.build_dir:
        for bn, dst_name in [
            ("crt0_amiga.o", "Lib/crt0_amiga.o"),
            ("libamiga.a", "Lib/libamiga.a"),
            ("libamiga_elf.a", "Lib/libamiga_elf.a"),
            ("libauto.a", "Lib/libauto.a"),
            ("libnix_amiga.a", "Lib/libnix_amiga.a"),
            ("libclassact.a", "Lib/libclassact.a"),
            ("libmui.a", "Lib/libmui.a"),
            ("flexcat_m68k", "Tools/FlexCat"),
            ("elf2hunk_m68k", "Tools/elf2hunk"),
        ]:
            bp = os.path.join(args.build_dir, bn)
            if os.path.isfile(bp):
                dp = os.path.join(stage, dst_name)
                shutil.copy2(bp, dp)
                if dst_name.startswith("Tools/"):
                    os.chmod(dp, 0o755)

    ex_src = os.path.join(repo, "ndk", "examples")
    if os.path.isdir(ex_src):
        ex_dst = os.path.join(stage, "Examples", "AmigaOS68k")
        copy_overwrite_tree(ex_src, ex_dst)
        if args.build_dir and args.m68k_gcc and shutil.which(args.m68k_gcc):
            host_e2h = os.path.join(args.build_dir, "elf2hunk")
            host_fc = os.path.join(args.build_dir, "flexcat")
            if os.path.isfile(host_e2h) and os.path.isfile(host_fc):
                sr = os.path.join(repo, "build", "m68k-sysroot")
                posix_flags = ""
                if os.path.isdir(sr):
                    posix_flags = (
                        f"--sysroot={sr} -B{sr}/usr/lib -L{sr}/usr/lib -L{sr}/lib "
                        f"-isystem {sr}/usr/include -U_TIME_BITS -U_FILE_OFFSET_BITS"
                    )
                print("[build_ndk] Prebuilding 10 NDK examples into SYS:NDK/Examples/AmigaOS68k/...")
                subprocess.check_call([
                    "make", "-C", ex_dst,
                    f"NDK={stage}",
                    f"NDK_GCC={os.path.join(repo, 'ndk', 'tools', 'ndk-gcc')}",
                    f"FLEXCAT={host_fc}",
                    f"ELF2HUNK={host_e2h}",
                    f"CC={args.m68k_gcc}",
                    f"POSIX_FLAGS={posix_flags}",
                ])
    stage_docs(repo, stage)

    if not args.skip_selftest:
        run_header_selftest(stage, args.m68k_gcc)

    print(f"[build_ndk] Staged complete SYS:NDK at {stage}")


if __name__ == "__main__":
    main()
