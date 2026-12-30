/* Clean-room amigaini.library v6.0 (on-disk Amiga Hunk shared library).
 * Exact public amigaini_lib.fd ABI (30 LVOs: -30..-204).
 * 0 B ROM cost — staged into SYS:Libs/amigaini.library.
 */
#include "aminet_lib_common.h"

#define INIV_Case_Sense  1
#define INIV_Case_Ignore 0
#define INIV_Type_Int    0
#define INIV_Type_Str    1
#define INIV_Type_Array  2
#define INIV_Type_Blank  3

#define INIE_Ok          0
#define INIE_File        1
#define INIE_Length      2
#define INIE_Open        3
#define INIE_Header      4
#define INIE_Item        5
#define INIE_Mem         6
#define INIE_Added       7
#define INIE_Command     8
#define INIE_UnKnown     9
#define INIE_GotHeader   10
#define INIE_ErrorTextNum 11

#define INI_MAX_LINES    256
#define INI_LINE_CAP     160

struct amigaini {
    char  *filename;
    LONG   error;
    char **list;
    LONG   length;
    LONG   groupstart;
    LONG   groupend;
    STRPTR paramstr;
    STRPTR arraystr;
    LONG   arraytype;
    LONG   casesense;
};

static struct Library *g_dos = NULL;
static char *g_err_texts[13] = {
    "OK", "File error", "Length error", "Cannot open file",
    "Group header not found", "Item not found", "Out of memory", "Added",
    "Invalid command", "Unknown error", "Group already exists", "Invalid error text", NULL
};

static char g_lines[INI_MAX_LINES][INI_LINE_CAP];
static char *g_line_ptrs[INI_MAX_LINES + 1];
static char g_param_buf[INI_LINE_CAP];
static char g_array_buf[INI_LINE_CAP];
static char g_fname_buf[160];
static char g_split_buf[INI_LINE_CAP];
static char g_grp_buf[80];
static char g_tmp_buf[INI_LINE_CAP];

struct Library *ini_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 6;
    lib->lib_Revision = 0;
    g_dos = am_OpenLibrary("dos.library", 36);
    return lib;
}

static int ini_cmp(const struct amigaini *ini, const char *a, const char *b) {
    return (ini && ini->casesense) ? am_strcmp(a, b) : am_stricmp(a, b);
}

static char *ini_strip_inplace(char *s) {
    if (!s) return s;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    unsigned long n = am_strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = '\0';
    return s;
}

static int ini_is_group_line(const char *s) {
    if (!s) return 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s != '[') return 0;
    unsigned long n = am_strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) n--;
    return (n >= 2 && s[n - 1] == ']') ? 1 : 0;
}

static void ini_sync_ptrs(struct amigaini *ini) {
    if (!ini) return;
    for (LONG i = 0; i < ini->length && i < INI_MAX_LINES; i++) g_line_ptrs[i] = g_lines[i];
    g_line_ptrs[ini->length < INI_MAX_LINES ? ini->length : INI_MAX_LINES] = NULL;
    ini->list = g_line_ptrs;
}

LONG c_Ini_Init(struct amigaini *ini, CONST_STRPTR fname) {
    if (!ini) return INIE_UnKnown;
    memset(ini, 0, sizeof(*ini));
    if (fname) {
        am_strncpy(g_fname_buf, fname, sizeof(g_fname_buf));
        ini->filename = g_fname_buf;
    }
    ini->list = g_line_ptrs;
    ini->paramstr = g_param_buf;
    ini->arraystr = g_array_buf;
    ini->error = INIE_Ok;
    g_line_ptrs[0] = NULL;
    return INIE_Ok;
}

