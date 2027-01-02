#include "wb_port.h"
#include "utility/date.h"
#include "libraries/keymap.h"
#include "libraries/locale.h"
#include "intuition/intuition.h"

/* Clean-room keymap.library v40.4, locale.library v40.4, & colorwheel.library v40.1 */

static const struct KeyMap g_keymap_usa = {
    "usa1",
    {
        /* 0x00..0x0F */ '`','1','2','3','4','5','6','7','8','9','0','-','=','\\',0,'0',
        /* 0x10..0x1F */ 'q','w','e','r','t','y','u','i','o','p','[',']',0,'1','2','3',
        /* 0x20..0x2F */ 'a','s','d','f','g','h','j','k','l',';','\'',0,0,'4','5','6',
        /* 0x30..0x3F */ '<','z','x','c','v','b','n','m',',','.','/',0,'.','7','8','9',
        /* 0x40..0x4F */ ' ','\b','\t','\n','\n',0x1B,0x7F,0,0,0,'-',0,0,0,0,0,
    },
    {
        /* 0x00..0x0F */ '~','!','@','#','$','%','^','&','*','(',')','_','+','|',0,'0',
        /* 0x10..0x1F */ 'Q','W','E','R','T','Y','U','I','O','P','{','}',0,'1','2','3',
        /* 0x20..0x2F */ 'A','S','D','F','G','H','J','K','L',':','"',0,0,'4','5','6',
        /* 0x30..0x3F */ '>','Z','X','C','V','B','N','M','<','>','?',0,'.','7','8','9',
        /* 0x40..0x4F */ ' ','\b','\t','\n','\n',0x1B,0x7F,0,0,0,'-',0,0,0,0,0,
    },
    {
        /* 0x00..0x0F */ '`','1','2','3','4','5','6','7','8','9','0','-','=','\\',0,'0',
        /* 0x10..0x1F */ 'q','w','e','r','t','y','u','i','o','p','[',']',0,'1','2','3',
        /* 0x20..0x2F */ 'a','s','d','f','g','h','j','k','l',';','\'',0,0,'4','5','6',
        /* 0x30..0x3F */ '<','z','x','c','v','b','n','m',',','.','/',0,'.','7','8','9',
        /* 0x40..0x4F */ ' ','\b','\t','\n','\n',0x1B,0x7F,0,0,0,'-',0,0,0,0,0,
    }
};

static struct KeyMap g_dyn_km;
static UBYTE g_dyn_dead[8][2];
static UBYTE g_dead_accent = 0; /* 1=acute 2=grave 3=circ 4=tilde 5=diaeresis */
static char g_dyn_km_name[24] = "usa1";
static const struct KeyMap *g_default_km = &g_keymap_usa;

const struct KeyMap *AskKeyMapDefault(void) { return g_default_km; }
void SetKeyMapDefault(const struct KeyMap *km) {
    if (km) {
        g_default_km = km;
        if (km->km_Name) wb_strncpy(g_dyn_km_name, km->km_Name, sizeof(g_dyn_km_name) - 1);
    }
}

const char *keymap_current_name(void) { return g_dyn_km_name; }
void keymap_reset_dead(void) { g_dead_accent = 0; }

BOOL keymap_load_amkm_mem(const UBYTE *buf, ULONG len, struct KeyMap *km, UBYTE dead_out[8][2]) {
    if (!buf || len < 276U || !km) return FALSE;
    if (wb_memcmp(buf, "AMKM", 4) != 0) return FALSE;
    wb_memset(km, 0, sizeof(*km));
    wb_memcpy((void *)km->km_Unshifted, buf + 20U, 80U);
    wb_memcpy((void *)km->km_Shifted,   buf + 100U, 80U);
    wb_memcpy((void *)km->km_Alt,       buf + 180U, 80U);
    if (dead_out) wb_memcpy(dead_out, buf + 260U, 16U);
    return TRUE;
}

static char km_compose_dead(UBYTE acc, char ch) {
    if (ch == ' ') {
        if (acc == 1) return '\'';
        if (acc == 2) return '`';
        if (acc == 3) return '^';
        if (acc == 4) return '~';
        if (acc == 5) return '"';
    }
    switch (acc) {
        case 1: /* acute */
            switch (ch) {
                case 'a': return (char)0xE1; case 'A': return (char)0xC1;
                case 'e': return (char)0xE9; case 'E': return (char)0xC9;
                case 'i': return (char)0xED; case 'I': return (char)0xCD;
                case 'o': return (char)0xF3; case 'O': return (char)0xD3;
                case 'u': return (char)0xFA; case 'U': return (char)0xDA;
                case 'y': return (char)0xFD; case 'Y': return (char)0xDD;
                default: return 0;
            }
        case 2: /* grave */
            switch (ch) {
                case 'a': return (char)0xE0; case 'A': return (char)0xC0;
                case 'e': return (char)0xE8; case 'E': return (char)0xC8;
                case 'i': return (char)0xEC; case 'I': return (char)0xCC;
                case 'o': return (char)0xF2; case 'O': return (char)0xD2;
                case 'u': return (char)0xF9; case 'U': return (char)0xD9;
                default: return 0;
            }
        case 3: /* circumflex */
            switch (ch) {
                case 'a': return (char)0xE2; case 'A': return (char)0xC2;
                case 'e': return (char)0xEA; case 'E': return (char)0xCA;
                case 'i': return (char)0xEE; case 'I': return (char)0xCE;
                case 'o': return (char)0xF4; case 'O': return (char)0xD4;
                case 'u': return (char)0xFB; case 'U': return (char)0xDB;
                default: return 0;
            }
        case 4: /* tilde */
            switch (ch) {
                case 'a': return (char)0xE3; case 'A': return (char)0xC3;
                case 'n': return (char)0xF1; case 'N': return (char)0xD1;
                case 'o': return (char)0xF5; case 'O': return (char)0xD5;
                default: return 0;
            }
        case 5: /* diaeresis / umlaut */
            switch (ch) {
                case 'a': return (char)0xE4; case 'A': return (char)0xC4;
                case 'e': return (char)0xEB; case 'E': return (char)0xCB;
                case 'i': return (char)0xEF; case 'I': return (char)0xCF;
                case 'o': return (char)0xF6; case 'O': return (char)0xD6;
                case 'u': return (char)0xFC; case 'U': return (char)0xDC;
                case 'y': return (char)0xFF;
                default: return 0;
            }
        default: return 0;
    }
}

