#!/usr/bin/env python3
"""GitHub REST API query demo using bundled `requests` + AmI x64 TLS certs."""

import requests


def main() -> None:
    repo = "KarlSheldon/AI-X"
    url = f"https://api.github.com/repos/{repo}"
    print(f"Fetching {url} ...")
    try:
        r = requests.get(
            url,
            headers={"User-Agent": "AmI-x64-PyIDE/1.0"},
            timeout=15,
        )
        r.raise_for_status()
        data = r.json()
        print(f"Repo        : {data.get('full_name')}")
        print(f"Description : {data.get('description')}")
        print(f"Branch      : {data.get('default_branch')}")
        print(f"Stars       : {data.get('stargazers_count')}")
        print(f"License     : {(data.get('license') or {}).get('spdx_id', 'n/a')}")
    except Exception as exc:
        print(f"GitHub query failed (check network): {exc}")


if __name__ == "__main__":
    main()
