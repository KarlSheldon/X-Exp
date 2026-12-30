/* Clean-room Icon Set Engine, SYS:Prefs/IconSets GUI & ICONSET CLI for AmI x64 v0.7.
 * Strictly portable C11 (zero __attribute__, zero VLAs, zero 64-bit div/mod).
 * Links into .text on m68k (0 B .extrom cost) and into host tests.
 * Pack pixel cache (~180 KiB) is heap-allocated on demand (zero .bss bloat).
 */
#include "wb_port.h"
#include "iconset_engine.h"
#include "workbench/workbench.h"
#include "libraries/iffparse.h"
#include "workbench_apps.h"

#ifdef PFS3_FREESTANDING
#include "intuition/intuition.h"
#include "libraries/gadtools.h"
#include "graphics/rastport.h"
#endif

#define ICONSET_PX_COUNT (ICONSET_IMG_W * ICONSET_IMG_H)
#define ICONSET_BASE_DIR "SYS:Prefs/Presets/IconSets"

typedef struct iconset_spec {
    const char *slug;
    const char *name;
    const char *desc;
} iconset_spec_t;

static const iconset_spec_t g_builtins[ICONSET_BUILTIN_COUNT] = {
    { "os13",    "AmigaOS 1.3",             "Classic 4-color blue/white/orange/black WB 1.3 style" },
    { "os20",    "AmigaOS 2.0",             "Embossed 4-color grey/white/black/blue WB 2.0 style" },
    { "os31",    "AmigaOS 3.1 (MagicWB)",   "8-color shaded slate, steel-blue & peach style" },
    { "os32",    "AmigaOS 3.2 (GlowIcons)", "32-bit gradient icons with warm amber selection glow" },
    { "os4",     "AmigaOS 4 (Glossy)",      "Glossy sapphire/cyan ARGB icons with specular sheen" },
    { "mac",     "Mac OS (Aqua/Finder)",    "Aluminum drives, glossy Aqua folders & mesh trash" },
    { "windows", "Windows (Explorer)",      "Golden manila folders, 3D drives & recycling bin" },
    { "beos",    "BeOS (Isometric)",        "Isometric tilted warm-gold, teal & RGB-accent icons" },
    { "next",    "NeXTSTEP (Mono 3D)",      "Monochrome grayscale 3D tiles & NeXT cube drives" },
};

static const char *const g_role_names[ICON_ROLE_COUNT] = {
    "disk", "ramdisk", "gdrive", "drawer", "drawer_prefs", "drawer_tools",
    "trashcan", "shell", "web", "prefs", "tool", "dev", "media",
    "doc", "doc_img", "doc_audio"
};

typedef struct custom_pack_entry {
    char slug[32];
    char name[40];
    char desc[64];
} custom_pack_entry_t;

static custom_pack_entry_t g_custom[ICONSET_MAX_TOTAL - ICONSET_BUILTIN_COUNT];
static int  g_custom_cnt = 0;
static int  g_active_id  = ICONSET_OS32;
static BOOL g_override   = TRUE;

/* Heap-allocated active pack cache (~180 KiB only when needed, never in .bss) */
typedef struct iconset_cache_slot {
    BOOL  loaded;
    ULONG nrm[ICONSET_PX_COUNT];
    ULONG sel[ICONSET_PX_COUNT];
} iconset_cache_slot_t;

typedef struct iconset_cache {
    int id;
    iconset_cache_slot_t roles[ICON_ROLE_COUNT];
} iconset_cache_t;

static iconset_cache_t *g_cache = NULL;
static BOOL g_rescan_done = FALSE;

#ifdef PFS3_FREESTANDING
static void is_copy_str(char *dst, size_t cap, const char *src) {
    size_t i = 0;
    if (!dst || cap == 0) return;
    if (src) {
        while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; }
    }
    dst[i] = '\0';
}
#endif

static BOOL is_contains_ci(const char *hay, const char *needle) {
    size_t nl;
    if (!hay || !needle || !needle[0]) return FALSE;
    nl = wb_strlen(needle);
    for (size_t i = 0; hay[i]; i++) {
        if (wb_strnicmp(hay + i, needle, nl) == 0) return TRUE;
    }
    return FALSE;
}

static BOOL is_ends_with_ci(const char *s, const char *suf) {
    size_t sl, fl;
    if (!s || !suf) return FALSE;
    sl = wb_strlen(s);
    fl = wb_strlen(suf);
    if (fl > sl) return FALSE;
    return wb_stricmp(s + (sl - fl), suf) == 0;
}

static int is_parse_uint(const char *s) {
    int v = 0;
    if (!s || !s[0]) return -1;
    for (int i = 0; s[i]; i++) {
        if (s[i] < '0' || s[i] > '9') return -1;
        v = v * 10 + (s[i] - '0');
        if (v > 999) return -1;
    }
    return v;
}

static void is_ensure_cache(int id) {
    if (!g_cache) {
        g_cache = (iconset_cache_t *)wb_zalloc(sizeof(iconset_cache_t));
        if (!g_cache) return;
        g_cache->id = -1;
    }
    if (g_cache->id != id) {
        wb_memset(g_cache, 0, sizeof(iconset_cache_t));
        g_cache->id = id;
    }
}

int iconset_builtin_count(void) {
    return ICONSET_BUILTIN_COUNT;
}

#ifdef PFS3_FREESTANDING
static BOOL is_builtin_slug(const char *slug) {
    for (int i = 0; i < ICONSET_BUILTIN_COUNT; i++) {
        if (wb_stricmp(g_builtins[i].slug, slug) == 0) return TRUE;
    }
    return FALSE;
}

static void parse_manifest_line(custom_pack_entry_t *e, const char *line) {
    if (wb_strnicmp(line, "NAME=", 5) == 0 && line[5]) {
        is_copy_str(e->name, sizeof(e->name), line + 5);
    } else if (wb_strnicmp(line, "DESC=", 5) == 0 && line[5]) {
        is_copy_str(e->desc, sizeof(e->desc), line + 5);
    }
}
#endif

