/* Clean-room codesets.library v6.22 (on-disk Amiga Hunk shared library).
 * Exact public codesets_lib.fd ABI (27 LVOs: -30..-186, -30 is private1).
 * 0 B ROM cost — staged into SYS:Libs/codesets.library.
 */
#include "aminet_lib_common.h"

#define CSA_BASE                   0xFEC901F4UL
#define CSA_SourceLen              (CSA_BASE + 1UL)
#define CSA_Source                 (CSA_BASE + 2UL)
#define CSA_Dest                   (CSA_BASE + 3UL)
#define CSA_DestLen                (CSA_BASE + 4UL)
#define CSA_DestLenPtr             (CSA_BASE + 6UL)
#define CSA_SourceCodeset          (CSA_BASE + 7UL)
#define CSA_AllocIfNeeded          (CSA_BASE + 10UL)
#define CSA_FallbackToDefault      (CSA_BASE + 12UL)
#define CSA_DestCodeset            (CSA_BASE + 13UL)
#define CSA_CodesetList            (CSA_BASE + 16UL)
#define CSA_ErrPtr                 (CSA_BASE + 19UL)
#define CSA_B64SourceString        (CSA_BASE + 20UL)
#define CSA_B64SourceLen           (CSA_BASE + 21UL)
#define CSA_B64DestPtr             (CSA_BASE + 23UL)
#define CSA_B64MaxLineLen          (CSA_BASE + 25UL)
#define CSA_B64Unix                (CSA_BASE + 26UL)
#define CSA_SourceMIBenum          (CSA_BASE + 31UL)
#define CSA_DestMIBenum            (CSA_BASE + 32UL)

#define CS_MIB_ASCII     3U
#define CS_MIB_LATIN1    4U
#define CS_MIB_UTF8      106U
#define CS_MIB_LATIN9    111U
#define CS_MIB_AMIGA1251 2104U
#define CS_MIB_CP1252    2252U

#define CS_CONV_OK       0UL
#define CS_CONV_SRC_EXH  1UL
#define CS_CONV_DST_EXH  2UL
#define CS_CONV_ILLEGAL  3UL

struct cs_single_convert {
    UBYTE code;
    UBYTE utf8[8];
    ULONG ucs4;
};

struct cs_codeset {
    struct MinNode node;
    char *name;
    char *alt_name;
    char *characterization;
    LONG  read_only;
    struct cs_single_convert table[256];
    struct cs_single_convert table_sorted[256];
    ULONG MIBenum;
};

#define CS_LIST_MAX 16

struct cs_list {
    struct List list;
    struct cs_codeset *items[CS_LIST_MAX];
    ULONG count;
};

#define CS_MAX_ALLOCS 128
typedef struct {
    APTR  ptr;
    ULONG sz;
} cs_alloc_t;

static struct cs_codeset g_cs[6];
static struct cs_codeset *g_default_cs = NULL;
static char *g_supported[7];
static cs_alloc_t g_allocs[CS_MAX_ALLOCS];