LONG c_Ini_Read(struct amigaini *ini) {
    if (!ini || !ini->filename) { if (ini) ini->error = INIE_File; return INIE_File; }
    if (!g_dos) g_dos = am_OpenLibrary("dos.library", 36);
    if (!g_dos) { ini->error = INIE_Open; return INIE_Open; }
    BPTR fh = am_dos_Open(g_dos, ini->filename, 1005 /* MODE_OLDFILE */);
    if (!fh) { ini->error = INIE_Open; return INIE_Open; }
    char chunk[1024];
    LONG got, cur = 0, lp = 0;
    ini->length = 0;
    while ((got = am_dos_Read(g_dos, fh, chunk, sizeof(chunk))) > 0) {
        for (LONG i = 0; i < got; i++) {
            char c = chunk[i];
            if (c == '\r') continue;
            if (c == '\n') {
                if (cur < INI_MAX_LINES) {
                    g_lines[cur][lp] = '\0';
                    cur++;
                }
                lp = 0;
            } else if (cur < INI_MAX_LINES && lp + 1 < INI_LINE_CAP) {
                g_lines[cur][lp++] = c;
            }
        }
    }
    if (lp > 0 && cur < INI_MAX_LINES) { g_lines[cur][lp] = '\0'; cur++; }
    am_dos_Close(g_dos, fh);
    ini->length = cur;
    ini_sync_ptrs(ini);
    ini->error = INIE_Ok;
    return INIE_Ok;
}

LONG c_Ini_Write(struct amigaini *ini) {
    if (!ini || !ini->filename) { if (ini) ini->error = INIE_File; return INIE_File; }
    if (!g_dos) g_dos = am_OpenLibrary("dos.library", 36);
    if (!g_dos) { ini->error = INIE_Open; return INIE_Open; }
    BPTR fh = am_dos_Open(g_dos, ini->filename, 1006 /* MODE_NEWFILE */);
    if (!fh) { ini->error = INIE_Open; return INIE_Open; }
    for (LONG i = 0; i < ini->length && i < INI_MAX_LINES; i++) {
        am_dos_Write(g_dos, fh, g_lines[i], (LONG)am_strlen(g_lines[i]));
        am_dos_Write(g_dos, fh, "\n", 1);
    }
    am_dos_Close(g_dos, fh);
    ini->error = INIE_Ok;
    return INIE_Ok;
}

LONG c_Ini_GroupLen(struct amigaini *ini) {
    if (!ini || ini->groupstart < 0 || ini->groupend < ini->groupstart) return 0;
    return ini->groupend - ini->groupstart + 1;
}

LONG c_Ini_GroupPos(struct amigaini *ini, LONG idx) {
    if (!ini || idx < 0 || idx >= ini->length) return INIE_Length;
    LONG s = idx;
    while (s > 0 && !ini_is_group_line(g_lines[s])) s--;
    if (!ini_is_group_line(g_lines[s])) { ini->error = INIE_Header; return INIE_Header; }
    LONG e = s;
    while (e + 1 < ini->length && !ini_is_group_line(g_lines[e + 1])) e++;
    ini->groupstart = s;
    ini->groupend = e;
    ini->error = INIE_Ok;
    return s;
}

static void ini_make_bracket(CONST_STRPTR name, char *out, unsigned long cap) {
    if (!name) { out[0] = '\0'; return; }
    if (name[0] == '[') am_strncpy(out, name, cap);
    else {
        unsigned long l = am_strlen(name);
        if (l + 3 > cap) l = cap - 3;
        out[0] = '[';
        memcpy(out + 1, name, l);
        out[l + 1] = ']';
        out[l + 2] = '\0';
    }
}

LONG c_Ini_FindGroup(struct amigaini *ini, CONST_STRPTR grp) {
    if (!ini || !grp) return -1;
    char hdr[80];
    ini_make_bracket(grp, hdr, sizeof(hdr));
    for (LONG i = 0; i < ini->length; i++) {
        if (ini_is_group_line(g_lines[i]) && ini_cmp(ini, g_lines[i], hdr) == 0) {
            c_Ini_GroupPos(ini, i);
            return i;
        }
    }
    ini->error = INIE_Header;
    return -1;
}