const struct KeyMap *keymap_load_by_name(const char *name) {
    if (!name || !name[0]) return g_default_km;
    /* Strip KEYMAPS: or DEVS:Keymaps/ prefix */
    const char *base = name;
    for (const char *p = name; *p; p++) if (*p == ':' || *p == '/') base = p + 1;

    g_dead_accent = 0;
    wb_memset(g_dyn_dead, 0, sizeof(g_dyn_dead));

    /* Try loading binary AMKM from KEYMAPS:, SYS:Devs/Keymaps/, SYS:Storage/Keymaps/ */
    const char *dirs[3] = { "KEYMAPS:", "SYS:Devs/Keymaps/", "SYS:Storage/Keymaps/" };
    BOOL loaded = FALSE;
    for (int i = 0; i < 3; i++) {
        char kp[96];
        wb_snprintf(kp, sizeof(kp), "%s%s", dirs[i], base);
        UBYTE *buf = NULL; ULONG len = 0;
        if (wb_file_read_all(kp, &buf, &len) == 0 && buf) {
            if (keymap_load_amkm_mem(buf, len, &g_dyn_km, g_dyn_dead)) {
                char nm[16];
                wb_memcpy(nm, buf + 4, 15);
                nm[15] = '\0';
                wb_strncpy(g_dyn_km_name, nm[0] ? nm : base, sizeof(g_dyn_km_name) - 1);
                g_dyn_km_name[sizeof(g_dyn_km_name) - 1] = '\0';
                g_dyn_km.km_Name = g_dyn_km_name;
                loaded = TRUE;
            }
            wb_free(buf);
            if (loaded) break;
        }
    }

    if (!loaded) {
        wb_memcpy(&g_dyn_km, &g_keymap_usa, sizeof(g_dyn_km));
        wb_strncpy(g_dyn_km_name, base, sizeof(g_dyn_km_name) - 1);
        g_dyn_km_name[sizeof(g_dyn_km_name) - 1] = '\0';
        g_dyn_km.km_Name = g_dyn_km_name;
        /* Common AltGr symbols for built-in fallback */
        ((char *)g_dyn_km.km_Alt)[0x02] = '@';
        ((char *)g_dyn_km.km_Alt)[0x03] = (char)0xA3;
        ((char *)g_dyn_km.km_Alt)[0x12] = (char)0xA4;
        ((char *)g_dyn_km.km_Alt)[0x36] = (char)0xF1;
        g_dyn_dead[0][0] = 0x00; g_dyn_dead[0][1] = 2; /* ` grave */

        /* Apply authentic clean-room national layout overrides */
        if (wb_stricmp(base, "gb") == 0) {
            ((char *)g_dyn_km.km_Shifted)[0x03] = (char)0xA3; /* £ */
            ((char *)g_dyn_km.km_Shifted)[0x2A] = '@';
            ((char *)g_dyn_km.km_Shifted)[0x02] = '"';
        } else if (wb_stricmp(base, "d") == 0 || wb_stricmp(base, "ch1") == 0 || wb_stricmp(base, "ch2") == 0) {
            ((char *)g_dyn_km.km_Unshifted)[0x15] = 'z'; ((char *)g_dyn_km.km_Shifted)[0x15] = 'Z';
            ((char *)g_dyn_km.km_Unshifted)[0x31] = 'y'; ((char *)g_dyn_km.km_Shifted)[0x31] = 'Y';
            ((char *)g_dyn_km.km_Unshifted)[0x0C] = (char)0xDF; /* ß */
            ((char *)g_dyn_km.km_Alt)[0x10] = '@';
            ((char *)g_dyn_km.km_Alt)[0x07] = '{';
            ((char *)g_dyn_km.km_Alt)[0x08] = '[';
            ((char *)g_dyn_km.km_Alt)[0x09] = ']';
            ((char *)g_dyn_km.km_Alt)[0x0A] = '}';
            g_dyn_dead[0][0] = 0x00; g_dyn_dead[0][1] = 3; /* ^ circumflex */
            g_dyn_dead[1][0] = 0x0D; g_dyn_dead[1][1] = 1; /* ' acute */
        } else if (wb_stricmp(base, "f") == 0 || wb_stricmp(base, "be") == 0) {
            ((char *)g_dyn_km.km_Unshifted)[0x10] = 'a'; ((char *)g_dyn_km.km_Shifted)[0x10] = 'A';
            ((char *)g_dyn_km.km_Unshifted)[0x11] = 'z'; ((char *)g_dyn_km.km_Shifted)[0x11] = 'Z';
            ((char *)g_dyn_km.km_Unshifted)[0x20] = 'q'; ((char *)g_dyn_km.km_Shifted)[0x20] = 'Q';
            ((char *)g_dyn_km.km_Unshifted)[0x31] = 'w'; ((char *)g_dyn_km.km_Shifted)[0x31] = 'W';
            ((char *)g_dyn_km.km_Unshifted)[0x29] = 'm'; ((char *)g_dyn_km.km_Shifted)[0x29] = 'M';
            ((char *)g_dyn_km.km_Unshifted)[0x02] = (char)0xE9;
            g_dyn_dead[0][0] = 0x1A; g_dyn_dead[0][1] = 3; /* ^ */
            g_dyn_dead[1][0] = 0x1B; g_dyn_dead[1][1] = 5; /* ¨ */
            g_dyn_dead[2][0] = 0x0D; g_dyn_dead[2][1] = 2; /* ` */
        } else if (wb_stricmp(base, "s") == 0 || wb_stricmp(base, "dk") == 0 || wb_stricmp(base, "n") == 0) {
            ((char *)g_dyn_km.km_Unshifted)[0x1A] = (char)0xE5; /* å */
            ((char *)g_dyn_km.km_Shifted)[0x1A]   = (char)0xC5;
        } else if (wb_stricmp(base, "i") == 0 || wb_stricmp(base, "e") == 0) {
            ((char *)g_dyn_km.km_Shifted)[0x02] = '"';
            if (wb_stricmp(base, "e") == 0) ((char *)g_dyn_km.km_Unshifted)[0x29] = (char)0xF1;
        } else if (wb_stricmp(base, "usa2") == 0) {
            ((char *)g_dyn_km.km_Unshifted)[0x10] = '\'';
            ((char *)g_dyn_km.km_Unshifted)[0x11] = ',';
            ((char *)g_dyn_km.km_Unshifted)[0x12] = '.';
        }
    }
    g_default_km = &g_dyn_km;
    return g_default_km;
}

