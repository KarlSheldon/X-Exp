#include "abasic.h"
#include "gfx.h"
#include "ide.h"
#include "github.h"
#include "help.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char cap_buf[65536];
static size_t cap_len = 0;

static void cap_out(void *ctx, const char *s, size_t n)
{
    (void)ctx;
    if (cap_len + n < sizeof(cap_buf) - 1) {
        memcpy(cap_buf + cap_len, s, n);
        cap_len += n;
        cap_buf[cap_len] = '\0';
    }
}

static void reset_cap(void)
{
    cap_len = 0;
    cap_buf[0] = '\0';
}

static AbState *new_test_state(void)
{
    AbState *st = ab_create();
    assert(st != NULL);
    st->io_ctx = NULL;
    st->out_fn = cap_out;
    reset_cap();
    return st;
}

static void test_math_and_errata_r85(void)
{
    AbState *st = new_test_state();
    assert(ab_exec_immediate(st, "10 PRINT (ATN(.5774))*(180/PI)") == 0);
    assert(ab_run_program(st, 0, 1) == 0);
    assert(strstr(cap_buf, "30.0021369781408") != NULL);

    reset_cap();
    assert(ab_exec_immediate(st, "PRINT TAN(PI/4)") == 0);
    assert(fabs(strtod(cap_buf, NULL) - 1.0) < 1e-9);

    /* Operator precedence: ^, unary -, *, /, \, MOD, +, -, relational, NOT/AND/OR/XOR/EQV/IMP */
    reset_cap();
    assert(ab_exec_immediate(st, "PRINT 2^3, 17\\5, 17 MOD 5, (3=3), (1 EQV 1), (0 IMP 1)") == 0);
    assert(strstr(cap_buf, "8") != NULL && strstr(cap_buf, "3") != NULL && strstr(cap_buf, "2") != NULL);
    assert(strstr(cap_buf, "-1") != NULL);

    ab_destroy(st);
    printf("PASS: math, precedence, Errata R-84/R-85\n");
}

static void test_strings_and_print_using(void)
{
    AbState *st = new_test_state();
    assert(ab_exec_immediate(st, "A$=\"STAIR\"+CHR$(10)+SPACE$(5)+\"STEP\"") == 0);
    reset_cap();
    assert(ab_exec_immediate(st, "PRINT LEN(A$)") == 0);
    assert(strstr(cap_buf, "15") != NULL);

    /* Errata R-48: trailing minus format */
    reset_cap();
    assert(ab_exec_immediate(st, "PRINT USING \"##.##-\"; -12.34") == 0);
    assert(strstr(cap_buf, "12.34-") != NULL);

    /* REPLACE$ statement */
    assert(ab_exec_immediate(st, "B$=\"HELLO WORLD\"") == 0);
    assert(ab_exec_immediate(st, "REPLACE$(B$,7,5)=\"AMIGA\"") == 0);
    reset_cap();
    assert(ab_exec_immediate(st, "PRINT B$") == 0);
    assert(strstr(cap_buf, "HELLO AMIGA") != NULL);

    /* Errata R-148: VARPTR string descriptor header */
    assert(ab_exec_immediate(st, "L$=\"graphics.library\"+CHR$(0)") == 0);
    reset_cap();
    assert(ab_exec_immediate(st, "PRINT PEEK_W(VARPTR(L$))") == 0);
    assert(strstr(cap_buf, "17") != NULL);

    /* Binary conversions (big-endian round-trip) */
    assert(ab_exec_immediate(st, "X% = CVI(MKI$(68060))") == 0);
    reset_cap();
    assert(ab_exec_immediate(st, "PRINT X%") == 0);
    assert(strstr(cap_buf, "68060") != NULL);

    assert(ab_exec_immediate(st, "Y# = CVD(MKD$(123.456789#))") == 0);
    reset_cap();
    assert(ab_exec_immediate(st, "PRINT Y#") == 0);
    assert(strstr(cap_buf, "123.456789") != NULL);

    ab_destroy(st);
    printf("PASS: strings, PRINT USING (R-48), REPLACE$, VARPTR (R-148), big-endian CV*/MK*\n");
}