static APTR cs_alloc_track(ULONG sz) {
    if (!sz) sz = 1;
    ULONG total = sz;
    APTR p = am_AllocMem(total, MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL;
    for (int i = 0; i < CS_MAX_ALLOCS; i++) {
        if (!g_allocs[i].ptr) { g_allocs[i].ptr = p; g_allocs[i].sz = total; break; }
    }
    return p;
}

static void cs_free_track(APTR p) {
    if (!p) return;
    for (int i = 0; i < CS_MAX_ALLOCS; i++) {
        if (g_allocs[i].ptr == p) {
            am_FreeMem(p, g_allocs[i].sz);
            g_allocs[i].ptr = NULL;
            g_allocs[i].sz = 0;
            return;
        }
    }
}

static int cs_encode_utf8_cp(ULONG cp, UBYTE *out) {
    if (cp <= 0x7FUL) { out[0] = (UBYTE)cp; return 1; }
    if (cp <= 0x7FFUL) {
        out[0] = (UBYTE)(0xC0U | (cp >> 6));
        out[1] = (UBYTE)(0x80U | (cp & 0x3FU));
        return 2;
    }
    if (cp <= 0xFFFFUL) {
        out[0] = (UBYTE)(0xE0U | (cp >> 12));
        out[1] = (UBYTE)(0x80U | ((cp >> 6) & 0x3FU));
        out[2] = (UBYTE)(0x80U | (cp & 0x3FU));
        return 3;
    }
    if (cp <= 0x10FFFFUL) {
        out[0] = (UBYTE)(0xF0U | (cp >> 18));
        out[1] = (UBYTE)(0x80U | ((cp >> 12) & 0x3FU));
        out[2] = (UBYTE)(0x80U | ((cp >> 6) & 0x3FU));
        out[3] = (UBYTE)(0x80U | (cp & 0x3FU));
        return 4;
    }
    out[0] = '?';
    return 1;
}

static ULONG cs_decode_utf8_one(const UBYTE *s, ULONG rem, ULONG *consumed) {
    if (!rem) { *consumed = 0; return 0xFFFFFFFFUL; }
    UBYTE b0 = s[0];
    if (b0 < 0x80U) { *consumed = 1; return b0; }
    if ((b0 & 0xE0U) == 0xC0U && rem >= 2 && (s[1] & 0xC0U) == 0x80U) {
        ULONG cp = ((ULONG)(b0 & 0x1FU) << 6) | (s[1] & 0x3FU);
        if (cp >= 0x80UL) { *consumed = 2; return cp; }
    } else if ((b0 & 0xF0U) == 0xE0U && rem >= 3 && (s[1] & 0xC0U) == 0x80U && (s[2] & 0xC0U) == 0x80U) {
        ULONG cp = ((ULONG)(b0 & 0x0FU) << 12) | ((ULONG)(s[1] & 0x3FU) << 6) | (s[2] & 0x3FU);
        if (cp >= 0x800UL && !(cp >= 0xD800UL && cp <= 0xDFFFUL)) { *consumed = 3; return cp; }
    } else if ((b0 & 0xF8U) == 0xF0U && rem >= 4 &&
               (s[1] & 0xC0U) == 0x80U && (s[2] & 0xC0U) == 0x80U && (s[3] & 0xC0U) == 0x80U) {
        ULONG cp = ((ULONG)(b0 & 0x07U) << 18) | ((ULONG)(s[1] & 0x3FU) << 12) |
                   ((ULONG)(s[2] & 0x3FU) << 6) | (s[3] & 0x3FU);
        if (cp >= 0x10000UL && cp <= 0x10FFFFUL) { *consumed = 4; return cp; }
    }
    *consumed = 1;
    return 0xFFFFFFFFUL;
}

static ULONG cs_map_to_ucs4(const struct cs_codeset *cs, UBYTE b) {
    if (!cs || cs->MIBenum == CS_MIB_LATIN1 || cs->MIBenum == CS_MIB_ASCII) {
        return (cs && cs->MIBenum == CS_MIB_ASCII && b > 127) ? '?' : (ULONG)b;
    }
    return cs->table[b].ucs4;
}

static UBYTE cs_map_from_ucs4(const struct cs_codeset *cs, ULONG cp) {
    if (!cs || cs->MIBenum == CS_MIB_LATIN1) return (cp <= 0xFFUL) ? (UBYTE)cp : '?';
    if (cs->MIBenum == CS_MIB_ASCII) return (cp <= 0x7FUL) ? (UBYTE)cp : '?';
    for (int i = 0; i < 256; i++) {
        if (cs->table[i].ucs4 == cp) return (UBYTE)i;
    }
    return (cp <= 0x7FUL) ? (UBYTE)cp : '?';
}

static void cs_fill_table(struct cs_codeset *cs, char *name, char *alt, char *desc, ULONG mib) {
    memset(cs, 0, sizeof(*cs));
    cs->name = name; cs->alt_name = alt; cs->characterization = desc;
    cs->read_only = 1; cs->MIBenum = mib;
    for (int i = 0; i < 256; i++) {
        ULONG cp = (ULONG)i;
        if (mib == CS_MIB_LATIN9) {
            if (i == 0xA4) cp = 0x20AC;
            else if (i == 0xA6) cp = 0x0160;
            else if (i == 0xA8) cp = 0x0161;
            else if (i == 0xB4) cp = 0x017D;
            else if (i == 0xB8) cp = 0x017E;
            else if (i == 0xBC) cp = 0x0152;
            else if (i == 0xBD) cp = 0x0153;
            else if (i == 0xBE) cp = 0x0178;
        } else if (mib == CS_MIB_CP1252) {
            if (i == 0x80) cp = 0x20AC;
            else if (i == 0x91) cp = 0x2018;
            else if (i == 0x92) cp = 0x2019;
            else if (i == 0x93) cp = 0x201C;
            else if (i == 0x94) cp = 0x201D;
            else if (i == 0x96) cp = 0x2013;
            else if (i == 0x97) cp = 0x2014;
        } else if (mib == CS_MIB_AMIGA1251 && i >= 0xC0) {
            cp = 0x0410UL + (ULONG)(i - 0xC0);
        }
        cs->table[i].code = (UBYTE)i;
        cs->table[i].ucs4 = cp;
        UBYTE u8[8];
        int n = cs_encode_utf8_cp(cp, u8);
        cs->table[i].utf8[0] = (UBYTE)n;
        for (int k = 0; k < n && k < 7; k++) cs->table[i].utf8[1 + k] = u8[k];
        cs->table_sorted[i] = cs->table[i];
    }
}

struct Library *cs_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 6;
    lib->lib_Revision = 22;
    memset(g_allocs, 0, sizeof(g_allocs));
    cs_fill_table(&g_cs[0], "ISO-8859-1",   "latin1",   "Western European", CS_MIB_LATIN1);
    cs_fill_table(&g_cs[1], "ISO-8859-15",  "latin9",   "Western European + Euro", CS_MIB_LATIN9);
    cs_fill_table(&g_cs[2], "UTF-8",        "utf8",     "Unicode UTF-8", CS_MIB_UTF8);
    cs_fill_table(&g_cs[3], "Windows-1252", "cp1252",   "Windows Western", CS_MIB_CP1252);
    cs_fill_table(&g_cs[4], "US-ASCII",     "ascii",    "7-bit ASCII", CS_MIB_ASCII);
    cs_fill_table(&g_cs[5], "Amiga-1251",   "cp1251",   "Cyrillic Amiga", CS_MIB_AMIGA1251);
    g_default_cs = &g_cs[0];
    for (int i = 0; i < 6; i++) g_supported[i] = g_cs[i].name;
    g_supported[6] = NULL;
    return lib;
}

