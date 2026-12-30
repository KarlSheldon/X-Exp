#!/usr/bin/env python3
"""AmI x64 ARexx automation demo using the native `arexx` Python bridge."""

import arexx


def main() -> None:
    print("=== AmI x64 ARexx Bridge Demo ===")
    print("Available ports:", ", ".join(arexx.ports()))

    for port in ("PYIDE", "AIXASM", "AMIGITHUB"):
        res = arexx.send(port, "STATUS")
        print(f"[{port}] RC={res.rc} -> {res.output}")

    print("\nSending HELP request to PYIDE...")
    help_res = arexx.send("PYIDE", "HELP arexx")
    print(f"PYIDE HELP RC={help_res.rc} -> {help_res.output}")


if __name__ == "__main__":
    main()