static void test_swap_and_errata_r34(void)
{
    AbState *st = new_test_state();
    assert(ab_exec_immediate(st, "DIM A%(3) : A%(0)=11 : A%(1)=22 : SWAP A%(0),A%(1)") == 0);
    reset_cap();
    assert(ab_exec_immediate(st, "PRINT A%(0);A%(1)") == 0);
    assert(strstr(cap_buf, "22") != NULL && strstr(cap_buf, "11") != NULL);

    /* Whole array SWAP must fail (Errata R-34) */
    st->suppress_stderr = 1;
    assert(ab_exec_immediate(st, "DIM B%(3) : SWAP A%(),B%()") < 0);
    assert(st->last_err == ERR_ILLEGAL_FUNC);
    st->suppress_stderr = 0;

    ab_destroy(st);
    printf("PASS: SWAP elements and whole-array rejection (R-34)\n");
}

static void test_flow_def_fn_and_errors(void)
{
    AbState *st = new_test_state();
    ab_prog_set_line(st, 10, "DEF FNSQ(X) = X * X + 1");
    ab_prog_set_line(st, 20, "SUM = 0 : I = 1");
    ab_prog_set_line(st, 30, "WHILE I <= 5");
    ab_prog_set_line(st, 40, "  SUM = SUM + FNSQ(I)");
    ab_prog_set_line(st, 50, "  I = I + 1");
    ab_prog_set_line(st, 60, "WEND");
    ab_prog_set_line(st, 70, "PRINT \"SUM=\"; SUM");
    ab_prog_set_line(st, 80, "READ A$, B% : PRINT A$; B%");
    ab_prog_set_line(st, 90, "DATA \"AMIGA\", 1200");
    ab_prog_set_line(st, 100, "ON ERROR GOTO 200");
    ab_prog_set_line(st, 110, "ERROR 11");
    ab_prog_set_line(st, 120, "END");
    ab_prog_set_line(st, 200, "PRINT \"TRAP ERR=\"; ERR; \"ERL=\"; ERL; \"MSG=\"; ERR$");
    ab_prog_set_line(st, 210, "END");
    assert(ab_run_program(st, 0, 1) == 0);
    assert(strstr(cap_buf, "SUM= 60") != NULL);
    assert(strstr(cap_buf, "AMIGA 1200") != NULL);
    assert(strstr(cap_buf, "TRAP ERR= 11") != NULL);
    assert(strstr(cap_buf, "Divide by zero") != NULL);

    /* RENUMBER check */
    assert(ab_prog_renumber(st, 100, 0, 10) == 0);
    assert(st->lines[0].lineno == 100);
    assert(strstr(st->lines[9].text, "220") != NULL);

    /* Debug BREAK + CONT */
    ab_prog_clear(st);
    ab_prog_set_line(st, 10, "X = 1");
    ab_prog_set_line(st, 20, "X = 2");
    ab_prog_set_line(st, 30, "PRINT \"DONE X=\"; X");
    ab_exec_immediate(st, "BREAK 20");
    reset_cap();
    assert(ab_run_program(st, 0, 1) == 0);
    assert(st->paused == 1);
    assert(ab_cont_program(st) == 0);
    assert(strstr(cap_buf, "DONE X= 2") != NULL);

    ab_destroy(st);
    printf("PASS: WHILE/WEND, DEF FN, DATA/READ, ON ERROR, RENUMBER, BREAK/CONT\n");
}

