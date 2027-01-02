/* Clean-room Unicode, iconv, regex, and AmigaInput libraries (0 B ROM cost).
 * Compiled with one of:
 *   -DUNI_LIB        -> uni.library
 *   -DICONV_LIB      -> iconv.library
 *   -DREGEX_LIB      -> regex.library
 *   -DAMIGAINPUT_LIB -> amigainput.library
 */
#include "aminet_lib_common.h"

#if defined(UNI_LIB)
struct Library *uni_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 5; lib->lib_Revision = 14;
    return lib;
}
LONG c_UNI_UTF8ToLatin1(const UBYTE *src, LONG srclen, UBYTE *dst, LONG dstlen) {
    if (!src || !dst || dstlen <= 0) return -1;
    LONG i = 0, o = 0;
    while (i < srclen && o < dstlen) {
        UBYTE c = src[i++];
        if (c < 0x80) dst[o++] = c;
        else if ((c & 0xE0) == 0xC0 && i < srclen) {
            ULONG cp = ((ULONG)(c & 0x1F) << 6) | (src[i++] & 0x3F);
            dst[o++] = (cp <= 0xFFU) ? (UBYTE)cp : '?';
        } else if ((c & 0xF0) == 0xE0 && i + 1 < srclen) {
            i += 2; dst[o++] = '?';
        } else if ((c & 0xF8) == 0xF0 && i + 2 < srclen) {
            i += 3; dst[o++] = '?';
        } else dst[o++] = '?';
    }
    return o;
}
LONG c_UNI_Latin1ToUTF8(const UBYTE *src, LONG srclen, UBYTE *dst, LONG dstlen) {
    if (!src || !dst || dstlen <= 0) return -1;
    LONG o = 0;
    for (LONG i = 0; i < srclen; i++) {
        UBYTE c = src[i];
        if (c < 0x80) { if (o + 1 > dstlen) break; dst[o++] = c; }
        else {
            if (o + 2 > dstlen) break;
            dst[o++] = (UBYTE)(0xC0U | (c >> 6));
            dst[o++] = (UBYTE)(0x80U | (c & 0x3FU));
        }
    }
    return o;
}
ULONG c_UNI_ToLower(ULONG cp) { return (cp >= 'A' && cp <= 'Z') ? cp + 32U : cp; }
ULONG c_UNI_ToUpper(ULONG cp) { return (cp >= 'a' && cp <= 'z') ? cp - 32U : cp; }
ULONG c_UNI_UTF8Len(const UBYTE *s) {
    if (!s) return 0;
    ULONG n = 0;
    while (*s) { if ((*s & 0xC0U) != 0x80U) n++; s++; }
    return n;
}

AMINET_LIB_BASE_STUBS(uni, uni_init)
LVO_FN4(_uni_u2l, c_UNI_UTF8ToLatin1, "%a0", "%d0", "%a1", "%d1")
LVO_FN4(_uni_l2u, c_UNI_Latin1ToUTF8, "%a0", "%d0", "%a1", "%d1")
LVO_FN1(_uni_low, c_UNI_ToLower,      "%d0")
LVO_FN1(_uni_upp, c_UNI_ToUpper,      "%d0")
LVO_FN1(_uni_len, c_UNI_UTF8Len,      "%a0")
static const ULONG g_uni_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_uni_open_entry, (ULONG)_uni_close_entry, (ULONG)_uni_expunge_entry, (ULONG)_uni_extfunc_entry,
    (ULONG)_uni_u2l, /* -30 */ (ULONG)_uni_l2u, /* -36 */ (ULONG)_uni_low, /* -42 */
    (ULONG)_uni_upp, /* -48 */ (ULONG)_uni_len, /* -54 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(uni, "uni.library", "uni 5.14 (Clean-Room)", 5)

#elif defined(ICONV_LIB)
typedef struct { int mode; /* 0=copy,1=u8->l1,2=l1->u8 */ } iconv_ctx_t;

