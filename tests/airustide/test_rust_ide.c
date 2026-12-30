#define _POSIX_C_SOURCE 200809L
#include "rustide.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; fprintf(stderr, "FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__); } \
} while (0)

static int run_cmd_capture(const char *cmd, char *out, size_t cap) {
    out[0] = '\0';
    FILE *fp = popen(cmd, "r");
    if (!fp) return -1;
    size_t pos = 0;
    while (pos + 1 < cap) {
        size_t n = fread(out + pos, 1, cap - pos - 1, fp);
        if (n == 0) break;
        pos += n;
    }
    out[pos] = '\0';
    int st = pclose(fp);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static void write_tmp(const char *path, const char *content) {
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    fputs(content, f);
    fclose(f);
}

int main(int argc, char **argv) {
    const char *repo = (argc > 1) ? argv[1] : ".";
    const char *rustc = (argc > 2) ? argv[2] : "./rustc_host";
    const char *cargo = (argc > 3) ? argv[3] : "./cargo_host";

    /* 1. Syntax highlighter tests */
    {
        uint8_t kinds[128]; memset(kinds, 0, sizeof(kinds));
        int bd = 0;
        const char *l1 = "pub fn hello<'a>(s: &str) -> String { println!(\"{}\", s); }";
        rs_highlight_line(l1, (int)strlen(l1), &bd, kinds);
        CHECK(kinds[0] == RS_TOK_KEYWORD, "pub is keyword");
        CHECK(kinds[4] == RS_TOK_KEYWORD, "fn is keyword");
        CHECK(kinds[7] == RS_TOK_DEFNAME, "hello is defname");
        CHECK(kinds[13] == RS_TOK_LIFETIME, "'a is lifetime");
        const char *mac = strstr(l1, "println!");
        CHECK(mac && kinds[mac - l1] == RS_TOK_MACRO, "println! is macro");

        memset(kinds, 0, sizeof(kinds));
        const char *l2 = "/// Doc comment";
        rs_highlight_line(l2, (int)strlen(l2), &bd, kinds);
        CHECK(kinds[0] == RS_TOK_DOC_COMMENT, "/// is doc comment");

        memset(kinds, 0, sizeof(kinds));
        const char *l3 = "#[test]";
        rs_highlight_line(l3, (int)strlen(l3), &bd, kinds);
        CHECK(kinds[0] == RS_TOK_ATTR, "#[test] is attribute");

        bd = 0;
        memset(kinds, 0, sizeof(kinds));
        const char *l4 = "/* outer /* inner */";
        rs_highlight_line(l4, (int)strlen(l4), &bd, kinds);
        CHECK(bd == 1, "nested block comment depth == 1");
        memset(kinds, 0, sizeof(kinds));
        const char *l5 = "still comment */";
        rs_highlight_line(l5, (int)strlen(l5), &bd, kinds);
        CHECK(bd == 0 && kinds[0] == RS_TOK_COMMENT, "nested block comment closed");
    }

    /* 2. Error-line parser */
    {
        char file[128] = "";
        int ln = rs_parse_error_line("error[E0384]: nope\n  --> /tmp/foo.rs:17:5\n", file, sizeof(file));
        CHECK(ln == 17 && strcmp(file, "/tmp/foo.rs") == 0, "parse --> file:line:col");
    }

    /* 3. Help database */
    {
        CHECK(rs_help_topic_count() >= 10, "10+ offline help topics");
        int idx = rs_help_find_topic("ownership");
        CHECK(idx >= 0 && strstr(rs_help_get_topic(idx)->body, "E0382") != NULL, "ownership help contains E0382");
        char sum[1024];
        int hits = rs_help_search_summary("arexx", sum, sizeof(sum));
        CHECK(hits >= 1 && strstr(sum, "ARexx") != NULL, "help search finds arexx");
    }

    /* 4. Host rustc compilation, execution, ownership errors, #[test], fmt, doc, cargo */
    char cmd[2048], out[8192];
    char r_inc[512], r_lib[512];
    snprintf(r_inc, sizeof(r_inc), "%s/rust/runtime", repo);
    snprintf(r_lib, sizeof(r_lib), "/tmp/librust_std_host.a");

    /* Build host librust_std_host.a */
    snprintf(cmd, sizeof(cmd),
             "cc -O2 -std=gnu11 -c %s/rust/runtime/rust_std.c -o /tmp/rust_std_host.o && ar rcs %s /tmp/rust_std_host.o",
             repo, r_lib);
    CHECK(run_cmd_capture(cmd, out, sizeof(out)) == 0, "compile host librust_std_host.a");

    /* 4a. Version */
    snprintf(cmd, sizeof(cmd), "%s --version", rustc);
    CHECK(run_cmd_capture(cmd, out, sizeof(out)) == 0 && strstr(out, "rustc 1.78") != NULL, "rustc --version");

    /* 4b. Compile & run hello_amix64.rs */
    snprintf(cmd, sizeof(cmd),
             "RUSTC_CC=cc RUSTC_INCLUDE=%s RUSTC_LIB=%s %s -o /tmp/rs_t_hello %s/apps/airustide/examples/hello_amix64.rs && /tmp/rs_t_hello",
             r_inc, r_lib, rustc, repo);
    int rc = run_cmd_capture(cmd, out, sizeof(out));
    CHECK(rc == 0 && strstr(out, "Hello, Amiga 68060!") != NULL && strstr(out, "Sum 1..=10 = 55") != NULL,
          "hello_amix64.rs compiles & runs");

    /* 4c. Compile & run ownership_match.rs */
    snprintf(cmd, sizeof(cmd),
             "RUSTC_CC=cc RUSTC_INCLUDE=%s RUSTC_LIB=%s %s -o /tmp/rs_t_own %s/apps/airustide/examples/ownership_match.rs && /tmp/rs_t_own",
             r_inc, r_lib, rustc, repo);
    rc = run_cmd_capture(cmd, out, sizeof(out));
    CHECK(rc == 0 && strstr(out, "Point dist^2 = 25") != NULL && strstr(out, "Status value = 42") != NULL &&
          strstr(out, "Vec sum = 100") != NULL, "ownership_match.rs compiles & runs");

    /* 4d. Compile & run crates_demo.rs */
    snprintf(cmd, sizeof(cmd),
             "RUSTC_CC=cc RUSTC_INCLUDE=%s RUSTC_LIB=%s %s -o /tmp/rs_t_crates %s/apps/airustide/examples/crates_demo.rs && /tmp/rs_t_crates",
             r_inc, r_lib, rustc, repo);
    rc = run_cmd_capture(cmd, out, sizeof(out));
    CHECK(rc == 0 && strstr(out, "SHA-256:") != NULL && strstr(out, "valid=true") != NULL &&
          strstr(out, "Regex match: true") != NULL, "crates_demo.rs compiles & runs");

    /* 4e. Unit test runner (--test) */
    snprintf(cmd, sizeof(cmd),
             "RUSTC_CC=cc RUSTC_INCLUDE=%s RUSTC_LIB=%s %s --test -o /tmp/rs_t_unit %s/apps/airustide/examples/crates_demo.rs && /tmp/rs_t_unit",
             r_inc, r_lib, rustc, repo);
    rc = run_cmd_capture(cmd, out, sizeof(out));
    CHECK(rc == 0 && strstr(out, "test result: ok. 1 passed; 0 failed") != NULL, "rustc --test passes");

    /* 4f. E0384 immutability violation */
    write_tmp("/tmp/rs_err_mut.rs", "fn main() {\n    let x = 1;\n    x = 2;\n}\n");
    snprintf(cmd, sizeof(cmd), "%s --emit=check /tmp/rs_err_mut.rs 2>&1", rustc);
    rc = run_cmd_capture(cmd, out, sizeof(out));
    CHECK(rc != 0 && strstr(out, "E0384") != NULL, "E0384 caught for immutable assign");

    /* 4g. E0382 move-after-use violation */
    write_tmp("/tmp/rs_err_move.rs", "fn take(s: String) { println!(\"{}\", s); }\nfn main() {\n    let a = String::from(\"hi\");\n    take(a);\n    println!(\"{}\", a);\n}\n");
    snprintf(cmd, sizeof(cmd), "%s --emit=check /tmp/rs_err_move.rs 2>&1", rustc);
    rc = run_cmd_capture(cmd, out, sizeof(out));
    CHECK(rc != 0 && strstr(out, "E0382") != NULL, "E0382 caught for use after move");

    /* 4h. rustfmt & rustdoc */
    write_tmp("/tmp/rs_fmt.rs", "fn main() {\nlet x=1;\nif x==1 {\nprintln!(\"ok\");\n}\n}\n");
    snprintf(cmd, sizeof(cmd), "%s --fmt /tmp/rs_fmt.rs && %s --fmt --check /tmp/rs_fmt.rs", rustc, rustc);
    CHECK(run_cmd_capture(cmd, out, sizeof(out)) == 0, "rustfmt formats & passes --check");

    snprintf(cmd, sizeof(cmd), "%s --doc -o /tmp/rs_doc.md %s/apps/airustide/examples/hello_amix64.rs && cat /tmp/rs_doc.md", rustc, repo);
    rc = run_cmd_capture(cmd, out, sizeof(out));
    CHECK(rc == 0 && strstr(out, "fn greet") != NULL && strstr(out, "Hello World") != NULL, "rustdoc extracts docs");

    /* 4i. Compile, run, and unit-test amiga_68060_demo.rs */
    CHECK(rs_help_find_topic("amiga68k") >= 0, "amiga68k help topic exists");
    snprintf(cmd, sizeof(cmd),
             "RUSTC_CC=cc RUSTC_INCLUDE=%s RUSTC_LIB=%s %s -o /tmp/rs_t_a68 %s/apps/airustide/examples/amiga_68060_demo.rs && /tmp/rs_t_a68",
             r_inc, r_lib, rustc, repo);
    rc = run_cmd_capture(cmd, out, sizeof(out));
    CHECK(rc == 0 && strstr(out, "CPU  :") != NULL && strstr(out, "GPU  :") != NULL &&
          strstr(out, "Hello from Rust 68060!") != NULL && strstr(out, "RATE : 22050") != NULL,
          "amiga_68060_demo.rs compiles & runs");

    snprintf(cmd, sizeof(cmd),
             "RUSTC_CC=cc RUSTC_INCLUDE=%s RUSTC_LIB=%s %s --test -o /tmp/rs_t_a68u %s/apps/airustide/examples/amiga_68060_demo.rs && /tmp/rs_t_a68u",
             r_inc, r_lib, rustc, repo);
    rc = run_cmd_capture(cmd, out, sizeof(out));
    CHECK(rc == 0 && strstr(out, "test result: ok. 1 passed; 0 failed") != NULL,
          "amiga_68060_demo.rs --test passes");

    /* 4j. Cargo end-to-end */
    snprintf(cmd, sizeof(cmd),
             "rm -rf /tmp/rs_cargo_proj && CARGO_RUSTC=%s RUSTC_CC=cc RUSTC_INCLUDE=%s RUSTC_LIB=%s "
             "sh -c '%s new /tmp/rs_cargo_proj && cd /tmp/rs_cargo_proj && %s check && %s run && %s test && %s tree'",
             rustc, r_inc, r_lib, cargo, cargo, cargo, cargo, cargo);
    rc = run_cmd_capture(cmd, out, sizeof(out));
    CHECK(rc == 0 && strstr(out, "Hello from Rust on AmI x64!") != NULL &&
          strstr(out, "test result: ok.") != NULL && strstr(out, "serde_json") != NULL &&
          strstr(out, "amiga_sys") != NULL && strstr(out, "amiga_gfx") != NULL &&
          strstr(out, "amiga_sound") != NULL,
          "cargo new/check/run/test/tree passes with amiga_sys/gfx/sound");

    printf("airustide_and_rustc_suite: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