ULONG c_cs_private1(void) { return 0; }

ULONG c_cs_utf32_to_utf16(ULONG **src, ULONG *src_end, UWORD **dst, UWORD *dst_end, ULONG flags) {
    (void)flags;
    if (!src || !*src || !dst || !*dst) return CS_CONV_ILLEGAL;
    ULONG *s = *src; UWORD *d = *dst;
    while (s < src_end) {
        ULONG cp = *s;
        if (cp <= 0xFFFFUL) {
            if (d >= dst_end) { *src = s; *dst = d; return CS_CONV_DST_EXH; }
            *d++ = (UWORD)cp;
        } else if (cp <= 0x10FFFFUL) {
            if (d + 1 >= dst_end) { *src = s; *dst = d; return CS_CONV_DST_EXH; }
            cp -= 0x10000UL;
            *d++ = (UWORD)(0xD800UL + (cp >> 10));
            *d++ = (UWORD)(0xDC00UL + (cp & 0x3FFUL));
        } else { *src = s; *dst = d; return CS_CONV_ILLEGAL; }
        s++;
    }
    *src = s; *dst = d;
    return CS_CONV_OK;
}

ULONG c_cs_utf16_to_utf32(UWORD **src, UWORD *src_end, ULONG **dst, ULONG *dst_end, ULONG flags) {
    (void)flags;
    if (!src || !*src || !dst || !*dst) return CS_CONV_ILLEGAL;
    UWORD *s = *src; ULONG *d = *dst;
    while (s < src_end) {
        if (d >= dst_end) { *src = s; *dst = d; return CS_CONV_DST_EXH; }
        ULONG ch = *s++;
        if (ch >= 0xD800UL && ch <= 0xDBFFUL && s < src_end && *s >= 0xDC00U && *s <= 0xDFFFU) {
            ULONG ch2 = *s++;
            ch = ((ch - 0xD800UL) << 10) + (ch2 - 0xDC00UL) + 0x10000UL;
        }
        *d++ = ch;
    }
    *src = s; *dst = d;
    return CS_CONV_OK;
}

