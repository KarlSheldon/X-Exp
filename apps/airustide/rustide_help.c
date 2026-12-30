#include "rustide.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static const rs_help_topic_t g_topics[] = {
    {
        "quickstart", "Getting Started", "Quick Start & Shortcuts",
        "AmI x64 RustIDE 1.0 — Rust 2021 IDE for MC68060\n"
        "================================================\n\n"
        "Keyboard Shortcuts:\n"
        "  F1          Open Help Guide\n"
        "  F5          Compile & Run current file\n"
        "  F6          Check syntax & ownership (rustc --emit=check)\n"
        "  F7          Build debug executable\n"
        "  F8          Run unit tests (cargo/rustc --test)\n"
        "  F9          Toggle Ferris Dark / Workbench Light theme\n"
        "  Ctrl+N      New .rs tab          Ctrl+O   Open file\n"
        "  Ctrl+S      Save file            Ctrl+Z   Undo\n"
        "  Ctrl+X/C/V  Cut / Copy / Paste   Ctrl+A   Select All\n"
        "  Ctrl+F      Find text or jump to line number\n"
        "  Shift+Arrow Extend text selection (Left/Right/Up/Down/Home/End)\n"
        "  Mouse Drag  Hold left mouse button to select text\n\n"
        "Tips:\n"
        "  - Click any rustc error line (--> file.rs:line:col) in the\n"
        "    Output Console to jump straight to that line.\n"
        "  - All toolbar icons show hover tooltips and mirror window menus."
    },
    {
        "syntax", "Language", "Syntax & Types",
        "Rust 2021 Core Syntax & Types\n"
        "=============================\n\n"
        "Variables:\n"
        "  let x = 42;             // immutable i64\n"
        "  let mut y: f64 = 3.14;  // mutable float\n"
        "  const MAX: i64 = 100;\n\n"
        "Primitive Types:\n"
        "  Signed:   i8, i16, i32, i64, i128, isize\n"
        "  Unsigned: u8, u16, u32, u64, u128, usize\n"
        "  Floats:   f32, f64      Other: bool, char, &str, ()\n\n"
        "Owned Collections:\n"
        "  String, Vec<T>, HashMap<K, V>, Option<T>, Result<T, E>\n\n"
        "Control Flow:\n"
        "  if cond { ... } else { ... }\n"
        "  if let Some(v) = opt { ... }\n"
        "  for i in 0..10 { ... }      // exclusive\n"
        "  for i in 0..=10 { ... }     // inclusive\n"
        "  while cond { ... }   loop { break; }"
    },
    {
        "ownership", "Language", "Ownership & Borrowing",
        "Ownership, Moves & Mutability Checking\n"
        "======================================\n\n"
        "AmI x64 rustc enforces key Rust safety rules at compile time:\n\n"
        "1. Immutability by default [E0384]:\n"
        "   let x = 1;\n"
        "   x = 2;  // error[E0384]: cannot assign twice to immutable variable\n"
        "   Fix: let mut x = 1;\n\n"
        "2. Move semantics [E0382]:\n"
        "   Owned types (String, Vec, HashMap, struct) move when assigned\n"
        "   or passed by value to a function.\n"
        "   let s = String::from(\"Amiga\");\n"
        "   consume(s);\n"
        "   println!(\"{}\", s); // error[E0382]: use of moved value\n"
        "   Fix: pass &s (borrow) or s.clone().\n\n"
        "3. Mutable borrowing [E0596]:\n"
        "   Cannot borrow an immutable variable as &mut.\n\n"
        "4. Loop control [E0268]:\n"
        "   `break` and `continue` must appear inside a loop."
    },
    {
        "types", "Language", "Structs, Enums & Match",
        "Structs, Enums, Traits & Pattern Matching\n"
        "=========================================\n\n"
        "struct Point { x: i64, y: i64 }\n"
        "impl Point {\n"
        "    fn new(x: i64, y: i64) -> Point { Point { x, y } }\n"
        "    fn dist2(self) -> i64 { self.x * self.x + self.y * self.y }\n"
        "}\n\n"
        "enum State { Idle, Running(i64), Done }\n\n"
        "match state {\n"
        "    State::Idle => println!(\"idle\"),\n"
        "    State::Running(n) => println!(\"step {}\", n),\n"
        "    State::Done => println!(\"finished\"),\n"
        "}\n\n"
        "Patterns support literals, OR-patterns (1 | 2), ranges (0..=9),\n"
        "Some(v)/None, Ok(v)/Err(e), and wildcard _."
    },
    {
        "stdlib", "Library", "Standard Library (std)",
        "AmI x64 Rust Standard Library (librust_std.a)\n"
        "=============================================\n\n"
        "Strings:  String::new(), String::from(\"hi\"), .len(), .trim(),\n"
        "          .to_uppercase(), .to_lowercase(), .contains(), .replace(),\n"
        "          .starts_with(), .ends_with(), .push_str(), .clone()\n"
        "Vectors:  vec![1, 2, 3], Vec::new(), .push(), .pop(), .len(),\n"
        "          .sort(), .reverse(), .sum(), .join(\",\"), .clear()\n"
        "Maps:     HashMap::new(), .insert(k, v), .get(k), .contains_key(k)\n"
        "Macros:   println!, print!, eprintln!, format!, vec!, assert!,\n"
        "          assert_eq!, assert_ne!, panic!, todo!, dbg!, env!, cfg!\n"
        "Format:   {} {:?} {:x} {:X} {:b} {:o} {:.2f} {:04} {{ }}\n"
        "std::fs:  read_to_string(p), write(p, s), exists(p)\n"
        "std::env: args_len(), arg(i), var(k), current_dir()\n"
        "std::time: now_ms()   std::thread::sleep_ms(ms)\n"
        "std::process: run(cmd), exit(code)"
    },
    {
        "crates", "Library", "Bundled Crates (14)",
        "Offline Bundled Crates (/usr/lib/rust/crates/)\n"
        "==============================================\n\n"
        "  std         1.78.0-amix64  Core runtime & POSIX stdlib\n"
        "  arexx       1.0.0          arexx::send(port, cmd), exec, ports\n"
        "  amiga       1.0.0          amiga::clip_read, clip_write, sys_info\n"
        "  amiga_sys   1.0.0          MC68060 CPU, mem, tasks, libs, DT, I/O\n"
        "  amiga_gfx   1.0.0          Windows, Canvas, Screens, Sprites, BOBs\n"
        "  amiga_sound 1.0.0          AHI PCM, synth, chords, Boing, MIDI\n"
        "  serde_json  1.0.120        is_valid, get_str, get_i64, kv_str\n"
        "  rand        0.8.5          seed, u64, range(lo, hi), f64\n"
        "  sha2        0.10.8         sha2::sha256(s) (FIPS 180-4 hex)\n"
        "  crc32       1.2.0          crc32::hash(s) (IEEE 802.3)\n"
        "  regex       1.10.6         is_match(pat, s), find(pat, s)\n"
        "  chrono      0.4.38         chrono::now() RFC-3339, timestamp()\n"
        "  flate2      1.0.30         adler32(s), crc32(s)\n"
        "  clap        4.5.9          has_flag(f), opt(f, def)"
    },
    {
        "amiga68k", "Amiga 68060", "System, Graphics & Sound Crates",
        "Amiga 68060 Native Crates (SYS_AMIGA_LVO #499)\n"
        "==============================================\n\n"
        "amiga_sys:\n"
        "  cpu_info(), cpu_profile(), cpu_cycles()\n"
        "  mem_free(), mem_fast(), hmem_free_mib(), mem_summary()\n"
        "  task_count(), sysbase(), open_library(name, ver), close_library(b)\n"
        "  dt_probe(path), usb_count(), net_info(), printer_status()\n"
        "  clip_read(), clip_write(txt), clip_clear(), downloads_dir()\n\n"
        "amiga_gfx:\n"
        "  rgb(r,g,b), argb(a,r,g,b), gpu_info()\n"
        "  win_open(t,w,h), win_clear, win_pixel, win_line, win_rect,\n"
        "  win_fill_rect, win_circle, win_fill_circle, win_text,\n"
        "  win_present(w), win_poll_event(w,ms), win_close(w)\n"
        "  scr_open/close/to_front/to_back/move/count/is_front\n"
        "  spr_alloc/free/fill_circle/move/show/collisions\n"
        "  bob_create/destroy/fill_rect/update/draw_all/collisions\n\n"
        "amiga_sound:\n"
        "  play_tone(freq, ms, wf, vol), play_beep(freq, ms), play_boing(ms)\n"
        "  play_chord(f1,f2,f3, ms, vol), play_melody(csv, bpm)\n"
        "  midi_note(n, vel, ch), midi_online(), capture_level(rate)"
    },
    {
        "cargo", "Toolchain", "Cargo & rustc CLI",
        "Cargo & rustc Command Reference\n"
        "===============================\n\n"
        "rustc:\n"
        "  rustc hello.rs -o hello       Compile native MC68060 binary\n"
        "  rustc -O hello.rs -o hello    Optimized build\n"
        "  rustc --emit=check hello.rs   Syntax & ownership check only\n"
        "  rustc --test app.rs           Compile & run #[test] suite\n"
        "  rustc --emit=c -o out.c a.rs  Inspect generated C11\n"
        "  rustfmt file.rs [--check]     4-space Rust formatter\n"
        "  rustdoc file.rs -o doc.md     Markdown doc generator\n\n"
        "cargo:\n"
        "  cargo new <dir> [--lib]       Create new Cargo project\n"
        "  cargo check / build [--release] / run [--release]\n"
        "  cargo test / fmt [--check] / doc / tree / clean"
    },
    {
        "arexx", "Automation", "ARexx Support (RUSTIDE.1)",
        "Full ARexx Integration (Host Port: RUSTIDE.1)\n"
        "=============================================\n\n"
        "From any ARexx script or shell:\n"
        "  ADDRESS 'RUSTIDE.1'\n"
        "  STATUS              Return active file, line, theme, tab\n"
        "  NEW / OPEN <path> / SAVE\n"
        "  GETTEXT / SETTEXT <text> / INSERTTEXT <text>\n"
        "  CUT / COPY / PASTE / SELECTALL\n"
        "  CHECK / BUILD / RUN / TEST / FMT / DOC\n"
        "  CRATES / HELP <topic> / TAB <editor|crates|help|git>\n"
        "  THEME <dark|light> / GETOUTPUT / QUIT\n\n"
        "CLI mode (headless IPC):\n"
        "  airustide --rexx-cmd \"STATUS\"\n"
        "  airustide --rexx-cmd \"CHECK\"\n"
        "  airustide --rexx-cmd \"HELP ownership\"\n\n"
        "Inside Rust code:\n"
        "  let p = arexx::ports();\n"
        "  let r = arexx::send(\"WORKBENCH\", \"INFO\");"
    },
    {
        "clipboard", "Editor", "Clipboard & Selection",
        "System-Wide Clipboard & Text Selection\n"
        "======================================\n\n"
        "Selection:\n"
        "  - Left-click and drag across editor text to select a range.\n"
        "  - Hold Shift and press Arrow keys, Home, or End.\n"
        "  - Press Ctrl+A or choose Edit -> Select All.\n\n"
        "Clipboard (AmI x64 Unit 0 — shared with ClipManager & all apps):\n"
        "  - Cut:   Ctrl+X, toolbar Cut icon, Edit -> Cut, ARexx CUT\n"
        "  - Copy:  Ctrl+C, toolbar Copy icon, Edit -> Copy, ARexx COPY\n"
        "  - Paste: Ctrl+V, toolbar Paste icon, Edit -> Paste, ARexx PASTE\n\n"
        "From Rust programs using the `amiga` crate:\n"
        "  amiga::clip_write(\"hello clipboard\");\n"
        "  let txt = amiga::clip_read();"
    },
    {
        "m68060", "Platform", "MC68060 Native & FFI",
        "MC68060 Native Execution & AmigaOS Interop\n"
        "==========================================\n\n"
        "Rust programs compiled with /usr/bin/rustc target MC68060 directly\n"
        "using AmI x64's GNU/POSIX toolchain (/usr/bin/gcc + glibc 2.39),\n"
        "linking against:\n"
        "  /usr/lib/rust/librust_std.a   (core runtime + 10 crates)\n"
        "  /usr/lib/libamiga_elf.a       (ARexx, Clipboard, Workbench LVOs)\n\n"
        "Works seamlessly on:\n"
        "  - Mainline AmI x64 (x86_64 UEFI / VirtualBox / VMware / QEMU)\n"
        "  - Ai-X-Mac (Apple Silicon AArch64)\n"
        "  - Ai-X-Web (WebAssembly browser runtime)\n"
        "  - Ai-XPi (Raspberry Pi 5)\n"
        "  - X-Exp (Experimental x86_64 acceleration bridge)"
    }
};