static void test_file_io_and_bsave(void)
{
    AbState *st = new_test_state();
    ab_prog_set_line(st, 10, "OPEN \"O\", #1, \"/tmp/ab_t_seq.txt\"");
    ab_prog_set_line(st, 20, "PRINT #1, \"ALPHA\"");
    ab_prog_set_line(st, 30, "CLOSE #1");
    ab_prog_set_line(st, 40, "APPEND #1, \"/tmp/ab_t_seq.txt\"");
    ab_prog_set_line(st, 50, "PRINT #1, \"BETA\"");
    ab_prog_set_line(st, 60, "CLOSE #1");
    ab_prog_set_line(st, 70, "OPEN \"I\", #1, \"/tmp/ab_t_seq.txt\"");
    ab_prog_set_line(st, 80, "LINE INPUT #1, A$ : LINE INPUT #1, B$");
    ab_prog_set_line(st, 90, "CLOSE #1 : PRINT A$; \"/\"; B$");
    ab_prog_set_line(st, 100, "OPEN \"R\", #2, \"/tmp/ab_t_rnd.dat\", 16");
    ab_prog_set_line(st, 110, "FIELD #2, 12 AS N$, 4 AS V$");
    ab_prog_set_line(st, 120, "LSET N$ = \"A4000\" : LSET V$ = MKI$(68060) : RPUT #2, 1");
    ab_prog_set_line(st, 130, "LSET N$ = \"\" : RGET #2, 1");
    ab_prog_set_line(st, 140, "PRINT LEFT$(N$,5); \"=\"; CVI(V$)");
    ab_prog_set_line(st, 150, "CLOSE #2");
    ab_prog_set_line(st, 160, "SCRATCH \"/tmp/ab_t_seq.txt\"");
    ab_prog_set_line(st, 170, "SCRATCH \"/tmp/ab_t_rnd.dat\"");
    ab_prog_set_line(st, 180, "END");
    assert(ab_run_program(st, 0, 1) == 0);
    assert(strstr(cap_buf, "ALPHA/BETA") != NULL);
    assert(strstr(cap_buf, "A4000= 68060") != NULL);

    /* CHDIR updates current_dir (Errata R-142) */
    assert(ab_file_chdir(st, "/tmp") == 0);
    assert(strcmp(st->current_dir, "/tmp") == 0);

    /* BSAVE / BLOAD 12-byte header */
    {
        uint8_t src[8] = {1, 2, 3, 4, 5, 6, 7, 8};
        uint8_t dst[8] = {0};
        assert(ab_file_bsave(st, "/tmp/ab_t_bin.dat", (uintptr_t)src, 8) == 0);
        assert(ab_file_bload(st, "/tmp/ab_t_bin.dat", (uintptr_t)dst) == 0);
        assert(memcmp(src, dst, 8) == 0);
        remove("/tmp/ab_t_bin.dat");
    }

    ab_destroy(st);
    printf("PASS: sequential/random file I/O, RGET#/RPUT# (R-167), CHDIR (R-142), BSAVE/BLOAD\n");
}

static void test_graphics_and_ide(void)
{
    AbState *st = new_test_state();
    assert(ab_prog_load(st, "examples/graphics_demo.bas", 0, 1) == 0);
    assert(ab_run_program(st, 0, 1) == 0);
    assert(st->gfx != NULL && st->gfx->fb != NULL);
    /* Verify circle center filled with pen 5 (orange) */
    assert(gfx_get_pixel(st->gfx, 220, 70) == 5);
    assert(ab_exec_immediate(st, "P% = PIXEL(220, 70)") == 0);
    {
        AbVar *pv = ab_var_find(st, "P%");
        assert(pv != NULL && pv->scalar.i == 5);
    }
    assert(gfx_save_ppm(st->gfx, "/tmp/test_abasic_gfx.ppm") == 0);

    /* Verify FONT clears screen (Errata R-105) */
    assert(ab_exec_immediate(st, "PENA 3 : PENB 0 : DRAW (10,10) : FONT 1") == 0);
    assert(gfx_get_pixel(st->gfx, 10, 10) == 0);

    /* Verify BOX omitting first corner uses cursor (Errata R-100) */
    assert(ab_exec_immediate(st, "PENA 6 : LOCATE (5,5) : BOX (15,15), 1") == 0);
    assert(gfx_get_pixel(st->gfx, 10, 10) == 6);

    /* Verify shapes_demo (SSHAPE/GSHAPE/MAT AREA/WINDOW/CMD) */
    assert(ab_prog_load(st, "examples/shapes_demo.bas", 0, 1) == 0);
    assert(ab_run_program(st, 0, 1) == 0);
    assert(gfx_get_pixel(st->gfx, 50, 40) == 5);

    /* Verify IDE buffer & rendering */
    {
        GfxContext *ig = gfx_create_context(640, 480, 8);
        IdeState ide;
        GfxEvent ev;
        gfx_plat_open(ig, GFX_DISPLAY_RTG, 640, 480, 8, 1, "Test IDE", NULL, 0);
        ide_init_state(&ide, st, ig);
        ide_render(&ide);
        assert(gfx_save_ppm(ig, "/tmp/test_abasic_ide.ppm") == 0);
        /* Toggle theme & Help dialog */
        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_KEY; ev.key = GFX_KEY_F1;
        ide_handle_event(&ide, &ev);
        assert(ide.dialog == IDE_DLG_HELP);
        ide_render(&ide);
        gfx_plat_close(ig);
        gfx_destroy_context(ig);
    }

    ab_destroy(st);
    printf("PASS: graphics rasterizer, Errata R-100/R-105, SSHAPE/GSHAPE/WINDOW/CMD, IDE render\n");
}