LONG c_Ini_NewGroup(struct amigaini *ini, CONST_STRPTR grp) {
    if (!ini || !grp) return -1;
    LONG existing = c_Ini_FindGroup(ini, grp);
    if (existing >= 0) { ini->error = INIE_GotHeader; return existing; }
    if (ini->length >= INI_MAX_LINES) { ini->error = INIE_Mem; return -1; }
    LONG idx = ini->length++;
    ini_make_bracket(grp, g_lines[idx], INI_LINE_CAP);
    ini_sync_ptrs(ini);
    ini->groupstart = idx;
    ini->groupend = idx;
    ini->error = INIE_Added;
    return idx;
}

LONG c_Ini_FindItem(struct amigaini *ini, CONST_STRPTR item, LONG start) {
    if (!ini || !item) return -1;
    if (start < 0) start = ini->groupstart + 1;
    LONG end = (ini->groupend >= start && ini->groupend < ini->length) ? ini->groupend : ini->length - 1;
    unsigned long klen = am_strlen(item);
    for (LONG i = start; i <= end; i++) {
        if (ini_is_group_line(g_lines[i])) break;
        const char *eq = g_lines[i];
        while (*eq && *eq != '=') eq++;
        if (*eq != '=') continue;
        unsigned long l = (unsigned long)(eq - g_lines[i]);
        while (l > 0 && (g_lines[i][l - 1] == ' ' || g_lines[i][l - 1] == '\t')) l--;
        if (l == klen) {
            char key[80];
            if (l >= sizeof(key)) l = sizeof(key) - 1;
            memcpy(key, g_lines[i], l); key[l] = '\0';
            if (ini_cmp(ini, key, item) == 0) {
                am_strncpy(g_param_buf, eq + 1, sizeof(g_param_buf));
                ini->paramstr = ini_strip_inplace(g_param_buf);
                ini->error = INIE_Ok;
                return i;
            }
        }
    }
    ini->error = INIE_Item;
    return -1;
}

LONG c_Ini_NewItem(struct amigaini *ini, CONST_STRPTR grp, CONST_STRPTR item, CONST_STRPTR val) {
    if (!ini || !item) return -1;
    if (grp && grp[0]) {
        if (c_Ini_FindGroup(ini, grp) < 0) c_Ini_NewGroup(ini, grp);
    }
    if (ini->length >= INI_MAX_LINES) { ini->error = INIE_Mem; return -1; }
    LONG ins = ini->groupend + 1;
    if (ins < 0 || ins > ini->length) ins = ini->length;
    for (LONG i = ini->length; i > ins; i--) am_strcpy(g_lines[i], g_lines[i - 1]);
    ini->length++;
    am_strncpy(g_lines[ins], item, INI_LINE_CAP);
    am_strcat(g_lines[ins], "=");
    if (val) am_strncpy(g_lines[ins] + am_strlen(g_lines[ins]), val, INI_LINE_CAP - am_strlen(g_lines[ins]));
    ini->groupend = ins;
    ini_sync_ptrs(ini);
    ini->error = INIE_Added;
    return ins;
}

LONG c_Ini_Get(struct amigaini *ini, CONST_STRPTR grp, CONST_STRPTR item, LONG type) {
    (void)type;
    if (!ini || !item) return 0;
    if (grp && grp[0] && c_Ini_FindGroup(ini, grp) < 0) return 0;
    LONG idx = c_Ini_FindItem(ini, item, ini->groupstart + 1);
    if (idx < 0) return 0;
    return (type == INIV_Type_Int) ? am_atoi(ini->paramstr) : (LONG)(uintptr_t)ini->paramstr;
}

