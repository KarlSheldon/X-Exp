#include "aixasm.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0, g_fail = 0;

static void chk(const char *name, int cond) {
    if (cond) {
        g_pass++;
        printf("  [PASS] %s\n", name);
    } else {
        g_fail++;
        printf("  [FAIL] %s\n", name);
    }
}

int main(int argc, char **argv) {
    const char *repo = (argc > 1) ? argv[1] : ".";
    char inc_dir[300], ex_path[300], ex_path2[300];
    snprintf(inc_dir, sizeof(inc_dir), "%s/ndk/include_asm", repo);

    printf("=== AmI x64 Asm 1.0 Clean-Room 68060 Toolchain Suite ===\n");

    /* 1. Syntax highlighter */
    {
        const char *ln = "start:  move.l  d0,a6 ; comment";
        uint8_t cls[64];
        aixasm_highlight_line(ln, (int)strlen(ln), cls);
        chk("syntax: label token", cls[0] == ASM_TOK_LABEL);
        chk("syntax: mnemonic token", cls[8] == ASM_TOK_MNEMONIC);
        chk("syntax: register token", cls[16] == ASM_TOK_REGISTER);
        chk("syntax: comment token", cls[24] == ASM_TOK_COMMENT);
    }

    /* 2. Hello World + real exec/dos INCLUDE + Debugger execution + PutStr capture */
    {
        snprintf(ex_path, sizeof(ex_path), "%s/apps/aixasm/examples/hello_dos.asm", repo);
        aixasm_asm_opts_t opts; memset(&opts, 0, sizeof(opts));
        opts.inc_dirs[0] = inc_dir; opts.inc_count = 1; opts.emit_syms = 1;
        aixasm_asm_result_t *res = (aixasm_asm_result_t *)calloc(1, sizeof(*res));
        int rc = aixasm_assemble_file(ex_path, &opts, res);
        chk("asm hello_dos.asm OK", rc == 0 && res->ok && res->out_size > 24);
        if (rc != 0) printf("    LOG: %s\n", res->log);

        aixasm_hunk_info_t hi;
        chk("hunk parse exe OK", aixasm_parse_hunk(res->out_buf, res->out_size, &hi) == 0 && hi.is_valid && !hi.is_object);

        char hrep[2048];
        aixasm_format_hunk_report(&hi, hrep, sizeof(hrep));
        chk("hunk report mentions CODE", strstr(hrep, "CODE") != NULL);

        char hex[2048];
        aixasm_format_hex_view(res->out_buf, res->out_size, 0x00010000U, 0, 4, hex, sizeof(hex));
        chk("hex view has 03 F3 magic", strstr(hex, "00 00 03 F3") != NULL);

        char strs[1024];
        aixasm_format_ascii_strings(res->out_buf, res->out_size, 0x00010000U, 4, strs, sizeof(strs));
        chk("ascii strings finds dos.library", strstr(strs, "dos.library") != NULL);

        aixasm_dbg_t dbg;
        chk("dbg init OK", aixasm_dbg_init(&dbg) == 0);
        chk("dbg load hunk OK", aixasm_dbg_load_hunk(&dbg, res->out_buf, res->out_size, NULL, 0) == 0);
        int st = aixasm_dbg_continue(&dbg, 2000U);
        chk("dbg ran hello_dos to exit D0=0", st > 0 && dbg.exited && dbg.exit_code == 0);
        chk("dbg captured _LVOPutStr output", strstr(dbg.console_buf, "Hello from AmI x64 Asm 1.0") != NULL);
        if (!strstr(dbg.console_buf, "Hello from AmI x64 Asm 1.0")) {
            printf("    stop=%s console='%s'\n", dbg.stop_reason, dbg.console_buf);
        }
        aixasm_dbg_free(&dbg);
        aixasm_result_free(res);
        free(res);
    }

    /* 3. PIC (Position-Independent) mode — zero relocs */
    {
        snprintf(ex_path, sizeof(ex_path), "%s/apps/aixasm/examples/pic_reloc.asm", repo);
        aixasm_asm_opts_t opts; memset(&opts, 0, sizeof(opts));
        opts.inc_dirs[0] = inc_dir; opts.inc_count = 1; opts.mode = AIXASM_MODE_PIC;
        aixasm_asm_result_t *res = (aixasm_asm_result_t *)calloc(1, sizeof(*res));
        int rc = aixasm_assemble_file(ex_path, &opts, res);
        chk("asm pic_reloc.asm OK with 0 relocs", rc == 0 && res->reloc_count == 0);
        if (rc == 0) {
            aixasm_dbg_t dbg; aixasm_dbg_init(&dbg);
            aixasm_dbg_load_hunk(&dbg, res->out_buf, res->out_size, NULL, 0);
            aixasm_dbg_continue(&dbg, 2000U);
            chk("pic_reloc runs & prints [PIC]", dbg.exited && dbg.exit_code == 0 && strstr(dbg.console_buf, "[PIC] Zero HUNK_RELOC32") != NULL);
            aixasm_dbg_free(&dbg);
        }
        if (rc != 0) printf("    LOG: %s\n", res->log);
        aixasm_result_free(res);
        free(res);
    }

    /* 4. Macros, PROC/ENDP, local labels, REPT & IFNE */
    {
        snprintf(ex_path, sizeof(ex_path), "%s/apps/aixasm/examples/macros_proc.asm", repo);
        aixasm_asm_opts_t opts; memset(&opts, 0, sizeof(opts));
        aixasm_asm_result_t *res = (aixasm_asm_result_t *)calloc(1, sizeof(*res));
        int rc = aixasm_assemble_file(ex_path, &opts, res);
        chk("asm macros_proc.asm OK", rc == 0 && res->ok);
        if (rc != 0) printf("    LOG: %s\n", res->log);
        if (rc == 0) {
            aixasm_dbg_t dbg; aixasm_dbg_init(&dbg);
            aixasm_dbg_load_hunk(&dbg, res->out_buf, res->out_size, NULL, 0);
            aixasm_dbg_continue(&dbg, 2000U);
            chk("macros_proc computes D0=123", dbg.exited && dbg.cpu.d[0] == 123U);
            if (dbg.cpu.d[0] != 123U) printf("    D0=%u stop=%s\n", dbg.cpu.d[0], dbg.stop_reason);
            aixasm_dbg_free(&dbg);
        }
        aixasm_result_free(res);
        free(res);
    }

    /* 5. MC68060 FPU + MULS.L + BFEXTU + Profiler */
    {
        snprintf(ex_path, sizeof(ex_path), "%s/apps/aixasm/examples/fpu_68060.asm", repo);
        aixasm_asm_opts_t opts; memset(&opts, 0, sizeof(opts));
        opts.inc_dirs[0] = inc_dir; opts.inc_count = 1;
        aixasm_asm_result_t *res = (aixasm_asm_result_t *)calloc(1, sizeof(*res));
        int rc = aixasm_assemble_file(ex_path, &opts, res);
        chk("asm fpu_68060.asm OK", rc == 0 && res->ok);
        if (rc != 0) printf("    LOG: %s\n", res->log);
        if (rc == 0) {
            aixasm_dbg_t dbg; aixasm_dbg_init(&dbg);
            aixasm_dbg_load_hunk(&dbg, res->out_buf, res->out_size, NULL, 0);
            aixasm_dbg_continue(&dbg, 2000U);
            chk("fpu_68060 D0=180 (sqrt/mul/add)", dbg.exited && dbg.cpu.d[0] == 180U);
            chk("profiler records FPU & branch stats", dbg.prof_insns > 15 && dbg.prof_fpu > 0 && dbg.prof_branch > 0);
            char prep[2048];
            aixasm_dbg_prof_report(&dbg, prep, sizeof(prep), 8);
            chk("profiler report formatted", strstr(prep, "MC68060 Profile:") != NULL);
            if (dbg.cpu.d[0] != 180U) printf("    D0=%u D2=%u D4=%X stop=%s\n", dbg.cpu.d[0], dbg.cpu.d[2], dbg.cpu.d[4], dbg.stop_reason);
            aixasm_dbg_free(&dbg);
        }
        aixasm_result_free(res);
        free(res);
    }

    /* 6. Multi-object Hunk linker (link_main.o + link_helper.o -> exe) */
    {
        snprintf(ex_path, sizeof(ex_path), "%s/apps/aixasm/examples/link_main.asm", repo);
        snprintf(ex_path2, sizeof(ex_path2), "%s/apps/aixasm/examples/link_helper.asm", repo);
        aixasm_asm_opts_t opts; memset(&opts, 0, sizeof(opts));
        opts.inc_dirs[0] = inc_dir; opts.inc_count = 1; opts.emit_obj = 1;
        aixasm_asm_result_t *r1 = (aixasm_asm_result_t *)calloc(1, sizeof(*r1));
        aixasm_asm_result_t *r2 = (aixasm_asm_result_t *)calloc(1, sizeof(*r2));
        int ok1 = aixasm_assemble_file(ex_path, &opts, r1);
        int ok2 = aixasm_assemble_file(ex_path2, &opts, r2);
        chk("asm link_main.o & link_helper.o OK", ok1 == 0 && ok2 == 0);
        if (ok1 == 0 && ok2 == 0) {
            aixasm_write_file("/tmp/aixasm_t1.o", r1->out_buf, r1->out_size);
            aixasm_write_file("/tmp/aixasm_t2.o", r2->out_buf, r2->out_size);
            const char *objs[2] = { "/tmp/aixasm_t1.o", "/tmp/aixasm_t2.o" };
            char llog[1024];
            int lrc = aixasm_link_objects(objs, 2, "/tmp/aixasm_linked", llog, sizeof(llog));
            chk("link 2 Hunk .o -> exe OK", lrc == 0);
            if (lrc != 0) printf("    LINK LOG: %s\n", llog);
            if (lrc == 0) {
                size_t lsz = 0; uint8_t *lb = aixasm_read_file("/tmp/aixasm_linked", &lsz);
                aixasm_dbg_t dbg; aixasm_dbg_init(&dbg);
                aixasm_dbg_load_hunk(&dbg, lb, lsz, NULL, 0);
                aixasm_dbg_continue(&dbg, 2000U);
                chk("linked exe runs & prints [LINKED]", dbg.exited && strstr(dbg.console_buf, "[LINKED]") != NULL);
                aixasm_dbg_free(&dbg);
                free(lb);
            }
        }
        aixasm_result_free(r1); aixasm_result_free(r2);
        free(r1); free(r2);
    }

    /* 7. 68060 Disassembler + LVO annotation + re-assemblable source */
    {
        uint8_t sample[8] = { 0x4E, 0xAE, 0xFD, 0xD8, 0x4E, 0x71, 0x4E, 0x75 }; /* jsr -$228(a6); nop; rts */
        char dline[128];
        int step = aixasm_disasm_one(sample, sizeof(sample), 0x1000, NULL, NULL, dline, sizeof(dline));
        chk("disasm jsr -552(a6) annotates OpenLibrary", step == 4 && strstr(dline, "_LVOOpenLibrary") != NULL);
        char src_out[512];
        aixasm_disasm_to_source(sample, sizeof(sample), 0x1000, 10, src_out, sizeof(src_out));
        chk("disasm_to_source emits ORG/END", strstr(src_out, "ORG") != NULL && strstr(src_out, "END") != NULL);
    }

    /* 8. Monitor (A, M, D, E, F, T, B, R, P) */
    {
        aixasm_dbg_t dbg; aixasm_dbg_init(&dbg);
        aixasm_mon_ctx_t mon; aixasm_mon_init(&mon, &dbg);
        char rep[1024];
        aixasm_mon_exec(&mon, "A 00010000 moveq #42,d0", rep, sizeof(rep));
        chk("mon inline assemble OK", strstr(rep, "Assembled 2 byte") != NULL);
        aixasm_mon_exec(&mon, "D 00010000 1", rep, sizeof(rep));
        chk("mon disasm sees moveq #42,d0", strstr(rep, "moveq") != NULL && strstr(rep, "#42") != NULL);
        aixasm_mon_exec(&mon, "F 00011000 16 41", rep, sizeof(rep));
        aixasm_mon_exec(&mon, "T 00011000 16 AAA", rep, sizeof(rep));
        chk("mon fill + text search OK", strstr(rep, "Found 'AAA'") != NULL);
        aixasm_mon_exec(&mon, "R d0=1234", rep, sizeof(rep));
        chk("mon set reg OK", dbg.cpu.d[0] == 0x1234U);
        aixasm_dbg_free(&dbg);
    }

    /* 9. Gemini AI JSON builder, parser & local 68060 fallback */
    {
        char req[1024];
        aixasm_gemini_build_request(AIXASM_AI_EXPLAIN, "check \"pairing\"", "moveq #1,d0\naddq.l #2,d1", req, sizeof(req));
        chk("gemini JSON escapes quotes & newlines", strstr(req, "\\\"pairing\\\"") != NULL && strstr(req, "\\n") != NULL);

        const char *fake_ok = "{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"Dual-issued in pOEP+sOEP\\nLine 2\"}]}}]}";
        char txt[256], err[128];
        int prc = aixasm_gemini_parse_response(fake_ok, txt, sizeof(txt), err, sizeof(err));
        chk("gemini JSON parses response text", prc == 0 && strstr(txt, "Dual-issued") != NULL && strchr(txt, '\n') != NULL);

        const char *fake_err = "{\"error\":{\"message\":\"API key not valid\"}}";
        int erc = aixasm_gemini_parse_response(fake_err, txt, sizeof(txt), err, sizeof(err));
        chk("gemini JSON parses error message", erc != 0 && strstr(err, "API key") != NULL);

        char lref[1024];
        aixasm_local_ref_search(AIXASM_AI_QUERY, "68060 pOEP pairing", "", lref, sizeof(lref));
        chk("local 68060 fallback OK", strstr(lref, "Local 68060 Ref") != NULL && strstr(lref, "sOEP") != NULL);
    }

    printf("=== AmI x64 Asm Suite: %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
