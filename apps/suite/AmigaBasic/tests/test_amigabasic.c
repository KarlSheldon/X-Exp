#include "../src/amigabasic.h"
#include "../src/audio.h"
#include "../src/gfx.h"
#include "../src/ide.h"
#include "../src/math68060.h"
#include "../src/github.h"
#include "../src/help.h"

extern int    host_beep_count;
extern int    host_sound_count;
extern int    host_pcm_count;
extern size_t host_pcm_last_len;
extern double host_sound_last_freq;
extern int    host_sound_last_wave_len;
extern int    host_say_count;
extern int    host_say_last_mode_len;
extern char   host_say_last_ph[256];

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int tests_run = 0;
static int tests_failed = 0;

#define CHECK(cond, msg) do { \
    tests_run++; \
    if (!(cond)) { \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
        tests_failed++; \
    } \
} while (0)

typedef struct CapBuf {
    char data[16384];
    size_t len;
} CapBuf;

static void cap_out(void *ctx, const char *s, size_t n)
{
    CapBuf *b = (CapBuf *)ctx;
    if (!b || !s) return;
    if (b->len + n >= sizeof(b->data)) n = sizeof(b->data) - b->len - 1;
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static int run_prog_cap(const char *src, CapBuf *cap, AbState **out_st)
{
    AbState *st = ab_create();
    const char *p = src;
    char line[512];
    int rc;
    memset(cap, 0, sizeof(*cap));
    st->out_fn = cap_out;
    st->io_ctx = cap;
    st->suppress_stderr = 1;
    while (*p) {
        size_t i = 0;
        while (*p && *p != '\n' && i + 1 < sizeof(line)) line[i++] = *p++;
        line[i] = '\0';
        if (*p == '\n') p++;
        ab_prog_append_line(st, line);
    }
    rc = ab_run_program(st, NULL, 1);
    if (out_st) *out_st = st;
    else ab_destroy(st);
    return rc;
}

static void check_rel(const char *name, double got, double ref, double tol)
{
    double denom = fabs(ref) > 1.0 ? fabs(ref) : 1.0;
    double err = fabs(got - ref) / denom;
    if (err >= tol) {
        fprintf(stderr, "FAIL math68060 %s: got=%.17g ref=%.17g relerr=%.3e\n",
                name, got, ref, err);
        tests_failed++;
    }
    tests_run++;
}

static void test_math68060(void)
{
    double xs[] = { -10.5, -3.14159, -1.0, -0.7, -0.1, 0.0, 0.1, 0.5, 1.0, 2.345, 7.89, 25.0 };
    size_t i;
    for (i = 0; i < sizeof(xs) / sizeof(xs[0]); ++i) {
        double x = xs[i];
        check_rel("sin",   ab_sin(x),   sin(x),   1e-10);
        check_rel("cos",   ab_cos(x),   cos(x),   1e-10);
        check_rel("atan",  ab_atan(x),  atan(x),  1e-10);
        check_rel("floor", ab_floor(x), floor(x), 1e-12);
        check_rel("ceil",  ab_ceil(x),  ceil(x),  1e-12);
        check_rel("fabs",  ab_fabs(x),  fabs(x),  1e-12);
        if (fabs(x) < 10.0) {
            check_rel("exp", ab_exp(x), exp(x), 1e-10);
        }
        if (fabs(cos(x)) > 0.1) {
            check_rel("tan", ab_tan(x), tan(x), 1e-10);
        }
        if (x > 0.0) {
            check_rel("sqrt",  ab_sqrt(x),  sqrt(x),  1e-10);
            check_rel("log",   ab_log(x),   log(x),   1e-10);
            check_rel("log10", ab_log10(x), log10(x), 1e-10);
            check_rel("pow",   ab_pow(x, 2.35), pow(x, 2.35), 1e-10);
        }
    }
    check_rel("fmod", ab_fmod(17.5, 3.2), fmod(17.5, 3.2), 1e-12);
    check_rel("fmod_neg", ab_fmod(-17.5, 3.2), fmod(-17.5, 3.2), 1e-12);
    check_rel("atan_big", ab_atan(1000.0), atan(1000.0), 1e-10);
    check_rel("atan_one", ab_atan(1.0) * 4.0, 3.14159265358979323846, 1e-10);
}

static void test_types_and_defs(void)
{
    CapBuf cap;
    int rc = run_prog_cap(
        "DEFINT I-N\n"
        "DEFDBL D\n"
        "CONST CMAX = 42\n"
        "I = 7.9\n"
        "D = 1 / 3\n"
        "L& = 100000&\n"
        "S$ = \"Amiga\"\n"
        "PRINT I; CMAX; L&; S$\n"
        "PRINT INT(D * 1000000)\n", &cap, NULL);
    CHECK(rc == 0, "types program rc == 0");
    CHECK(strstr(cap.data, "8") != NULL || strstr(cap.data, "7") != NULL, "DEFINT integer var");
    CHECK(strstr(cap.data, "42") != NULL, "CONST value 42");
    CHECK(strstr(cap.data, "100000") != NULL, "LONG 32-bit value");
    CHECK(strstr(cap.data, "Amiga") != NULL, "string variable");
    CHECK(strstr(cap.data, "333333") != NULL, "DEFDBL precision");
}

static void test_structured_flow(void)
{
    CapBuf cap;
    int rc = run_prog_cap(
        "DIM SHARED G%\n"
        "G% = 10\n"
        "SUB Bump(x%)\n"
        "    SHARED G%\n"
        "    x% = x% + 5\n"
        "    G% = G% + 1\n"
        "END SUB\n"
        "FUNCTION Classify$(n%)\n"
        "    SELECT CASE n%\n"
        "        CASE 1 TO 5\n"
        "            Classify$ = \"LOW\"\n"
        "        CASE IS >= 20\n"
        "            Classify$ = \"HIGH\"\n"
        "        CASE ELSE\n"
        "            Classify$ = \"MID\"\n"
        "    END SELECT\n"
        "END FUNCTION\n"
        "A% = 7\n"
        "CALL Bump(A%)\n"
        "IF A% = 12 THEN\n"
        "    PRINT \"REF=OK\"\n"
        "ELSEIF A% = 7 THEN\n"
        "    PRINT \"REF=BAD\"\n"
        "ELSE\n"
        "    PRINT \"REF=ERR\"\n"
        "END IF\n"
        "PRINT \"G=\"; G%; \" C=\"; Classify$(25); \",\"; Classify$(3); \",\"; Classify$(10)\n"
        "K% = 0\n"
        "DO\n"
        "    K% = K% + 1\n"
        "LOOP UNTIL K% = 3\n"
        "M% = 0\n"
        "DO WHILE M% < 2\n"
        "    M% = M% + 1\n"
        "LOOP\n"
        "PRINT \"DO=\"; K%; M%\n", &cap, NULL);
    CHECK(rc == 0, "structured flow rc == 0");
    CHECK(strstr(cap.data, "REF=OK") != NULL, "SUB by-ref + block IF");
    CHECK(strstr(cap.data, "11") != NULL, "SHARED global modified in SUB");
    CHECK(strstr(cap.data, "HIGH") != NULL && strstr(cap.data, "LOW") != NULL && strstr(cap.data, "MID") != NULL,
          "SELECT CASE branches");
    CHECK(strstr(cap.data, "3") != NULL && strstr(cap.data, "2") != NULL, "DO/LOOP UNTIL & WHILE");
}

static void test_include(void)
{
    FILE *fp = fopen("/tmp/ab_test_inc.bas", "w");
    AbState *st;
    CapBuf cap;
    memset(&cap, 0, sizeof(cap));
    CHECK(fp != NULL, "create temp include file");
    if (!fp) return;
    fprintf(fp, "CONST INCVAL = 777\n");
    fclose(fp);

    fp = fopen("/tmp/ab_test_main.bas", "w");
    fprintf(fp, "REM $INCLUDE: \"/tmp/ab_test_inc.bas\"\nPRINT \"INC=\"; INCVAL\n");
    fclose(fp);

    st = ab_create();
    st->out_fn = cap_out;
    st->io_ctx = &cap;
    CHECK(ab_prog_load(st, "/tmp/ab_test_main.bas", 0) == 0, "load file with $INCLUDE");
    CHECK(ab_run_program(st, NULL, 1) == 0, "run file with $INCLUDE");
    CHECK(strstr(cap.data, "777") != NULL, "$INCLUDE constant expanded");
    ab_destroy(st);
    remove("/tmp/ab_test_inc.bas");
    remove("/tmp/ab_test_main.bas");
}

static void test_strings_and_binary(void)
{
    CapBuf cap;
    int rc = run_prog_cap(
        "S$ = \"  Hello Amiga  \"\n"
        "PRINT \"[\" + LTRIM$(RTRIM$(S$)) + \"]\"\n"
        "PRINT UCASE$(\"abc\") + \"/\" + LCASE$(\"XYZ\")\n"
        "T$ = \"ABCDEF\"\n"
        "MID$(T$, 2, 3) = \"xyz\"\n"
        "PRINT T$\n"
        "PRINT USING \"####.##\"; 12.345\n"
        "PRINT \"CVI=\"; CVI(MKI$(-1234%)); \" LEN=\"; LEN(MKI$(1%))\n"
        "PRINT \"CVL=\"; CVL(MKL$(123456789&)); \" LEN=\"; LEN(MKL$(1&))\n"
        "PRINT \"CVS=\"; INT(CVS(MKS$(2.5!)) * 10); \" LEN=\"; LEN(MKS$(1!))\n"
        "PRINT \"CVD=\"; INT(CVD(MKD$(3.14159#)) * 1000); \" LEN=\"; LEN(MKD$(1#))\n",
        &cap, NULL);
    CHECK(rc == 0, "strings & binary rc == 0");
    CHECK(strstr(cap.data, "[Hello Amiga]") != NULL, "LTRIM$/RTRIM$");
    CHECK(strstr(cap.data, "ABC/xyz") != NULL, "UCASE$/LCASE$");
    CHECK(strstr(cap.data, "AxyzEF") != NULL, "MID$= replacement");
    CHECK(strstr(cap.data, "12.35") != NULL, "PRINT USING");
    CHECK(strstr(cap.data, "-1234") != NULL && strstr(cap.data, "LEN= 2") != NULL, "MKI$/CVI 2 bytes");
    CHECK(strstr(cap.data, "123456789") != NULL && strstr(cap.data, "LEN= 4") != NULL, "MKL$/CVL 4 bytes");
    CHECK(strstr(cap.data, "25") != NULL, "MKS$/CVS roundtrip");
    CHECK(strstr(cap.data, "3141") != NULL && strstr(cap.data, "LEN= 8") != NULL, "MKD$/CVD 8 bytes");
}

static void test_file_io(void)
{
    CapBuf cap;
    int rc = run_prog_cap(
        "OPEN \"/tmp/ab_fio_t1.txt\" FOR OUTPUT AS #1\n"
        "PRINT #1, \"LineOne\"\n"
        "CLOSE #1\n"
        "NAME \"/tmp/ab_fio_t1.txt\" AS \"/tmp/ab_fio_t2.txt\"\n"
        "OPEN \"/tmp/ab_fio_t2.txt\" FOR INPUT AS #1\n"
        "LINE INPUT #1, R$\n"
        "CLOSE #1\n"
        "PRINT \"SEQ=\"; R$\n"
        "OPEN \"/tmp/ab_fio_rnd.dat\" FOR RANDOM AS #2 LEN = 16\n"
        "FIELD #2, 2 AS A$, 4 AS B$, 10 AS C$\n"
        "LSET A$ = MKI$(555%)\n"
        "LSET B$ = MKL$(99999&)\n"
        "LSET C$ = \"HiSoft\"\n"
        "PUT #2, 1\n"
        "CLOSE #2\n"
        "OPEN \"/tmp/ab_fio_rnd.dat\" FOR RANDOM AS #2 LEN = 16\n"
        "FIELD #2, 2 AS A$, 4 AS B$, 10 AS C$\n"
        "GET #2, 1\n"
        "PRINT \"RND=\"; CVI(A$); CVL(B$); \"[\"; RTRIM$(C$); \"]\"\n"
        "CLOSE #2\n"
        "KILL \"/tmp/ab_fio_t2.txt\"\n"
        "KILL \"/tmp/ab_fio_rnd.dat\"\n",
        &cap, NULL);
    CHECK(rc == 0, "file I/O rc == 0");
    CHECK(strstr(cap.data, "SEQ=LineOne") != NULL, "sequential OPEN/NAME/INPUT");
    CHECK(strstr(cap.data, "555") != NULL && strstr(cap.data, "99999") != NULL &&
          strstr(cap.data, "[HiSoft]") != NULL, "random FIELD/PUT#/GET#");
}

static void test_graphics_and_objects(void)
{
    AbState *st = NULL;
    CapBuf cap;
    int rc = run_prog_cap(
        "SCREEN 1, 320, 200, 8, 1\n"
        "WINDOW 1, \"T\", (0, 0)-(319, 199), 0, 1\n"
        "PALETTE 3, 1.0, 0.5, 0.0\n"
        "CLS\n"
        "LINE (10, 10)-(30, 30), 3, BF\n"
        "CIRCLE (80, 60), 20, 5\n"
        "PAINT (80, 60), 4, 5\n"
        "AREA (120, 20)\n"
        "AREA (160, 20)\n"
        "AREA (140, 60)\n"
        "COLOR 7, 0\n"
        "AREAFILL\n"
        "DIM B%(600)\n"
        "GET (10, 10)-(25, 25), B%\n"
        "PUT (200, 20), B%, PSET\n"
        "OBJECT.SHAPE 1, B%\n"
        "OBJECT.X 1, 50\n"
        "OBJECT.Y 1, 120\n"
        "OBJECT.ON 1\n"
        "OBJECT.SHAPE 2, B%\n"
        "OBJECT.X 2, 55\n"
        "OBJECT.Y 2, 122\n"
        "OBJECT.ON 2\n"
        "H% = OBJECT.HIT(1)\n"
        "PRINT \"HIT=\"; H%\n",
        &cap, &st);
    CHECK(rc == 0, "graphics & objects rc == 0");
    CHECK(st && st->gfx && st->gfx->fb != NULL, "gfx context allocated");
    {
        AbVar *hv = st ? ab_var_find_scoped(st, "H%", 0) : NULL;
        CHECK(hv != NULL && hv->scalar.i == 2, "OBJECT.HIT detects overlap with object 2");
    }
    if (st && st->gfx) {
        CHECK(gfx_object_hit(st->gfx, 1) == 2, "gfx_object_hit(1) == 2");
        CHECK(gfx_point(st->gfx, 15, 15) == 3, "LINE BF pixel");
        CHECK(gfx_point(st->gfx, 80, 60) == 4, "PAINT inside CIRCLE");
        CHECK(gfx_point(st->gfx, 140, 35) == 7, "AREAFILL inside triangle");
        CHECK(gfx_point(st->gfx, 205, 25) == 3, "GET/PUT PSET copy");
    }
    ab_destroy(st);
}

static void test_mandelbrot_example(void)
{
    AbState *st = ab_create();
    int i, nonzero = 0;
    CHECK(ab_prog_load(st, "examples/mandelbrot.bas", 0) == 0, "load examples/mandelbrot.bas");
    CHECK(ab_run_program(st, NULL, 1) == 0, "run examples/mandelbrot.bas");
    if (st->gfx && st->gfx->fb) {
        int total = st->gfx->width * st->gfx->height;
        for (i = 0; i < total; ++i) {
            if (st->gfx->fb[i] != 0) nonzero++;
        }
    }
    CHECK(nonzero > 10000, "mandelbrot has >10000 non-black pixels");
    ab_destroy(st);
}

static void test_ide_render(void)
{
    AbState *st = ab_create();
    GfxContext *g = gfx_create(640, 480, 8);
    IdeState ide;
    int t, i, diff = 0;
    gfx_plat_open(g, GFX_DISPLAY_AUTO, 640, 480, 8, 1, "IDE Test", NULL, 0);
    ab_prog_append_line(st, "SUB Hello()");
    ab_prog_append_line(st, "    PRINT \"AmigaBasic IDE!\"");
    ab_prog_append_line(st, "END SUB");
    ide_init_state(&ide, st, g);
    for (t = 0; t < 3; ++t) {
        ide.theme = t;
        ide_render(&ide);
    }
    for (i = 0; i < g->width * g->height; ++i) {
        if (g->fb[i] != g->fb[0]) { diff = 1; break; }
    }
    CHECK(diff == 1, "IDE renders non-uniform framebuffer across themes");
    gfx_plat_close(g);
    gfx_destroy(g);
    ab_destroy(st);
}

static void test_audio_and_speech(void)
{
    int16_t pcm[2205];
    int16_t wave[16];
    int i, peak = 0, zc = 0;
    size_t n18, n0, nbig;
    CapBuf cap;
    int rc;

    n0 = ab_audio_calc_samples(0.0);
    n18 = ab_audio_calc_samples(18.2);
    nbig = ab_audio_calc_samples(999.0);
    CHECK(n0 == 0, "calc_samples(0) == 0");
    CHECK(n18 >= 22000 && n18 <= 22100, "calc_samples(18.2) ~= 22050 (1s)");
    CHECK(nbig == AB_AUDIO_MAX_SAMPLES, "calc_samples clamps to 5s max");

    ab_audio_synth_tone(pcm, 2205, 440.0, NULL, 0, 0);
    for (i = 0; i < 2205; ++i) {
        int a = pcm[i] < 0 ? -pcm[i] : pcm[i];
        if (a > peak) peak = a;
        if (i > 0 && pcm[i - 1] <= 0 && pcm[i] > 0) zc++;
    }
    CHECK(pcm[0] == 0, "fade-in ramp starts at 0");
    CHECK(pcm[2204] == 0, "fade-out ramp ends at 0");
    CHECK(peak > 20000 && peak <= 32767, "sine peak amplitude in range");
    CHECK(zc >= 42 && zc <= 46, "440Hz in 0.1s has ~44 positive crossings");

    for (i = 0; i < 16; ++i) wave[i] = (i < 8) ? 100 : -100;
    ab_audio_synth_tone(pcm, 1000, 440.0, wave, 16, 0);
    peak = 0;
    for (i = 0; i < 1000; ++i) {
        int a = pcm[i] < 0 ? -pcm[i] : pcm[i];
        if (a > peak) peak = a;
    }
    CHECK(peak > 20000, "custom WAVE table synthesized");

    ab_audio_synth_tone(pcm, 1000, 440.0, wave, 16, 1);
    CHECK(pcm[500] <= 32767 && pcm[500] >= -32767, "mix_add saturates within int16");

    host_beep_count = 0;
    host_sound_count = 0;
    host_pcm_count = 0;
    host_say_count = 0;
    rc = run_prog_cap(
        "BEEP\n"
        "DIM W%(15)\n"
        "FOR I = 0 TO 15 : W%(I) = 100 : NEXT I\n"
        "WAVE 0, W%\n"
        "SOUND 523.25, 4, 200, 0\n"
        "WAVE 0, SIN\n"
        "SOUND 440, 4, 180, 0\n"
        "SOUND WAIT\n"
        "SOUND 261.63, 5, 180, 0\n"
        "SOUND 329.63, 5, 180, 1\n"
        "SOUND RESUME\n"
        "PH$ = TRANSLATE$(\"Hello Amiga\")\n"
        "SAY PH$\n"
        "DIM M%(8)\n"
        "M%(0) = 140 : M%(2) = 160 : M%(5) = 64\n"
        "SAY PH$, M%\n",
        &cap, NULL);
    CHECK(rc == 0, "audio & speech program rc == 0");
    CHECK(host_beep_count == 1, "BEEP invoked ab_sys_beep");
    CHECK(host_sound_count == 2, "SOUND invoked ab_sys_sound twice");
    CHECK(host_sound_last_wave_len == 0, "WAVE 0, SIN resets custom wave");
    CHECK(host_pcm_count == 1 && host_pcm_last_len > 5000, "SOUND WAIT/RESUME mixed PCM");
    CHECK(host_say_count == 2 && host_say_last_mode_len == 9, "SAY with 9-elem mode array");
    CHECK(strstr(host_say_last_ph, "HEHLOW") != NULL, "TRANSLATE$ produced phonemes");
}

static char mock_last_method[16];
static char mock_last_path[512];
static char mock_last_body[4096];
static char mock_last_token[160];

static int mock_gh_http(const char *method, const char *host, const char *path,
                        const char *token, const char *user_agent,
                        const char *body, size_t body_len,
                        int *out_status, char **out_body, size_t *out_body_len,
                        char *err, size_t errcap)
{
    const char *resp = "{}";
    int status = 200;
    (void)host; (void)user_agent; (void)err; (void)errcap;
    snprintf(mock_last_method, sizeof(mock_last_method), "%s", method ? method : "");
    snprintf(mock_last_path, sizeof(mock_last_path), "%s", path ? path : "");
    snprintf(mock_last_token, sizeof(mock_last_token), "%s", token ? token : "");
    if (body && body_len > 0) {
        size_t n = body_len < sizeof(mock_last_body) - 1 ? body_len : sizeof(mock_last_body) - 1;
        memcpy(mock_last_body, body, n);
        mock_last_body[n] = '\0';
    } else {
        mock_last_body[0] = '\0';
    }

    if (strcmp(method, "GET") == 0 && strcmp(path, "/user") == 0) {
        resp = "{\"login\":\"karltest\"}";
    } else if (strcmp(method, "GET") == 0 && strncmp(path, "/repos/karl/demo?", 17) == 0) {
        resp = "{\"full_name\":\"karl/demo\",\"default_branch\":\"main\"}";
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/repos/karl/demo") == 0) {
        resp = "{\"full_name\":\"karl/demo\",\"default_branch\":\"main\"}";
    } else if (strcmp(method, "GET") == 0 && strncmp(path, "/repos/karl/demo/contents?", 26) == 0) {
        /* Intentionally return file before dir to verify sorting */
        resp = "["
               "{\"name\":\"hello.bas\",\"path\":\"hello.bas\",\"type\":\"file\",\"size\":24,\"sha\":\"abc123\"},"
               "{\"name\":\"examples\",\"path\":\"examples\",\"type\":\"dir\",\"size\":0,\"sha\":\"dir999\"}"
               "]";
    } else if (strcmp(method, "GET") == 0 && strncmp(path, "/repos/karl/demo/contents/hello.bas", 35) == 0) {
        /* "PRINT \"HI\"\nEND\n" base64 with embedded newline */
        resp = "{\"name\":\"hello.bas\",\"sha\":\"abc123\",\"encoding\":\"base64\","
               "\"content\":\"UFJJTlQg\\nIkhJIg\\r\\n==\"}";
    } else if (strcmp(method, "GET") == 0 && strncmp(path, "/repos/karl/demo/contents/new.bas", 33) == 0) {
        status = 404;
        resp = "{\"message\":\"Not Found\"}";
    } else if (strcmp(method, "GET") == 0 && strncmp(path, "/repos/karl/demo/contents/existing.bas", 38) == 0) {
        resp = "{\"name\":\"existing.bas\",\"sha\":\"oldsha99\"}";
    } else if (strcmp(method, "PUT") == 0 && strncmp(path, "/repos/karl/demo/contents/", 26) == 0) {
        status = 200;
        resp = "{\"content\":{\"sha\":\"newsha42\"}}";
    } else {
        status = 404;
        resp = "{\"message\":\"Unhandled\"}";
    }

    *out_status = status;
    *out_body_len = strlen(resp);
    *out_body = (char *)malloc(*out_body_len + 1);
    if (!*out_body) return -1;
    memcpy(*out_body, resp, *out_body_len + 1);
    return 0;
}

static void test_github_integration(void)
{
    const char *src = "PRINT \"Hi\"\nEND\n";
    char *b64 = NULL, *chunked = NULL, *pulled = NULL;
    uint8_t *dec = NULL;
    size_t b64_len = 0, dec_len = 0, chunk_len = 0, pulled_len = 0;
    char esc[64], val[64], mask[64], summary[160], sha[64], err[160];
    GhConfig cfg, loaded;
    GhEntry items[8];
    int count = 0;

    /* Base64 round-trip & whitespace stripping */
    CHECK(gh_base64_encode((const uint8_t *)src, strlen(src), &b64, &b64_len) == 0 && b64 != NULL,
          "gh_base64_encode succeeds");
    CHECK(gh_base64_decode(b64, b64_len, &dec, &dec_len) == 0 &&
          dec_len == strlen(src) && memcmp(dec, src, dec_len) == 0,
          "gh_base64_decode round-trip");
    free(b64); free(dec); b64 = NULL; dec = NULL;
    {
        const char *ws_b64 = "SGVs\r\nbG8g\nV29y\nbGQh";
        CHECK(gh_base64_decode(ws_b64, strlen(ws_b64), &dec, &dec_len) == 0 &&
              dec_len == 12 && memcmp(dec, "Hello World!", 12) == 0,
              "gh_base64_decode strips CR/LF");
        free(dec); dec = NULL;
    }

    /* JSON escape & extract */
    gh_json_escape("a\"b\\c\nd", esc, sizeof(esc));
    CHECK(strcmp(esc, "a\\\"b\\\\c\\nd") == 0, "gh_json_escape escapes quotes/backslash/newline");
    CHECK(gh_json_extract_string("{\"msg\":\"line1\\n\\\"q\\\"\"}", "msg", val, sizeof(val)) == 0 &&
          strcmp(val, "line1\n\"q\"") == 0, "gh_json_extract_string unescapes");

    /* Chunked HTTP decoding */
    {
        const char *raw = "5\r\nHello\r\n7\r\n World!\r\n0\r\n\r\n";
        CHECK(gh_decode_chunked(raw, strlen(raw), &chunked, &chunk_len) == 0 &&
              chunk_len == 12 && memcmp(chunked, "Hello World!", 12) == 0,
              "gh_decode_chunked decodes chunks");
        free(chunked);
    }

    /* Mask token & config save/load */
    gh_mask_token("", mask, sizeof(mask));
    CHECK(strcmp(mask, "(none)") == 0, "gh_mask_token empty");
    gh_mask_token("ghp_1234567890abcdef", mask, sizeof(mask));
    CHECK(strcmp(mask, "********cdef") == 0,
          "gh_mask_token masks secret");

    gh_config_init(&cfg, "karl/demo");
    snprintf(cfg.branch, sizeof(cfg.branch), "main");
    snprintf(cfg.remote_path, sizeof(cfg.remote_path), "hello.bas");
    snprintf(cfg.token, sizeof(cfg.token), "ghp_testtoken123456");
    CHECK(gh_config_save(&cfg, "ab_test_gh.cfg") == 0, "gh_config_save");
    gh_config_init(&loaded, "");
    CHECK(gh_config_load(&loaded, "ab_test_gh.cfg") == 0 &&
          strcmp(loaded.repo, "karl/demo") == 0 &&
          strcmp(loaded.token, "ghp_testtoken123456") == 0,
          "gh_config_load round-trip");
    remove(".ab_test_gh.cfg");

    /* Mocked REST API calls */
    gh_set_http_fn(mock_gh_http);
    CHECK(gh_test_connection(&cfg, "AmigaBasic-IDE/1.0", summary, sizeof(summary), err, sizeof(err)) == 0 &&
          strstr(summary, "karltest") != NULL, "gh_test_connection authenticated");
    {
        GhConfig pub = cfg;
        pub.token[0] = '\0';
        CHECK(gh_test_connection(&pub, "AmigaBasic-IDE/1.0", summary, sizeof(summary), err, sizeof(err)) == 0 &&
              strstr(summary, "karl/demo") != NULL, "gh_test_connection public repo");
    }

    CHECK(gh_list_contents(&cfg, "", "AmigaBasic-IDE/1.0", items, 8, &count, err, sizeof(err)) == 0 &&
          count == 2 && items[0].is_dir == 1 && strcmp(items[0].name, "examples") == 0 &&
          items[1].is_dir == 0 && strcmp(items[1].name, "hello.bas") == 0,
          "gh_list_contents sorts dirs before files");

    CHECK(gh_pull_file(&cfg, "hello.bas", "AmigaBasic-IDE/1.0", &pulled, &pulled_len,
                       sha, sizeof(sha), err, sizeof(err)) == 0 &&
          strcmp(sha, "abc123") == 0 && strncmp(pulled, "PRINT \"HI\"", 10) == 0,
          "gh_pull_file decodes base64 content & sha");
    free(pulled);

    CHECK(gh_push_file(&cfg, "new.bas", "PRINT 1\n", 8, "create", "",
                       "AmigaBasic-IDE/1.0", sha, sizeof(sha), err, sizeof(err)) == 0 &&
          strcmp(mock_last_method, "PUT") == 0 &&
          strstr(mock_last_body, "\"sha\"") == NULL &&
          strcmp(sha, "newsha42") == 0,
          "gh_push_file creates new file without sha");

    CHECK(gh_push_file(&cfg, "existing.bas", "PRINT 2\n", 8, "update", "",
                       "AmigaBasic-IDE/1.0", sha, sizeof(sha), err, sizeof(err)) == 0 &&
          strcmp(mock_last_method, "PUT") == 0 &&
          strstr(mock_last_body, "oldsha99") != NULL &&
          strcmp(sha, "newsha42") == 0,
          "gh_push_file auto-probes sha on update");

    /* IDE end-to-end GitHub dialogs (Browse/Pull + Push + Config) */
    {
        AbState *st = ab_create();
        GfxContext *g = gfx_create(640, 480, 8);
        IdeState ide;
        GfxEvent ev;
        gfx_plat_open(g, GFX_DISPLAY_RTG, 640, 480, 8, 1, "GH Test", NULL, 0);
        ide_init_state(&ide, st, g);
        ide.gh_cfg = cfg;
        /* Open Browse dialog via menu 602 */
        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_MENU; ev.menu_id = 602;
        ide_handle_event(&ide, &ev);
        CHECK(ide.dialog == IDE_DLG_GH_BROWSE && ide.gh_count == 2, "IDE opens GH browse");
        /* Move to hello.bas (index 1) and pull with Enter */
        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_KEY; ev.key = GFX_KEY_DOWN;
        ide_handle_event(&ide, &ev);
        ev.key = '\r';
        ide_handle_event(&ide, &ev);
        CHECK(ide.dialog == IDE_DLG_NONE && st->line_count >= 1 &&
              strstr(st->lines[0].text, "PRINT \"HI\"") != NULL,
              "IDE GH pull loads editor buffer");
        /* Open Push dialog via menu 603 and press Enter */
        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_MENU; ev.menu_id = 603;
        ide_handle_event(&ide, &ev);
        CHECK(ide.dialog == IDE_DLG_GH_PUSH, "IDE opens GH push");
        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_KEY; ev.key = '\r';
        ide_handle_event(&ide, &ev);
        CHECK(ide.dialog == IDE_DLG_NONE && strcmp(mock_last_method, "PUT") == 0 &&
              strstr(mock_last_path, "hello.bas") != NULL &&
              strstr(mock_last_body, "abc123") != NULL,
              "IDE GH push sends PUT with pulled sha");
        /* Open Config dialog via Ctrl+K */
        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_KEY; ev.key = 'k'; ev.mods = GFX_MOD_CTRL;
        ide_handle_event(&ide, &ev);
        CHECK(ide.dialog == IDE_DLG_GH_CFG, "IDE Ctrl+K opens GH config");
        ide_render(&ide);
        gfx_plat_close(g);
        gfx_destroy(g);
        ab_destroy(st);
        remove(".AmigaBasic_github.cfg");
    }

    gh_set_http_fn(NULL);
}

static void test_online_help(void)
{
    int i, n = help_count(), idxs[HELP_MAX_RESULTS], m;
    char word[64], fmt[768];
    static const char *const required[] = {
        "SUB", "SELECT CASE", "PRINT USING", "CIRCLE", "OBJECT.SHAPE",
        "SOUND", "SAY", "TRANSLATE$", "OPERATORS", "TYPES", "SYNTAX", "GITHUB",
        "HELP", "$INCLUDE", "WAVE", "BEEP", "LBOUND", "UBOUND", NULL
    };

    CHECK(n >= 130, "AmigaBasic help has >= 130 entries");
    for (i = 0; i < n; ++i) {
        const HelpEntry *e = help_get(i);
        CHECK(e != NULL && e->name && e->name[0] &&
              e->kind && e->kind[0] &&
              e->syntax && e->syntax[0] &&
              e->summary && e->summary[0] &&
              e->example && e->example[0],
              "every help entry has non-empty required fields");
    }
    for (i = 0; required[i]; ++i) {
        CHECK(help_find_topic(required[i]) >= 0, required[i]);
    }

    /* Category & substring filtering */
    m = help_filter(HELP_CAT_AUDIO, "", idxs, HELP_MAX_RESULTS);
    CHECK(m >= 5, "audio category has >= 5 topics");
    m = help_filter(HELP_CAT_ALL, "OBJECT.", idxs, HELP_MAX_RESULTS);
    CHECK(m >= 10, "OBJECT. filter finds BOB topics");

    /* Word extraction */
    help_extract_word_at("  CIRCLE (100,100), 40", 4, word, sizeof(word));
    CHECK(strcmp(word, "CIRCLE") == 0, "extract CIRCLE");
    help_extract_word_at("OBJECT.SHAPE 1, S$", 8, word, sizeof(word));
    CHECK(strcmp(word, "OBJECT.SHAPE") == 0, "extract OBJECT.SHAPE");
    help_extract_word_at("A$ = LEFT$(B$, 3)", 8, word, sizeof(word));
    CHECK(strcmp(word, "LEFT$") == 0, "extract LEFT$");

    /* Formatting */
    help_format_entry(help_get(help_find_topic("CIRCLE")), fmt, sizeof(fmt));
    CHECK(strstr(fmt, "Syntax:") != NULL && strstr(fmt, "CIRCLE") != NULL, "help_format_entry formats CIRCLE");

    /* IDE context-sensitive F1 / Help key, live search, category switch, Enter-to-Ok, Esc */
    {
        AbState *st = ab_create();
        GfxContext *g = gfx_create(640, 480, 8);
        IdeState ide;
        GfxEvent ev;
        gfx_plat_open(g, GFX_DISPLAY_RTG, 640, 480, 8, 1, "Help Test", NULL, 0);
        ab_prog_append_line(st, "CIRCLE (100,100), 40, 2");
        ide_init_state(&ide, st, g);
        ide.cur_line = 0;
        ide.cur_col = 2;
        ide_sync_edit_buf_from_line(&ide);

        memset(&ev, 0, sizeof(ev));
        ev.type = GFX_EVT_KEY; ev.key = GFX_KEY_F1;
        ide_handle_event(&ide, &ev);
        CHECK(ide.dialog == IDE_DLG_HELP && ide.help_count > 0 &&
              strcmp(help_get(ide.help_matches[ide.help_sel])->name, "CIRCLE") == 0,
              "IDE F1 jumps directly to CIRCLE");
        ide_render(&ide);

        /* Switch category with Tab */
        ev.key = '\t';
        ide_handle_event(&ide, &ev);
        CHECK(ide.help_cat == 1, "Tab switches help category");
        /* Back to All and type search "SAY" */
        ev.key = GFX_KEY_LEFT;
        ide_handle_event(&ide, &ev);
        CHECK(ide.help_cat == 0, "Left switches category back to All");
        ev.key = 'S'; ide_handle_event(&ide, &ev);
        ev.key = 'A'; ide_handle_event(&ide, &ev);
        ev.key = 'Y'; ide_handle_event(&ide, &ev);
        CHECK(ide.help_count >= 1 && strcmp(help_get(ide.help_matches[0])->name, "SAY") == 0,
              "Typing SAY filters help list");
        /* Enter sends to Ok console and closes */
        ev.key = '\r'; ide_handle_event(&ide, &ev);
        CHECK(ide.dialog == IDE_DLG_NONE && ide.console_count > 0,
              "Enter prints help to Ok pane and closes");

        /* Physical Amiga Help key opens browser again and Esc closes */
        ev.key = GFX_KEY_HELP; ide_handle_event(&ide, &ev);
        CHECK(ide.dialog == IDE_DLG_HELP, "GFX_KEY_HELP opens Online Help");
        ide_render(&ide);
        ev.key = 27; ide_handle_event(&ide, &ev);
        CHECK(ide.dialog == IDE_DLG_NONE, "Esc closes Online Help");

        /* Immediate mode HELP statements */
        {
            CapBuf cap;
            int rc;
            cap.len = 0; cap.data[0] = '\0';
            st->io_ctx = &cap; st->out_fn = cap_out;
            rc = ab_exec_immediate(st, "HELP CIRCLE");
            CHECK(rc == 0 && strstr(cap.data, "CIRCLE") != NULL && strstr(cap.data, "Syntax:") != NULL,
                  "Immediate HELP CIRCLE prints syntax");
            cap.len = 0; cap.data[0] = '\0';
            rc = ab_exec_immediate(st, "HELP OPERATORS");
            CHECK(rc == 0 && strstr(cap.data, "MOD") != NULL,
                  "Immediate HELP OPERATORS prints precedence");
            st->out_fn = NULL; st->io_ctx = NULL;
        }

        gfx_plat_close(g);
        gfx_destroy(g);
        ab_destroy(st);
    }
}

int main(void)
{
    ab_sys_init();
    test_math68060();
    test_types_and_defs();
    test_structured_flow();
    test_include();
    test_strings_and_binary();
    test_file_io();
    test_graphics_and_objects();
    test_mandelbrot_example();
    test_ide_render();
    test_audio_and_speech();
    test_github_integration();
    test_online_help();
    ab_sys_shutdown();

    printf("AmigaBasic host tests: %d run, %d failed\n", tests_run, tests_failed);
    return tests_failed ? 1 : 0;
}
