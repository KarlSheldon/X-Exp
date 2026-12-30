"""amiga_sys — AmI x64 MC68060 System, Exec, Clipboard, DataTypes & ARexx API."""

from __future__ import annotations

import struct

from ._bridge import (
    HOST_CLIP_HISTORY,
    HOST_CLIPBOARD,
    get_native,
    is_native_amiga,
)

__version__ = "1.0.0"

__all__ = [
    "__version__",
    "is_native_amiga",
    "bridge_version",
    "sysbase",
    "open_library",
    "close_library",
    "lvo_call",
    "cpu_info",
    "mem_info",
    "list_tasks",
    "clip_read",
    "clip_write",
    "clip_clear",
    "clip_history_count",
    "dt_probe",
    "dt_decode_text",
    "dt_decode_argb",
    "open_file_dialog",
    "save_file_dialog",
    "select_folder_dialog",
    "open_workbench_file",
    "open_workbench_drawer",
    "print_file",
    "downloads_dir",
    "net_info",
    "dns_resolve",
    "usb_devices",
    "printer_status",
    "scanner_status",
    "mount_container",
    "unmount_container",
    "rexx_send",
    "rexx_exec",
    "RexxPort",
]

_CPU_NAMES = {
    0: "MC68000",
    1: "MC68010",
    2: "MC68020",
    3: "MC68030",
    4: "MC68040",
    5: "MC68060",
    6: "MC68060",
}


def _ip_str(ip_be: int) -> str:
    b0, b1, b2, b3 = struct.unpack(">BBBB", struct.pack(">I", ip_be & 0xFFFFFFFF))
    return f"{b0}.{b1}.{b2}.{b3}"


def bridge_version() -> str:
    """Return native bridge version string (e.g. '1.0.0' or '1.0.0-host')."""
    nat = get_native()
    if nat is None:
        return "1.0.0-host"
    v = int(nat.bridge_version())
    return f"{(v >> 16) & 0xFF}.{(v >> 8) & 0xFF}.{v & 0xFF}"


def sysbase() -> int:
    """Return Amiga Exec SysBase pointer (0 on non-Amiga hosts)."""
    nat = get_native()
    if nat is None:
        return 0
    return int(nat.sysbase())


def open_library(name: str, version: int = 0) -> int:
    """Open an AmigaOS shared .library via Exec OpenLibrary()."""
    nat = get_native()
    if nat is None:
        return 0
    return int(nat.open_library(name, int(version)))


def close_library(base: int) -> None:
    """Close an AmigaOS shared .library opened with open_library()."""
    nat = get_native()
    if nat is not None and base:
        nat.close_library(int(base))


def lvo_call(base: int, neg_lvo: int, regs14: Sequence[int] = ()) -> int:
    """Invoke a raw MC68060 AmigaOS library LVO (regs14: [D0..D7, A0..A5])."""
    nat = get_native()
    if nat is None or not base:
        return 0
    return int(nat.lvo_call(int(base), int(neg_lvo), regs14))


def cpu_info() -> Dict[str, Any]:
    """Query MC68060 CPU/FPU/MMU state, CACR, cycle and instruction counters."""
    nat = get_native()
    if nat is None:
        return {
            "profile": 5,
            "name": "MC68060 (host-sim)",
            "fpu_mode": 1,
            "mmu_flags": 1,
            "compat_flags": 0,
            "cacr": 0x80008000,
            "cycles": 0,
            "insns": 0,
            "native": False,
        }
    info = nat.cpu_query()
    prof = int(info["profile"])
    return {
        "profile": prof,
        "name": _CPU_NAMES.get(prof, f"MC68060-{prof}"),
        "fpu_mode": int(info["fpu_mode"]),
        "mmu_flags": int(info["mmu_flags"]),
        "compat_flags": int(info["compat_flags"]),
        "cacr": int(info["cacr"]),
        "cycles": int(info["cycles"]),
        "insns": int(info["insns"]),
        "native": True,
    }


def mem_info() -> Dict[str, Any]:
    """Query Amiga Exec Chip/Fast memory, HighMem pool, and RAD RAM-disk info."""
    nat = get_native()
    if nat is None:
        return {
            "exec_free_bytes": 16 * 1024 * 1024,
            "exec_fast_bytes": 64 * 1024 * 1024,
            "hmem_total_mib": 1024,
            "hmem_free_mib": 1024,
            "hmem_bank_count": 1,
            "rad_count": 0,
            "rad_path": "",
            "native": False,
        }
    info = nat.mem_query()
    info["native"] = True
    return info