ULONG c_cs_utf16_to_utf8(UWORD **src, UWORD *src_end, UBYTE **dst, UBYTE *dst_end, ULONG flags) {
    (void)flags;
    if (!src || !*src || !dst || !*dst) return CS_CONV_ILLEGAL;
    UWORD *s = *src; UBYTE *d = *dst;
    while (s < src_end) {
        ULONG cp = *s;
        int inc = 1;
        if (cp >= 0xD800UL && cp <= 0xDBFFUL && s + 1 < src_end && s[1] >= 0xDC00U && s[1] <= 0xDFFFU) {
            cp = ((cp - 0xD800UL) << 10) + (s[1] - 0xDC00UL) + 0x10000UL;
            inc = 2;
        }
        UBYTE u8[8]; int n = cs_encode_utf8_cp(cp, u8);
        if (d + n > dst_end) { *src = s; *dst = d; return CS_CONV_DST_EXH; }
        for (int i = 0; i < n; i++) *d++ = u8[i];
        s += inc;
    }
    *src = s; *dst = d;
    return CS_CONV_OK;
}

ULONG c_cs_is_legal_utf8(const UBYTE *src, ULONG len) {
    ULONG pos = 0;
    while (pos < len) {
        ULONG c = 0;
        if (cs_decode_utf8_one(src + pos, len - pos, &c) == 0xFFFFFFFFUL || c == 0) return FALSE;
        pos += c;
    }
    return TRUE;
}

ULONG c_cs_is_legal_utf8_seq(const UBYTE *src, const UBYTE *end) {
    if (!src || !end || src >= end) return FALSE;
    ULONG c = 0;
    return (cs_decode_utf8_one(src, (ULONG)(end - src), &c) != 0xFFFFFFFFUL && c == (ULONG)(end - src)) ? TRUE : FALSE;
}

ULONG c_cs_utf8_to_utf16(UBYTE **src, UBYTE *src_end, UWORD **dst, UWORD *dst_end, ULONG flags) {
    (void)flags;
    if (!src || !*src || !dst || !*dst) return CS_CONV_ILLEGAL;
    UBYTE *s = *src; UWORD *d = *dst;
    while (s < src_end) {
        ULONG c = 0, cp = cs_decode_utf8_one(s, (ULONG)(src_end - s), &c);
        if (cp == 0xFFFFFFFFUL) cp = '?';
        if (cp <= 0xFFFFUL) {
            if (d >= dst_end) { *src = s; *dst = d; return CS_CONV_DST_EXH; }
            *d++ = (UWORD)cp;
        } else {
            if (d + 1 >= dst_end) { *src = s; *dst = d; return CS_CONV_DST_EXH; }
            cp -= 0x10000UL;
            *d++ = (UWORD)(0xD800UL + (cp >> 10));
            *d++ = (UWORD)(0xDC00UL + (cp & 0x3FFUL));
        }
        s += c;
    }
    *src = s; *dst = d;
    return CS_CONV_OK;
}

ULONG c_cs_utf32_to_utf8(ULONG **src, ULONG *src_end, UBYTE **dst, UBYTE *dst_end, ULONG flags) {
    (void)flags;
    if (!src || !*src || !dst || !*dst) return CS_CONV_ILLEGAL;
    ULONG *s = *src; UBYTE *d = *dst;
    while (s < src_end) {
        UBYTE u8[8]; int n = cs_encode_utf8_cp(*s, u8);
        if (d + n > dst_end) { *src = s; *dst = d; return CS_CONV_DST_EXH; }
        for (int i = 0; i < n; i++) *d++ = u8[i];
        s++;
    }
    *src = s; *dst = d;
    return CS_CONV_OK;
}

ULONG c_cs_utf8_to_utf32(UBYTE **src, UBYTE *src_end, ULONG **dst, ULONG *dst_end, ULONG flags) {
    (void)flags;
    if (!src || !*src || !dst || !*dst) return CS_CONV_ILLEGAL;
    UBYTE *s = *src; ULONG *d = *dst;
    while (s < src_end) {
        if (d >= dst_end) { *src = s; *dst = d; return CS_CONV_DST_EXH; }
        ULONG c = 0, cp = cs_decode_utf8_one(s, (ULONG)(src_end - s), &c);
        *d++ = (cp == 0xFFFFFFFFUL) ? '?' : cp;
        s += c;
    }
    *src = s; *dst = d;
    return CS_CONV_OK;
}

static struct cs_codeset *cs_find_internal(CONST_STRPTR name) {
    if (!name || !name[0]) return NULL;
    for (int i = 0; i < 6; i++) {
        if (am_stricmp(g_cs[i].name, name) == 0 || am_stricmp(g_cs[i].alt_name, name) == 0)
            return &g_cs[i];
    }
    return NULL;
}