static void test_sound_and_speech(void)
{
    AbState *st = new_test_state();
    assert(ab_prog_load(st, "examples/sound_demo.bas", 0, 1) == 0);
    assert(ab_run_program(st, 0, 1) == 0);
    assert(strstr(cap_buf, "Assigned sound channel: 0") != NULL);
    assert(strstr(cap_buf, "HEHLOW") != NULL);
    ab_destroy(st);
    printf("PASS: sound/WAVE/VOLUME/AUDIO/INPLAY, TRANSLATE$ (R-134), NARRATE\n");
}

static void test_errata_program(void)
{
    AbState *st = new_test_state();
    assert(ab_prog_load(st, "examples/errata_tests.bas", 0, 1) == 0);
    assert(ab_run_program(st, 0, 1) == 0);
    assert(strstr(cap_buf, "PASS: ALL REV-A ERRATA CHECKS PASSED") != NULL);
    ab_destroy(st);
    printf("PASS: examples/errata_tests.bas\n");
}

static char mock_last_method[16];
static char mock_last_path[512];
static char mock_last_body[4096];

static int mock_gh_http(const char *method, const char *host, const char *path,
                        const char *token, const char *user_agent,
                        const char *body, size_t body_len,
                        int *out_status, char **out_body, size_t *out_body_len,
                        char *err, size_t errcap)
{
    const char *resp = "{}";
    int status = 200;
    (void)host; (void)token; (void)user_agent; (void)err; (void)errcap;
    snprintf(mock_last_method, sizeof(mock_last_method), "%s", method ? method : "");
    snprintf(mock_last_path, sizeof(mock_last_path), "%s", path ? path : "");
    if (body && body_len > 0) {
        size_t n = body_len < sizeof(mock_last_body) - 1 ? body_len : sizeof(mock_last_body) - 1;
        memcpy(mock_last_body, body, n);
        mock_last_body[n] = '\0';
    } else {
        mock_last_body[0] = '\0';
    }

    if (strcmp(method, "GET") == 0 && strcmp(path, "/user") == 0) {
        resp = "{\"login\":\"karltest\"}";
    } else if (strcmp(method, "GET") == 0 && strncmp(path, "/repos/karl/abasic", 18) == 0 &&
               strstr(path, "/contents") == NULL) {
        resp = "{\"full_name\":\"karl/abasic\",\"default_branch\":\"main\"}";
    } else if (strcmp(method, "GET") == 0 && strncmp(path, "/repos/karl/abasic/contents?", 28) == 0) {
        resp = "["
               "{\"name\":\"mixed.bas\",\"path\":\"mixed.bas\",\"type\":\"file\",\"size\":32,\"sha\":\"sha777\"},"
               "{\"name\":\"demos\",\"path\":\"demos\",\"type\":\"dir\",\"size\":0,\"sha\":\"dir111\"}"
               "]";
    } else if (strcmp(method, "GET") == 0 && strncmp(path, "/repos/karl/abasic/contents/mixed.bas", 37) == 0) {
        /* "10 PRINT \"A\"\nPRINT \"B\"\n" encoded in base64 with embedded CRLF */
        resp = "{\"name\":\"mixed.bas\",\"sha\":\"sha777\",\"encoding\":\"base64\","
               "\"content\":\"MTAgUFJJTlQgIkEi\\r\\nClBSSU5UICJCIgo=\"}";
    } else if (strcmp(method, "GET") == 0 && strncmp(path, "/repos/karl/abasic/contents/new.bas", 35) == 0) {
        status = 404;
        resp = "{\"message\":\"Not Found\"}";
    } else if (strcmp(method, "GET") == 0 && strncmp(path, "/repos/karl/abasic/contents/old.bas", 35) == 0) {
        resp = "{\"name\":\"old.bas\",\"sha\":\"oldsha55\"}";
    } else if (strcmp(method, "PUT") == 0 && strncmp(path, "/repos/karl/abasic/contents/", 28) == 0) {
        status = 200;
        resp = "{\"content\":{\"sha\":\"newsha88\"}}";
    } else {
        status = 404;
        resp = "{\"message\":\"Unhandled\"}";
    }

    *out_status = status;
    *out_body_len = strlen(resp);
    *out_body = (char *)malloc(*out_body_len + 1);
    assert(*out_body != NULL);
    memcpy(*out_body, resp, *out_body_len + 1);
    return 0;
}

