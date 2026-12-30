"""AmI x64 ARexx Bridge for Python 3.

Lets Python scripts automate AmI x64 Workbench and ARexx-enabled apps
(PYIDE, RUSTIDE, AIXASM, AMIGITHUB, AERION, AIWRITER, AMIGAWEB, WORKBENCH, etc.)
using direct SYS_AMIGA_LVO IPC, the system `rx` command, or `--rexx-cmd`.
"""

from __future__ import annotations

import os

__all__ = [
    "ARexxError",
    "ARexxResult",
    "send",
    "call",
    "run_script",
    "ports",
    "ping",
    "KNOWN_PORTS",
]

# Well-known AmI x64 ARexx host ports mapped to CLI fallback binaries.
KNOWN_PORTS: Dict[str, str] = {
    "PYIDE": "/usr/bin/aipyide",
    "PYIDE.1": "/usr/bin/aipyide",
    "RUSTIDE": "/usr/bin/airustide",
    "RUSTIDE.1": "/usr/bin/airustide",
    "AIXASM": "/usr/bin/aixasm",
    "AIXASM.1": "/usr/bin/aixasm",
    "AMIGITHUB": "/usr/bin/amigithub",
    "AMIGITHUB.1": "/usr/bin/amigithub",
    "AERION": "/usr/bin/aerion",
    "AERION.1": "/usr/bin/aerion",
    "AIXOPUS": "/usr/bin/aixopus",
    "CLIPMAN": "/usr/bin/clipman",
    "WORKBENCH": "WORKBENCH",
    "REXX": "REXX",
}


class ARexxError(RuntimeError):
    """Raised when an ARexx command or script fails with a non-zero RC."""

    def __init__(self, message: str, rc: int = 10, output: str = "") -> None:
        super().__init__(message)
        self.rc = rc
        self.output = output


class ARexxResult:
    """Result returned by sending an ARexx command or executing a script."""

    def __init__(self, port: str, command: str, rc: int, output: str) -> None:
        self.port = port
        self.command = command
        self.rc = rc
        self.output = output

    @property
    def ok(self) -> bool:
        return self.rc == 0

    def __str__(self) -> str:
        return self.output

    def __repr__(self) -> str:
        return f"ARexxResult(port={self.port!r}, command={self.command!r}, rc={self.rc!r}, output={self.output!r})"

    def __eq__(self, other: object) -> bool:
        if not isinstance(other, ARexxResult):
            return NotImplemented
        return (self.port, self.command, self.rc, self.output) == (
            other.port, other.command, other.rc, other.output
        )


def _find_rx() -> Optional[str]:
    import shutil
    for cand in ("rx", "/C/RX", "/C/rx", "/usr/bin/rx", "SYS:Rexxc/RX"):
        p = shutil.which(cand) if os.sep not in cand else (cand if os.path.isfile(cand) else None)
        if p:
            return p
    return None


def _run(cmd: List[str], timeout: float = 15.0):
    import subprocess
    return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)


def send(port: str, command: str, timeout: float = 15.0, check: bool = False) -> ARexxResult:
    """Send an ARexx command string to `port` (e.g. 'PYIDE', 'RUSTIDE', 'WORKBENCH')."""
    port_u = port.strip().upper()

    # Fast path: direct native SYS_AMIGA_LVO IPC when running on MC68060 AmI x64
    try:
        import amiga_sys
        if amiga_sys.is_native_amiga():
            rc, out = amiga_sys.rexx_send(port_u, command)
            if rc == 0:
                return ARexxResult(port=port_u, command=command, rc=0, output=out.strip())
    except Exception:
        pass

    cli_bin = KNOWN_PORTS.get(port_u)
    if cli_bin and cli_bin.startswith("/") and os.path.isfile(cli_bin):
        try:
            cp = _run([cli_bin, "--rexx-cmd", command], timeout=timeout)
            out = (cp.stdout or cp.stderr or "").strip()
            res = ARexxResult(port=port_u, command=command, rc=cp.returncode, output=out)
            if check and res.rc != 0:
                raise ARexxError(f"ARexx {port_u}: {command!r} failed (RC={res.rc})", res.rc, out)
            return res
        except OSError:
            pass

    rx = _find_rx()
    if rx:
        escaped = command.replace("'", "''")
        expr = f"ADDRESS '{port_u}'; OPTIONS RESULTS; '{escaped}'; SAY RESULT"
        cp = _run([rx, expr], timeout=timeout)
        out = (cp.stdout or cp.stderr or "").strip()
        res = ARexxResult(port=port_u, command=command, rc=cp.returncode, output=out)
        if check and res.rc != 0:
            raise ARexxError(f"ARexx {port_u}: {command!r} failed (RC={res.rc})", res.rc, out)
        return res

    res = ARexxResult(
        port=port_u,
        command=command,
        rc=20,
        output=f"ARexx port '{port_u}' unreachable (no rx command found)",
    )
    if check:
        raise ARexxError(res.output, res.rc, res.output)
    return res


def call(port: str, command: str, timeout: float = 15.0) -> str:
    """Send an ARexx command, raise ARexxError on failure, and return RESULT text."""
    return send(port, command, timeout=timeout, check=True).output


def run_script(path: str, *args: str, timeout: float = 30.0) -> ARexxResult:
    """Execute a `.rexx` script via the AmI x64 `rx` interpreter."""
    rx = _find_rx()
    if not rx:
        return ARexxResult(port="REXX", command=path, rc=20, output="rx interpreter not found")
    cp = _run([rx, path, *args], timeout=timeout)
    out = (cp.stdout or cp.stderr or "").strip()
    return ARexxResult(port="REXX", command=path, rc=cp.returncode, output=out)


def ports() -> List[str]:
    """Return available AmI x64 ARexx ports."""
    found: List[str] = []
    for name, target in KNOWN_PORTS.items():
        if name.endswith(".1"):
            continue
        if target.startswith("/") and os.path.isfile(target):
            found.append(name)
        elif target in ("WORKBENCH", "REXX"):
            found.append(name)
    return sorted(set(found))


def ping(port: str) -> bool:
    """Return True if `port` responds cleanly to a STATUS/PING probe."""
    res = send(port, "STATUS", timeout=5.0)
    return res.rc == 0
