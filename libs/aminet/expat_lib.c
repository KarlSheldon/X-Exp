/* Clean-room expat.library v4.1 (James Clark Expat streaming SAX XML parser).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * Note: user callbacks are invoked with standard C (cdecl) calling convention.
 * LVOs: -30..-102 (13 functions).
 */
#include "aminet_lib_common.h"

typedef void (*xml_start_cb)(void *ud, const char *name, const char **atts);
typedef void (*xml_end_cb)(void *ud, const char *name);
typedef void (*xml_cdata_cb)(void *ud, const char *s, LONG len);
typedef void (*xml_comment_cb)(void *ud, const char *data);

typedef struct {
    void *user_data;
    xml_start_cb start_cb;
    xml_end_cb end_cb;
    xml_cdata_cb cdata_cb;
    xml_comment_cb comment_cb;
    LONG error_code;
    ULONG line;
    ULONG col;
    char ns_sep;
} xml_parser_t;

struct Library *exp_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 4;
    lib->lib_Revision = 1;
    return lib;
}

xml_parser_t *c_XML_ParserCreate(CONST_STRPTR enc) {
    (void)enc;
    xml_parser_t *p = (xml_parser_t *)am_AllocMem(sizeof(*p), MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL;
    p->line = 1; p->col = 0;
    return p;
}
xml_parser_t *c_XML_ParserCreateNS(CONST_STRPTR enc, ULONG sep) {
    xml_parser_t *p = c_XML_ParserCreate(enc);
    if (p) p->ns_sep = (char)sep;
    return p;
}
void c_XML_ParserFree(xml_parser_t *p) { if (p) am_FreeMem(p, sizeof(*p)); }
void c_XML_SetUserData(xml_parser_t *p, void *ud) { if (p) p->user_data = ud; }
void c_XML_SetElementHandler(xml_parser_t *p, xml_start_cb s, xml_end_cb e) {
    if (p) { p->start_cb = s; p->end_cb = e; }
}
void c_XML_SetCharacterDataHandler(xml_parser_t *p, xml_cdata_cb cb) {
    if (p) p->cdata_cb = cb;
}
void c_XML_SetCommentHandler(xml_parser_t *p, xml_comment_cb cb) {
    if (p) p->comment_cb = cb;
}

static void xml_adv(xml_parser_t *p, char c) {
    if (c == '\n') { p->line++; p->col = 0; }
    else p->col++;
}

static LONG xml_unescape(const char *s, LONG len, char *out, LONG ocap) {
    LONG i = 0, o = 0;
    while (i < len && o + 1 < ocap) {
        if (s[i] == '&') {
            if (i + 5 <= len && am_memcmp(s + i, "&amp;", 5) == 0) { out[o++] = '&'; i += 5; }
            else if (i + 4 <= len && am_memcmp(s + i, "&lt;", 4) == 0) { out[o++] = '<'; i += 4; }
            else if (i + 4 <= len && am_memcmp(s + i, "&gt;", 4) == 0) { out[o++] = '>'; i += 4; }
            else if (i + 6 <= len && am_memcmp(s + i, "&quot;", 6) == 0) { out[o++] = '"'; i += 6; }
            else if (i + 6 <= len && am_memcmp(s + i, "&apos;", 6) == 0) { out[o++] = '\''; i += 6; }
            else out[o++] = s[i++];
        } else {
            out[o++] = s[i++];
        }
    }
    out[o] = '\0';
    return o;
}

static int xml_ws(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

LONG c_XML_Parse(xml_parser_t *p, const char *s, LONG len, LONG is_final) {
    (void)is_final;
    if (!p || !s || len < 0) return 0;
    p->error_code = 0;
    LONG i = 0;
    while (i < len) {
        if (s[i] != '<') {
            LONG start = i;
            while (i < len && s[i] != '<') { xml_adv(p, s[i]); i++; }
            if (p->cdata_cb && i > start) {
                char txt[256];
                LONG tlen = xml_unescape(s + start, i - start, txt, sizeof(txt));
                if (tlen > 0) p->cdata_cb(p->user_data, txt, tlen);
            }
            continue;
        }
        xml_adv(p, s[i++]); /* skip '<' */
        if (i >= len) { p->error_code = 3; return 0; }
        /* XML declaration <?...?> */
        if (s[i] == '?') {
            while (i + 1 < len && !(s[i] == '?' && s[i+1] == '>')) { xml_adv(p, s[i]); i++; }
            if (i + 1 < len) { xml_adv(p, s[i++]); xml_adv(p, s[i++]); }
            continue;
        }
        /* Comment <!--...--> */
        if (i + 3 <= len && s[i] == '!' && s[i+1] == '-' && s[i+2] == '-') {
            i += 3;
            LONG cstart = i;
            while (i + 2 < len && !(s[i] == '-' && s[i+1] == '-' && s[i+2] == '>')) { xml_adv(p, s[i]); i++; }
            if (p->comment_cb) {
                char cbuf[128];
                LONG cl = i - cstart; if (cl > 127) cl = 127;
                memcpy(cbuf, s + cstart, (unsigned long)cl); cbuf[cl] = '\0';
                p->comment_cb(p->user_data, cbuf);
            }
            if (i + 2 < len) i += 3;
            continue;
        }
        /* End tag </name> */
        if (s[i] == '/') {
            xml_adv(p, s[i++]);
            char name[64]; int nl = 0;
            while (i < len && s[i] != '>' && !xml_ws(s[i]) && nl < 63) { name[nl++] = s[i]; xml_adv(p, s[i++]); }
            name[nl] = '\0';
            while (i < len && s[i] != '>') xml_adv(p, s[i++]);
            if (i < len) xml_adv(p, s[i++]);
            if (p->end_cb) p->end_cb(p->user_data, name);
            continue;
        }
        /* Start tag <name attr="val" ... [/]> */
        char tag[64]; int tl = 0;
        while (i < len && !xml_ws(s[i]) && s[i] != '>' && s[i] != '/' && tl < 63) { tag[tl++] = s[i]; xml_adv(p, s[i++]); }
        tag[tl] = '\0';
        char abuf[8][2][64];
        const char *atts[17];
        int nattr = 0;
        int self_close = 0;
        while (i < len) {
            while (i < len && xml_ws(s[i])) xml_adv(p, s[i++]);
            if (i >= len) break;
            if (s[i] == '/') { self_close = 1; xml_adv(p, s[i++]); continue; }
            if (s[i] == '>') { xml_adv(p, s[i++]); break; }
            char k[64]; int kl = 0;
            while (i < len && s[i] != '=' && !xml_ws(s[i]) && s[i] != '>' && kl < 63) { k[kl++] = s[i]; xml_adv(p, s[i++]); }
            k[kl] = '\0';
            while (i < len && xml_ws(s[i])) xml_adv(p, s[i++]);
            if (i < len && s[i] == '=') xml_adv(p, s[i++]);
            while (i < len && xml_ws(s[i])) xml_adv(p, s[i++]);
            char q = (i < len && (s[i] == '"' || s[i] == '\'')) ? s[i] : 0;
            if (q) xml_adv(p, s[i++]);
            char v[64]; int vl = 0;
            while (i < len && ((q && s[i] != q) || (!q && !xml_ws(s[i]) && s[i] != '>')) && vl < 63) {
                v[vl++] = s[i]; xml_adv(p, s[i++]);
            }
            v[vl] = '\0';
            if (q && i < len) xml_adv(p, s[i++]);
            if (nattr < 8) {
                am_strcpy(abuf[nattr][0], k);
                xml_unescape(v, vl, abuf[nattr][1], 64);
                atts[nattr * 2 + 0] = abuf[nattr][0];
                atts[nattr * 2 + 1] = abuf[nattr][1];
                nattr++;
            }
        }
        atts[nattr * 2] = NULL;
        if (p->start_cb) p->start_cb(p->user_data, tag, atts);
        if (self_close && p->end_cb) p->end_cb(p->user_data, tag);
    }
    return 1;
}

LONG c_XML_GetErrorCode(xml_parser_t *p) { return p ? p->error_code : 0; }
CONST_STRPTR c_XML_ErrorString(LONG code) {
    if (code == 0) return "no error";
    return "syntax error";
}
ULONG c_XML_GetCurrentLineNumber(xml_parser_t *p) { return p ? p->line : 0; }
ULONG c_XML_GetCurrentColumnNumber(xml_parser_t *p) { return p ? p->col : 0; }
CONST_STRPTR c_XML_ExpatVersion(void) { return "expat_2.6.2"; }

AMINET_LIB_BASE_STUBS(exp, exp_init)
LVO_FN1(_exp_cr,    c_XML_ParserCreate,           "%a0")
LVO_FN2(_exp_crns,  c_XML_ParserCreateNS,         "%a0", "%d0")
LVO_FN1(_exp_free,  c_XML_ParserFree,             "%a0")
LVO_FN2(_exp_ud,    c_XML_SetUserData,            "%a0", "%a1")
LVO_FN3(_exp_elh,   c_XML_SetElementHandler,      "%a0", "%a1", "%a2")
LVO_FN2(_exp_cdh,   c_XML_SetCharacterDataHandler,"%a0", "%a1")
LVO_FN2(_exp_cmh,   c_XML_SetCommentHandler,      "%a0", "%a1")
LVO_FN4(_exp_parse, c_XML_Parse,                  "%a0", "%a1", "%d0", "%d1")
LVO_FN1(_exp_err,   c_XML_GetErrorCode,           "%a0")
LVO_FN1(_exp_estr,  c_XML_ErrorString,            "%d0")
LVO_FN1(_exp_line,  c_XML_GetCurrentLineNumber,   "%a0")
LVO_FN1(_exp_col,   c_XML_GetCurrentColumnNumber, "%a0")
LVO_FN0(_exp_ver,   c_XML_ExpatVersion)

static const ULONG g_exp_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_exp_open_entry, (ULONG)_exp_close_entry, (ULONG)_exp_expunge_entry, (ULONG)_exp_extfunc_entry,
    (ULONG)_exp_cr,    /* -30 */  (ULONG)_exp_crns,  /* -36 */
    (ULONG)_exp_free,  /* -42 */  (ULONG)_exp_ud,    /* -48 */
    (ULONG)_exp_elh,   /* -54 */  (ULONG)_exp_cdh,   /* -60 */
    (ULONG)_exp_cmh,   /* -66 */  (ULONG)_exp_parse, /* -72 */
    (ULONG)_exp_err,   /* -78 */  (ULONG)_exp_estr,  /* -84 */
    (ULONG)_exp_line,  /* -90 */  (ULONG)_exp_col,   /* -96 */
    (ULONG)_exp_ver,   /* -102 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(exp, "expat.library", "expat 4.1 (Clean-Room)", 4)