static void test_github_integration(void)
{
    const char *src = "10 PRINT \"ABasiC\"\n";
    char *b64 = NULL, *chunked = NULL, *pulled = NULL;
    uint8_t *dec = NULL;
    size_t b64_len = 0, dec_len = 0, chunk_len = 0, pulled_len = 0;
    char esc[64], val[64], mask[64], summary[160], sha[64], err[160];
    GhConfig cfg, loaded;
    GhEntry items[8];
    int count = 0;

    /* Base64 round-trip & CR/LF stripping */
    assert(gh_base64_encode((const uint8_t *)src, strlen(src), &b64, &b64_len) == 0);
    assert(gh_base64_decode(b64, b64_len, &dec, &dec_len) == 0);
    assert(dec_len == strlen(src) && memcmp(dec, src, dec_len) == 0);
    free(b64); free(dec);

    /* JSON & chunked decoding */
    gh_json_escape("a\"b\\c\nd", esc, sizeof(esc));
    assert(strcmp(esc, "a\\\"b\\\\c\\nd") == 0);
    assert(gh_json_extract_string("{\"k\":\"v\\n\\\"1\\\"\"}", "k", val, sizeof(val)) == 0);
    assert(strcmp(val, "v\n\"1\"") == 0);
    {
        const char *raw = "4\r\nTEST\r\n3\r\n123\r\n0\r\n\r\n";
        assert(gh_decode_chunked(raw, strlen(raw), &chunked, &chunk_len) == 0);
        assert(chunk_len == 7 && memcmp(chunked, "TEST123", 7) == 0);
        free(chunked);
    }

    /* Mask token & config round-trip */
    gh_mask_token("ghp_1234567890abcdef", mask, sizeof(mask));
    assert(strcmp(mask, "********cdef") == 0);
    gh_config_init(&cfg, "karl/abasic");
    snprintf(cfg.branch, sizeof(cfg.branch), "main");
    snprintf(cfg.remote_path, sizeof(cfg.remote_path), "mixed.bas");
    snprintf(cfg.token, sizeof(cfg.token), "ghp_abasictok123456");
    assert(gh_config_save(&cfg, "abasic_test_gh.cfg") == 0);
    gh_config_init(&loaded, "");
    assert(gh_config_load(&loaded, "abasic_test_gh.cfg") == 0);
    assert(strcmp(loaded.repo, "karl/abasic") == 0 && strcmp(loaded.token, "ghp_abasictok123456") == 0);
    remove(".abasic_test_gh.cfg");

    /* Mocked REST calls */
    gh_set_http_fn(mock_gh_http);
    assert(gh_test_connection(&cfg, "ABasiC-IDE/1.0", summary, sizeof(summary), err, sizeof(err)) == 0);
    assert(strstr(summary, "karltest") != NULL);
    {
        GhConfig pub = cfg;
        pub.token[0] = '\0';
        assert(gh_test_connection(&pub, "ABasiC-IDE/1.0", summary, sizeof(summary), err, sizeof(err)) == 0);
        assert(strstr(summary, "karl/abasic") != NULL);
    }
    assert(gh_list_contents(&cfg, "", "ABasiC-IDE/1.0", items, 8, &count, err, sizeof(err)) == 0);
    assert(count == 2 && items[0].is_dir == 1 && strcmp(items[0].name, "demos") == 0);
    assert(items[1].is_dir == 0 && strcmp(items[1].name, "mixed.bas") == 0);

    assert(gh_pull_file(&cfg, "mixed.bas", "ABasiC-IDE/1.0", &pulled, &pulled_len,
                        sha, sizeof(sha), err, sizeof(err)) == 0);
    assert(strcmp(sha, "sha777") == 0 && strstr(pulled, "10 PRINT \"A\"") != NULL);
    free(pulled);

    assert(gh_push_file(&cfg, "new.bas", src, strlen(src), "create", "",
                        "ABasiC-IDE/1.0", sha, sizeof(sha), err, sizeof(err)) == 0);
    assert(strstr(mock_last_body, "\"sha\"") == NULL && strcmp(sha, "newsha88") == 0);
    assert(gh_push_file(&cfg, "old.bas", src, strlen(src), "update", "",
                        "ABasiC-IDE/1.0", sha, sizeof(sha), err, sizeof(err)) == 0);
    assert(strstr(mock_last_body, "oldsha55") != NULL && strcmp(sha, "newsha88") == 0);

    /* IDE line-numbered pull + auto-numbering + push serialization */
    {
        AbState *st = new_test_state();
        GfxContext *ig = gfx_create_context(640, 480, 8);
        IdeState ide;
        GfxEvent ev;
        char b64_content[256];
        uint8_t *pushed_dec = NULL;
        size_t pushed_len = 0;

        gfx_plat_open(ig, GFX_DISPLAY_RTG, 640, 480, 8, 1, "ABasiC GH Test", NULL, 0);
        ide_init_state(&ide, st, ig);
        ide.gh_cfg = cfg;
        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_MENU; ev.menu_id = 602;
        ide_handle_event(&ide, &ev);
        assert(ide.dialog == IDE_DLG_GH_BROWSE && ide.gh_count == 2);
        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_KEY; ev.key = GFX_KEY_DOWN;
        ide_handle_event(&ide, &ev);
        ev.key = '\r';
        ide_handle_event(&ide, &ev);
        assert(ide.dialog == IDE_DLG_NONE);
        assert(st->line_count == 2);
        assert(st->lines[0].lineno == 10 && strcmp(st->lines[0].text, "PRINT \"A\"") == 0);
        assert(st->lines[1].lineno == 20 && strcmp(st->lines[1].text, "PRINT \"B\"") == 0);

        /* Push back and confirm serialized "<lineno> <text>\n" */
        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_MENU; ev.menu_id = 603;
        ide_handle_event(&ide, &ev);
        assert(ide.dialog == IDE_DLG_GH_PUSH);
        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_KEY; ev.key = '\r';
        ide_handle_event(&ide, &ev);
        assert(ide.dialog == IDE_DLG_NONE && strcmp(mock_last_method, "PUT") == 0);
        assert(strstr(mock_last_body, "sha777") != NULL);
        assert(gh_json_extract_string(mock_last_body, "content", b64_content, sizeof(b64_content)) == 0);
        assert(gh_base64_decode(b64_content, strlen(b64_content), &pushed_dec, &pushed_len) == 0);
        assert(strstr((const char *)pushed_dec, "10 PRINT \"A\"\n20 PRINT \"B\"\n") != NULL);
        free(pushed_dec);

        /* Ctrl+K opens Config */
        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_KEY; ev.key = 'k'; ev.mods = GFX_MOD_CTRL;
        ide_handle_event(&ide, &ev);
        assert(ide.dialog == IDE_DLG_GH_CFG);
        ide_render(&ide);
        gfx_plat_close(ig);
        gfx_destroy_context(ig);
        ab_destroy(st);
        remove(".ABasiC_github.cfg");
    }

    gh_set_http_fn(NULL);
    printf("PASS: GitHub REST/base64/JSON/chunked/config & IDE pull/push (auto-numbering)\n");
}