LONG c_Ini_Set(struct amigaini *ini, CONST_STRPTR grp, CONST_STRPTR item, CONST_STRPTR val) {
    if (!ini || !item) return -1;
    if (grp && grp[0]) {
        if (c_Ini_FindGroup(ini, grp) < 0) c_Ini_NewGroup(ini, grp);
    }
    LONG idx = c_Ini_FindItem(ini, item, ini->groupstart + 1);
    if (idx < 0) return c_Ini_NewItem(ini, NULL, item, val);
    am_strncpy(g_lines[idx], item, INI_LINE_CAP);
    am_strcat(g_lines[idx], "=");
    if (val) am_strncpy(g_lines[idx] + am_strlen(g_lines[idx]), val, INI_LINE_CAP - am_strlen(g_lines[idx]));
    ini->error = INIE_Ok;
    return idx;
}

STRPTR c_Ini_GetStr(struct amigaini *ini, CONST_STRPTR grp, CONST_STRPTR item) {
    return (STRPTR)(uintptr_t)c_Ini_Get(ini, grp, item, INIV_Type_Str);
}
LONG c_Ini_SetStr(struct amigaini *ini, CONST_STRPTR grp, CONST_STRPTR item_eq_val) {
    if (!ini || !item_eq_val) return -1;
    am_strncpy(g_tmp_buf, item_eq_val, sizeof(g_tmp_buf));
    char *eq = g_tmp_buf;
    while (*eq && *eq != '=') eq++;
    if (*eq == '=') { *eq++ = '\0'; return c_Ini_Set(ini, grp, ini_strip_inplace(g_tmp_buf), eq); }
    return c_Ini_Set(ini, grp, g_tmp_buf, "");
}
LONG c_Ini_GetInt(struct amigaini *ini, CONST_STRPTR grp, CONST_STRPTR item) {
    return c_Ini_Get(ini, grp, item, INIV_Type_Int);
}
LONG c_Ini_SetInt(struct amigaini *ini, CONST_STRPTR grp, CONST_STRPTR item_and_val) {
    return c_Ini_SetStr(ini, grp, item_and_val);
}
STRPTR c_Ini_GetArray(struct amigaini *ini, CONST_STRPTR grp, CONST_STRPTR item) {
    return c_Ini_GetStr(ini, grp, item);
}
LONG c_Ini_SetArray(struct amigaini *ini, CONST_STRPTR grp, CONST_STRPTR item_and_val) {
    return c_Ini_SetStr(ini, grp, item_and_val);
}

STRPTR c_Ini_Strip(STRPTR s) { return ini_strip_inplace(s); }
void c_Ini_SetErrorTexts(char **texts, LONG count) {
    (void)count;
    if (!texts) return;
    for (int i = 0; i < 12 && texts[i]; i++) g_err_texts[i] = texts[i];
}
CONST_STRPTR c_Ini_GetErrorMsg(LONG err) {
    if (err < 0 || err >= INIE_ErrorTextNum) return "Unknown error";
    return g_err_texts[err];
}
STRPTR c_Ini_Bracket(CONST_STRPTR s) { ini_make_bracket(s, g_grp_buf, sizeof(g_grp_buf)); return g_grp_buf; }
LONG c_Ini_IsGroup(CONST_STRPTR s) { return ini_is_group_line(s); }