int iconset_rescan_custom(void) {
    g_custom_cnt = 0;
    g_rescan_done = TRUE;
#ifdef PFS3_FREESTANDING
    {
        fs_dirent_t *ents = (fs_dirent_t *)wb_zalloc(sizeof(fs_dirent_t) * 32U);
        if (!ents) return 0;
        int n = vfs_readdir(ICONSET_BASE_DIR, ents, 32);
        for (int i = 0; i < n && g_custom_cnt < (ICONSET_MAX_TOTAL - ICONSET_BUILTIN_COUNT); i++) {
            if (!ents[i].is_dir) continue;
            if (ents[i].name[0] == '.' ) continue;
            if (is_builtin_slug(ents[i].name)) continue;
            /* Check directory contains at least one .info file */
            char dpath[160];
            wb_snprintf(dpath, sizeof(dpath), "%s/%s", ICONSET_BASE_DIR, ents[i].name);
            fs_dirent_t *sub = (fs_dirent_t *)wb_zalloc(sizeof(fs_dirent_t) * 24U);
            BOOL has_info = FALSE;
            if (sub) {
                int sn = vfs_readdir(dpath, sub, 24);
                for (int j = 0; j < sn; j++) {
                    if (!sub[j].is_dir && is_ends_with_ci(sub[j].name, ".info")) {
                        has_info = TRUE;
                        break;
                    }
                }
                wb_free(sub);
            }
            if (!has_info) continue;
            custom_pack_entry_t *ce = &g_custom[g_custom_cnt++];
            wb_memset(ce, 0, sizeof(*ce));
            is_copy_str(ce->slug, sizeof(ce->slug), ents[i].name);
            is_copy_str(ce->name, sizeof(ce->name), ents[i].name);
            is_copy_str(ce->desc, sizeof(ce->desc), "Custom user icon pack");
            /* Optional manifest.txt metadata */
            char mpath[192];
            UBYTE *mbuf = NULL;
            ULONG mlen = 0;
            wb_snprintf(mpath, sizeof(mpath), "%s/manifest.txt", dpath);
            if (wb_file_read_all(mpath, &mbuf, &mlen) == 0 && mbuf && mlen > 0) {
                char line[128];
                ULONG pos = 0;
                while (pos < mlen) {
                    size_t k = 0;
                    while (pos < mlen && mbuf[pos] != '\n' && mbuf[pos] != '\r' && k + 1 < sizeof(line)) {
                        line[k++] = (char)mbuf[pos++];
                    }
                    line[k] = '\0';
                    while (pos < mlen && (mbuf[pos] == '\n' || mbuf[pos] == '\r')) pos++;
                    if (line[0]) parse_manifest_line(ce, line);
                }
                wb_free(mbuf);
            }
        }
        wb_free(ents);
    }
#endif
    return g_custom_cnt;
}

int iconset_count(void) {
    if (!g_rescan_done) (void)iconset_rescan_custom();
    return ICONSET_BUILTIN_COUNT + g_custom_cnt;
}

BOOL iconset_is_custom(int id) {
    return (id >= ICONSET_BUILTIN_COUNT && id < ICONSET_BUILTIN_COUNT + g_custom_cnt);
}

const char *iconset_get_slug(int id) {
    if (id >= 0 && id < ICONSET_BUILTIN_COUNT) return g_builtins[id].slug;
    if (iconset_is_custom(id)) return g_custom[id - ICONSET_BUILTIN_COUNT].slug;
    return g_builtins[ICONSET_OS32].slug;
}

const char *iconset_get_name(int id) {
    if (id >= 0 && id < ICONSET_BUILTIN_COUNT) return g_builtins[id].name;
    if (iconset_is_custom(id)) return g_custom[id - ICONSET_BUILTIN_COUNT].name;
    return g_builtins[ICONSET_OS32].name;
}

const char *iconset_get_desc(int id) {
    if (id >= 0 && id < ICONSET_BUILTIN_COUNT) return g_builtins[id].desc;
    if (iconset_is_custom(id)) return g_custom[id - ICONSET_BUILTIN_COUNT].desc;
    return g_builtins[ICONSET_OS32].desc;
}

int iconset_find_by_name(const char *query) {
    int total, num;
    if (!query || !query[0]) return -1;
    total = iconset_count();
    num = is_parse_uint(query);
    if (num >= 0 && num < total) return num;
    for (int i = 0; i < total; i++) {
        if (wb_stricmp(query, iconset_get_slug(i)) == 0 ||
            wb_stricmp(query, iconset_get_name(i)) == 0) {
            return i;
        }
    }
    /* Helpful aliases */
    if (wb_stricmp(query, "1.3") == 0 || wb_stricmp(query, "wb13") == 0) return ICONSET_OS13;
    if (wb_stricmp(query, "2.0") == 0 || wb_stricmp(query, "wb20") == 0) return ICONSET_OS20;
    if (wb_stricmp(query, "3.1") == 0 || wb_stricmp(query, "wb31") == 0 ||
        wb_stricmp(query, "magicwb") == 0 || wb_stricmp(query, "mwb") == 0) return ICONSET_OS31;
    if (wb_stricmp(query, "3.2") == 0 || wb_stricmp(query, "wb32") == 0 ||
        wb_stricmp(query, "glowicons") == 0 || wb_stricmp(query, "glow") == 0) return ICONSET_OS32;
    if (wb_stricmp(query, "4") == 0 || wb_stricmp(query, "4.0") == 0 ||
        wb_stricmp(query, "os41") == 0 || wb_stricmp(query, "wb4") == 0) return ICONSET_OS4;
    if (wb_stricmp(query, "macos") == 0 || wb_stricmp(query, "aqua") == 0 ||
        wb_stricmp(query, "mac7") == 0 || wb_stricmp(query, "finder") == 0) return ICONSET_MAC;
    if (wb_stricmp(query, "win") == 0 || wb_stricmp(query, "win95") == 0 ||
        wb_stricmp(query, "winxp") == 0 || wb_stricmp(query, "win11") == 0) return ICONSET_WINDOWS;
    if (wb_stricmp(query, "be") == 0 || wb_stricmp(query, "haiku") == 0) return ICONSET_BEOS;
    if (wb_stricmp(query, "nextstep") == 0 || wb_stricmp(query, "NeXT") == 0) return ICONSET_NEXT;
    return -1;
}

