/* Clean-room Borland Pascal 7.0 (bpc/tpc) & Free Pascal (fpc) driver.
 * Detects invocation basename, parses options, compiles to MC68060 GAS assembly,
 * assembles, and links directly to AmigaDOS Hunk (-Tamiga) or POSIX ELF32 (-Tposix). */
#include "pas_common.h"

#ifdef __unix__
#include <unistd.h>
#include <sys/stat.h>
#endif

#include <sys/wait.h>

static const char *path_base(const char *p) {
    const char *s = strrchr(p, '/');
    return s ? (s + 1) : p;
}

static bool path_exists(const char *p) {
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

static const char *find_tool(const char *preferred, const char *c1, const char *c2, const char *c3) {
    if (preferred && preferred[0]) return preferred;
    if (c1 && path_exists(c1)) return c1;
    if (c2 && path_exists(c2)) return c2;
    if (c3 && path_exists(c3)) return c3;
    return c1 ? c1 : "as";
}

static bool detect_libgcc_dir(const char *sr, const char *cc_bin, char *out, size_t cap) {
    char try_p[PAS_MAX_STR];
    static const char *const rels[] = {
        "/usr/lib/gcc/m68k-linux-gnu/13.3.0",
        "/usr/lib/gcc/m68k-linux-gnu/13",
        "/usr/lib/gcc/m68k-linux-gnu/14",
        "/usr/lib/gcc-cross/m68k-linux-gnu/13",
        "/usr/lib/gcc-cross/m68k-linux-gnu/13.3.0",
        "/usr/lib/gcc-cross/m68k-linux-gnu/14",
        NULL
    };
    for (int i = 0; rels[i]; i++) {
        if (sr && sr[0]) {
            snprintf(try_p, sizeof(try_p), "%s%s/libgcc.a", sr, rels[i]);
            if (path_exists(try_p)) {
                snprintf(out, cap, "%s%s", sr, rels[i]);
                return true;
            }
        }
        snprintf(try_p, sizeof(try_p), "%s/libgcc.a", rels[i]);
        if (path_exists(try_p)) {
            snprintf(out, cap, "%s", rels[i]);
            return true;
        }
    }
    if (cc_bin && cc_bin[0]) {
        char qcmd[512];
        snprintf(qcmd, sizeof(qcmd), "\"%s\" -m68060 -print-libgcc-file-name 2>/dev/null", cc_bin);
        FILE *pp = popen(qcmd, "r");
        if (pp) {
            char line[PAS_MAX_STR] = "";
            if (fgets(line, sizeof(line), pp)) {
                size_t l = strlen(line);
                while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = '\0';
                char *sl = strrchr(line, '/');
                if (sl && path_exists(line)) {
                    *sl = '\0';
                    snprintf(out, cap, "%s", line);
                    pclose(pp);
                    return true;
                }
            }
            pclose(pp);
        }
    }
    snprintf(out, cap, "%s/usr/lib/gcc/m68k-linux-gnu/13.3.0", sr ? sr : "");
    return false;
}

static int run_cmd(const char *cmd, bool verbose) {
    if (verbose) fprintf(stderr, "[bpc] %s\n", cmd);
    int rc = system(cmd);
    if (rc == -1) return 1;
#ifdef WIFEXITED
    if (!WIFEXITED(rc) || WEXITSTATUS(rc) != 0) return 1;
    return 0;
#else
    return (rc == 0) ? 0 : 1;
#endif
}

static void print_usage(const char *prog) {
    printf("Usage: %s [options] <source.pas>\n", prog);
    printf("  -Tamiga          Target native AmigaDOS Hunk executable\n");
    printf("  -Tposix          Target native POSIX/glibc ELF32 executable\n");
    printf("  -Mtp | -Mobjfpc | -Mdelphi   Select Pascal dialect mode\n");
    printf("  -Fu<dir>         Add unit search path\n");
    printf("  -Fi<dir>         Add include search path\n");
    printf("  -d<SYM>          Define conditional symbol\n");
    printf("  -o <file>        Output executable/object/asm path\n");
    printf("  -FE<dir>         Output directory\n");
    printf("  -S               Emit MC68060 assembly (.s) only\n");
    printf("  -c               Assemble to ELF object (.o) only\n");
    printf("  --use-gcc | -Cg  Assemble and link via gcc driver\n");
    printf("  --cc=<bin>       GCC compiler driver path\n");
    printf("  --sysroot=<dir>  POSIX sysroot path\n");
    printf("  --ndk=<dir>      AmigaOS68k NDK path\n");
    printf("  --bp7=<dir>      BP7/FPC runtime & units root\n");
    printf("  --as=<bin>       Assembler path\n");
    printf("  --ld=<bin>       Linker path\n");
    printf("  --elf2hunk=<bin> elf2hunk path\n");
    printf("  -v               Verbose tool invocation\n");
    printf("  --version        Print compiler version\n");
}

int main(int argc, char **argv) {
    pas_ctx_t *ctx = (pas_ctx_t *)pas_zalloc(sizeof(pas_ctx_t));
    const char *base = path_base(argv[0]);
    bool is_fpc = (pas_stricmp(base, "fpc") == 0 || strstr(base, "fpc") != NULL);
    bool use_gcc = false;
    const char *cc_bin_opt = NULL;

    if (is_fpc) {
        ctx->mode = MODE_OBJFPC;
        ctx->long_strings = true;
        ctx->target = TGT_POSIX;
    } else {
        ctx->mode = MODE_TP;
        ctx->long_strings = false;
        ctx->target = TGT_AMIGA;
    }
    ctx->io_checks = true;
    ctx->bp7_dir = "/usr/share/bp7";
    ctx->ndk_dir = "/sys/NDK";
    ctx->sysroot = "";

    const char *in_file = NULL;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--version") == 0 || strcmp(a, "-iV") == 0) {
            if (is_fpc) {
                printf("Free Pascal Compiler (clean-room AmigaOS68k MC68060) 3.2.2-amiga68k\n");
            } else {
                printf("Borland Pascal 7.0 with Objects (clean-room AmigaOS68k MC68060) 7.01\n");
            }
            free(ctx);
            return 0;
        }
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            print_usage(base);
            free(ctx);
            return 0;
        }
        if (strcmp(a, "-Tamiga") == 0) { ctx->target = TGT_AMIGA; continue; }
        if (strcmp(a, "-Tposix") == 0) { ctx->target = TGT_POSIX; continue; }
        if (strcmp(a, "-Mtp") == 0 || strcmp(a, "-Mbp") == 0) { ctx->mode = MODE_TP; ctx->long_strings = false; continue; }
        if (strcmp(a, "-Mobjfpc") == 0 || strcmp(a, "-Mfpc") == 0) { ctx->mode = MODE_OBJFPC; ctx->long_strings = true; continue; }
        if (strcmp(a, "-Mdelphi") == 0) { ctx->mode = MODE_DELPHI; ctx->long_strings = true; continue; }
        if (strcmp(a, "-S") == 0) { ctx->emit_asm_only = true; continue; }
        if (strcmp(a, "-c") == 0) { ctx->compile_only = true; continue; }
        if (strcmp(a, "-v") == 0) { ctx->verbose = true; continue; }
        if (strcmp(a, "--use-gcc") == 0 || strcmp(a, "-Cg") == 0) { use_gcc = true; continue; }
        if (strncmp(a, "--cc=", 5) == 0) { cc_bin_opt = a + 5; use_gcc = true; continue; }
        if (strcmp(a, "-o") == 0 && i + 1 < argc) { ctx->out_path = argv[++i]; continue; }
        if (strncmp(a, "-o", 2) == 0 && a[2]) { ctx->out_path = a + 2; continue; }
        if (strncmp(a, "-FE", 3) == 0 && a[3]) { ctx->out_dir = a + 3; continue; }
        if ((strncmp(a, "-Fu", 3) == 0 || strncmp(a, "-U", 2) == 0)) {
            const char *p = (a[1] == 'F') ? (a + 3) : (a + 2);
            if (p[0] && ctx->unit_path_cnt < PAS_MAX_PATHS) ctx->unit_paths[ctx->unit_path_cnt++] = p;
            continue;
        }
        if ((strncmp(a, "-Fi", 3) == 0 || strncmp(a, "-I", 2) == 0)) {
            const char *p = (a[1] == 'F') ? (a + 3) : (a + 2);
            if (p[0] && ctx->inc_path_cnt < PAS_MAX_PATHS) ctx->inc_paths[ctx->inc_path_cnt++] = p;
            continue;
        }
        if (strncmp(a, "-d", 2) == 0 || strncmp(a, "-D", 2) == 0) {
            pas_define(ctx, a + 2);
            continue;
        }
        if (strncmp(a, "--sysroot=", 10) == 0) { ctx->sysroot = a + 10; continue; }
        if (strncmp(a, "--ndk=", 6) == 0) { ctx->ndk_dir = a + 6; continue; }
        if (strncmp(a, "--bp7=", 6) == 0) { ctx->bp7_dir = a + 6; continue; }
        if (strncmp(a, "--as=", 5) == 0) { ctx->as_bin = a + 5; continue; }
        if (strncmp(a, "--ld=", 5) == 0) { ctx->ld_bin = a + 5; continue; }
        if (strncmp(a, "--elf2hunk=", 11) == 0) { ctx->elf2hunk_bin = a + 11; continue; }
        if (a[0] == '-') continue; /* ignore benign BP7/FPC flags like -O2, -M, -g, -gl, -XX */
        in_file = a;
    }

    if (!in_file) {
        fprintf(stderr, "%s: missing input Pascal source file\n", base);
        free(ctx);
        return 1;
    }

    /* Default predefined symbols */
    pas_define(ctx, "CPU68060");
    pas_define(ctx, "M68K");
    pas_define(ctx, "CPUM68K");
    pas_define(ctx, "AMIGAOS68K");
    if (ctx->target == TGT_AMIGA) pas_define(ctx, "AMIGA");
    else { pas_define(ctx, "UNIX"); pas_define(ctx, "LINUX"); pas_define(ctx, "POSIX"); }
    if (ctx->mode == MODE_OBJFPC) { pas_define(ctx, "FPC"); pas_define(ctx, "OBJFPC"); }
    else pas_define(ctx, "TP");

    /* Default unit & include search paths */
    char def_u1[PAS_MAX_STR], def_u2[PAS_MAX_STR];
    char def_i1[PAS_MAX_STR], def_i2[PAS_MAX_STR];
    snprintf(def_u1, sizeof(def_u1), "%s/units", ctx->bp7_dir);
    snprintf(def_u2, sizeof(def_u2), "%s/Pascal/Units", ctx->ndk_dir);
    snprintf(def_i1, sizeof(def_i1), "%s/include", ctx->bp7_dir);
    snprintf(def_i2, sizeof(def_i2), "%s/Pascal/Include", ctx->ndk_dir);
    if (ctx->unit_path_cnt < PAS_MAX_PATHS) ctx->unit_paths[ctx->unit_path_cnt++] = def_u1;
    if (ctx->unit_path_cnt < PAS_MAX_PATHS) ctx->unit_paths[ctx->unit_path_cnt++] = def_u2;
    if (ctx->inc_path_cnt < PAS_MAX_PATHS) ctx->inc_paths[ctx->inc_path_cnt++] = def_i1;
    if (ctx->inc_path_cnt < PAS_MAX_PATHS) ctx->inc_paths[ctx->inc_path_cnt++] = def_i2;

    pas_types_init(ctx);

    fprintf(stderr, "[STAGE 1/4] Parsing %s\n", in_file);
    fflush(stderr);
    if (!pas_parse_program(ctx, in_file) || ctx->err_cnt > 0) {
        fprintf(stderr, "Fatal: Compilation aborted (%d error(s))\n", (int)ctx->err_cnt);
        free(ctx);
        return 1;
    }

    /* Derive output path */
    char out_buf[PAS_MAX_STR];
    if (ctx->out_path && ctx->out_path[0]) {
        pas_strncpy(out_buf, ctx->out_path, sizeof(out_buf));
    } else {
        const char *bn = path_base(in_file);
        char stem[256];
        pas_strncpy(stem, bn, sizeof(stem));
        char *dot = strrchr(stem, '.');
        if (dot) *dot = '\0';
        const char *ext = ctx->emit_asm_only ? ".s" : (ctx->compile_only ? ".o" : "");
        if (ctx->out_dir && ctx->out_dir[0]) snprintf(out_buf, sizeof(out_buf), "%s/%s%s", ctx->out_dir, stem, ext);
        else snprintf(out_buf, sizeof(out_buf), "%s%s", stem, ext);
    }

    char asm_path[PAS_MAX_STR + 16], obj_path[PAS_MAX_STR + 16], elf_tmp[PAS_MAX_STR + 16];
    if (ctx->emit_asm_only) {
        pas_strncpy(asm_path, out_buf, sizeof(asm_path));
    } else {
        snprintf(asm_path, sizeof(asm_path), "%s.pas.s", out_buf);
    }
    if (ctx->compile_only) {
        pas_strncpy(obj_path, out_buf, sizeof(obj_path));
    } else {
        snprintf(obj_path, sizeof(obj_path), "%s.pas.o", out_buf);
    }
    snprintf(elf_tmp, sizeof(elf_tmp), "%s.elf.tmp", out_buf);

    fprintf(stderr, "[STAGE 2/4] Generating MC68060 assembly\n");
    fflush(stderr);
    if (!pas_codegen(ctx, asm_path) || ctx->err_cnt > 0) {
        free(ctx);
        return 1;
    }
    if (ctx->emit_asm_only) {
        if (ctx->verbose) fprintf(stderr, "Wrote assembly '%s'\n", asm_path);
        free(ctx);
        return 0;
    }

    const char *as_bin = find_tool(ctx->as_bin, "/usr/bin/m68k-linux-gnu-as", "/usr/bin/as", "/usr/local/bin/as");
    const char *ld_bin = find_tool(ctx->ld_bin, "/usr/bin/m68k-linux-gnu-ld", "/usr/bin/ld", "/usr/local/bin/ld");
    const char *cc_bin = find_tool(cc_bin_opt, "/usr/bin/m68k-linux-gnu-gcc", "/usr/bin/gcc", "/usr/local/bin/gcc");
    const char *e2h_bin = find_tool(ctx->elf2hunk_bin, "/usr/local/bin/elf2hunk", "/sys/NDK/Tools/elf2hunk", "/usr/bin/elf2hunk");

    bool gcc_available = (cc_bin && path_exists(cc_bin));
    if (use_gcc && !gcc_available) {
        fprintf(stderr, "Warning: gcc not found at '%s', falling back to %s/%s\n", cc_bin ? cc_bin : "", as_bin, ld_bin);
        use_gcc = false;
    }

    char cmd[2048];
    fprintf(stderr, "[STAGE 3/4] Assembling (%s)\n", use_gcc ? "gcc" : "as");
    fflush(stderr);
    if (use_gcc) {
        snprintf(cmd, sizeof(cmd), "\"%s\" -m68060 -c -x assembler \"%s\" -o \"%s\"", cc_bin, asm_path, obj_path);
    } else {
        snprintf(cmd, sizeof(cmd), "\"%s\" -m68060 -o \"%s\" \"%s\"", as_bin, obj_path, asm_path);
    }
    if (run_cmd(cmd, ctx->verbose) != 0) {
        fprintf(stderr, "Fatal: Assembler failed\n");
        remove(asm_path);
        free(ctx);
        return 1;
    }
    remove(asm_path);

    if (ctx->compile_only) {
        free(ctx);
        return 0;
    }

    const char *sr = (ctx->sysroot && ctx->sysroot[0]) ? ctx->sysroot : "";
    char gcc_dir[PAS_MAX_STR] = "";
    detect_libgcc_dir(sr, gcc_available ? cc_bin : NULL, gcc_dir, sizeof(gcc_dir));

    fprintf(stderr, "[STAGE 4/4] Linking (%s, %s)\n",
            use_gcc ? "gcc" : "ld",
            (ctx->target == TGT_AMIGA) ? "AmigaDOS Hunk" : "POSIX ELF32");
    fflush(stderr);

    if (ctx->target == TGT_AMIGA) {
        if (use_gcc) {
            snprintf(cmd, sizeof(cmd),
                     "\"%s\" -m68060 -nostdlib -nostartfiles -no-pie -Wl,--no-warn-rwx-segments,-q "
                     "-T \"%s/Lib/amiga_hunk.ld\" "
                     "\"%s/Lib/crt0_amiga.o\" \"%s\" "
                     "\"%s/lib/libbp7sdk_amiga.a\" \"%s/lib/libbp7rtl_amiga.a\" \"%s/Lib/libamiga.a\" \"%s/libgcc.a\" -o \"%s\"",
                     cc_bin, ctx->ndk_dir, ctx->ndk_dir, obj_path,
                     ctx->bp7_dir, ctx->bp7_dir, ctx->ndk_dir, gcc_dir, elf_tmp);
        } else {
            snprintf(cmd, sizeof(cmd),
                     "\"%s\" -m m68kelf --no-warn-rwx-segments -q -T \"%s/Lib/amiga_hunk.ld\" "
                     "\"%s/Lib/crt0_amiga.o\" \"%s\" "
                     "\"%s/lib/libbp7sdk_amiga.a\" \"%s/lib/libbp7rtl_amiga.a\" \"%s/Lib/libamiga.a\" \"%s/libgcc.a\" -o \"%s\"",
                     ld_bin, ctx->ndk_dir, ctx->ndk_dir, obj_path,
                     ctx->bp7_dir, ctx->bp7_dir, ctx->ndk_dir, gcc_dir, elf_tmp);
        }
        if (run_cmd(cmd, ctx->verbose) != 0) {
            remove(obj_path);
            fprintf(stderr, "Fatal: AmigaDOS Hunk link failed\n");
            free(ctx);
            return 1;
        }
        remove(obj_path);
        snprintf(cmd, sizeof(cmd), "\"%s\" \"%s\" \"%s\"", e2h_bin, elf_tmp, out_buf);
        if (run_cmd(cmd, ctx->verbose) != 0) {
            remove(elf_tmp);
            fprintf(stderr, "Fatal: elf2hunk conversion failed\n");
            free(ctx);
            return 1;
        }
        remove(elf_tmp);
    } else {
        if (use_gcc) {
            char sr_flag[PAS_MAX_STR + 32];
            if (sr[0]) snprintf(sr_flag, sizeof(sr_flag), "--sysroot=\"%s\"", sr);
            else sr_flag[0] = '\0';
            snprintf(cmd, sizeof(cmd),
                     "\"%s\" -m68060 %s -no-pie \"%s\" "
                     "\"%s/lib/libbp7sdk_posix.a\" \"%s/lib/libbp7rtl_posix.a\" \"%s/Lib/libamiga_elf.a\" "
                     "-lm -o \"%s\"",
                     cc_bin, sr_flag, obj_path,
                     ctx->bp7_dir, ctx->bp7_dir, ctx->ndk_dir, out_buf);
        } else {
            char sr_flag[PAS_MAX_STR + 32];
            if (sr[0]) snprintf(sr_flag, sizeof(sr_flag), "--sysroot=\"%s\"", sr);
            else sr_flag[0] = '\0';
            snprintf(cmd, sizeof(cmd),
                     "\"%s\" -m m68kelf %s -dynamic-linker /lib/ld.so.1 "
                     "\"%s/usr/lib/crt1.o\" \"%s/usr/lib/crti.o\" \"%s/crtbegin.o\" "
                     "\"%s\" \"%s/lib/libbp7sdk_posix.a\" \"%s/lib/libbp7rtl_posix.a\" \"%s/Lib/libamiga_elf.a\" "
                     "-L\"%s/usr/lib\" -L\"%s/lib\" -rpath-link \"%s/lib\" -rpath-link \"%s/usr/lib\" "
                     "-lc -lm \"%s/libgcc.a\" \"%s/crtend.o\" \"%s/usr/lib/crtn.o\" -o \"%s\"",
                     ld_bin, sr_flag, sr, sr, gcc_dir,
                     obj_path, ctx->bp7_dir, ctx->bp7_dir, ctx->ndk_dir,
                     sr, sr, sr, sr,
                     gcc_dir, gcc_dir, sr, out_buf);
        }
        if (run_cmd(cmd, ctx->verbose) != 0) {
            remove(obj_path);
            fprintf(stderr, "Fatal: POSIX ELF32 link failed\n");
            free(ctx);
            return 1;
        }
        remove(obj_path);
    }

    printf("Compiled '%s' -> '%s' (%s%s, MC68060)\n",
           in_file, out_buf,
           (ctx->target == TGT_AMIGA) ? "AmigaDOS Hunk" : "POSIX ELF32",
           use_gcc ? " via gcc" : "");
    free(ctx);
    return 0;
}