struct cs_codeset *c_cs_set_default(CONST_STRPTR name, const struct TagItem *tags) {
    (void)tags;
    struct cs_codeset *cs = cs_find_internal(name);
    if (cs) g_default_cs = cs;
    return g_default_cs;
}

void c_cs_free(APTR obj, const struct TagItem *tags) {
    (void)tags;
    cs_free_track(obj);
}

char **c_cs_supported(const struct TagItem *tags) { (void)tags; return g_supported; }

struct cs_codeset *c_cs_find(CONST_STRPTR name, const struct TagItem *tags) {
    struct cs_codeset *cs = cs_find_internal(name);
    if (!cs && tags && am_tag_get(tags, CSA_FallbackToDefault, FALSE)) return g_default_cs;
    return cs;
}

struct cs_codeset *c_cs_find_best(const struct TagItem *tags) {
    ULONG mib = am_tag_get(tags, CSA_SourceMIBenum, 0);
    if (mib) {
        for (int i = 0; i < 6; i++) if (g_cs[i].MIBenum == mib) return &g_cs[i];
    }
    return g_default_cs;
}

ULONG c_cs_utf8_len(const UBYTE *str) {
    if (!str) return 0;
    ULONG cnt = 0, pos = 0;
    while (str[pos]) {
        ULONG c = 0; (void)cs_decode_utf8_one(str + pos, 4, &c);
        pos += (c ? c : 1);
        cnt++;
    }
    return cnt;
}

STRPTR c_cs_utf8_to_str(const struct TagItem *tags) {
    const UBYTE *src = (const UBYTE *)(uintptr_t)am_tag_get(tags, CSA_Source, 0);
    ULONG slen = am_tag_get(tags, CSA_SourceLen, src ? am_strlen((const char *)src) : 0);
    struct cs_codeset *dst_cs = (struct cs_codeset *)(uintptr_t)am_tag_get(tags, CSA_DestCodeset, (ULONG)(uintptr_t)g_default_cs);
    UBYTE *dst = (UBYTE *)(uintptr_t)am_tag_get(tags, CSA_Dest, 0);
    ULONG dlen = am_tag_get(tags, CSA_DestLen, 0);
    ULONG *dlenp = (ULONG *)(uintptr_t)am_tag_get(tags, CSA_DestLenPtr, 0);
    ULONG alloc = am_tag_get(tags, CSA_AllocIfNeeded, TRUE);
    if (!src) return NULL;
    if (!dst && alloc) { dlen = slen + 1; dst = (UBYTE *)cs_alloc_track(dlen); }
    if (!dst || !dlen) return NULL;
    ULONG sp = 0, dp = 0;
    while (sp < slen && dp + 1 < dlen) {
        ULONG c = 0, cp = cs_decode_utf8_one(src + sp, slen - sp, &c);
        if (cp == 0xFFFFFFFFUL) cp = '?';
        dst[dp++] = cs_map_from_ucs4(dst_cs, cp);
        sp += c;
    }
    dst[dp] = '\0';
    if (dlenp) *dlenp = dp;
    return (STRPTR)dst;
}

UBYTE *c_cs_utf8_create(const struct TagItem *tags) {
    const UBYTE *src = (const UBYTE *)(uintptr_t)am_tag_get(tags, CSA_Source, 0);
    ULONG slen = am_tag_get(tags, CSA_SourceLen, src ? am_strlen((const char *)src) : 0);
    struct cs_codeset *src_cs = (struct cs_codeset *)(uintptr_t)am_tag_get(tags, CSA_SourceCodeset, (ULONG)(uintptr_t)g_default_cs);
    UBYTE *dst = (UBYTE *)(uintptr_t)am_tag_get(tags, CSA_Dest, 0);
    ULONG dlen = am_tag_get(tags, CSA_DestLen, 0);
    ULONG *dlenp = (ULONG *)(uintptr_t)am_tag_get(tags, CSA_DestLenPtr, 0);
    ULONG alloc = am_tag_get(tags, CSA_AllocIfNeeded, TRUE);
    if (!src) return NULL;
    if (!dst && alloc) { dlen = slen * 4U + 1U; dst = (UBYTE *)cs_alloc_track(dlen); }
    if (!dst || !dlen) return NULL;
    ULONG dp = 0;
    for (ULONG i = 0; i < slen; i++) {
        ULONG cp = cs_map_to_ucs4(src_cs, src[i]);
        UBYTE u8[8]; int n = cs_encode_utf8_cp(cp, u8);
        if (dp + (ULONG)n + 1U > dlen) break;
        for (int k = 0; k < n; k++) dst[dp++] = u8[k];
    }
    dst[dp] = '\0';
    if (dlenp) *dlenp = dp;
    return dst;
}

