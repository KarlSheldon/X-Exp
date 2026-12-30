/* Clean-room rexxmathlib.library v1.31 (on-disk Amiga Hunk shared library).
 * Standard ARexx function dispatch at LVO -30 Query(rm, result_out) -> rc.
 * Delegates ALL double arithmetic strictly to mathieeedoubbas.library &
 * mathieeedoubtrans.library LVOs (zero libgcc soft-float dependencies!).
 */
#include "aminet_lib_common.h"

typedef struct {
    struct Message rm_Node;
    APTR   rm_TaskBlock;
    APTR   rm_LibBase;
    LONG   rm_Action;
    LONG   rm_Result1;
    LONG   rm_Result2;
    STRPTR rm_Args[16];
} rexx_msg_t;

typedef struct {
    ULONG hi;
    ULONG lo;
} d64_t;

/* __amiga_lvo_call preserves d0:d1 pair on m68k return */
extern uint64_t __amiga_lvo_call64(APTR base, LONG lvo, const am_regs_t *regs) __asm__("__amiga_lvo_call");

static struct Library *g_rxs = NULL;
static struct Library *g_idb = NULL;
static struct Library *g_idt = NULL;

static d64_t from_u64(uint64_t v) { d64_t r; r.hi = (ULONG)(v >> 32); r.lo = (ULONG)(v & 0xFFFFFFFFU); return r; }
static d64_t d_make(ULONG hi, ULONG lo) { d64_t r; r.hi = hi; r.lo = lo; return r; }

#define D_ZERO  d_make(0x00000000U, 0x00000000U)
#define D_ONE   d_make(0x3FF00000U, 0x00000000U)
#define D_TWO   d_make(0x40000000U, 0x00000000U)
#define D_HALF  d_make(0x3FE00000U, 0x00000000U)
#define D_TEN   d_make(0x40240000U, 0x00000000U)
#define D_TENTH d_make(0x3FB99999U, 0x9999999AU)
#define D_PI    d_make(0x400921FBU, 0x54442D18U)
#define D_HALFPI d_make(0x3FF921FBU, 0x54442D18U)
#define D_180   d_make(0x40668000U, 0x00000000U)

static d64_t m1(struct Library *lib, LONG lvo, d64_t x) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = x.hi; r.d[1] = x.lo;
    return from_u64(__amiga_lvo_call64(lib, lvo, &r));
}
static d64_t m2(struct Library *lib, LONG lvo, d64_t a, d64_t b) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = a.hi; r.d[1] = a.lo;
    r.d[2] = b.hi; r.d[3] = b.lo;
    return from_u64(__amiga_lvo_call64(lib, lvo, &r));
}

static d64_t d_flt(LONG n) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = (ULONG)n;
    return from_u64(__amiga_lvo_call64(g_idb, -36 /* IEEEDPFlt */, &r));
}
static LONG d_fix(d64_t x) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = x.hi; r.d[1] = x.lo;
    return (LONG)__amiga_lvo_call(g_idb, -30 /* IEEEDPFix */, &r);
}
static LONG d_cmp(d64_t a, d64_t b) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = a.hi; r.d[1] = a.lo;
    r.d[2] = b.hi; r.d[3] = b.lo;
    return (LONG)__amiga_lvo_call(g_idb, -42 /* IEEEDPCmp */, &r);
}
static LONG d_tst(d64_t x) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = x.hi; r.d[1] = x.lo;
    return (LONG)__amiga_lvo_call(g_idb, -48 /* IEEEDPTst */, &r);
}
static d64_t d_abs(d64_t x)   { return m1(g_idb, -54, x); }
static d64_t d_neg(d64_t x)   { return m1(g_idb, -60, x); }
static d64_t d_add(d64_t a, d64_t b) { return m2(g_idb, -66, a, b); }
static d64_t d_sub(d64_t a, d64_t b) { return m2(g_idb, -72, a, b); }
static d64_t d_mul(d64_t a, d64_t b) { return m2(g_idb, -78, a, b); }
static d64_t d_div(d64_t a, d64_t b) { return m2(g_idb, -84, a, b); }
static d64_t d_floor(d64_t x) { return m1(g_idb, -90, x); }
static d64_t d_ceil(d64_t x)  { return m1(g_idb, -96, x); }

