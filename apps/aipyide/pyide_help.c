#define _GNU_SOURCE
#include "pyide.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static const py_help_topic_t g_topics[] = {
    {
        "welcome", "Guide", "Welcome to AmI x64 PyIDE",
        "AmI x64 PyIDE - Python 3.12 IDE for MC68060\n"
        "===========================================\n"
        "Runtime : CPython 3.12.16 (/usr/bin/python3, python)\n"
        "SSL/TLS : OpenSSL 3.0.15 + /etc/ssl/certs/ca-certificates.crt\n"
        "Extras  : sqlite3 (FTS5/JSON1), ctypes (libffi), pyexpat,\n"
        "          zlib, bz2, lzma, curses, readline, arexx bridge\n"
        "Wheels  : /usr/share/python-wheels (offline pip wheelhouse)\n"
        "Examples: SYS:Examples/Python/*.py\n"
        "ARexx   : Host port PYIDE.1 (and REXX:pyide_demo.rexx)\n"
        "\n"
        "Quick Start:\n"
        "  1. Edit code in the Editor tab with live Python 3 highlighting.\n"
        "  2. Press F5 or click Run to execute and inspect output/tracebacks.\n"
        "  3. Switch to REPL for interactive Python 3 evaluation.\n"
        "  4. Use Packages (Pip) to inspect or install offline wheels.\n"
        "  5. Use GitHub/Git to clone, diff, commit, pull, and push.\n"
        "  6. Press F1 anytime to browse offline Help or run live pydoc.\n"
    },
    {
        "keywords", "Language", "Python 3.12 Keywords",
        "Python 3.12 Reserved & Soft Keywords\n"
        "====================================\n"
        "Control Flow : if, elif, else, for, while, break, continue,\n"
        "               pass, match, case, return, yield\n"
        "Exceptions   : try, except, else, finally, raise, assert\n"
        "Definitions  : def, class, lambda, async, await, type\n"
        "Scoping      : global, nonlocal, del, with, as, import, from\n"
        "Logic/Values : True, False, None, and, or, not, in, is\n"
        "\n"
        "Example (Structural Pattern Matching):\n"
        "  def describe(cmd):\n"
        "      match cmd.split():\n"
        "          case ['OPEN', path]: return f'Opening {path}'\n"
        "          case ['RUN']:          return 'Running script'\n"
        "          case _:                return 'Unknown command'\n"
    },
    {
        "builtins", "Language", "Built-in Functions",
        "Core Python 3 Built-in Functions\n"
        "================================\n"
        "I/O        : print(*args, sep=' ', end='\\n'), input(prompt), open()\n"
        "Types      : int, float, str, bytes, bytearray, bool, list, tuple,\n"
        "             dict, set, frozenset, complex, object, memoryview\n"
        "Sequences  : len, range, enumerate, zip, map, filter, sorted,\n"
        "             reversed, sum, min, max, any, all, slice\n"
        "Numbers    : abs, round, pow, divmod, bin, oct, hex, chr, ord\n"
        "Inspect    : type, isinstance, issubclass, dir, vars, help, id,\n"
        "             getattr, setattr, hasattr, delattr, callable, repr\n"
        "Dynamic    : eval, exec, compile, __import__, globals, locals\n"
    },
    {
        "stdlib", "Library", "Standard Library Highlights",
        "Key CPython 3.12 Modules Available on AmI x64\n"
        "=============================================\n"
        "os, sys, pathlib, shutil, glob, tempfile, subprocess, signal\n"
        "json, csv, configparser, tomllib, xml.etree.ElementTree, html\n"
        "sqlite3 (with FTS5, JSON1, RTree), hashlib, hmac, secrets\n"
        "ssl, socket, http.client, http.server, urllib.request, urllib.parse\n"
        "zlib, gzip, bz2, lzma, zipfile, tarfile, base64, struct\n"
        "ctypes (libffi 3.4.6), re, math, statistics, random, decimal\n"
        "datetime, time, collections, itertools, functools, dataclasses\n"
        "threading, queue, asyncio, cProfile, pstats, traceback, pdb\n"
        "unittest, pydoc, py_compile, ast, dis, curses, readline\n"
        "\n"
        "Tip: Use the live 'pydoc' box above to inspect any module or class.\n"
    },
    {
        "arexx", "AmI x64", "ARexx Bridge (import arexx)",
        "AmI x64 ARexx Automation from Python 3\n"
        "======================================\n"
        "Module: arexx (/usr/lib/python3.12/site-packages/arexx.py)\n"
        "\n"
        "Functions:\n"
        "  arexx.ports()                  -> list active ARexx host ports\n"
        "  arexx.ping(port)               -> True if port responds OK\n"
        "  arexx.send(port, cmd)          -> ARexxResult(port, cmd, rc, output)\n"
        "  arexx.call(port, cmd)          -> str output (raises ARexxError)\n"
        "  arexx.run_script(path, *args)  -> run a .rexx script via rx\n"
        "\n"
        "Example:\n"
        "  import arexx\n"
        "  print(arexx.ports())\n"
        "  res = arexx.send('AIXASM', 'STATUS')\n"
        "  print(res.rc, res.output)\n"
        "  arexx.send('PYIDE', 'HELP stdlib')\n"
        "\n"
        "Known Ports: PYIDE, AIXASM, AMIGITHUB, AERION, AIXOPUS,\n"
        "             CLIPMAN, WORKBENCH, REXX\n"
    },
    {
        "wheels", "Packages", "Bundled Python Wheels",
        "Pre-Installed Popular Pure-Python Wheels (py3-none-any)\n"
        "=======================================================\n"
        "Cached offline in: /usr/share/python-wheels/\n"
        "\n"
        "AmI x64   : amiga, amiga_sys, amiga_gfx, amiga_sound, arexx\n"
        "Packaging : pip, setuptools, wheel, packaging\n"
        "HTTP/Web  : requests, urllib3, certifi, idna, charset-normalizer,\n"
        "            httpx, httpcore, h11, anyio, sniffio\n"
        "Web/HTML  : flask, werkzeug, jinja2, markupsafe, itsdangerous,\n"
        "            blinker, beautifulsoup4, soupsieve\n"
        "CLI/Rich  : click, colorama, tabulate, tqdm, rich, pygments,\n"
        "            markdown-it-py, mdurl, markdown\n"
        "Data/Fmt  : pyyaml, toml, tomli, defusedxml, sqlparse, pyparsing\n"
        "Testing   : pytest, pluggy, iniconfig\n"
        "Math/Util : sympy, mpmath, networkx, attrs, six, python-dateutil,\n"
        "            more-itertools, typing-extensions\n"
        "\n"
        "Offline install:\n"
        "  pip install --no-index --find-links=/usr/share/python-wheels <pkg>\n"
    },
    {
        "amiga68k", "AmI x64", "Amiga 68060 System, Gfx & Sound",
        "AmI x64 Python Wheels (/usr/lib/libamiga_bridge.so)\n"
        "===================================================\n"
        "import amiga  # re-exports amiga.sys, amiga.gfx, amiga.sound, arexx\n"
        "\n"
        "amiga_sys:\n"
        "  cpu_info(), mem_info(), list_tasks(), sysbase()\n"
        "  open_library(name), lvo_call(base, neg_lvo, regs14)\n"
        "  clip_read()/clip_write(), dt_probe(), dt_decode_argb()\n"
        "  net_info(), usb_devices(), printer_status(), rexx_send()\n"
        "\n"
        "amiga_gfx:\n"
        "  Canvas (lines, rects, circles, gradients, 8x8 text, blit)\n"
        "  Window, Screen (Z-order), Sprite, Bob, gpu_info(), mesa_info()\n"
        "\n"
        "amiga_sound:\n"
        "  play_pcm(), play_tone(), play_beep(), play_boing()\n"
        "  play_chord(), play_melody(), play_wav(), PaulaMixer\n"
        "  midi_note(), midi_online(), capture_pcm()\n"
    },
    {
        "github", "GitHub", "Git & GitHub Support",
        "Using Git & GitHub Inside AmI x64 PyIDE\n"
        "=======================================\n"
        "CLI Tools : /usr/bin/git (2.47.1 HTTPS), /usr/bin/amigithub\n"
        "TLS Certs : Configured automatically via sitecustomize.py\n"
        "\n"
        "PyIDE GitHub Tab Actions:\n"
        "  Status  : git status -sb + recent commits\n"
        "  Diff    : git diff --stat / unified diff preview\n"
        "  Stage   : git add -A\n"
        "  Commit  : git commit -m '<message>'\n"
        "  Pull    : git pull --ff-only\n"
        "  Push    : git push\n"
        "  Clone   : Clone any https://github.com/owner/repo.git\n"
        "  API     : Query GitHub REST API via Python requests/urllib\n"
        "\n"
        "Launch the full native GitHub client anytime via 'Open AmIGitHub'.\n"
    },
    {
        "pyide_rexx", "AmI x64", "PYIDE ARexx Host Port",
        "PYIDE.1 ARexx Host Commands\n"
        "===========================\n"
        "  STATUS                  -> IDE state, active file, tab, line count\n"
        "  NEW                     -> Open a new blank Python buffer\n"
        "  OPEN <path>             -> Load a .py file into the active tab\n"
        "  SAVE                    -> Save the active buffer to disk\n"
        "  RUN                     -> Execute active script with python3\n"
        "  CHECK                   -> Syntax check via py_compile\n"
        "  PROFILE                 -> Run script under cProfile\n"
        "  EXEC <code>             -> Run one-liner via python3 -c\n"
        "  TAB <editor|repl|help|pip|git> -> Switch active IDE tab\n"
        "  HELP <topic>            -> Jump to Help topic or run pydoc\n"
        "  PIP LIST                -> List installed packages\n"
        "  PIP INSTALL <pkg>       -> Install wheel from local wheelhouse\n"
        "  GIT STATUS|PULL|PUSH    -> Run Git operation in repo dir\n"
        "  GIT COMMIT <msg>        -> Stage all & commit with message\n"
        "  GIT CLONE <url>         -> Clone GitHub repository\n"
        "  THEME <dark|light>      -> Switch IDE color theme\n"
        "  QUIT                    -> Close AmI x64 PyIDE\n"
    },
    {
        "shortcuts", "Guide", "Keyboard Shortcuts",
        "AmI x64 PyIDE Keyboard Shortcuts\n"
        "================================\n"
        "  F1         Open built-in Help browser\n"
        "  F5         Run active Python script\n"
        "  F6         Check syntax (py_compile)\n"
        "  F9         Toggle Dark / Workbench Light theme\n"
        "  Ctrl+N     New tab / blank script\n"
        "  Ctrl+S     Save active script\n"
        "  Ctrl+Z     Undo last edit snapshot\n"
        "  Ctrl+F     Find text / Go to line\n"
        "  Tab        Insert 4 spaces (Editor)\n"
        "  Enter      New line with auto-indent (Editor) / Eval (REPL)\n"
        "  Esc        Close modal dialog / Exit IDE\n"
    }
};

