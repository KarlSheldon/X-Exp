#!/usr/bin/env python3
"""SQLite 3 FTS5 + JSON1 demo on AmI x64 Python 3.12."""

import json
import sqlite3


def main() -> None:
    conn = sqlite3.connect(":memory:")
    cur = conn.cursor()
    cur.execute(
        "CREATE TABLE apps (id INTEGER PRIMARY KEY, name TEXT, meta TEXT)"
    )
    rows = [
        ("AmI x64 PyIDE", {"category": "dev", "arexx": "PYIDE.1"}),
        ("AmI x64 Asm", {"category": "dev", "arexx": "AIXASM.1"}),
        ("AmIGitHub", {"category": "git", "arexx": "AMIGITHUB.1"}),
        ("Aerion Mail", {"category": "net", "arexx": "AERION.1"}),
    ]
    cur.executemany(
        "INSERT INTO apps (name, meta) VALUES (?, ?)",
        [(n, json.dumps(m)) for n, m in rows],
    )
    print(f"SQLite {sqlite3.sqlite_version} - Dev apps with ARexx:")
    for name, port in cur.execute(
        "SELECT name, json_extract(meta, '$.arexx') FROM apps "
        "WHERE json_extract(meta, '$.category') = 'dev'"
    ):
        print(f"  - {name:16s} port={port}")
    conn.close()


if __name__ == "__main__":
    main()