static const int g_topic_count = (int)(sizeof(g_topics) / sizeof(g_topics[0]));

int rs_help_topic_count(void) { return g_topic_count; }

const rs_help_topic_t *rs_help_get_topic(int idx) {
    if (idx < 0 || idx >= g_topic_count) return &g_topics[0];
    return &g_topics[idx];
}

int rs_help_find_topic(const char *query) {
    if (!query || !*query) return 0;
    for (int i = 0; i < g_topic_count; i++) {
        if (strcasecmp(g_topics[i].id, query) == 0 ||
            strcasestr(g_topics[i].title, query) != NULL) return i;
    }
    for (int i = 0; i < g_topic_count; i++) {
        if (strcasestr(g_topics[i].body, query) != NULL) return i;
    }
    return -1;
}

int rs_help_search_summary(const char *query, char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = '\0';
    int hits = 0;
    size_t pos = 0;
    pos += (size_t)snprintf(out + pos, cap - pos, "Search results for \"%s\":\n\n", query ? query : "");
    for (int i = 0; i < g_topic_count && pos + 80 < cap; i++) {
        if (!query || !*query ||
            strcasestr(g_topics[i].title, query) ||
            strcasestr(g_topics[i].body, query) ||
            strcasestr(g_topics[i].id, query)) {
            pos += (size_t)snprintf(out + pos, cap - pos,
                                    "  [%s] %s (%s)\n", g_topics[i].id, g_topics[i].title, g_topics[i].category);
            hits++;
        }
    }
    if (hits == 0 && pos + 40 < cap) {
        snprintf(out + pos, cap - pos, "  No offline help topics matched.\n");
    }
    return hits;
}
