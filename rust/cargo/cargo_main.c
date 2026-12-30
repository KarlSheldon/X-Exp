#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void get_pkg_name(char *out, size_t cap) {
    snprintf(out, cap, "app");
    FILE *f = fopen("Cargo.toml", "rb");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "name", 4) == 0) {
            char *q1 = strchr(line, '"');
            char *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
            if (q1 && q2) {
                size_t n = (size_t)(q2 - q1 - 1);
                if (n >= cap) n = cap - 1;
                memcpy(out, q1 + 1, n);
                out[n] = '\0';
                break;
            }
        }
    }
    fclose(f);
}

static const char *find_rustc(void) {
    const char *env = getenv("CARGO_RUSTC");
    if (env && *env) return env;
#ifdef __AMIGAOS68K_POSIX__
    return "/usr/bin/rustc";
#else
    return "rustc";
#endif
}

static int run_cmd(const char *cmd) {
    int rc = system(cmd);
    return rc == 0 ? 0 : 1;
}

static int cmd_new(const char *dir, int is_lib) {
    if (!dir || !*dir) { fprintf(stderr, "error: missing project path\n"); return 1; }
    char src_dir[512];
    snprintf(src_dir, sizeof(src_dir), "%s/src", dir);
    mkdir(dir, 0755);
    mkdir(src_dir, 0755);
    const char *nm = strrchr(dir, '/'); nm = nm ? nm + 1 : dir;
    char toml[512];
    snprintf(toml, sizeof(toml), "%s/Cargo.toml", dir);
    FILE *f = fopen(toml, "wb");
    if (!f) { fprintf(stderr, "error: cannot create %s\n", toml); return 1; }
    fprintf(f, "[package]\nname = \"%s\"\nversion = \"0.1.0\"\nedition = \"2021\"\n\n[dependencies]\narexx = \"1.0\"\namiga = \"1.0\"\n", nm);
    fclose(f);

    char rs[512];
    snprintf(rs, sizeof(rs), "%s/src/%s", dir, is_lib ? "lib.rs" : "main.rs");
    f = fopen(rs, "wb");
    if (!f) return 1;
    if (is_lib) {
        fprintf(f, "/// Adds two integers.\npub fn add(a: i64, b: i64) -> i64 {\n    a + b\n}\n\n#[test]\nfn test_add() {\n    assert_eq!(add(2, 3), 5);\n}\n");
    } else {
        fprintf(f, "/// Entry point for %s on AmI x64.\nfn main() {\n    let msg = String::from(\"Hello from Rust on AmI x64!\");\n    println!(\"{}\", msg);\n}\n\n#[test]\nfn test_sanity() {\n    assert_eq!(21 * 2, 42);\n}\n", nm);
    }
    fclose(f);
    printf("     Created %s package `%s`\n", is_lib ? "library" : "binary (application)", nm);
    return 0;
}