static d64_t d_atan(d64_t x)  { return m1(g_idt, -30, x); }
static d64_t d_sin(d64_t x)   { return m1(g_idt, -36, x); }
static d64_t d_cos(d64_t x)   { return m1(g_idt, -42, x); }
static d64_t d_tan(d64_t x)   { return m1(g_idt, -48, x); }
static d64_t d_sinh(d64_t x)  { return m1(g_idt, -60, x); }
static d64_t d_cosh(d64_t x)  { return m1(g_idt, -66, x); }
static d64_t d_tanh(d64_t x)  { return m1(g_idt, -72, x); }
static d64_t d_exp(d64_t x)   { return m1(g_idt, -78, x); }
static d64_t d_log(d64_t x)   { return m1(g_idt, -84, x); }
static d64_t d_pow(d64_t base, d64_t exp) {
    /* IEEEDPPow(-90): d2:d3 = exp, d0:d1 = base */
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = base.hi; r.d[1] = base.lo;
    r.d[2] = exp.hi;  r.d[3] = exp.lo;
    return from_u64(__amiga_lvo_call64(g_idt, -90, &r));
}
static d64_t d_sqrt(d64_t x)  { return m1(g_idt, -96, x); }
static d64_t d_asin(d64_t x)  { return m1(g_idt, -114, x); }
static d64_t d_acos(d64_t x)  { return m1(g_idt, -120, x); }
static d64_t d_log10(d64_t x) { return m1(g_idt, -126, x); }

static d64_t rml_parse_dbl(const char *s) {
    if (!s) return D_ZERO;
    while (*s == ' ' || *s == '\t') s++;
    int neg = 0;
    if (*s == '+' || *s == '-') { neg = (*s == '-'); s++; }
    while (*s == ' ' || *s == '\t') s++;
    d64_t val = D_ZERO;
    int has_dig = 0;
    while (*s >= '0' && *s <= '9') {
        has_dig = 1;
        val = d_add(d_mul(val, D_TEN), d_flt(*s - '0'));
        s++;
    }
    if (*s == '.') {
        s++;
        d64_t frac = D_TENTH;
        while (*s >= '0' && *s <= '9') {
            has_dig = 1;
            val = d_add(val, d_mul(d_flt(*s - '0'), frac));
            frac = d_mul(frac, D_TENTH);
            s++;
        }
    }
    if (!has_dig) return D_ZERO;
    if (*s == 'e' || *s == 'E') {
        s++;
        int eneg = 0, exp = 0;
        if (*s == '+' || *s == '-') { eneg = (*s == '-'); s++; }
        while (*s >= '0' && *s <= '9') { if (exp < 300) exp = exp * 10 + (*s - '0'); s++; }
        d64_t p10 = D_ONE;
        for (int i = 0; i < exp; i++) p10 = d_mul(p10, D_TEN);
        val = eneg ? d_div(val, p10) : d_mul(val, p10);
    }
    return neg ? d_neg(val) : val;
}