struct Library *icv_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 17;
    return lib;
}
iconv_ctx_t *c_ICV_Open(CONST_STRPTR tocode, CONST_STRPTR fromcode) {
    iconv_ctx_t *c = (iconv_ctx_t *)am_AllocMem(sizeof(*c), MEMF_PUBLIC | MEMF_CLEAR);
    if (!c) return NULL;
    int fu = (fromcode && am_stricmp(fromcode, "UTF-8") == 0);
    int tu = (tocode && am_stricmp(tocode, "UTF-8") == 0);
    c->mode = (fu && !tu) ? 1 : ((!fu && tu) ? 2 : 0);
    return c;
}
LONG c_ICV_Close(iconv_ctx_t *c) { if (c) am_FreeMem(c, sizeof(*c)); return 0; }
LONG c_ICV_Convert(iconv_ctx_t *c, const UBYTE **inbuf, ULONG *inleft, UBYTE **outbuf, ULONG *outleft) {
    if (!c || !inbuf || !*inbuf || !inleft || !outbuf || !*outbuf || !outleft) return -1;
    while (*inleft && *outleft) {
        UBYTE ch = **inbuf;
        if (c->mode == 1 && ch >= 0xC0 && *inleft >= 2) {
            ULONG cp = ((ULONG)(ch & 0x1F) << 6) | ((*inbuf)[1] & 0x3F);
            **outbuf = (cp <= 0xFFU) ? (UBYTE)cp : '?';
            (*inbuf) += 2; (*inleft) -= 2; (*outbuf)++; (*outleft)--;
        } else if (c->mode == 2 && ch >= 0x80) {
            if (*outleft < 2) break;
            (*outbuf)[0] = (UBYTE)(0xC0U | (ch >> 6));
            (*outbuf)[1] = (UBYTE)(0x80U | (ch & 0x3FU));
            (*inbuf)++; (*inleft)--; (*outbuf) += 2; (*outleft) -= 2;
        } else {
            **outbuf = ch;
            (*inbuf)++; (*inleft)--; (*outbuf)++; (*outleft)--;
        }
    }
    return 0;
}

AMINET_LIB_BASE_STUBS(icv, icv_init)
LVO_FN2(_icv_opn, c_ICV_Open,    "%a0", "%a1")
LVO_FN1(_icv_cls, c_ICV_Close,   "%a0")
LVO_FN5(_icv_cvt, c_ICV_Convert, "%a0", "%a1", "%a2", "%a3", "%a4")
static const ULONG g_icv_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_icv_open_entry, (ULONG)_icv_close_entry, (ULONG)_icv_expunge_entry, (ULONG)_icv_extfunc_entry,
    (ULONG)_icv_opn, /* -30 */ (ULONG)_icv_cls, /* -36 */ (ULONG)_icv_cvt, /* -42 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(icv, "iconv.library", "iconv 1.17 (Clean-Room)", 1)

#elif defined(REGEX_LIB)
typedef struct {
    char pat[128];
    int  cflags;
} rx_pat_t;

struct Library *rgx_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 2;
    return lib;
}
static int rx_match_here(const char *re, const char *txt, int icase);
static int rx_ch_eq(char a, char b, int icase) {
    if (a == '.') return 1;
    if (icase) {
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
    }
    return a == b;
}
static int rx_match_star(char c, const char *re, const char *txt, int icase) {
    do {
        if (rx_match_here(re, txt, icase)) return 1;
    } while (*txt != '\0' && rx_ch_eq(c, *txt++, icase));
    return 0;
}
static int rx_match_here(const char *re, const char *txt, int icase) {
    if (re[0] == '\0') return 1;
    if (re[1] == '*') return rx_match_star(re[0], re + 2, txt, icase);
    if (re[0] == '$' && re[1] == '\0') return *txt == '\0';
    if (*txt != '\0' && rx_ch_eq(re[0], *txt, icase)) return rx_match_here(re + 1, txt + 1, icase);
    return 0;
}
LONG c_RGX_Comp(rx_pat_t *preg, CONST_STRPTR pat, LONG cflags) {
    if (!preg || !pat) return 1;
    am_strncpy(preg->pat, pat, sizeof(preg->pat));
    preg->cflags = (int)cflags;
    return 0;
}
LONG c_RGX_Exec(const rx_pat_t *preg, CONST_STRPTR txt, ULONG nmatch, APTR pmatch, LONG eflags) {
    (void)nmatch; (void)pmatch; (void)eflags;
    if (!preg || !txt) return 1;
    int ic = (preg->cflags & 2) ? 1 : 0; /* REG_ICASE */
    if (preg->pat[0] == '^') return rx_match_here(preg->pat + 1, txt, ic) ? 0 : 1;
    do {
        if (rx_match_here(preg->pat, txt, ic)) return 0;
    } while (*txt++ != '\0');
    return 1;
}
void c_RGX_Free(rx_pat_t *preg) { if (preg) preg->pat[0] = '\0'; }
CONST_STRPTR c_RGX_Error(LONG err) { return err == 0 ? "Success" : "No match"; }