static int cs_b64_val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

LONG c_cs_encode_b64(const struct TagItem *tags) {
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const UBYTE *src = (const UBYTE *)(uintptr_t)am_tag_get(tags, CSA_B64SourceString, 0);
    ULONG slen = am_tag_get(tags, CSA_B64SourceLen, src ? am_strlen((const char *)src) : 0);
    STRPTR *destp = (STRPTR *)(uintptr_t)am_tag_get(tags, CSA_B64DestPtr, 0);
    if (!src || !destp) return 1;
    ULONG cap = ((slen + 2U) / 3U) * 4U + 1U;
    char *out = (char *)cs_alloc_track(cap);
    if (!out) return 2;
    ULONG o = 0;
    for (ULONG i = 0; i < slen; i += 3) {
        ULONG v = (ULONG)src[i] << 16;
        if (i + 1 < slen) v |= (ULONG)src[i + 1] << 8;
        if (i + 2 < slen) v |= (ULONG)src[i + 2];
        out[o++] = b64[(v >> 18) & 63U];
        out[o++] = b64[(v >> 12) & 63U];
        out[o++] = (i + 1 < slen) ? b64[(v >> 6) & 63U] : '=';
        out[o++] = (i + 2 < slen) ? b64[v & 63U] : '=';
    }
    out[o] = '\0';
    *destp = out;
    return 0;
}

LONG c_cs_decode_b64(const struct TagItem *tags) {
    const char *src = (const char *)(uintptr_t)am_tag_get(tags, CSA_B64SourceString, 0);
    ULONG slen = am_tag_get(tags, CSA_B64SourceLen, src ? am_strlen(src) : 0);
    STRPTR *destp = (STRPTR *)(uintptr_t)am_tag_get(tags, CSA_B64DestPtr, 0);
    if (!src || !destp) return 1;
    UBYTE *out = (UBYTE *)cs_alloc_track(slen + 4U);
    if (!out) return 2;
    ULONG o = 0;
    int q[4], qn = 0;
    for (ULONG i = 0; i < slen; i++) {
        char c = src[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c == '=') { q[qn++] = -2; }
        else { int v = cs_b64_val(c); if (v >= 0) q[qn++] = v; }
        if (qn == 4) {
            out[o++] = (UBYTE)((q[0] << 2) | (q[1] >> 4));
            if (q[2] >= 0) out[o++] = (UBYTE)(((q[1] & 15) << 4) | (q[2] >> 2));
            if (q[3] >= 0) out[o++] = (UBYTE)(((q[2] & 3) << 6) | q[3]);
            qn = 0;
        }
    }
    out[o] = '\0';
    *destp = (STRPTR)out;
    return 0;
}

ULONG c_cs_strlen(CONST_STRPTR str, const struct TagItem *tags) {
    (void)tags;
    return str ? am_strlen(str) : 0;
}

ULONG c_cs_is_valid_utf8(CONST_STRPTR str) {
    if (!str) return FALSE;
    return c_cs_is_legal_utf8((const UBYTE *)str, am_strlen(str));
}

void c_cs_free_vec_pooled(APTR pool, APTR mem, const struct TagItem *tags) {
    (void)pool; (void)tags; cs_free_track(mem);
}