static void rml_fmt_dbl(d64_t v, char *out, ULONG osz) {
    if (!osz) return;
    /* NaN check: exponent 0x7FF and non-zero mantissa */
    if (((v.hi & 0x7FF00000U) == 0x7FF00000U) && ((v.hi & 0x000FFFFFU) || v.lo)) {
        am_strncpy(out, "NaN", osz); return;
    }
    if (d_tst(v) == 0) { am_strncpy(out, "0", osz); return; }
    int neg = 0;
    if (v.hi & 0x80000000U) { neg = 1; v = d_abs(v); }
    if ((v.hi & 0x7FF00000U) == 0x7FF00000U) {
        am_strncpy(out, neg ? "-Inf" : "Inf", osz); return;
    }
    int exp10 = 0;
    d64_t sc = v;
    while (d_cmp(sc, D_TEN) >= 0 && exp10 < 305) { sc = d_div(sc, D_TEN); exp10++; }
    while (d_cmp(sc, D_ONE) < 0 && exp10 > -305) { sc = d_mul(sc, D_TEN); exp10--; }

    /* Extract 9 significant decimal digits with rounding */
    d64_t rscale = d_make(0x4197D784U, 0x00000000U); /* 1e8 */
    ULONG mant = (ULONG)d_fix(d_add(d_mul(sc, rscale), D_HALF));
    if (mant >= 1000000000U) { mant /= 10U; exp10++; }
    char dig[16];
    for (int i = 8; i >= 0; i--) { dig[i] = (char)('0' + (mant % 10U)); mant /= 10U; }
    int nd = 9;
    dig[nd] = '\0';
    while (nd > 1 && dig[nd - 1] == '0') dig[--nd] = '\0';
    /* Snap tiny noise like 0.00000000001 -> handled via exp10 */
    if (exp10 < -12) { am_strncpy(out, "0", osz); return; }

    ULONG oi = 0;
    if (neg && oi + 1 < osz) out[oi++] = '-';
    if (exp10 >= -6 && exp10 < 12) {
        int id = exp10 + 1;
        if (id <= 0) {
            if (oi + 2 < osz) { out[oi++] = '0'; out[oi++] = '.'; }
            for (int i = 0; i < -id && oi + 1 < osz; i++) out[oi++] = '0';
            for (int i = 0; i < nd && oi + 1 < osz; i++) out[oi++] = dig[i];
        } else if (id >= nd) {
            for (int i = 0; i < nd && oi + 1 < osz; i++) out[oi++] = dig[i];
            for (int i = nd; i < id && oi + 1 < osz; i++) out[oi++] = '0';
        } else {
            for (int i = 0; i < id && oi + 1 < osz; i++) out[oi++] = dig[i];
            if (oi + 1 < osz) out[oi++] = '.';
            for (int i = id; i < nd && oi + 1 < osz; i++) out[oi++] = dig[i];
        }
        out[oi] = '\0';
    } else {
        if (oi + 1 < osz) out[oi++] = dig[0];
        if (nd > 1) {
            if (oi + 1 < osz) out[oi++] = '.';
            for (int i = 1; i < nd && oi + 1 < osz; i++) out[oi++] = dig[i];
        }
        out[oi++] = 'E';
        if (exp10 >= 0) out[oi++] = '+';
        else { out[oi++] = '-'; exp10 = -exp10; }
        char eb[12]; am_ultoa((ULONG)exp10, eb, 10);
        am_strncpy(out + oi, eb, osz - oi);
    }
}

struct Library *rml_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 1;
    lib->lib_Revision = 31;
    g_rxs = am_OpenLibrary("rexxsyslib.library", 36);
    g_idb = am_OpenLibrary("mathieeedoubbas.library", 34);
    g_idt = am_OpenLibrary("mathieeedoubtrans.library", 34);
    return lib;
}

static STRPTR rml_mkarg(const char *s) {
    if (!g_rxs) return NULL;
    const char *src = s ? s : "";
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)src;
    r.d[0] = (ULONG)am_strlen(src);
    return (STRPTR)(uintptr_t)__amiga_lvo_call(g_rxs, -126, &r);
}