def list_tasks(max_tasks: int = 64) -> List[Dict[str, Any]]:
    """List running Amiga Exec tasks and POSIX processes."""
    nat = get_native()
    if nat is None:
        return [
            {
                "pid": 0,
                "state": 1,
                "code_start": 0x00F80000,
                "code_size": 0x00080000,
                "data_start": 0x00000000,
                "data_size": 0,
                "sp": 0,
                "pc": 0x00F80040,
                "name": "Kickstart/Exec",
            }
        ]
    return list(nat.list_tasks(int(max_tasks)))


def clip_write(text: str, unit: int = 0, source: str = "Python") -> int:
    """Write UTF-8 text to the system-wide AmI x64 clipboard."""
    nat = get_native()
    if nat is None:
        HOST_CLIPBOARD[unit] = text
        HOST_CLIP_HISTORY.insert(0, text)
        return len(text.encode("utf-8", errors="replace"))
    return int(nat.clip_write(text, int(unit), source))


def clip_read(unit: int = 0, max_bytes: int = 65536) -> str:
    """Read UTF-8 text from the system-wide AmI x64 clipboard."""
    nat = get_native()
    if nat is None:
        return HOST_CLIPBOARD.get(unit, "")
    return str(nat.clip_read(int(unit), int(max_bytes)))


def clip_clear(unit: int = 0) -> int:
    """Clear the specified AmI x64 clipboard unit."""
    nat = get_native()
    if nat is None:
        HOST_CLIPBOARD.pop(unit, None)
        return 0
    return int(nat.clip_clear(int(unit)))


def clip_history_count() -> int:
    """Return number of entries in the AmI x64 clipboard history."""
    nat = get_native()
    if nat is None:
        return len(HOST_CLIP_HISTORY)
    return int(nat.clip_hist_count())


def dt_probe(path: str) -> Optional[Dict[str, Any]]:
    """Probe a file with the AmI x64 DataTypes v47.4 subsystem."""
    nat = get_native()
    if nat is None:
        return None
    return nat.dt_probe(path)


def dt_decode_text(path: str, max_bytes: int = 65536) -> Optional[str]:
    """Decode any document DataType (HTML, PDF, Markdown, DOCX, etc.) to text."""
    nat = get_native()
    if nat is None:
        return None
    return nat.dt_decode_text(path, int(max_bytes))


def dt_decode_argb(path: str, max_pixels: int = 1024 * 1024) -> Optional[Dict[str, Any]]:
    """Decode any image DataType (PNG, JPEG, GIF, SVG, TIFF, WebP, ILBM, etc.) to ARGB32."""
    nat = get_native()
    if nat is None:
        return None
    res = nat.dt_decode_argb(path, int(max_pixels) * 4)
    if res is None:
        return None
    info, pixels = res
    return {
        "w": int(info["w"]),
        "h": int(info["h"]),
        "pixels": pixels,
        "base_name": str(info["base_name"]),
    }


def open_file_dialog(title: str = "Open File", init_dir: str = "", pattern: str = "#?") -> Optional[str]:
    """Show the unified AmI x64 ASL Open File requester."""
    nat = get_native()
    if nat is None:
        return None
    return nat.file_dialog(0, title, init_dir, "", pattern)


def save_file_dialog(
    title: str = "Save File", init_dir: str = "", init_file: str = "", pattern: str = "#?"
) -> Optional[str]:
    """Show the unified AmI x64 ASL Save File requester."""
    nat = get_native()
    if nat is None:
        return None
    return nat.file_dialog(1, title, init_dir, init_file, pattern)


def select_folder_dialog(title: str = "Select Folder", init_dir: str = "") -> Optional[str]:
    """Show the unified AmI x64 ASL Folder requester."""
    nat = get_native()
    if nat is None:
        return None
    return nat.file_dialog(2, title, init_dir, "", "#?")


def open_workbench_file(path: str) -> int:
    nat = get_native()
    return 0 if nat is None else int(nat.wb_open_file(path))


def open_workbench_drawer(path: str) -> int:
    nat = get_native()
    return 0 if nat is None else int(nat.wb_open_drawer(path))


def print_file(path: str) -> int:
    """Send a file to the AmI x64 printer subsystem (defaults to PDF if no printer)."""
    nat = get_native()
    return 0 if nat is None else int(nat.wb_print_file(path))


def downloads_dir(posix_mode: bool = True) -> str:
    nat = get_native()
    if nat is None:
        return "/sys/Downloads" if posix_mode else "SYS:Downloads"
    return str(nat.downloads_get_dir(1 if posix_mode else 0))