WORD MapRawKey(UWORD rawkey, UWORD qual, char *buffer, LONG length, const struct KeyMap *km) {
    if (!buffer || length <= 0) return 0;
    if (!km) km = g_default_km;
    if (rawkey & 0x80U) return 0; /* key up */
    rawkey &= 0x7FU;
    BOOL shift = (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;
    BOOL ctrl  = (qual & IEQUALIFIER_CONTROL) != 0;
    BOOL alt   = (qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) != 0;
    BOOL caps  = (qual & IEQUALIFIER_CAPSLOCK) != 0;

    /* Arrow keys, F1-F10, Help & nav keys -> Amiga CSI sequences */
    const char *seq = NULL;
    char fseq[8];
    if (rawkey == 0x4C) seq = "\x9B""A";
    else if (rawkey == 0x4D) seq = "\x9B""B";
    else if (rawkey == 0x4E) seq = "\x9B""C";
    else if (rawkey == 0x4F) seq = "\x9B""D";
    else if (rawkey == 0x5F) seq = "\x9B""?~";   /* Help */
    else if (rawkey == 0x47) seq = "\x9B""40~";  /* Insert */
    else if (rawkey == 0x48) seq = "\x9B""6~";   /* PageUp */
    else if (rawkey == 0x49) seq = "\x9B""5~";   /* PageDown */
    else if (rawkey == 0x70) seq = "\x9B""H";    /* Home */
    else if (rawkey == 0x71) seq = "\x9B""F";    /* End */
    else if (rawkey >= 0x50U && rawkey <= 0x59U) {
        int fn = (int)(rawkey - 0x50U) + (shift ? 10 : 0);
        wb_snprintf(fseq, sizeof(fseq), "\x9B%d~", fn);
        seq = fseq;
    }
    if (seq) {
        g_dead_accent = 0;
        WORD n = 0;
        while (seq[n] && n < length) { buffer[n] = seq[n]; n++; }
        return n;
    }

    /* Dead-key trigger (only on active dynamic keymap, unmodified or shifted? plain/no-ctrl/no-alt) */
    if (!ctrl && !alt && !shift && km == &g_dyn_km && g_dead_accent == 0) {
        for (int i = 0; i < 8; i++) {
            if (g_dyn_dead[i][1] != 0 && g_dyn_dead[i][0] == (UBYTE)rawkey) {
                g_dead_accent = g_dyn_dead[i][1];
                return 0;
            }
        }
    }

    char ch = 0;
    if (alt && km->km_Alt[rawkey] != 0) {
        ch = km->km_Alt[rawkey];
    } else {
        ch = shift ? km->km_Shifted[rawkey] : km->km_Unshifted[rawkey];
    }
    if (caps && ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    if (ctrl && ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))) ch = (char)(ch & 0x1F);
    if (!ch) return 0;

    if (g_dead_accent != 0 && !ctrl && !alt) {
        UBYTE acc = g_dead_accent;
        g_dead_accent = 0;
        char comp = km_compose_dead(acc, ch);
        if (comp) {
            buffer[0] = comp;
            return 1;
        }
        /* Non-composable: emit accent char + base char if room */
        char ac = (acc == 1) ? '\'' : (acc == 2) ? '`' : (acc == 3) ? '^' : (acc == 4) ? '~' : '"';
        if (length >= 2) {
            buffer[0] = ac;
            buffer[1] = ch;
            return 2;
        }
    }
    buffer[0] = ch;
    return 1;
}