static void test_online_help(void)
{
    int i, n = help_count(), idxs[HELP_MAX_RESULTS], m;
    char word[64], fmt[768];
    static const char *const required[] = {
        "SCREEN", "BOX", "SSHAPE", "RGET #", "TRANSLATE$", "NARRATE",
        "VARPTR", "LIBCALL", "PI", "ERRATA", "OPERATORS", "SYNTAX",
        "GITHUB", "HELP", "SWAP", "SOUND", "PRINT USING", NULL
    };

    assert(n >= 130);
    for (i = 0; i < n; ++i) {
        const HelpEntry *e = help_get(i);
        assert(e != NULL && e->name && e->name[0]);
        assert(e->kind && e->kind[0]);
        assert(e->syntax && e->syntax[0]);
        assert(e->summary && e->summary[0]);
        assert(e->example && e->example[0]);
    }
    for (i = 0; required[i]; ++i) {
        assert(help_find_topic(required[i]) >= 0);
    }

    m = help_filter(HELP_CAT_GFX, "", idxs, HELP_MAX_RESULTS);
    assert(m >= 15);
    m = help_filter(HELP_CAT_ALL, "ERRATA", idxs, HELP_MAX_RESULTS);
    assert(m >= 1);

    help_extract_word_at("10 BOX (10,10; 50,50), 1", 4, word, sizeof(word));
    assert(strcmp(word, "BOX") == 0);
    help_extract_word_at("10 P$ = TRANSLATE$(\"Hi\")", 10, word, sizeof(word));
    assert(strcmp(word, "TRANSLATE$") == 0);
    help_extract_word_at("10 RGET# 1, 2", 4, word, sizeof(word));
    assert(strcmp(word, "RGET#") == 0 && help_find_topic(word) >= 0);

    help_format_entry(help_get(help_find_topic("BOX")), fmt, sizeof(fmt));
    assert(strstr(fmt, "Syntax:") != NULL && strstr(fmt, "BOX") != NULL);

    /* IDE context-sensitive F1 / Help key, search, category switch, Enter-to-console */
    {
        AbState *st = new_test_state();
        GfxContext *ig = gfx_create_context(640, 480, 8);
        IdeState ide;
        GfxEvent ev;
        gfx_plat_open(ig, GFX_DISPLAY_RTG, 640, 480, 8, 1, "ABasiC Help Test", NULL, 0);
        ab_prog_set_line(st, 10, "BOX (10,10; 50,50), 1");
        ide_init_state(&ide, st, ig);
        ide.cur_line = 0;
        ide.cur_col = 1;
        ide_sync_edit_buf_from_line(&ide);

        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_KEY; ev.key = GFX_KEY_F1;
        ide_handle_event(&ide, &ev);
        assert(ide.dialog == IDE_DLG_HELP && ide.help_count > 0);
        assert(strcmp(help_get(ide.help_matches[ide.help_sel])->name, "BOX") == 0);
        ide_render(&ide);

        /* Category switch with Tab and back with Left */
        ev.key = '\t'; ide_handle_event(&ide, &ev);
        assert(ide.help_cat == 1);
        ev.key = GFX_KEY_LEFT; ide_handle_event(&ide, &ev);
        assert(ide.help_cat == 0);

        /* Type search "PI" */
        ev.key = 'P'; ide_handle_event(&ide, &ev);
        ev.key = 'I'; ide_handle_event(&ide, &ev);
        assert(ide.help_count >= 1 && strcmp(help_get(ide.help_matches[0])->name, "PI") == 0);

        /* Enter outputs entry to console and closes */
        ev.key = '\r'; ide_handle_event(&ide, &ev);
        assert(ide.dialog == IDE_DLG_NONE && ide.console_count > 0);

        /* Physical Amiga Help key opens browser; Esc closes */
        ev.key = GFX_KEY_HELP; ide_handle_event(&ide, &ev);
        assert(ide.dialog == IDE_DLG_HELP);
        ide_render(&ide);
        ev.key = 27; ide_handle_event(&ide, &ev);
        assert(ide.dialog == IDE_DLG_NONE);

        /* Immediate HELP BOX prints syntax AND bare HELP preserves MetaComCo behavior */
        reset_cap();
        assert(ab_exec_immediate(st, "HELP BOX") == 0);
        assert(strstr(cap_buf, "BOX") != NULL && strstr(cap_buf, "Syntax:") != NULL);

        reset_cap();
        st->last_erl = 0;
        assert(ab_exec_immediate(st, "HELP") == 0);
        assert(strstr(cap_buf, "No error line set") != NULL);

        gfx_plat_close(ig);
        gfx_destroy_context(ig);
        ab_destroy(st);
    }
    printf("PASS: Online Help DB (%d topics), context F1/Help, search, HELP topic & bare HELP\n", n);
}

int main(void)
{
    ab_sys_init();
    test_math_and_errata_r85();
    test_strings_and_print_using();
    test_swap_and_errata_r34();
    test_flow_def_fn_and_errors();
    test_file_io_and_bsave();
    test_graphics_and_ide();
    test_sound_and_speech();
    test_errata_program();
    test_github_integration();
    test_online_help();
    ab_sys_shutdown();
    printf("ALL HOST REGRESSION TESTS PASSED!\n");
    return 0;
}