static const int g_topic_count = (int)(sizeof(g_topics) / sizeof(g_topics[0]));

int py_help_topic_count(void) {
    return g_topic_count;
}

const py_help_topic_t *py_help_get_topic(int idx) {
    if (idx < 0 || idx >= g_topic_count) return NULL;
    return &g_topics[idx];
}

int py_help_find_topic(const char *query) {
    if (!query || !*query) return 0;
    for (int i = 0; i < g_topic_count; i++) {
        if (strcasecmp(g_topics[i].id, query) == 0) return i;
    }
    for (int i = 0; i < g_topic_count; i++) {
        if (strcasestr(g_topics[i].title, query) != NULL ||
            strcasestr(g_topics[i].category, query) != NULL)
            return i;
    }
    for (int i = 0; i < g_topic_count; i++) {
        if (strcasestr(g_topics[i].body, query) != NULL)
            return i;
    }
    return -1;
}

int py_help_search_summary(const char *query, char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = '\0';
    int hits = 0;
    size_t pos = 0;
    pos += (size_t)snprintf(out + pos, cap - pos, "Search results for '%s':\n\n", query ? query : "");
    for (int i = 0; i < g_topic_count && pos + 80 < cap; i++) {
        if (!query || !*query ||
            strcasestr(g_topics[i].id, query) ||
            strcasestr(g_topics[i].title, query) ||
            strcasestr(g_topics[i].body, query)) {
            pos += (size_t)snprintf(out + pos, cap - pos, "  [%s] %s (%s)\n",
                                    g_topics[i].category, g_topics[i].title, g_topics[i].id);
            hits++;
        }
    }
    if (hits == 0 && pos + 48 < cap) {
        pos += (size_t)snprintf(out + pos, cap - pos, "  No offline matches. Click 'pydoc' to query Python 3.\n");
    }
    return hits;
}