LONG MapANSI(const char *str, LONG count, char *buffer, LONG length, const struct KeyMap *km) {
    if (!str || !buffer || length < 2) return 0;
    if (!km) km = g_default_km;
    LONG written = 0;
    for (LONG i = 0; i < count && written + 2 <= length; i++) {
        char c = str[i];
        BOOL found = FALSE;
        for (int k = 0; k < 0x50; k++) {
            if (km->km_Unshifted[k] == c) { buffer[written++] = (char)k; buffer[written++] = 0; found = TRUE; break; }
            if (km->km_Shifted[k] == c)   { buffer[written++] = (char)k; buffer[written++] = IEQUALIFIER_LSHIFT; found = TRUE; break; }
        }
        if (!found) break;
    }
    return written / 2;
}

/* locale.library */
static char g_default_locale_name[32] = "english_USA";

void locale_set_default(const char *name) {
    if (name && name[0]) {
        wb_strncpy(g_default_locale_name, name, sizeof(g_default_locale_name) - 1);
        g_default_locale_name[sizeof(g_default_locale_name) - 1] = '\0';
    }
}

const char *locale_current_name(void) { return g_default_locale_name; }

static ULONG be32_loc(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | (ULONG)p[3];
}

static void loc_bind_ptrs(struct Locale *loc) {
    loc->loc_LocaleName = loc->_loc_buf_locale;
    loc->loc_LanguageName = loc->_loc_buf_lang;
    loc->loc_PrefLanguages[0] = loc->_loc_buf_lang;
    loc->loc_DateTimeFormat = loc->_loc_buf_dt;
    loc->loc_DateFormat = loc->_loc_buf_date;
    loc->loc_TimeFormat = loc->_loc_buf_time;
    loc->loc_ShortDateTimeFormat = loc->_loc_buf_dt;
    loc->loc_ShortDateFormat = loc->_loc_buf_date;
    loc->loc_ShortTimeFormat = loc->_loc_buf_time;
    loc->loc_DecimalPoint = loc->_loc_buf_dec;
    loc->loc_GroupSeparator = loc->_loc_buf_grp;
    loc->loc_FracGroupSeparator = loc->_loc_buf_grp;
    loc->loc_Grouping = loc->_loc_grouping;
    loc->loc_FracGrouping = loc->_loc_grouping;
    loc->loc_MonDecimalPoint = loc->_loc_buf_dec;
    loc->loc_MonGroupSeparator = loc->_loc_buf_grp;
    loc->loc_MonFracGroupSeparator = loc->_loc_buf_grp;
    loc->loc_MonGrouping = loc->_loc_grouping;
    loc->loc_MonFracGrouping = loc->_loc_grouping;
    loc->loc_MonCS = loc->_loc_buf_cs;
    loc->loc_MonSmallCS = loc->_loc_buf_cs;
    loc->loc_MonIntCS = loc->_loc_buf_cs;
    loc->loc_MonPositiveSign = (STRPTR)"";
    loc->loc_MonNegativeSign = (STRPTR)"-";
}

BOOL loc_parse_country_mem(const UBYTE *buf, ULONG len, struct Locale *loc) {
    if (!buf || len < 20U || !loc) return FALSE;
    if (wb_memcmp(buf, "FORM", 4) != 0 || wb_memcmp(buf + 8, "CTRY", 4) != 0) return FALSE;
    ULONG pos = 12U;
    while (pos + 8U <= len) {
        ULONG cid = be32_loc(buf + pos);
        ULONG csz = be32_loc(buf + pos + 4U);
        pos += 8U;
        if (pos + csz > len) break;
        if (cid == 0x43545259U && csz >= 64U) { /* 'CTRY' */
            const char *pay = (const char *)(buf + pos);
            wb_strncpy(loc->_loc_buf_lang, pay + 0, 15);
            loc->_loc_buf_lang[15] = '\0';
            wb_strncpy(loc->_loc_buf_dec, pay + 16, 3);
            loc->_loc_buf_dec[3] = '\0';
            wb_strncpy(loc->_loc_buf_grp, pay + 20, 3);
            loc->_loc_buf_grp[3] = '\0';
            wb_strncpy(loc->_loc_buf_date, pay + 24, 15);
            loc->_loc_buf_date[15] = '\0';
            wb_strncpy(loc->_loc_buf_time, pay + 40, 15);
            loc->_loc_buf_time[15] = '\0';
            loc->_loc_buf_cs[0] = '\0';
            wb_strncpy(loc->_loc_buf_cs, pay + 56, 7);
            loc->_loc_buf_cs[7] = '\0';
            loc_bind_ptrs(loc);
            return TRUE;
        }
        pos += csz + (csz & 1U);
    }
    return FALSE;
}