STRPTR c_cs_convert_str(const struct TagItem *tags) {
    const UBYTE *src = (const UBYTE *)(uintptr_t)am_tag_get(tags, CSA_Source, 0);
    ULONG slen = am_tag_get(tags, CSA_SourceLen, src ? am_strlen((const char *)src) : 0);
    struct cs_codeset *sc = (struct cs_codeset *)(uintptr_t)am_tag_get(tags, CSA_SourceCodeset, (ULONG)(uintptr_t)g_default_cs);
    struct cs_codeset *dc = (struct cs_codeset *)(uintptr_t)am_tag_get(tags, CSA_DestCodeset, (ULONG)(uintptr_t)g_default_cs);
    if (!src) return NULL;
    if (sc && sc->MIBenum == CS_MIB_UTF8 && (!dc || dc->MIBenum != CS_MIB_UTF8)) return c_cs_utf8_to_str(tags);
    if (dc && dc->MIBenum == CS_MIB_UTF8 && (!sc || sc->MIBenum != CS_MIB_UTF8)) return (STRPTR)c_cs_utf8_create(tags);
    UBYTE *dst = (UBYTE *)(uintptr_t)am_tag_get(tags, CSA_Dest, 0);
    ULONG dlen = am_tag_get(tags, CSA_DestLen, 0);
    ULONG *dlenp = (ULONG *)(uintptr_t)am_tag_get(tags, CSA_DestLenPtr, 0);
    if (!dst && am_tag_get(tags, CSA_AllocIfNeeded, TRUE)) { dlen = slen + 1; dst = (UBYTE *)cs_alloc_track(dlen); }
    if (!dst || !dlen) return NULL;
    ULONG n = slen < dlen - 1 ? slen : dlen - 1;
    for (ULONG i = 0; i < n; i++) dst[i] = cs_map_from_ucs4(dc, cs_map_to_ucs4(sc, src[i]));
    dst[n] = '\0';
    if (dlenp) *dlenp = n;
    return (STRPTR)dst;
}

struct cs_list *c_cs_list_create(const struct TagItem *tags) {
    (void)tags;
    struct cs_list *l = (struct cs_list *)cs_alloc_track(sizeof(*l));
    if (l) am_NewList(&l->list);
    return l;
}
void c_cs_list_delete(const struct TagItem *tags) {
    struct cs_list *l = (struct cs_list *)(uintptr_t)am_tag_get(tags, CSA_CodesetList, 0);
    cs_free_track(l);
}
ULONG c_cs_list_add(struct cs_list *l, const struct TagItem *tags) {
    if (!l) return FALSE;
    struct cs_codeset *cs = (struct cs_codeset *)(uintptr_t)am_tag_get(tags, CSA_SourceCodeset, 0);
    if (!cs) cs = (struct cs_codeset *)(uintptr_t)am_tag_get(tags, CSA_DestCodeset, 0);
    if (!cs) {
        ULONG mib = am_tag_get(tags, CSA_SourceMIBenum, 0);
        if (mib) {
            for (int i = 0; i < 6; i++) {
                if (g_cs[i].MIBenum == mib) { cs = &g_cs[i]; break; }
            }
        }
    }
    if (!cs) return FALSE;
    for (ULONG i = 0; i < l->count; i++) {
        if (l->items[i] == cs) return TRUE;
    }
    if (l->count >= CS_LIST_MAX) return FALSE;
    l->items[l->count++] = cs;
    return TRUE;
}
ULONG c_cs_list_remove(const struct TagItem *tags) {
    struct cs_list *l = (struct cs_list *)(uintptr_t)am_tag_get(tags, CSA_CodesetList, 0);
    if (!l) return FALSE;
    struct cs_codeset *cs = (struct cs_codeset *)(uintptr_t)am_tag_get(tags, CSA_SourceCodeset, 0);
    if (!cs) cs = (struct cs_codeset *)(uintptr_t)am_tag_get(tags, CSA_DestCodeset, 0);
    if (!cs) {
        l->count = 0;
        return TRUE;
    }
    for (ULONG i = 0; i < l->count; i++) {
        if (l->items[i] == cs) {
            for (ULONG j = i; j + 1 < l->count; j++) l->items[j] = l->items[j + 1];
            l->count--;
            l->items[l->count] = NULL;
            return TRUE;
        }
    }
    return FALSE;
}