LONG c_Ini_RemGroup(struct amigaini *ini, CONST_STRPTR grp) {
    LONG s = c_Ini_FindGroup(ini, grp);
    if (s < 0) return INIE_Header;
    LONG e = ini->groupend;
    LONG cnt = e - s + 1;
    for (LONG i = s; i + cnt < ini->length; i++) am_strcpy(g_lines[i], g_lines[i + cnt]);
    ini->length -= cnt;
    ini_sync_ptrs(ini);
    return INIE_Ok;
}
LONG c_Ini_RemItem(struct amigaini *ini, CONST_STRPTR item) {
    if (!ini) return INIE_Item;
    LONG idx = c_Ini_FindItem(ini, item, ini->groupstart + 1);
    if (idx < 0) return INIE_Item;
    for (LONG i = idx; i + 1 < ini->length; i++) am_strcpy(g_lines[i], g_lines[i + 1]);
    ini->length--;
    if (ini->groupend > ini->groupstart) ini->groupend--;
    ini_sync_ptrs(ini);
    return INIE_Ok;
}
LONG c_Ini_NextGroup(struct amigaini *ini) {
    if (!ini) return -1;
    for (LONG i = ini->groupend + 1; i < ini->length; i++) {
        if (ini_is_group_line(g_lines[i])) { c_Ini_GroupPos(ini, i); return i; }
    }
    return -1;
}
LONG c_Ini_PrevGroup(struct amigaini *ini) {
    if (!ini || ini->groupstart <= 0) return -1;
    for (LONG i = ini->groupstart - 1; i >= 0; i--) {
        if (ini_is_group_line(g_lines[i])) { c_Ini_GroupPos(ini, i); return i; }
    }
    return -1;
}
STRPTR c_Ini_GroupName(struct amigaini *ini) {
    if (!ini || ini->groupstart < 0 || ini->groupstart >= ini->length) return NULL;
    am_strncpy(g_grp_buf, g_lines[ini->groupstart], sizeof(g_grp_buf));
    char *s = g_grp_buf;
    if (*s == '[') s++;
    unsigned long n = am_strlen(s);
    if (n && s[n - 1] == ']') s[n - 1] = '\0';
    return s;
}
LONG c_Ini_Str2Array(struct amigaini *ini, CONST_STRPTR str, LONG type) {
    (void)type;
    if (!ini || !str) return 0;
    am_strncpy(g_array_buf, str, sizeof(g_array_buf));
    ini->arraystr = g_array_buf;
    return 1;
}
STRPTR c_Ini_Array2Str(struct amigaini *ini, CONST_STRPTR arr, LONG len, LONG type, LONG sep) {
    (void)len; (void)type; (void)sep;
    if (!ini || !arr) return "";
    am_strncpy(g_array_buf, arr, sizeof(g_array_buf));
    return g_array_buf;
}
STRPTR c_Ini_SplitItem(struct amigaini *ini, CONST_STRPTR line) {
    if (!ini || !line) return NULL;
    am_strncpy(g_split_buf, line, sizeof(g_split_buf));
    char *eq = g_split_buf;
    while (*eq && *eq != '=') eq++;
    if (*eq == '=') {
        *eq++ = '\0';
        am_strncpy(g_param_buf, eq, sizeof(g_param_buf));
        ini->paramstr = ini_strip_inplace(g_param_buf);
    }
    return ini_strip_inplace(g_split_buf);
}