int iconset_for_theme_id(int theme_id) {
    switch (theme_id) {
        case 0: return ICONSET_OS13;    /* THEME_WB13 */
        case 1: return ICONSET_OS20;    /* THEME_WB20 */
        case 2: return ICONSET_OS32;    /* THEME_WB31 / 3.2 */
        case 3: return ICONSET_OS4;     /* THEME_WB4 */
        case 4:
        case 5:
        case 6: return ICONSET_MAC;     /* THEME_MAC7 / AQUA / CURRENT */
        case 7:
        case 8:
        case 9: return ICONSET_WINDOWS; /* THEME_WIN95 / WINXP / WIN11 */
        case 10: return ICONSET_BEOS;   /* THEME_BEOS */
        case 11: return ICONSET_NEXT;   /* THEME_NEXT */
        case 12: return ICONSET_OS20;   /* THEME_GEM */
        default: return ICONSET_OS32;
    }
}

int iconset_get_active_id(void) {
    return g_active_id;
}

const char *iconset_get_active_slug(void) {
    return iconset_get_slug(g_active_id);
}

int iconset_set_active_id(int id) {
    int total = iconset_count();
    if (id < 0 || id >= total) return -1;
    g_active_id = id;
    if (g_cache && g_cache->id != id) {
        g_cache->id = -1;
    }
    return 0;
}

BOOL iconset_get_override(void) {
    return g_override;
}

void iconset_set_override(BOOL ov) {
    g_override = ov ? TRUE : FALSE;
}

/* ==================== Role Classification ==================== */
int iconset_classify_role(const char *path, int wb_type) {
    const char *p = path ? path : "";
    if (wb_type == WBDISK || wb_type == WBDEVICE) {
        if (is_contains_ci(p, "RAM") || is_contains_ci(p, "RAD")) return ICON_ROLE_RAMDISK;
        if (is_contains_ci(p, "GDRIVE") || is_contains_ci(p, "GD0") || is_contains_ci(p, "Google"))
            return ICON_ROLE_GDRIVE;
        return ICON_ROLE_DISK;
    }
    if (wb_type == WBGARBAGE || is_contains_ci(p, "Trashcan")) return ICON_ROLE_TRASHCAN;
    if (wb_type == WBDRAWER) {
        if (is_contains_ci(p, "Prefs") || is_contains_ci(p, "Env-Archive")) return ICON_ROLE_DRAWER_PREFS;
        if (is_contains_ci(p, "Tools") || is_contains_ci(p, "Utilities") ||
            is_contains_ci(p, "System") || is_contains_ci(p, "Commodities")) return ICON_ROLE_DRAWER_TOOLS;
        return ICON_ROLE_DRAWER;
    }
    if (wb_type == WBTOOL) {
        if (is_contains_ci(p, "Shell") || is_contains_ci(p, "CLI")) return ICON_ROLE_SHELL;
        if (is_contains_ci(p, "Web") || is_contains_ci(p, "FTP") || is_contains_ci(p, "Telnet") ||
            is_contains_ci(p, "IRC") || is_contains_ci(p, "Aminet")) return ICON_ROLE_WEB;
        if (is_contains_ci(p, "Prefs") || is_contains_ci(p, "Palette") || is_contains_ci(p, "Font") ||
            is_contains_ci(p, "ScreenMode") || is_contains_ci(p, "Locale") || is_contains_ci(p, "Themes") ||
            is_contains_ci(p, "IconSets") || is_contains_ci(p, "Sound") || is_contains_ci(p, "Input") ||
            is_contains_ci(p, "Pointer") || is_contains_ci(p, "Overscan") || is_contains_ci(p, "Time") ||
            is_contains_ci(p, "Printer") || is_contains_ci(p, "Serial") || is_contains_ci(p, "AHI") ||
            is_contains_ci(p, "MIDI") || is_contains_ci(p, "IControl") || is_contains_ci(p, "ASL") ||
            is_contains_ci(p, "DefIcons") || is_contains_ci(p, "ReAction") || is_contains_ci(p, "MUI") ||
            is_contains_ci(p, "Memory")) return ICON_ROLE_PREFS;
        if (is_contains_ci(p, "Dev") || is_contains_ci(p, "IDE") || is_contains_ci(p, "BP7") ||
            is_contains_ci(p, "GCC") || is_contains_ci(p, "Pascal") || is_contains_ci(p, "Conv"))
            return ICON_ROLE_DEV;
        if (is_contains_ci(p, "MultiView") || is_contains_ci(p, "Player") || is_contains_ci(p, "Say") ||
            is_contains_ci(p, "Clock") || is_contains_ci(p, "Show") || is_contains_ci(p, "MIDI"))
            return ICON_ROLE_MEDIA;
        return ICON_ROLE_TOOL;
    }
    /* WBPROJECT / document */
    if (is_ends_with_ci(p, ".png") || is_ends_with_ci(p, ".ilbm") || is_ends_with_ci(p, ".bmp") ||
        is_ends_with_ci(p, ".jpg") || is_ends_with_ci(p, ".jpeg") || is_ends_with_ci(p, ".gif") ||
        is_ends_with_ci(p, ".webp") || is_ends_with_ci(p, ".tga") || is_ends_with_ci(p, ".svg") ||
        is_ends_with_ci(p, ".ico") || is_ends_with_ci(p, ".ppm")) return ICON_ROLE_DOC_IMG;
    if (is_ends_with_ci(p, ".8svx") || is_ends_with_ci(p, ".wav") || is_ends_with_ci(p, ".mp3") ||
        is_ends_with_ci(p, ".flac") || is_ends_with_ci(p, ".aiff") || is_ends_with_ci(p, ".mid") ||
        is_ends_with_ci(p, ".midi") || is_ends_with_ci(p, ".mod")) return ICON_ROLE_DOC_AUDIO;
    return ICON_ROLE_DOC;
}

/* ==================== Minimal Procedural Fallback Renderer ==================== */
static void px_put(ULONG *b, int x, int y, ULONG c) {
    if (x >= 0 && x < ICONSET_IMG_W && y >= 0 && y < ICONSET_IMG_H) b[y * ICONSET_IMG_W + x] = c;
}
static void px_fill(ULONG *b, int x, int y, int w, int h, ULONG c) {
    for (int r = 0; r < h; r++) for (int k = 0; k < w; k++) px_put(b, x + k, y + r, c);
}
static void px_frame(ULONG *b, int x, int y, int w, int h, ULONG hi, ULONG lo) {
    px_fill(b, x, y, w, 1, hi);
    px_fill(b, x, y, 1, h, hi);
    px_fill(b, x, y + h - 1, w, 1, lo);
    px_fill(b, x + w - 1, y, 1, h, lo);
}

