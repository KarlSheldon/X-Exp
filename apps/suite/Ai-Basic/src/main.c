#include "abasic.h"
#include "gfx.h"
#include "ide.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(void)
{
    printf("ABasiC %s (%s) - MetaComCo ABasiC IDE & Interpreter for Amiga 68060 (RTG/AGA)\n",
           ABASIC_VERSION, ABASIC_DATE);
    printf("\nUsage:\n");
    printf("  ABasiC                           Launch native RTG/AGA ABasiC IDE\n");
    printf("  ABasiC [options] <program[.bas]> Run BASIC program directly from CLI\n");
    printf("  ABasiC --ide [program[.bas]]     Open program in IDE\n");
    printf("  ABasiC --repl                    Start CLI interactive REPL\n");
    printf("\nOptions:\n");
    printf("  --rtg             Force CyberGraphX/RTG screen output\n");
    printf("  --aga             Force native AGA chipset screen output\n");
    printf("  --auto            Prefer RTG when available, else fallback to AGA (default)\n");
    printf("  --width <W>       Requested screen width (e.g. 320, 640, 800)\n");
    printf("  --height <H>      Requested screen height (e.g. 200, 256, 480, 600)\n");
    printf("  --depth <D>       Requested bitplane depth (1..8)\n");
    printf("  --check <file>    Syntax-check program without executing\n");
    printf("  --dump <file.ppm> Save final graphics framebuffer to PPM file\n");
    printf("  --version         Show version and target info\n");
    printf("  --help, ?         Show this help text\n");
}

static void print_version(void)
{
    printf("ABasiC %s (%s) - AmigaOS 3.1+ MC68060/FPU (RTG/AGA)\n",
           ABASIC_VERSION, ABASIC_DATE);
}

static int parse_cli(int argc, char **argv, AbRunOptions *opts)
{
    int i;
    memset(opts, 0, sizeof(*opts));
    opts->display_mode = GFX_DISPLAY_AUTO;

    if (argc == 0) {
        return ab_sys_parse_workbench((void *)argv, opts);
    }

    if (argc == 1) {
        opts->mode_ide = 1;
        return 1;
    }

    for (i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0 || strcmp(arg, "?") == 0) {
            print_usage();
            return 0;
        }
        if (strcmp(arg, "--version") == 0 || strcmp(arg, "-v") == 0) {
            print_version();
            return 0;
        }
        if (strcmp(arg, "--ide") == 0) {
            opts->mode_ide = 1;
        } else if (strcmp(arg, "--repl") == 0) {
            opts->mode_repl = 1;
        } else if (strcmp(arg, "--rtg") == 0) {
            opts->display_mode = GFX_DISPLAY_RTG;
        } else if (strcmp(arg, "--aga") == 0) {
            opts->display_mode = GFX_DISPLAY_AGA;
        } else if (strcmp(arg, "--auto") == 0) {
            opts->display_mode = GFX_DISPLAY_AUTO;
        } else if (strcmp(arg, "--width") == 0 && i + 1 < argc) {
            opts->req_width = atoi(argv[++i]);
        } else if (strcmp(arg, "--height") == 0 && i + 1 < argc) {
            opts->req_height = atoi(argv[++i]);
        } else if (strcmp(arg, "--depth") == 0 && i + 1 < argc) {
            opts->req_depth = atoi(argv[++i]);
        } else if (strcmp(arg, "--check") == 0 && i + 1 < argc) {
            opts->mode_check = 1;
            opts->program_path = argv[++i];
        } else if (strcmp(arg, "--dump") == 0 && i + 1 < argc) {
            opts->dump_ppm_path = argv[++i];
        } else if (strcmp(arg, "--") == 0) {
            if (i + 1 < argc) {
                opts->program_path = argv[++i];
                opts->prog_argc = argc - (i + 1);
                opts->prog_argv = &argv[i + 1];
            }
            break;
        } else if (arg[0] == '-' && arg[1] == '-') {
            fprintf(stderr, "ABasiC: Unknown option '%s'\n", arg);
            return -1;
        } else {
            opts->program_path = arg;
            opts->prog_argc = argc - (i + 1);
            opts->prog_argv = &argv[i + 1];
            break;
        }
    }

    if (!opts->program_path && !opts->mode_repl && !opts->mode_check) {
        opts->mode_ide = 1;
    }
    return 1;
}

static int run_repl(AbState *st)
{
    char line[ABASIC_MAX_LINE_LEN + 64];
    printf("ABasiC %s (%s) - CLI Immediate Mode\nReady\n", ABASIC_VERSION, ABASIC_DATE);
    while (!st->exit_requested) {
        if (!fgets(line, sizeof(line), stdin)) break;
        {
            size_t len = strlen(line);
            while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
                line[--len] = '\0';
            }
        }
        ab_exec_immediate(st, line);
    }
    return st->return_code;
}

int main(int argc, char **argv)
{
    AbRunOptions opts;
    AbState *st;
    int rc = 0;
    int prc;

    ab_sys_init();
    prc = parse_cli(argc, argv, &opts);
    if (prc == 0) {
        ab_sys_shutdown();
        return 0;
    }
    if (prc < 0) {
        ab_sys_shutdown();
        return 10;
    }

    st = ab_create();
    if (!st) {
        fprintf(stderr, "ABasiC: Out of memory\n");
        ab_sys_shutdown();
        return 10;
    }
    st->display_pref = opts.display_mode;
    st->gfx_req_w = opts.req_width;
    st->gfx_req_h = opts.req_height;
    st->gfx_req_d = opts.req_depth;
    st->dump_ppm_path = opts.dump_ppm_path;
    st->prog_argc = opts.prog_argc;
    st->prog_argv = opts.prog_argv;

    if (opts.mode_ide) {
        rc = ide_run(st, &opts);
    } else if (opts.mode_repl) {
        rc = run_repl(st);
    } else if (opts.mode_check) {
        if (ab_prog_load(st, opts.program_path, 0, 1) < 0) {
            rc = 10;
        } else {
            int errs = ab_check_syntax_program(st);
            if (errs == 0) {
                printf("Syntax OK (%lu lines)\n", (unsigned long)st->line_count);
                rc = 0;
            } else {
                rc = 10;
            }
        }
    } else if (opts.program_path) {
        if (ab_prog_load(st, opts.program_path, 0, 1) < 0) {
            rc = 10;
        } else {
            /* If user explicitly forced --rtg or --aga with --dump, open upfront */
            if (opts.dump_ppm_path && opts.display_mode != GFX_DISPLAY_AUTO) {
                if (ab_ensure_gfx(st, 0) < 0) {
                    ab_destroy(st);
                    ab_sys_shutdown();
                    return 10;
                }
            }
            if (ab_run_program(st, 0, 1) < 0) {
                rc = st->return_code ? st->return_code : 10;
            } else {
                rc = st->return_code;
            }
            if (opts.dump_ppm_path && st->gfx && st->gfx->fb) {
                if (gfx_save_ppm(st->gfx, opts.dump_ppm_path) == 0) {
                    printf("Saved PPM: %s (%dx%d)\n",
                           opts.dump_ppm_path, st->gfx->width, st->gfx->height);
                } else {
                    fprintf(stderr, "ABasiC: Failed to write PPM '%s'\n",
                            opts.dump_ppm_path);
                    rc = 10;
                }
            }
        }
    }

    ab_destroy(st);
    ab_sys_shutdown();
    return rc;
}