AMINET_LIB_BASE_STUBS(ini, ini_init)
LVO_FN2(lvo_ini_init,    c_Ini_Init,          "%a0", "%d0")
LVO_FN1(lvo_ini_read,    c_Ini_Read,          "%d0")
LVO_FN1(lvo_ini_write,   c_Ini_Write,         "%d0")
LVO_FN2(lvo_ini_grppos,  c_Ini_GroupPos,      "%a0", "%d0")
LVO_FN2(lvo_ini_findgrp, c_Ini_FindGroup,     "%a0", "%d0")
LVO_FN2(lvo_ini_newgrp,  c_Ini_NewGroup,      "%a0", "%d0")
LVO_FN4(lvo_ini_newitem, c_Ini_NewItem,       "%a1", "%a0", "%d1", "%d0")
LVO_FN4(lvo_ini_get,     c_Ini_Get,           "%a1", "%a0", "%d1", "%d0")
LVO_FN4(lvo_ini_set,     c_Ini_Set,           "%a1", "%a0", "%d1", "%d0")
LVO_FN3(lvo_ini_getstr,  c_Ini_GetStr,        "%a0", "%d1", "%d0")
LVO_FN3(lvo_ini_setstr,  c_Ini_SetStr,        "%a0", "%d1", "%d0")
LVO_FN3(lvo_ini_getint,  c_Ini_GetInt,        "%a0", "%d1", "%d0")
LVO_FN3(lvo_ini_setint,  c_Ini_SetInt,        "%a0", "%d1", "%d0")
LVO_FN3(lvo_ini_getarr,  c_Ini_GetArray,      "%a0", "%d1", "%d0")
LVO_FN3(lvo_ini_setarr,  c_Ini_SetArray,      "%a0", "%d1", "%d0")
LVO_FN1(lvo_ini_strip,   c_Ini_Strip,         "%d0")
LVO_FN2(lvo_ini_seterr,  c_Ini_SetErrorTexts, "%a0", "%d0")
LVO_FN1(lvo_ini_geterr,  c_Ini_GetErrorMsg,   "%d0")
LVO_FN1(lvo_ini_bracket, c_Ini_Bracket,       "%d0")
LVO_FN1(lvo_ini_isgrp,   c_Ini_IsGroup,       "%d0")
LVO_FN1(lvo_ini_grplen,  c_Ini_GroupLen,      "%d0")
LVO_FN3(lvo_ini_finditm, c_Ini_FindItem,      "%a0", "%d1", "%d0")
LVO_FN2(lvo_ini_remgrp,  c_Ini_RemGroup,      "%a0", "%d0")
LVO_FN2(lvo_ini_remitm,  c_Ini_RemItem,       "%a0", "%d0")
LVO_FN1(lvo_ini_nextgrp, c_Ini_NextGroup,     "%d0")
LVO_FN1(lvo_ini_prevgrp, c_Ini_PrevGroup,     "%d0")
LVO_FN1(lvo_ini_grpname, c_Ini_GroupName,     "%d0")
LVO_FN3(lvo_ini_str2arr, c_Ini_Str2Array,     "%a0", "%d1", "%d0")
LVO_FN5(lvo_ini_arr2str, c_Ini_Array2Str,     "%a1", "%a0", "%d2", "%d1", "%d0")
LVO_FN2(lvo_ini_split,   c_Ini_SplitItem,     "%a0", "%d0")

static const APTR g_ini_functable[] = {
    (APTR)_ini_open_entry,
    (APTR)_ini_close_entry,
    (APTR)_ini_expunge_entry,
    (APTR)_ini_extfunc_entry,
    (APTR)lvo_ini_init,    /* -30 */
    (APTR)lvo_ini_read,    /* -36 */
    (APTR)lvo_ini_write,   /* -42 */
    (APTR)lvo_ini_grppos,  /* -48 */
    (APTR)lvo_ini_findgrp, /* -54 */
    (APTR)lvo_ini_newgrp,  /* -60 */
    (APTR)lvo_ini_newitem, /* -66 */
    (APTR)lvo_ini_get,     /* -72 */
    (APTR)lvo_ini_set,     /* -78 */
    (APTR)lvo_ini_getstr,  /* -84 */
    (APTR)lvo_ini_setstr,  /* -90 */
    (APTR)lvo_ini_getint,  /* -96 */
    (APTR)lvo_ini_setint,  /* -102 */
    (APTR)lvo_ini_getarr,  /* -108 */
    (APTR)lvo_ini_setarr,  /* -114 */
    (APTR)lvo_ini_strip,   /* -120 */
    (APTR)lvo_ini_seterr,  /* -126 */
    (APTR)lvo_ini_geterr,  /* -132 */
    (APTR)lvo_ini_bracket, /* -138 */
    (APTR)lvo_ini_isgrp,   /* -144 */
    (APTR)lvo_ini_grplen,  /* -150 */
    (APTR)lvo_ini_finditm, /* -156 */
    (APTR)lvo_ini_remgrp,  /* -162 */
    (APTR)lvo_ini_remitm,  /* -168 */
    (APTR)lvo_ini_nextgrp, /* -174 */
    (APTR)lvo_ini_prevgrp, /* -180 */
    (APTR)lvo_ini_grpname, /* -186 */
    (APTR)lvo_ini_str2arr, /* -192 */
    (APTR)lvo_ini_arr2str, /* -198 */
    (APTR)lvo_ini_split,   /* -204 */
    (APTR)-1
};

AMINET_LIB_ROMTAG(ini, "amigaini.library", "amigaini 6.0 (Clean-Room)", 6)