static void render_fallback_role(int id, int role, ULONG *nrm, ULONG *sel) {
    ULONG body, top, acc, hi, lo;
    wb_memset(nrm, 0, (size_t)ICONSET_PX_COUNT * 4U);
    wb_memset(sel, 0, (size_t)ICONSET_PX_COUNT * 4U);
    switch (id) {
        case ICONSET_OS13:    body = 0xFFFFFFFFU; top = 0xFF0055AAU; acc = 0xFFFF8800U; hi = 0xFFFFFFFFU; lo = 0xFF000000U; break;
        case ICONSET_OS20:    body = 0xFFAAAAAAU; top = 0xFF6688BBU; acc = 0xFFFFFFFFU; hi = 0xFFFFFFFFU; lo = 0xFF000000U; break;
        case ICONSET_OS31:    body = 0xFF9E9E9EU; top = 0xFF3B67A2U; acc = 0xFFE8B898U; hi = 0xFFFFFFFFU; lo = 0xFF181818U; break;
        case ICONSET_OS4:     body = 0xFFD4E4F8U; top = 0xFF2872E0U; acc = 0xFF42C8FFU; hi = 0xFFFFFFFFU; lo = 0xFF12284CU; break;
        case ICONSET_MAC:     body = 0xFFE2E6ECU; top = 0xFF3C9CF0U; acc = 0xFF2E7CE8U; hi = 0xFFFFFFFFU; lo = 0xFF606A78U; break;
        case ICONSET_WINDOWS: body = 0xFFFFCE42U; top = 0xFF0078D4U; acc = 0xFF2CA848U; hi = 0xFFFFEA88U; lo = 0xFF8A6010U; break;
        case ICONSET_BEOS:    body = 0xFFFFCC33U; top = 0xFF2C9AB0U; acc = 0xFFDA3830U; hi = 0xFFFFEC80U; lo = 0xFF181614U; break;
        case ICONSET_NEXT:    body = 0xFF686872U; top = 0xFF222228U; acc = 0xFF41CDEBU; hi = 0xFFD8D8E0U; lo = 0xFF101014U; break;
        default:              body = 0xFFC2CAD8U; top = 0xFF4A7EC8U; acc = 0xFFEEAA28U; hi = 0xFFFFFFFFU; lo = 0xFF1C2636U; break;
    }
    if (role == ICON_ROLE_DISK || role == ICON_ROLE_RAMDISK || role == ICON_ROLE_GDRIVE) {
        ULONG band = (role == ICON_ROLE_RAMDISK) ? 0xFFEEB838U : ((role == ICON_ROLE_GDRIVE) ? 0xFF4285F4U : top);
        px_fill(nrm, 3, 9, 34, 21, body);
        px_frame(nrm, 3, 9, 34, 21, hi, lo);
        px_fill(nrm, 5, 11, 30, 11, band);
        px_fill(nrm, 28, 24, 5, 3, (id == ICONSET_OS13) ? acc : 0xFF44BB55U);
    } else if (role == ICON_ROLE_DRAWER || role == ICON_ROLE_DRAWER_PREFS || role == ICON_ROLE_DRAWER_TOOLS) {
        px_fill(nrm, 3, 8, 34, 22, (id == ICONSET_WINDOWS || id == ICONSET_BEOS || id == ICONSET_MAC) ? body : top);
        px_frame(nrm, 3, 8, 34, 22, hi, lo);
        px_fill(nrm, 6, 13, 28, 13, body);
        px_fill(nrm, 15, 18, 10, 3, acc);
    } else if (role == ICON_ROLE_TRASHCAN) {
        px_fill(nrm, 10, 10, 20, 22, body);
        px_frame(nrm, 10, 10, 20, 22, hi, lo);
        px_fill(nrm, 8, 7, 24, 4, top);
        px_frame(nrm, 8, 7, 24, 4, hi, lo);
    } else if (role >= ICON_ROLE_SHELL && role <= ICON_ROLE_MEDIA) {
        px_fill(nrm, 4, 5, 32, 26, body);
        px_frame(nrm, 4, 5, 32, 26, hi, lo);
        px_fill(nrm, 6, 7, 28, 5, top);
        px_fill(nrm, 7, 14, 26, 14, (role == ICON_ROLE_SHELL) ? 0xFF182234U : acc);
    } else {
        px_fill(nrm, 7, 3, 26, 30, 0xFFF8F8FAU);
        px_frame(nrm, 7, 3, 26, 30, hi, lo);
        px_fill(nrm, 10, 7, 14, 5, top);
        for (int y = 16; y <= 26; y += 3) px_fill(nrm, 10, y, 19, 1, lo);
    }
    wb_memcpy(sel, nrm, (size_t)ICONSET_PX_COUNT * 4U);
    px_frame(sel, 2, 2, ICONSET_IMG_W - 4, ICONSET_IMG_H - 4, acc, lo);
}

/* ==================== FORM ICON Loader with Nearest-Neighbor Scale ==================== */
#ifdef PFS3_FREESTANDING
static void scale_argb_nn(const ULONG *src, int sw, int sh, ULONG *dst, int dw, int dh) {
    for (int y = 0; y < dh; y++) {
        int sy = (y * sh) / dh;
        for (int x = 0; x < dw; x++) {
            int sx = (x * sw) / dw;
            dst[y * dw + x] = src[sy * sw + sx];
        }
    }
}