def net_info() -> Dict[str, Any]:
    """Query AmI x64 TCP/IP interface address, netmask, gateway, DNS, MAC, and link state."""
    nat = get_native()
    if nat is None:
        return {
            "ip": "127.0.0.1",
            "mask": "255.0.0.0",
            "gateway": "127.0.0.1",
            "dns": "127.0.0.1",
            "mac": "00:00:00:00:00:00",
            "link_up": True,
            "mtu": 1500,
            "native": False,
        }
    ni = nat.net_info()
    mac = ":".join(f"{int(b):02x}" for b in ni["mac"])
    return {
        "ip": _ip_str(ni["ip_be"]),
        "mask": _ip_str(ni["mask_be"]),
        "gateway": _ip_str(ni["gw_be"]),
        "dns": _ip_str(ni["dns_be"]),
        "mac": mac,
        "link_up": bool(ni["link_up"]),
        "mtu": int(ni["mtu"]),
        "native": True,
    }


def dns_resolve(host: str) -> Optional[str]:
    """Resolve a hostname using the AmI x64 bsdsocket/TCP-IP stack."""
    nat = get_native()
    if nat is None:
        import socket
        try:
            return socket.gethostbyname(host)
        except OSError:
            return None
    ip_be = nat.dns_resolve(host)
    return _ip_str(ip_be) if ip_be is not None else None


def usb_devices(max_devs: int = 16) -> List[Dict[str, Any]]:
    """Enumerate xHCI / virtual USB devices attached to AmI x64."""
    nat = get_native()
    if nat is None:
        return [{"vid": "0x1b36", "pid": "0x000d", "class": 0x09, "port": 0, "online": True, "name": "xHCI Root Hub (host-sim)"}]
    raw = nat.usb_enum(int(max_devs))
    return [
        {
            "vid": f"0x{int(d['vid']):04x}",
            "pid": f"0x{int(d['pid']):04x}",
            "class": int(d["dev_class"]),
            "port": int(d["port"]),
            "online": bool(d["online"]),
            "name": str(d["name"]),
        }
        for d in raw
    ]


def printer_status() -> Dict[str, Any]:
    """Query AmI x64 printer preferences and online state."""
    nat = get_native()
    if nat is None:
        return {"driver_mode": 0, "transport": 0, "paper_size": 0, "copies": 1, "online": True, "native": False}
    return dict(nat.printer_status())


def scanner_status() -> Dict[str, Any]:
    """Query AmI x64 scanner preferences."""
    nat = get_native()
    if nat is None:
        return {"driver_id": 0, "transport": 0, "color_mode": 0, "out_format": 0, "dpi": 150, "net_port": 0, "native": False}
    return dict(nat.scanner_status())


def mount_container(image_path: str, dev_hint: str = "") -> Optional[str]:
    nat = get_native()
    if nat is None:
        return None
    return nat.mount_container(image_path, dev_hint)


def unmount_container(dev_or_path: str) -> int:
    nat = get_native()
    return 0 if nat is None else int(nat.unmount_container(dev_or_path))


def rexx_send(port: str, cmd: str, res_cap: int = 2048) -> tuple[int, str]:
    """Send a command directly to a live ARexx port via SYS_AMIGA_LVO op 27."""
    nat = get_native()
    if nat is None:
        return (20, f"ARexx port {port} unavailable on host")
    rc, txt = nat.rexx_send(port, cmd, int(res_cap))
    return (int(rc), str(txt))


def rexx_exec(script_or_path: str, is_file: bool = False, arg: str = "", res_cap: int = 2048) -> tuple[int, str]:
    """Execute an inline ARexx script or `.rexx` file via SYS_AMIGA_LVO op 28."""
    nat = get_native()
    if nat is None:
        return (20, "ARexx unavailable on host")
    rc, txt = nat.rexx_exec(script_or_path, 1 if is_file else 0, arg, int(res_cap))
    return (int(rc), str(txt))


class RexxPort:
    """Context manager for hosting a native AmI x64 ARexx port from Python."""

    def __init__(self, base_name: str) -> None:
        self.base_name = base_name
        self.handle = -1
        self.name = f"{base_name}.1"
        nat = get_native()
        if nat is not None:
            h, out_name = nat.rexx_port_open(base_name)
            if int(h) >= 0:
                self.handle = int(h)
                self.name = str(out_name) or self.name

    def poll(self, cap: int = 512) -> tuple[int, str]:
        """Poll for an incoming ARexx message. Returns (msg_id, command) or (0, '')."""
        nat = get_native()
        if nat is None or self.handle < 0:
            return (0, "")
        mid, cmd = nat.rexx_port_poll(self.handle, int(cap))
        return (int(mid), str(cmd))

    def reply(self, msg_id: int, rc: int = 0, result: str = "") -> int:
        nat = get_native()
        if nat is None or self.handle < 0:
            return 0
        return int(nat.rexx_port_reply(self.handle, int(msg_id), int(rc), result))

    def close(self) -> None:
        nat = get_native()
        if nat is not None and self.handle >= 0:
            nat.rexx_port_close(self.handle)
            self.handle = -1

    def __enter__(self) -> "RexxPort":
        return self

    def __exit__(self, *_: object) -> None:
        self.close()