static int cmd_tree(void) {
    char name[128];
    get_pkg_name(name, sizeof(name));
    printf("%s v0.1.0\n", name);
    const char *manifest = "/usr/lib/rust/crates/crates_manifest.txt";
    FILE *f = fopen(manifest, "rb");
    if (!f) {
        printf("|-- std         v1.78.0-amix64\n|-- arexx       v1.0.0\n|-- amiga       v1.0.0\n"
               "|-- amiga_sys   v1.0.0\n|-- amiga_gfx   v1.0.0\n|-- amiga_sound v1.0.0\n"
               "|-- serde_json  v1.0.120\n|-- rand        v0.8.5\n|-- sha2        v0.10.8\n"
               "|-- crc32       v1.2.0\n|-- regex       v1.10.6\n|-- chrono      v0.4.38\n"
               "|-- flate2      v1.0.30\n|-- clap        v4.5.9\n");
        return 0;
    }
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        char *nm = strtok(line, "|");
        char *vr = strtok(NULL, "|");
        char *cat = strtok(NULL, "|");
        char *desc = strtok(NULL, "\n");
        if (nm && vr) printf("|-- %-11s v%-14s [%-8s] - %s\n", nm, vr, cat ? cat : "", desc ? desc : "");
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2 || strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
        puts("AmI x64 Cargo 1.78.0 — Rust Package Manager & Build Tool");
        puts("Usage: cargo <command> [options]");
        puts("Commands: new [--lib], init, build [--release], run [--release], check, test, fmt [--check], doc, clean, tree");
        return 0;
    }
    if (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-V") == 0) {
        puts("cargo 1.78.0-amix64 (MC68060 AmI x64)");
        return 0;
    }

    const char *sub = argv[1];
    const char *rustc = find_rustc();
    int release = 0;
    int check_only = 0;
    int is_lib = 0;
    const char *arg_path = NULL;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--release") == 0) release = 1;
        else if (strcmp(argv[i], "--check") == 0) check_only = 1;
        else if (strcmp(argv[i], "--lib") == 0) is_lib = 1;
        else if (strcmp(argv[i], "--") == 0) break;
        else if (argv[i][0] != '-') arg_path = argv[i];
    }

    if (strcmp(sub, "new") == 0) return cmd_new(arg_path ? arg_path : "rust_app", is_lib);
    if (strcmp(sub, "init") == 0) return cmd_new(".", is_lib);
    if (strcmp(sub, "tree") == 0) return cmd_tree();
    if (strcmp(sub, "clean") == 0) {
        (void)run_cmd("rm -rf target");
        puts("     Removed `target` directory");
        return 0;
    }

    char pkg[128]; get_pkg_name(pkg, sizeof(pkg));
    const char *entry = "src/main.rs";
    struct stat st;
    if (stat(entry, &st) != 0) {
        if (stat("src/lib.rs", &st) == 0) entry = "src/lib.rs";
        else if (arg_path) entry = arg_path;
        else { fprintf(stderr, "error: could not find `src/main.rs` or `Cargo.toml`\n"); return 1; }
    }

    const char *prof = release ? "release" : "debug";
    char out_dir[256], out_bin[320], cmd[1024];
    mkdir("target", 0755);
    snprintf(out_dir, sizeof(out_dir), "target/%s", prof);
    mkdir(out_dir, 0755);
    snprintf(out_bin, sizeof(out_bin), "%s/%s", out_dir, pkg);

    if (strcmp(sub, "check") == 0) {
        snprintf(cmd, sizeof(cmd), "%s --emit=check %s", rustc, entry);
        return run_cmd(cmd);
    }
    if (strcmp(sub, "fmt") == 0) {
        snprintf(cmd, sizeof(cmd), "%s --fmt %s %s", rustc, check_only ? "--check" : "", entry);
        return run_cmd(cmd);
    }
    if (strcmp(sub, "doc") == 0) {
        mkdir("target/doc", 0755);
        snprintf(cmd, sizeof(cmd), "%s --doc -o target/doc/%s.md %s", rustc, pkg, entry);
        int rc = run_cmd(cmd);
        if (rc == 0) printf("   Generated target/doc/%s.md\n", pkg);
        return rc;
    }
    if (strcmp(sub, "test") == 0) {
        snprintf(cmd, sizeof(cmd), "%s --test -o %s_test %s && %s_test", rustc, out_bin, entry, out_bin);
        return run_cmd(cmd);
    }
    if (strcmp(sub, "build") == 0 || strcmp(sub, "run") == 0) {
        printf("   Compiling %s v0.1.0 (%s)\n", pkg, prof);
        snprintf(cmd, sizeof(cmd), "%s %s -o %s %s", rustc, release ? "-O" : "", out_bin, entry);
        if (run_cmd(cmd) != 0) return 1;
        printf("    Finished %s target(s)\n", prof);
        if (strcmp(sub, "run") == 0) {
            printf("     Running `%s`\n", out_bin);
            return run_cmd(out_bin);
        }
        return 0;
    }

    fprintf(stderr, "error: no such command: `%s`\n", sub);
    return 1;
}