AMINET_LIB_BASE_STUBS(cs, cs_init)
LVO_FN0(lvo_cs_priv1,    c_cs_private1)
LVO_FN5(lvo_cs_u32_u16,  c_cs_utf32_to_utf16, "%a0", "%a1", "%a2", "%a3", "%d0")
LVO_FN5(lvo_cs_u16_u32,  c_cs_utf16_to_utf32, "%a0", "%a1", "%a2", "%a3", "%d0")
LVO_FN5(lvo_cs_u16_u8,   c_cs_utf16_to_utf8,  "%a0", "%a1", "%a2", "%a3", "%d0")
LVO_FN2(lvo_cs_leg_u8,   c_cs_is_legal_utf8,  "%a0", "%d0")
LVO_FN2(lvo_cs_leg_seq,  c_cs_is_legal_utf8_seq, "%a0", "%a1")
LVO_FN5(lvo_cs_u8_u16,   c_cs_utf8_to_utf16,  "%a0", "%a1", "%a2", "%a3", "%d0")
LVO_FN5(lvo_cs_u32_u8,   c_cs_utf32_to_utf8,  "%a0", "%a1", "%a2", "%a3", "%d0")
LVO_FN5(lvo_cs_u8_u32,   c_cs_utf8_to_utf32,  "%a0", "%a1", "%a2", "%a3", "%d0")
LVO_FN2(lvo_cs_setdef,   c_cs_set_default,    "%a0", "%a1")
LVO_FN2(lvo_cs_free,     c_cs_free,           "%a0", "%a1")
LVO_FN1(lvo_cs_supp,     c_cs_supported,      "%a0")
LVO_FN2(lvo_cs_find,     c_cs_find,           "%a0", "%a1")
LVO_FN1(lvo_cs_findbest, c_cs_find_best,      "%a0")
LVO_FN1(lvo_cs_u8len,    c_cs_utf8_len,       "%a0")
LVO_FN1(lvo_cs_u8tostr,  c_cs_utf8_to_str,    "%a0")
LVO_FN1(lvo_cs_u8creat,  c_cs_utf8_create,    "%a0")
LVO_FN1(lvo_cs_encb64,   c_cs_encode_b64,     "%a0")
LVO_FN1(lvo_cs_decb64,   c_cs_decode_b64,     "%a0")
LVO_FN2(lvo_cs_strlen,   c_cs_strlen,         "%a0", "%a1")
LVO_FN1(lvo_cs_validu8,  c_cs_is_valid_utf8,  "%a0")
LVO_FN3(lvo_cs_freevp,   c_cs_free_vec_pooled,"%a0", "%a1", "%a2")
LVO_FN1(lvo_cs_convstr,  c_cs_convert_str,    "%a0")
LVO_FN1(lvo_cs_lcreate,  c_cs_list_create,    "%a0")
LVO_FN1(lvo_cs_ldelete,  c_cs_list_delete,    "%a0")
LVO_FN2(lvo_cs_ladd,     c_cs_list_add,       "%a0", "%a1")
LVO_FN1(lvo_cs_lrem,     c_cs_list_remove,    "%a0")

static const APTR g_cs_functable[] = {
    (APTR)_cs_open_entry,
    (APTR)_cs_close_entry,
    (APTR)_cs_expunge_entry,
    (APTR)_cs_extfunc_entry,
    (APTR)lvo_cs_priv1,    /* -30 private1 */
    (APTR)lvo_cs_u32_u16,  /* -36 */
    (APTR)lvo_cs_u16_u32,  /* -42 */
    (APTR)lvo_cs_u16_u8,   /* -48 */
    (APTR)lvo_cs_leg_u8,   /* -54 */
    (APTR)lvo_cs_leg_seq,  /* -60 */
    (APTR)lvo_cs_u8_u16,   /* -66 */
    (APTR)lvo_cs_u32_u8,   /* -72 */
    (APTR)lvo_cs_u8_u32,   /* -78 */
    (APTR)lvo_cs_setdef,   /* -84 */
    (APTR)lvo_cs_free,     /* -90 */
    (APTR)lvo_cs_supp,     /* -96 */
    (APTR)lvo_cs_find,     /* -102 */
    (APTR)lvo_cs_findbest, /* -108 */
    (APTR)lvo_cs_u8len,    /* -114 */
    (APTR)lvo_cs_u8tostr,  /* -120 */
    (APTR)lvo_cs_u8creat,  /* -126 */
    (APTR)lvo_cs_encb64,   /* -132 */
    (APTR)lvo_cs_decb64,   /* -138 */
    (APTR)lvo_cs_strlen,   /* -144 */
    (APTR)lvo_cs_validu8,  /* -150 */
    (APTR)lvo_cs_freevp,   /* -156 */
    (APTR)lvo_cs_convstr,  /* -162 */
    (APTR)lvo_cs_lcreate,  /* -168 */
    (APTR)lvo_cs_ldelete,  /* -174 */
    (APTR)lvo_cs_ladd,     /* -180 */
    (APTR)lvo_cs_lrem,     /* -186 */
    (APTR)-1
};

AMINET_LIB_ROMTAG(cs, "codesets.library", "codesets 6.22 (Clean-Room)", 6)