static BOOL parse_info_form_icon(const UBYTE *buf, ULONG len, ULONG *nrm_out, ULONG *sel_out) {
    ULONG pos;
    if (!buf || len < 92) return FALSE;
    for (pos = 78; pos + 12 <= len; pos++) {
        if (buf[pos] == 'F' && buf[pos + 1] == 'O' && buf[pos + 2] == 'R' && buf[pos + 3] == 'M' &&
            buf[pos + 8] == 'I' && buf[pos + 9] == 'C' && buf[pos + 10] == 'O' && buf[pos + 11] == 'N') {
            break;
        }
    }
    if (pos + 12 > len) return FALSE;
    {
        ULONG fsz = wb_be32(buf + pos + 4);
        ULONG end = pos + 8U + fsz;
        ULONG p = pos + 12U;
        UWORD fw = 0, fh = 0;
        UBYTE nimgs = 1;
        BOOL got_nrm = FALSE, got_sel = FALSE;
        if (end > len) end = len;
        while (p + 8U <= end) {
            ULONG cid = wb_be32(buf + p);
            ULONG csz = wb_be32(buf + p + 4U);
            p += 8U;
            if (p + csz > end) break;
            if (cid == MAKE_ID('F','A','C','E') && csz >= 6U) {
                fw = wb_be16(buf + p);
                fh = wb_be16(buf + p + 2U);
                nimgs = buf[p + 4U];
            } else if (cid == MAKE_ID('A','R','G','B') && fw > 0 && fh > 0 && fw <= 128 && fh <= 128) {
                ULONG pxc = (ULONG)fw * (ULONG)fh;
                if (csz >= pxc * 4U) {
                    if (fw == ICONSET_IMG_W && fh == ICONSET_IMG_H) {
                        for (ULONG i = 0; i < pxc; i++) nrm_out[i] = wb_be32(buf + p + i * 4U);
                        got_nrm = TRUE;
                        if (nimgs >= 2 && csz >= pxc * 8U) {
                            for (ULONG i = 0; i < pxc; i++) sel_out[i] = wb_be32(buf + p + (pxc + i) * 4U);
                            got_sel = TRUE;
                        }
                    } else {
                        ULONG *tmp = (ULONG *)wb_malloc(pxc * 4U);
                        if (tmp) {
                            for (ULONG i = 0; i < pxc; i++) tmp[i] = wb_be32(buf + p + i * 4U);
                            scale_argb_nn(tmp, fw, fh, nrm_out, ICONSET_IMG_W, ICONSET_IMG_H);
                            got_nrm = TRUE;
                            if (nimgs >= 2 && csz >= pxc * 8U) {
                                for (ULONG i = 0; i < pxc; i++) tmp[i] = wb_be32(buf + p + (pxc + i) * 4U);
                                scale_argb_nn(tmp, fw, fh, sel_out, ICONSET_IMG_W, ICONSET_IMG_H);
                                got_sel = TRUE;
                            }
                            wb_free(tmp);
                        }
                    }
                }
            }
            p += csz;
            if (csz & 1U) p++;
        }
        if (got_nrm) {
            if (!got_sel) {
                wb_memcpy(sel_out, nrm_out, (size_t)ICONSET_PX_COUNT * 4U);
                px_frame(sel_out, 1, 1, ICONSET_IMG_W - 2, ICONSET_IMG_H - 2, 0xFFFFC840U, 0xFF181818U);
            }
            return TRUE;
        }
    }
    return FALSE;
}
#endif

static BOOL try_load_role_file(const char *slug, const char *fname, ULONG *nrm_out, ULONG *sel_out) {
#ifdef PFS3_FREESTANDING
    char fp[192];
    UBYTE *buf = NULL;
    ULONG len = 0;
    wb_snprintf(fp, sizeof(fp), "%s/%s/%s.info", ICONSET_BASE_DIR, slug, fname);
    if (wb_file_read_all(fp, &buf, &len) == 0 && buf && len > 0) {
        BOOL ok = parse_info_form_icon(buf, len, nrm_out, sel_out);
        wb_free(buf);
        if (ok) return TRUE;
    }
    wb_snprintf(fp, sizeof(fp), "%s/%s/def_%s.info", ICONSET_BASE_DIR, slug, fname);
    if (wb_file_read_all(fp, &buf, &len) == 0 && buf && len > 0) {
        BOOL ok = parse_info_form_icon(buf, len, nrm_out, sel_out);
        wb_free(buf);
        if (ok) return TRUE;
    }
#else
    (void)slug; (void)fname; (void)nrm_out; (void)sel_out;
#endif
    return FALSE;
}

static int role_fallback_index(int role) {
    if (role == ICON_ROLE_RAMDISK || role == ICON_ROLE_GDRIVE) return ICON_ROLE_DISK;
    if (role == ICON_ROLE_DRAWER_PREFS || role == ICON_ROLE_DRAWER_TOOLS) return ICON_ROLE_DRAWER;
    if (role == ICON_ROLE_DOC_IMG || role == ICON_ROLE_DOC_AUDIO) return ICON_ROLE_DOC;
    if (role >= ICON_ROLE_SHELL && role <= ICON_ROLE_MEDIA) return ICON_ROLE_TOOL;
    return -1;
}

BOOL iconset_render_role_argb(int id, int role, ULONG *nrm_out, ULONG *sel_out) {
    const char *slug;
    if (!nrm_out || !sel_out) return FALSE;
    if (role < 0 || role >= ICON_ROLE_COUNT) role = ICON_ROLE_DOC;
    if (id < 0 || id >= iconset_count()) id = ICONSET_OS32;

    is_ensure_cache(id);
    if (g_cache && g_cache->id == id && g_cache->roles[role].loaded) {
        wb_memcpy(nrm_out, g_cache->roles[role].nrm, (size_t)ICONSET_PX_COUNT * 4U);
        wb_memcpy(sel_out, g_cache->roles[role].sel, (size_t)ICONSET_PX_COUNT * 4U);
        return TRUE;
    }

    slug = iconset_get_slug(id);
    if (!try_load_role_file(slug, g_role_names[role], nrm_out, sel_out)) {
        int fb = role_fallback_index(role);
        if (fb < 0 || !try_load_role_file(slug, g_role_names[fb], nrm_out, sel_out)) {
            render_fallback_role(id, role, nrm_out, sel_out);
        }
    }

    if (g_cache && g_cache->id == id) {
        wb_memcpy(g_cache->roles[role].nrm, nrm_out, (size_t)ICONSET_PX_COUNT * 4U);
        wb_memcpy(g_cache->roles[role].sel, sel_out, (size_t)ICONSET_PX_COUNT * 4U);
        g_cache->roles[role].loaded = TRUE;
    }
    return TRUE;
}