static void loc_lower_copy(char *dst, const char *src, size_t max_len) {
    size_t i = 0;
    while (src[i] && i + 1 < max_len) {
        char c = src[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        dst[i] = c;
        i++;
    }
    dst[i] = '\0';
}

struct Locale *OpenLocale(const char *name) {
    struct Locale *loc = (struct Locale *)wb_zalloc(sizeof(struct Locale));
    if (!loc) return NULL;
    const char *nm = (name && name[0]) ? name : g_default_locale_name;
    wb_strncpy(loc->_loc_buf_locale, nm, sizeof(loc->_loc_buf_locale) - 1);
    wb_strcpy(loc->_loc_buf_lang, "english");
    wb_strcpy(loc->_loc_buf_dec, ".");
    wb_strcpy(loc->_loc_buf_grp, ",");
    wb_strcpy(loc->_loc_buf_date, "%Y-%m-%d");
    wb_strcpy(loc->_loc_buf_time, "%H:%M:%S");
    wb_strcpy(loc->_loc_buf_dt, "%Y-%m-%d %H:%M:%S");
    wb_strcpy(loc->_loc_buf_cs, "$");
    loc->_loc_grouping[0] = 3;
    loc->_loc_grouping[1] = 0;
    loc->loc_MonFracDigits = 2;
    loc->loc_MonIntFracDigits = 2;
    loc_bind_ptrs(loc);

    /* Extract country suffix after '_' if present (e.g. deutsch_germany -> germany) */
    const char *ctry = nm;
    for (const char *p = nm; *p; p++) if (*p == '_') ctry = p + 1;
    char ctry_lo[32];
    loc_lower_copy(ctry_lo, ctry, sizeof(ctry_lo));

    /* Probe disk FORM CTRY files */
    const char *dirs[2] = { "LOCALE:Countries/", "SYS:Locale/Countries/" };
    BOOL loaded = FALSE;
    for (int i = 0; i < 2; i++) {
        char cp[96];
        wb_snprintf(cp, sizeof(cp), "%s%s.country", dirs[i], ctry_lo);
        UBYTE *buf = NULL; ULONG len = 0;
        if (wb_file_read_all(cp, &buf, &len) == 0 && buf) {
            if (loc_parse_country_mem(buf, len, loc)) loaded = TRUE;
            wb_free(buf);
            if (loaded) break;
        }
    }

    if (!loaded) {
        if (wb_strstr(nm, "UK") || wb_strstr(nm, "GB") || wb_strstr(ctry_lo, "uk")) {
            wb_strcpy(loc->_loc_buf_date, "%d/%m/%Y");
        } else if (wb_strstr(nm, "deutsch") || wb_strstr(nm, "german") || wb_strstr(ctry_lo, "germany")) {
            wb_strcpy(loc->_loc_buf_lang, "deutsch");
            wb_strcpy(loc->_loc_buf_dec, ",");
            wb_strcpy(loc->_loc_buf_grp, ".");
            wb_strcpy(loc->_loc_buf_date, "%d.%m.%Y");
        } else if (wb_strstr(nm, "francais") || wb_strstr(nm, "french") || wb_strstr(ctry_lo, "france")) {
            wb_strcpy(loc->_loc_buf_lang, "francais");
            wb_strcpy(loc->_loc_buf_dec, ",");
            wb_strcpy(loc->_loc_buf_grp, " ");
            wb_strcpy(loc->_loc_buf_date, "%d/%m/%Y");
        } else if (wb_strstr(nm, "espanol") || wb_strstr(nm, "spanish") || wb_strstr(ctry_lo, "spain")) {
            wb_strcpy(loc->_loc_buf_lang, "espanol");
            wb_strcpy(loc->_loc_buf_dec, ",");
            wb_strcpy(loc->_loc_buf_grp, ".");
            wb_strcpy(loc->_loc_buf_date, "%d/%m/%Y");
        } else if (wb_strstr(nm, "italiano") || wb_strstr(nm, "italian") || wb_strstr(ctry_lo, "italy")) {
            wb_strcpy(loc->_loc_buf_lang, "italiano");
            wb_strcpy(loc->_loc_buf_dec, ",");
            wb_strcpy(loc->_loc_buf_grp, ".");
            wb_strcpy(loc->_loc_buf_date, "%d/%m/%Y");
        }
    }
    /* Per AmigaOS NDK specification, OpenLocale()->loc_LanguageName ends with ".language" */
    if (!wb_strchr(loc->_loc_buf_lang, '.')) {
        size_t ll = wb_strlen(loc->_loc_buf_lang);
        if (ll + 9 < sizeof(loc->_loc_buf_lang)) {
            wb_strcpy(loc->_loc_buf_lang + ll, ".language");
        }
    }
    return loc;
}

void CloseLocale(struct Locale *loc) {
    if (loc) wb_free(loc);
}

BOOL Loc_IsAlpha(UBYTE c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c != 0xD7 && c != 0xF7); }
BOOL Loc_IsDigit(UBYTE c) { return (c >= '0' && c <= '9'); }
BOOL Loc_IsAlNum(UBYTE c) { return Loc_IsAlpha(c) || Loc_IsDigit(c); }
BOOL Loc_IsSpace(UBYTE c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }

/* colorwheel.library (integer 0..255 HSB <-> 0xFFRRGGBB) */
ULONG ConvertHSBToRGB(ULONG h, ULONG s, ULONG b) {
    h %= 360U;
    if (s > 255U) s = 255U;
    if (b > 255U) b = 255U;
    if (s == 0) return 0xFF000000U | (b << 16) | (b << 8) | b;
    ULONG region = h / 60U;
    ULONG rem = (h % 60U) * 255U / 60U;
    ULONG p = (b * (255U - s)) / 255U;
    ULONG q = (b * (255U - (s * rem) / 255U)) / 255U;
    ULONG t = (b * (255U - (s * (255U - rem)) / 255U)) / 255U;
    ULONG r = 0, g = 0, bl = 0;
    switch (region) {
        case 0: r = b; g = t; bl = p; break;
        case 1: r = q; g = b; bl = p; break;
        case 2: r = p; g = b; bl = t; break;
        case 3: r = p; g = q; bl = b; break;
        case 4: r = t; g = p; bl = b; break;
        default: r = b; g = p; bl = q; break;
    }
    return 0xFF000000U | (r << 16) | (g << 8) | bl;
}