AMINET_LIB_BASE_STUBS(rgx, rgx_init)
LVO_FN3(_rgx_cmp, c_RGX_Comp,  "%a0", "%a1", "%d0")
LVO_FN5(_rgx_exe, c_RGX_Exec,  "%a0", "%a1", "%d0", "%a2", "%d1")
LVO_FN1(_rgx_fre, c_RGX_Free,  "%a0")
LVO_FN1(_rgx_err, c_RGX_Error, "%d0")
static const ULONG g_rgx_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_rgx_open_entry, (ULONG)_rgx_close_entry, (ULONG)_rgx_expunge_entry, (ULONG)_rgx_extfunc_entry,
    (ULONG)_rgx_cmp, /* -30 */ (ULONG)_rgx_exe, /* -36 */ (ULONG)_rgx_fre, /* -42 */
    (ULONG)_rgx_err, /* -48 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(rgx, "regex.library", "regex 1.2 (Clean-Room)", 1)

#elif defined(AMIGAINPUT_LIB)
static struct Library *g_ll = NULL;
struct Library *ain_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 51; lib->lib_Revision = 1;
    g_ll = am_OpenLibrary("lowlevel.library", 40);
    return lib;
}
APTR c_AIN_ObtainContext(CONST_STRPTR name, const struct TagItem *tags) {
    (void)name; (void)tags;
    return am_AllocMem(32, MEMF_PUBLIC | MEMF_CLEAR);
}
void c_AIN_ReleaseContext(APTR ctx) { if (ctx) am_FreeMem(ctx, 32); }
ULONG c_AIN_QueryPort(APTR ctx, ULONG port) {
    (void)ctx;
    if (!g_ll) return 0U;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = port;
    return __amiga_lvo_call(g_ll, -30 /* ReadJoyPort */, &r);
}
ULONG c_AIN_GetDeviceCount(APTR ctx) { (void)ctx; return g_ll ? 2U : 0U; }

AMINET_LIB_BASE_STUBS(ain, ain_init)
LVO_FN2(_ain_obt, c_AIN_ObtainContext,  "%a0", "%a1")
LVO_FN1(_ain_rel, c_AIN_ReleaseContext, "%a0")
LVO_FN2(_ain_qry, c_AIN_QueryPort,      "%a0", "%d0")
LVO_FN1(_ain_cnt, c_AIN_GetDeviceCount, "%a0")
static const ULONG g_ain_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_ain_open_entry, (ULONG)_ain_close_entry, (ULONG)_ain_expunge_entry, (ULONG)_ain_extfunc_entry,
    (ULONG)_ain_obt, /* -30 */ (ULONG)_ain_rel, /* -36 */ (ULONG)_ain_qry, /* -42 */
    (ULONG)_ain_cnt, /* -48 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(ain, "amigainput.library", "amigainput 51.1 (Clean-Room)", 51)
#endif