BOOL iconset_apply_to_diskobject(struct DiskObject *dob, const char *path, BOOL is_deficon) {
    int role;
    ULONG *nrm, *sel;
    if (!dob) return FALSE;
    if (!is_deficon && ((dob->do_IconFlags & ICONF_CUSTOM) ||
                        dob->do_IconFormat == ICON_FMT_PNG ||
                        dob->do_IconFormat == ICON_FMT_OS4_ARGB ||
                        dob->do_IconFormat == ICON_FMT_NEWICON)) {
        return FALSE;
    }
    if (!is_deficon && !g_override) return FALSE;
    role = iconset_classify_role(path, (int)dob->do_Type);
    nrm = (ULONG *)wb_malloc((size_t)ICONSET_PX_COUNT * 4U);
    sel = (ULONG *)wb_malloc((size_t)ICONSET_PX_COUNT * 4U);
    if (!nrm || !sel) {
        if (nrm) wb_free(nrm);
        if (sel) wb_free(sel);
        return FALSE;
    }
    iconset_render_role_argb(g_active_id, role, nrm, sel);
    if (dob->do_ARGBNormal) wb_free(dob->do_ARGBNormal);
    if (dob->do_ARGBSelected) wb_free(dob->do_ARGBSelected);
    dob->do_ARGBNormal = nrm;
    dob->do_ARGBSelected = sel;
    dob->do_ImgW = ICONSET_IMG_W;
    dob->do_ImgH = ICONSET_IMG_H;
    dob->do_Gadget.Width = ICONSET_IMG_W;
    dob->do_Gadget.Height = ICONSET_IMG_H;
    dob->do_HasGlow = TRUE;
    return TRUE;
}

/* ==================== Live OS Prefs, GUI & Shell CLI ==================== */
#ifdef PFS3_FREESTANDING
void iconset_init_from_prefs(void) {
    (void)iconset_rescan_custom();
    g_override = g_wb_prefs.iconset_override;
    if (g_wb_prefs.iconset_slug[0]) {
        int id = iconset_find_by_name(g_wb_prefs.iconset_slug);
        if (id >= 0) {
            g_active_id = id;
            g_wb_prefs.iconset_id = id;
            return;
        }
    }
    if (g_wb_prefs.iconset_id >= 0 && g_wb_prefs.iconset_id < iconset_count()) {
        g_active_id = g_wb_prefs.iconset_id;
        is_copy_str(g_wb_prefs.iconset_slug, sizeof(g_wb_prefs.iconset_slug), iconset_get_slug(g_active_id));
    } else {
        g_active_id = ICONSET_OS32;
        g_wb_prefs.iconset_id = ICONSET_OS32;
        is_copy_str(g_wb_prefs.iconset_slug, sizeof(g_wb_prefs.iconset_slug), "os32");
    }
}

int wb_apply_iconset_id(int id, BOOL override_all, BOOL save_env, BOOL save_envarc) {
    int total = iconset_count();
    if (id < 0 || id >= total) return -1;
    g_active_id = id;
    g_override = override_all ? TRUE : FALSE;
    if (g_cache && g_cache->id != id) g_cache->id = -1;
    g_wb_prefs.iconset_id = id;
    g_wb_prefs.iconset_override = g_override;
    is_copy_str(g_wb_prefs.iconset_slug, sizeof(g_wb_prefs.iconset_slug), iconset_get_slug(id));
    if (save_env || save_envarc) {
        wb_pref_save_iconset_pair(save_envarc);
    }
    wb_desktop_reload_icons();
    return 0;
}

int wb_apply_iconset_slug(const char *slug, BOOL override_all, BOOL save_env, BOOL save_envarc) {
    int id = iconset_find_by_name(slug);
    if (id < 0) return -1;
    return wb_apply_iconset_id(id, override_all, save_env, save_envarc);
}

/* ==================== SYS:Prefs/IconSets GUI ==================== */
typedef struct iconset_pref_st {
    int  orig_id;
    int  sel_id;
    BOOL orig_override;
    BOOL cur_override;
    BOOL orig_borderless;
    BOOL show_selected;
    struct Gadget *glist;
} iconset_pref_st_t;

static struct Window *g_iconset_win = NULL;

static const struct {
    int role;
    const char *label;
} g_showcase[8] = {
    { ICON_ROLE_DISK,     "AmigaSys" },
    { ICON_ROLE_RAMDISK,  "RAM Disk" },
    { ICON_ROLE_DRAWER,   "Drawer"   },
    { ICON_ROLE_TRASHCAN, "Trashcan" },
    { ICON_ROLE_SHELL,    "Shell"    },
    { ICON_ROLE_WEB,      "AmigaWeb" },
    { ICON_ROLE_PREFS,    "Prefs"    },
    { ICON_ROLE_DOC,      "Welcome"  },
};