void ConvertRGBToHSB(ULONG rgb, ULONG *out_h, ULONG *out_s, ULONG *out_b) {
    int r = (int)((rgb >> 16) & 0xFFU);
    int g = (int)((rgb >> 8) & 0xFFU);
    int b = (int)(rgb & 0xFFU);
    int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    int mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    int delta = mx - mn;
    int h = 0;
    if (delta > 0) {
        if (mx == r) h = 60 * (g - b) / delta;
        else if (mx == g) h = 120 + 60 * (b - r) / delta;
        else h = 240 + 60 * (r - g) / delta;
        if (h < 0) h += 360;
    }
    if (out_h) *out_h = (ULONG)h;
    if (out_s) *out_s = mx ? (ULONG)(delta * 255 / mx) : 0;
    if (out_b) *out_b = (ULONG)mx;
}

/* Additional locale.library v40 functions */
ULONG ConvToLower(const struct Locale *loc, ULONG ch) { (void)loc; return (ch >= 'A' && ch <= 'Z') ? (ch + 32U) : ch; }
ULONG ConvToUpper(const struct Locale *loc, ULONG ch) { (void)loc; return (ch >= 'a' && ch <= 'z') ? (ch - 32U) : ch; }
BOOL Loc_IsCntrl(const struct Locale *loc, ULONG c) { (void)loc; return (c < 0x20U || c == 0x7FU); }
BOOL Loc_IsGraph(const struct Locale *loc, ULONG c) { (void)loc; return (c > 0x20U && c < 0x7FU); }
BOOL Loc_IsLower(const struct Locale *loc, ULONG c) { (void)loc; return (c >= 'a' && c <= 'z'); }
BOOL Loc_IsPrint(const struct Locale *loc, ULONG c) { (void)loc; return (c >= 0x20U && c < 0x7FU); }
BOOL Loc_IsPunct(const struct Locale *loc, ULONG c) { (void)loc; return Loc_IsGraph(loc, c) && !Loc_IsAlNum((UBYTE)c); }
BOOL Loc_IsUpper(const struct Locale *loc, ULONG c) { (void)loc; return (c >= 'A' && c <= 'Z'); }
BOOL Loc_IsXDigit(const struct Locale *loc, ULONG c) { (void)loc; return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

LONG Loc_StrnCmp(const struct Locale *loc, const char *s1, const char *s2, LONG len, ULONG type) {
    (void)loc;
    if (!s1) s1 = "";
    if (!s2) s2 = "";
    for (LONG i = 0; i < len || len < 0; i++) {
        UBYTE a = (UBYTE)s1[i], b = (UBYTE)s2[i];
        if (type != 0) { a = (UBYTE)ConvToLower(loc, a); b = (UBYTE)ConvToLower(loc, b); }
        if (a != b) return (LONG)a - (LONG)b;
        if (a == 0) return 0;
    }
    return 0;
}

static int loc_lang_index(const struct Locale *loc) {
    const char *ln = (loc && loc->loc_LanguageName && loc->loc_LanguageName[0]) ? loc->loc_LanguageName : "english";
    char base[32];
    size_t i = 0;
    while (ln[i] && ln[i] != '.' && i + 1 < sizeof(base)) {
        base[i] = ln[i];
        i++;
    }
    base[i] = '\0';
    if (wb_stricmp(base, "deutsch") == 0 || wb_stricmp(base, "german") == 0) return 1;
    if (wb_stricmp(base, "francais") == 0 || wb_stricmp(base, "french") == 0) return 2;
    if (wb_stricmp(base, "espanol") == 0 || wb_stricmp(base, "spanish") == 0) return 3;
    if (wb_stricmp(base, "italiano") == 0 || wb_stricmp(base, "italian") == 0) return 4;
    return 0;
}

static const char *const k_loc_days[5][7] = {
    { "Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday" },
    { "Sonntag","Montag","Dienstag","Mittwoch","Donnerstag","Freitag","Samstag" },
    { "Dimanche","Lundi","Mardi","Mercredi","Jeudi","Vendredi","Samedi" },
    { "Domingo","Lunes","Martes","Mi\xE9rcoles","Jueves","Viernes","S\xE1" "bado" },
    { "Domenica","Luned\xEC","Marted\xEC","Mercoled\xEC","Gioved\xEC","Venerd\xEC","Sabato" },
};
static const char *const k_loc_dshort[5][7] = {
    { "Sun","Mon","Tue","Wed","Thu","Fri","Sat" },
    { "So","Mo","Di","Mi","Do","Fr","Sa" },
    { "Dim","Lun","Mar","Mer","Jeu","Ven","Sam" },
    { "Dom","Lun","Mar","Mi\xE9","Jue","Vie","S\xE1" "b" },
    { "Dom","Lun","Mar","Mer","Gio","Ven","Sab" },
};
static const char *const k_loc_months[5][12] = {
    { "January","February","March","April","May","June","July","August","September","October","November","December" },
    { "Januar","Februar","M\xE4rz","April","Mai","Juni","Juli","August","September","Oktober","November","Dezember" },
    { "Janvier","F\xE9vrier","Mars","Avril","Mai","Juin","Juillet","Ao\xFBt","Septembre","Octobre","Novembre","D\xE9" "cembre" },
    { "Enero","Febrero","Marzo","Abril","Mayo","Junio","Julio","Agosto","Septiembre","Octubre","Noviembre","Diciembre" },
    { "Gennaio","Febbraio","Marzo","Aprile","Maggio","Giugno","Luglio","Agosto","Settembre","Ottobre","Novembre","Dicembre" },
};
static const char *const k_loc_mshort[5][12] = {
    { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" },
    { "Jan","Feb","M\xE4r","Apr","Mai","Jun","Jul","Aug","Sep","Okt","Nov","Dez" },
    { "Jan","F\xE9v","Mar","Avr","Mai","Jun","Jul","Ao\xFB","Sep","Oct","Nov","D\xE9" "c" },
    { "Ene","Feb","Mar","Abr","May","Jun","Jul","Ago","Sep","Oct","Nov","Dic" },
    { "Gen","Feb","Mar","Apr","Mag","Giu","Lug","Ago","Set","Ott","Nov","Dic" },
};

STRPTR GetLocaleStr(const struct Locale *loc, ULONG strNum) {
    int li = loc_lang_index(loc);
    if (strNum >= 1 && strNum <= 7)   return (STRPTR)k_loc_days[li][strNum - 1];
    if (strNum >= 8 && strNum <= 14)  return (STRPTR)k_loc_dshort[li][strNum - 8];
    if (strNum >= 15 && strNum <= 26) return (STRPTR)k_loc_months[li][strNum - 15];
    if (strNum >= 27 && strNum <= 38) return (STRPTR)k_loc_mshort[li][strNum - 27];
    return (STRPTR)"";
}

#ifdef __m68k__
static void fmt_put(APTR proc, char ch, APTR *user) {
    if (!proc) return;
    register ULONG d0 __asm__("d0") = (UBYTE)ch;
    register APTR  a2 __asm__("a2") = proc;
    register APTR  a3 __asm__("a3") = *user;
    __asm__ volatile(
        "movem.l %%d2-%%d7/%%a4-%%a6,-(%%sp)\n\t"
        "jsr (%%a2)\n\t"
        "movem.l (%%sp)+,%%d2-%%d7/%%a4-%%a6"
        : "+d"(d0), "+a"(a3) : "a"(a2) : "d1","a0","a1","cc","memory"
    );
    *user = a3;
}
#endif

WORD MapRawKey_lvo(APTR ie_p, char *buffer, LONG length, const struct KeyMap *km) {
    if (!ie_p || !buffer || length <= 0) return 0;
    const UBYTE *ie = (const UBYTE *)ie_p;
    UWORD code = (UWORD)(((UWORD)ie[6] << 8) | ie[7]);
    UWORD qual = (UWORD)(((UWORD)ie[8] << 8) | ie[9]);
    return MapRawKey(code, qual, buffer, length, km);
}

void FormatDate(const struct Locale *loc, const char *fmt, const ULONG *ds, APTR putCharFunc) {
    if (!fmt || !ds) return;
    int li = loc_lang_index(loc);
    ULONG days = ds[0], mins = ds[1], ticks = ds[2];
    ULONG secs = days * 86400U + mins * 60U + ticks / 50U;
    struct ClockData cd;
    extern void Amiga2Date(ULONG seconds, struct ClockData *r);
    Amiga2Date(secs, &cd);
    char out[128];
    int o = 0;
    for (const char *p = fmt; *p && o < 120; p++) {
        if (*p != '%' || !p[1]) { out[o++] = *p; continue; }
        p++;
        char tmp[32]; tmp[0] = '\0';
        switch (*p) {
            case 'Y': wb_snprintf(tmp, sizeof(tmp), "%04u", (unsigned)cd.year); break;
            case 'y': wb_snprintf(tmp, sizeof(tmp), "%02u", (unsigned)(cd.year % 100U)); break;
            case 'm': wb_snprintf(tmp, sizeof(tmp), "%02u", (unsigned)cd.month); break;
            case 'd': wb_snprintf(tmp, sizeof(tmp), "%02u", (unsigned)cd.mday); break;
            case 'H': wb_snprintf(tmp, sizeof(tmp), "%02u", (unsigned)cd.hour); break;
            case 'M': wb_snprintf(tmp, sizeof(tmp), "%02u", (unsigned)cd.min); break;
            case 'S': wb_snprintf(tmp, sizeof(tmp), "%02u", (unsigned)cd.sec); break;
            case 'A': wb_strcpy(tmp, k_loc_days[li][cd.wday % 7U]); break;
            case 'a': wb_strcpy(tmp, k_loc_dshort[li][cd.wday % 7U]); break;
            case 'B': wb_strcpy(tmp, k_loc_months[li][(cd.month >= 1 && cd.month <= 12) ? (cd.month - 1) : 0]); break;
            case 'b': wb_strcpy(tmp, k_loc_mshort[li][(cd.month >= 1 && cd.month <= 12) ? (cd.month - 1) : 0]); break;
            case 'p': wb_strcpy(tmp, cd.hour < 12 ? "AM" : "PM"); break;
            default: tmp[0] = *p; tmp[1] = '\0'; break;
        }
        for (int k = 0; tmp[k] && o < 126; k++) out[o++] = tmp[k];
    }
    out[o] = '\0';
#ifdef __m68k__
    if (putCharFunc) {
        APTR usr = NULL;
        for (int i = 0; i <= o; i++) fmt_put(putCharFunc, out[i], &usr);
    }
#else
    if (putCharFunc) {
        char *dst = (char *)putCharFunc;
        wb_strcpy(dst, out);
    }
#endif
}

typedef struct cat_entry {
    LONG  id;
    char *str;
} cat_entry_t;

typedef struct cat_handle {
    ULONG        magic;
    cat_entry_t *entries;
    int          count;
    UBYTE       *raw;
    ULONG        raw_len;
} cat_handle_t;

static ULONG be32_cat(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | (ULONG)p[3];
}

APTR loc_parse_catalog_mem(const UBYTE *buf, ULONG len) {
    if (!buf || len < 12) return NULL;
    if (wb_memcmp(buf, "FORM", 4) != 0 || wb_memcmp(buf + 8, "CTLG", 4) != 0) return NULL;
    cat_handle_t *ch = (cat_handle_t *)wb_zalloc(sizeof(*ch));
    if (!ch) return NULL;
    ch->magic = 0x43544C47U;
    ch->raw = (UBYTE *)wb_malloc(len);
    if (!ch->raw) { wb_free(ch); return NULL; }
    wb_memcpy(ch->raw, buf, len);
    ch->raw_len = len;
    ULONG pos = 12;
    while (pos + 8 <= len) {
        ULONG cid = be32_cat(ch->raw + pos);
        ULONG csz = be32_cat(ch->raw + pos + 4);
        pos += 8;
        if (pos + csz > len) break;
        if (cid == 0x53545253U) { /* 'STRS' */
            ULONG sp = pos, end = pos + csz;
            int cnt = 0;
            while (sp + 8 <= end) {
                ULONG sl = be32_cat(ch->raw + sp + 4);
                ULONG pad = (sl + 3U) & ~3U;
                sp += 8 + pad;
                cnt++;
            }
            if (cnt > 0) {
                ch->entries = (cat_entry_t *)wb_zalloc((size_t)cnt * sizeof(cat_entry_t));
                if (ch->entries) {
                    sp = pos;
                    while (sp + 8 <= end && ch->count < cnt) {
                        LONG sid = (LONG)be32_cat(ch->raw + sp);
                        ULONG sl = be32_cat(ch->raw + sp + 4);
                        ULONG pad = (sl + 3U) & ~3U;
                        if (sp + 8 + sl <= end) {
                            ch->entries[ch->count].id = sid;
                            ch->entries[ch->count].str = (char *)(ch->raw + sp + 8);
                            ch->count++;
                        }
                        sp += 8 + pad;
                    }
                }
            }
        }
        pos += csz + (csz & 1U);
    }
    return ch;
}

APTR OpenCatalogA(const struct Locale *loc, const char *name, const struct TagItem *tags) {
    if (!name || !name[0]) return NULL;
    const char *lang = (loc && loc->loc_LanguageName && loc->loc_LanguageName[0]) ? loc->loc_LanguageName : "english";
    const char *builtin = "english";
    if (tags) {
        const struct TagItem *t = tags;
        for (int guard = 0; guard < 64 && t->ti_Tag != TAG_DONE; guard++) {
            if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
            if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
            if (t->ti_Tag == TAG_SKIP) { t += 1 + (ULONG)t->ti_Data; continue; }
            if (t->ti_Tag == (TAG_USER + 0x9001U) && t->ti_Data) builtin = (const char *)(uintptr_t)t->ti_Data; /* OC_BuiltInLanguage */
            else if (t->ti_Tag == (TAG_USER + 0x9003U) && t->ti_Data) lang = (const char *)(uintptr_t)t->ti_Data; /* OC_Language */
            t++;
        }
    }
    char lbase[32];
    size_t li = 0;
    while (lang[li] && lang[li] != '.' && li + 1 < sizeof(lbase)) { lbase[li] = lang[li]; li++; }
    lbase[li] = '\0';
    if (wb_stricmp(lbase, builtin) == 0) {
        /* Still allow disk catalog override if present */
    }
    char probes[3][160];
    wb_snprintf(probes[0], sizeof(probes[0]), "LOCALE:Catalogs/%s/%s", lbase, name);
    wb_snprintf(probes[1], sizeof(probes[1]), "PROGDIR:Catalogs/%s/%s", lbase, name);
    wb_snprintf(probes[2], sizeof(probes[2]), "SYS:Locale/Catalogs/%s/%s", lbase, name);
    for (int i = 0; i < 3; i++) {
        UBYTE *buf = NULL; ULONG len = 0;
        if (wb_file_read_all(probes[i], &buf, &len) == 0 && buf) {
            APTR h = loc_parse_catalog_mem(buf, len);
            wb_free(buf);
            if (h) return h;
        }
    }
    return NULL;
}

void CloseCatalog(APTR catalog) {
    cat_handle_t *ch = (cat_handle_t *)catalog;
    if (!ch || ch->magic != 0x43544C47U) return;
    ch->magic = 0;
    if (ch->entries) wb_free(ch->entries);
    if (ch->raw) wb_free(ch->raw);
    wb_free(ch);
}

STRPTR GetCatalogStr(APTR catalog, LONG strNum, const char *defaultStr) {
    cat_handle_t *ch = (cat_handle_t *)catalog;
    if (ch && ch->magic == 0x43544C47U && ch->entries) {
        for (int i = 0; i < ch->count; i++) {
            if (ch->entries[i].id == strNum && ch->entries[i].str) {
                return (STRPTR)ch->entries[i].str;
            }
        }
    }
    return (STRPTR)(defaultStr ? defaultStr : "");
}