LONG c_RML_Query(rexx_msg_t *rm, STRPTR *result_out) {
    if (!rm || !result_out || !rm->rm_Args[0] || !g_idb || !g_idt) return 1;
    *result_out = NULL;
    int argc = (int)(rm->rm_Action & 0x0FUL);
    const char *fn = rm->rm_Args[0];
    const char *a1 = (argc >= 1 && rm->rm_Args[1]) ? rm->rm_Args[1] : "0";
    const char *a2 = (argc >= 2 && rm->rm_Args[2]) ? rm->rm_Args[2] : "0";
    d64_t x = rml_parse_dbl(a1);
    d64_t y = rml_parse_dbl(a2);
    d64_t res;
    int matched = 1;

    if      (am_stricmp(fn, "SIN") == 0)   res = d_sin(x);
    else if (am_stricmp(fn, "COS") == 0)   res = d_cos(x);
    else if (am_stricmp(fn, "TAN") == 0)   res = d_tan(x);
    else if (am_stricmp(fn, "ASIN") == 0)  res = d_asin(x);
    else if (am_stricmp(fn, "ACOS") == 0)  res = d_acos(x);
    else if (am_stricmp(fn, "ATAN") == 0)  res = d_atan(x);
    else if (am_stricmp(fn, "ATAN2") == 0) {
        if (d_tst(y) > 0) res = d_atan(d_div(x, y));
        else if (d_tst(y) < 0) res = (d_tst(x) >= 0) ? d_add(d_atan(d_div(x, y)), D_PI) : d_sub(d_atan(d_div(x, y)), D_PI);
        else res = (d_tst(x) > 0) ? D_HALFPI : (d_tst(x) < 0) ? d_neg(D_HALFPI) : D_ZERO;
    }
    else if (am_stricmp(fn, "SINH") == 0)  res = d_sinh(x);
    else if (am_stricmp(fn, "COSH") == 0)  res = d_cosh(x);
    else if (am_stricmp(fn, "TANH") == 0)  res = d_tanh(x);
    else if (am_stricmp(fn, "ASINH") == 0) res = d_log(d_add(x, d_sqrt(d_add(d_mul(x, x), D_ONE))));
    else if (am_stricmp(fn, "ACOSH") == 0) res = d_log(d_add(x, d_sqrt(d_sub(d_mul(x, x), D_ONE))));
    else if (am_stricmp(fn, "ATANH") == 0) res = d_mul(D_HALF, d_log(d_div(d_add(D_ONE, x), d_sub(D_ONE, x))));
    else if (am_stricmp(fn, "EXP") == 0)   res = d_exp(x);
    else if (am_stricmp(fn, "LOG") == 0)   res = d_log(x);
    else if (am_stricmp(fn, "LOG10") == 0) res = d_log10(x);
    else if (am_stricmp(fn, "SQRT") == 0)  res = d_sqrt(x);
    else if (am_stricmp(fn, "POW") == 0)   res = d_pow(x, (argc >= 2) ? y : D_ONE);
    else if (am_stricmp(fn, "POW10") == 0) res = d_pow(D_TEN, x);
    else if (am_stricmp(fn, "FLOOR") == 0) res = d_floor(x);
    else if (am_stricmp(fn, "CEIL") == 0)  res = d_ceil(x);
    else if (am_stricmp(fn, "INT") == 0)   res = d_floor(x);
    else if (am_stricmp(fn, "NINT") == 0)  res = (d_tst(x) >= 0) ? d_floor(d_add(x, D_HALF)) : d_ceil(d_sub(x, D_HALF));
    else if (am_stricmp(fn, "MODF") == 0) {
        d64_t ip = (d_tst(x) >= 0) ? d_floor(x) : d_ceil(x);
        res = d_sub(x, ip);
    }
    else if (am_stricmp(fn, "COT") == 0) { d64_t t = d_tan(x); res = (d_tst(t) != 0) ? d_div(D_ONE, t) : D_ZERO; }
    else if (am_stricmp(fn, "CSC") == 0) { d64_t s = d_sin(x); res = (d_tst(s) != 0) ? d_div(D_ONE, s) : D_ZERO; }
    else if (am_stricmp(fn, "SEC") == 0) { d64_t c = d_cos(x); res = (d_tst(c) != 0) ? d_div(D_ONE, c) : D_ZERO; }
    else if (am_stricmp(fn, "FACT") == 0) {
        LONG n = am_atoi(a1);
        res = D_ONE;
        if (n > 170) n = 170;
        for (LONG i = 2; i <= n; i++) res = d_mul(res, d_flt(i));
    }
    else if (am_stricmp(fn, "DEG") == 0) res = d_mul(x, d_div(D_180, D_PI));
    else if (am_stricmp(fn, "RAD") == 0) res = d_mul(x, d_div(D_PI, D_180));
    else matched = 0;

    if (!matched) return 1;
    char buf[64];
    rml_fmt_dbl(res, buf, sizeof(buf));
    *result_out = rml_mkarg(buf);
    return 0;
}

AMINET_LIB_BASE_STUBS(rml, rml_init)
extern void _rml_query(void);
__asm__(
    ".section .text, \"ax\", @progbits\n"
    ".global _rml_query\n"
    "_rml_query:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  %a1, %a3\n"
    "    clr.l   -(%sp)\n"
    "    move.l  %sp, -(%sp)\n"
    "    move.l  %a0, -(%sp)\n"
    "    jsr     c_RML_Query\n"
    "    addq.l  #8, %sp\n"
    "    move.l  (%sp)+, %a0\n"
    "    tst.l   %a3\n"
    "    beq.s   1f\n"
    "    move.l  %a0, (%a3)\n"
    "1:\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
);

static const ULONG g_rml_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_rml_open_entry, (ULONG)_rml_close_entry, (ULONG)_rml_expunge_entry, (ULONG)_rml_extfunc_entry,
    (ULONG)_rml_query, /* -30 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(rml, "rexxmathlib.library", "rexxmathlib 1.31 (Clean-Room)", 1)