static void iconset_pref_close(struct Window *w) {
    iconset_pref_st_t *st = (iconset_pref_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL;
    if (g_iconset_win == w) g_iconset_win = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}

static void draw_chk(struct RastPort *rp, LONG x, LONG y, BOOL checked, const char *lbl) {
    ULONG fg = intuition_theme_text_argb(rp);
    gfx_fill_rect_argb(rp, x, y, 14, 14, 0xFF505050U);
    gfx_fill_rect_argb(rp, x + 1, y + 1, 12, 12, 0xFFFFFFFFU);
    if (checked) {
        gfx_fill_rect_argb(rp, x + 3, y + 3, 8, 8, intuition_theme_accent_argb(rp));
    }
    gfx_draw_text_argb(rp, x + 20, y + 11, lbl, -1, fg, 0, FALSE);
}

static void iconset_pref_draw(struct Window *w, struct RastPort *rp) {
    iconset_pref_st_t *st = (iconset_pref_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    ULONG fg;
    int cnt;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    fg = intuition_theme_text_argb(rp);
    cnt = iconset_count();

    gfx_draw_text_argb(rp, 12, 20, "Icon Sets (Built-in + Custom):", -1, fg, 0, FALSE);
    /* Left selectable list box */
    gfx_fill_rect_argb(rp, 12, 28, 204, 266, 0xFF606060U);
    gfx_fill_rect_argb(rp, 13, 29, 202, 264, 0xFFFFFFFFU);
    for (int i = 0; i < cnt && i < 16; i++) {
        LONG ry = 31 + i * 16;
        BOOL sel = (i == st->sel_id);
        char row[44];
        if (sel) gfx_fill_rect_argb(rp, 14, ry, 200, 15, intuition_theme_accent_argb(rp));
        wb_snprintf(row, sizeof(row), "%c %s", iconset_is_custom(i) ? '+' : ' ', iconset_get_name(i));
        gfx_draw_text_argb(rp, 16, ry + 11, row, -1, sel ? 0xFFFFFFFFU : 0xFF000000U, 0, FALSE);
    }

    /* Right live 2x4 icon showcase */
    {
        LONG px = 226, py = 28, pw = iw - 238, ph = 188;
        ULONG bg = (st->sel_id == ICONSET_OS13) ? 0xFF0055AAU :
                   ((st->sel_id == ICONSET_OS4) ? 0xFF3F5B82U :
                   ((st->sel_id == ICONSET_WINDOWS) ? 0xFF008080U : 0xFFAAAAAAU));
        ULONG lfg = (st->sel_id == ICONSET_OS13 || st->sel_id == ICONSET_OS4 || st->sel_id == ICONSET_WINDOWS)
                    ? 0xFFFFFFFFU : 0xFF101010U;
        ULONG *nrm, *sel;
        if (pw < 320) pw = 320;
        gfx_fill_rect_argb(rp, px - 2, py - 2, pw + 4, ph + 4, 0xFF404040U);
        gfx_fill_rect_argb(rp, px, py, pw, ph, bg);
        gfx_draw_text_argb(rp, px + 8, py + 14,
                           st->show_selected ? "Preview: Selected State (2x4)" : "Preview: Normal State (2x4)",
                           -1, lfg, 0, FALSE);
        nrm = (ULONG *)wb_malloc((size_t)ICONSET_PX_COUNT * 4U);
        sel = (ULONG *)wb_malloc((size_t)ICONSET_PX_COUNT * 4U);
        if (nrm && sel) {
            int cw = pw / 4;
            for (int k = 0; k < 8; k++) {
                int col = k & 3, row = k >> 2;
                LONG ix = px + col * cw + (cw - ICONSET_IMG_W) / 2;
                LONG iy = py + 26 + row * 78;
                iconset_render_role_argb(st->sel_id, g_showcase[k].role, nrm, sel);
                if (!g_wb_prefs.wb_borderless) {
                    gfx_fill_rect_argb(rp, ix - 3, iy - 3, ICONSET_IMG_W + 6, ICONSET_IMG_H + 6, 0xFFBBBBBCU);
                    gfx_draw_bevel(rp, ix - 3, iy - 3, ICONSET_IMG_W + 6, ICONSET_IMG_H + 6,
                                   st->show_selected, 0xFFFFFFFFU, 0xFF303030U);
                }
                gfx_blit_argb_alpha(rp, ix, iy, ICONSET_IMG_W, ICONSET_IMG_H,
                                    st->show_selected ? sel : nrm, ICONSET_IMG_W);
                gfx_draw_text_argb(rp, px + col * cw + (cw - (LONG)wb_strlen(g_showcase[k].label) * 7) / 2,
                                   iy + ICONSET_IMG_H + 14, g_showcase[k].label, -1, lfg, 0, FALSE);
            }
        }
        if (nrm) wb_free(nrm);
        if (sel) wb_free(sel);
    }

    /* Info line + checkboxes */
    {
        char info[96];
        wb_snprintf(info, sizeof(info), "%s  (%s)  |  %s",
                    iconset_get_name(st->sel_id), iconset_get_slug(st->sel_id),
                    iconset_is_custom(st->sel_id) ? "Custom pack" : "Built-in clean-room");
        gfx_draw_text_argb(rp, 226, 232, info, -1, fg, 0, FALSE);
        gfx_draw_text_argb(rp, 226, 246, iconset_get_desc(st->sel_id), -1, fg, 0, FALSE);
    }
    draw_chk(rp, 226, 258, st->cur_override, "Skin All .info Icons");
    draw_chk(rp, 434, 258, g_wb_prefs.wb_borderless, "Borderless Icons");
}

static void iconset_pref_ev(struct Window *w, struct IntuiMessage *m) {
    iconset_pref_st_t *st = (iconset_pref_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) {
        g_wb_prefs.wb_borderless = st->orig_borderless;
        (void)wb_apply_iconset_id(st->orig_id, st->orig_override, FALSE, FALSE);
        iconset_pref_close(w);
        return;
    }
    if (m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTDOWN) {
        LONG ix = m->MouseX - w->BorderLeft, iy = m->MouseY - w->BorderTop;
        if (ix >= 14 && ix < 214 && iy >= 31 && iy < 31 + 16 * 16) {
            int row = (int)((iy - 31) / 16);
            if (row >= 0 && row < iconset_count()) {
                st->sel_id = row;
                (void)wb_apply_iconset_id(st->sel_id, st->cur_override, FALSE, FALSE);
                intuition_redraw_all();
            }
            return;
        }
        /* Click showcase toggles Normal/Selected */
        if (ix >= 226 && ix < 600 && iy >= 28 && iy < 216) {
            st->show_selected = st->show_selected ? FALSE : TRUE;
            intuition_redraw_window(w);
            return;
        }
        /* Checkboxes */
        if (ix >= 226 && ix < 418 && iy >= 256 && iy < 276) {
            st->cur_override = st->cur_override ? FALSE : TRUE;
            (void)wb_apply_iconset_id(st->sel_id, st->cur_override, FALSE, FALSE);
            intuition_redraw_all();
            return;
        }
        if (ix >= 434 && ix < 596 && iy >= 256 && iy < 276) {
            g_wb_prefs.wb_borderless = g_wb_prefs.wb_borderless ? FALSE : TRUE;
            wb_desktop_apply_prefs();
            intuition_redraw_all();
            return;
        }
        return;
    }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { /* Save */
            (void)wb_apply_iconset_id(st->sel_id, st->cur_override, TRUE, TRUE);
            iconset_pref_close(w);
        } else if (g->GadgetID == 2) { /* Use */
            (void)wb_apply_iconset_id(st->sel_id, st->cur_override, TRUE, FALSE);
            iconset_pref_close(w);
        } else if (g->GadgetID == 3) { /* Cancel */
            g_wb_prefs.wb_borderless = st->orig_borderless;
            (void)wb_apply_iconset_id(st->orig_id, st->orig_override, FALSE, FALSE);
            iconset_pref_close(w);
        } else if (g->GadgetID == 4) { /* Normal/Selected toggle */
            st->show_selected = st->show_selected ? FALSE : TRUE;
            intuition_redraw_window(w);
        } else if (g->GadgetID == 5) { /* Match Theme */
            st->sel_id = iconset_for_theme_id(theme_get_active_id());
            (void)wb_apply_iconset_id(st->sel_id, st->cur_override, FALSE, FALSE);
            intuition_redraw_all();
        } else if (g->GadgetID == 6) { /* Rescan */
            (void)iconset_rescan_custom();
            intuition_redraw_window(w);
        }
    }
}

void wb_app_prefs_iconsets(void) {
    if (g_iconset_win) {
        if (g_iconset_win->IsIconified) UniconifyWindow(g_iconset_win);
        ActivateWindow(g_iconset_win);
        intuition_redraw_all();
        return;
    }
    (void)iconset_rescan_custom();
    iconset_pref_st_t *st = (iconset_pref_st_t *)wb_zalloc(sizeof(iconset_pref_st_t));
    if (!st) return;
    st->orig_id = st->sel_id = iconset_get_active_id();
    st->orig_override = st->cur_override = iconset_get_override();
    st->orig_borderless = g_wb_prefs.wb_borderless;
    st->show_selected = FALSE;

    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n4 = { 226, 304, 120, 22, (STRPTR)"Toggle State", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n5 = { 354, 304, 120, 22, (STRPTR)"Match Theme",  NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    struct NewGadget n6 = { 482, 304, 114, 22, (STRPTR)"Rescan",       NULL, 6, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n6, NULL);
    struct NewGadget n1 = { 12,  338, 120, 24, (STRPTR)"Save",         NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n1, NULL);
    struct NewGadget n2 = { 244, 338, 120, 24, (STRPTR)"Use",          NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct NewGadget n3 = { 476, 338, 120, 24, (STRPTR)"Cancel",       NULL, 3, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    st->glist = glist;

    struct TagItem wt[] = {
        { WA_Left, 150 }, { WA_Top, 70 }, { WA_Width, 620 }, { WA_Height, 392 },
        { WA_Title, (IPTR)"IconSets Preferences (AmI x64 v0.7)" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        g_iconset_win = w;
        w->OnRedraw = iconset_pref_draw;
        w->OnEvent = iconset_pref_ev;
        w->OnClose = iconset_pref_close;
    } else {
        FreeGadgets(glist);
        wb_free(st);
    }
    intuition_redraw_all();
}

/* ==================== ICONSET Shell CLI ==================== */
static void is_tok(const char **pp, char *out, int cap) {
    const char *p = *pp;
    int i = 0;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p == '"') {
        p++;
        while (*p && *p != '"' && i + 1 < cap) out[i++] = *p++;
        if (*p == '"') p++;
    } else {
        while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && i + 1 < cap) out[i++] = *p++;
    }
    out[i] = '\0';
    *pp = p;
}

int dcmd_iconset(const char *args) {
    extern void kcon_puts(const char *s);
    extern void kcon_printf(const char *fmt, ...);
    char sub[32], arg[64], opt1[32], opt2[32];
    const char *p = args ? args : "";
    sub[0] = arg[0] = opt1[0] = opt2[0] = '\0';
    is_tok(&p, sub, (int)sizeof(sub));
    is_tok(&p, arg, (int)sizeof(arg));
    is_tok(&p, opt1, (int)sizeof(opt1));
    is_tok(&p, opt2, (int)sizeof(opt2));

    if (!sub[0]) {
        wb_app_prefs_iconsets();
        return 0;
    }
    if (wb_stricmp(sub, "SHOW") == 0) {
        int cur = iconset_get_active_id();
        kcon_printf("Active icon set: [%d] %s (%s) override=%d borderless=%d\n",
                    cur, iconset_get_slug(cur), iconset_get_name(cur),
                    (int)iconset_get_override(), (int)g_wb_prefs.wb_borderless);
        kcon_printf("Pack path: %s/%s/\n", ICONSET_BASE_DIR, iconset_get_slug(cur));
        return 0;
    }
    if (wb_stricmp(sub, "LIST") == 0) {
        int cur = iconset_get_active_id();
        int n = iconset_count();
        kcon_printf("Available Icon Sets (%d):\n", n);
        for (int i = 0; i < n; i++) {
            kcon_printf("  %c [%2d] %-10s  %-24s  [%s]\n",
                        (i == cur ? '*' : ' '), i, iconset_get_slug(i), iconset_get_name(i),
                        iconset_is_custom(i) ? "Custom" : "Built-in");
        }
        return 0;
    }
    if (wb_stricmp(sub, "RESCAN") == 0) {
        int c = iconset_rescan_custom();
        kcon_printf("ICONSET: rescanned %s (%d custom pack(s), %d total)\n",
                    ICONSET_BASE_DIR, c, iconset_count());
        return 0;
    }
    if (wb_stricmp(sub, "MATCH") == 0) {
        BOOL save_perm = (wb_stricmp(arg, "SAVE") == 0);
        int id = iconset_for_theme_id(theme_get_active_id());
        if (wb_apply_iconset_id(id, g_override, TRUE, save_perm) != 0) {
            kcon_puts("ICONSET: failed to match theme.\n");
            return 20;
        }
        kcon_printf("ICONSET: matched theme -> [%d] %s (%s)%s\n",
                    id, iconset_get_name(id), iconset_get_slug(id), save_perm ? " [saved]" : "");
        return 0;
    }
    if (wb_stricmp(sub, "SET") == 0 && arg[0]) {
        int id = iconset_find_by_name(arg);
        BOOL save_perm = FALSE;
        if (id < 0) {
            kcon_printf("ICONSET: unknown icon set '%s'. Run ICONSET LIST.\n", arg);
            return 10;
        }
        if (wb_stricmp(opt1, "SAVE") == 0 || wb_stricmp(opt2, "SAVE") == 0) save_perm = TRUE;
        if (wb_stricmp(opt1, "BORDERLESS") == 0 || wb_stricmp(opt2, "BORDERLESS") == 0) g_wb_prefs.wb_borderless = TRUE;
        if (wb_stricmp(opt1, "FRAMED") == 0 || wb_stricmp(opt2, "FRAMED") == 0) g_wb_prefs.wb_borderless = FALSE;
        if (wb_apply_iconset_id(id, g_override, TRUE, save_perm) != 0) {
            kcon_puts("ICONSET: failed to apply icon set.\n");
            return 20;
        }
        kcon_printf("ICONSET: switched to [%d] %s (%s)%s\n",
                    id, iconset_get_name(id), iconset_get_slug(id), save_perm ? " [saved]" : "");
        return 0;
    }
    kcon_puts("Usage: ICONSET [LIST | SHOW | SET <slug|name|id> [SAVE] [BORDERLESS|FRAMED] | MATCH [SAVE] | RESCAN]\n");
    return 5;
}
#endif /* PFS3_FREESTANDING */
