#!/usr/bin/env python3
"""Bundled pure-Python wheels demo (tabulate, pygments, jinja2, yaml, sympy)."""

import jinja2
import sympy
import yaml
from tabulate import tabulate


def main() -> None:
    print("=== Bundled Python Wheels Demo ===")
    cfg = yaml.safe_load("system: AmI x64\ncpu: MC68060\npython: '3.12'\n")
    tpl = jinja2.Template("Running {{ system }} on {{ cpu }} (Python {{ python }})")
    print(tpl.render(**cfg))

    x = sympy.Symbol("x")
    deriv = sympy.diff(sympy.sin(x) * x**2, x)
    print(f"d/dx [x^2 * sin(x)] = {deriv}")

    table = [
        ["requests", "HTTP/REST & GitHub APIs"],
        ["flask", "Lightweight web server"],
        ["rich", "Styled terminal output"],
        ["pyyaml", "YAML config parser"],
        ["sympy", "Symbolic mathematics"],
    ]
    print("\n" + tabulate(table, headers=["Wheel", "Purpose"], tablefmt="simple"))


if __name__ == "__main__":
    main()
