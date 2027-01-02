/* Clean-room AmigaOS 3.1/3.2 Devices, Resources, System Libraries & ReAction Classes (.extrom)
 * Covers:
 *   - Device I/O: timer, clipboard, console, printer, scsi/trackdisk/ramdrive/pcblk,
 *                 serial, parallel, input, keyboard, gameport, audio, amiganet
 *   - Resources:  battclock, battmem, misc, potgo, ciaa/ciab, disk, filesysres, card
 *   - Libraries:  expansion, lowlevel, nonvolatile, realtime, translator,
 *                 colorwheel NDK ABI wrappers, and 16 OS 3.2 ReAction/BOOPSI classes
 */
#include "k68_kernel.h"
#include "devices/amiga_devices.h"
#include "intuition/classusr.h"
#include "libraries/locale.h"
#include "libraries/keymap.h"
#include "devices/ahi_api.h"
#include "devices/narrator_synth.h"
#include "rtg/rtg_api.h"
#include "k68_net.h"

/* ==================== Enhanced System-Wide Clipboard Engine ====================
 * 16 units (0..15), dynamic buffers up to 4 MiB, 64-entry history ring,
 * EA IFF-85 FTXT wrap/unwrap, MIME/content sniffing, pinning, deduplication,
 * sensitive auto-expiry, ignored apps, pause toggle, and ENVARC:Clipboard/ persistence. */
#define CLIP_PREFS_DIR  "/sys/Prefs/Env-Archive/Clipboard"
#define CLIP_PREFS_PATH "/sys/Prefs/Env-Archive/Clipboard/prefs.ini"
#define CLIP_HIST_PATH  "/sys/Prefs/Env-Archive/Clipboard/history.bin"

typedef struct sys_clip_unit {
    uint8_t *buf;
    ULONG    cap;
    ULONG    len;
    LONG     clip_id;
    uint32_t format;
    uint32_t flags;
    uint32_t timestamp;
    char     mime[32];
    char     source_app[32];
    char     preview[96];
} sys_clip_unit_t;

typedef struct sys_clip_hist_slot {
    BOOL     used;
    uint32_t entry_id;
    uint32_t unit;
    uint8_t *buf;
    ULONG    len;
    uint32_t format;
    uint32_t flags;
    uint32_t timestamp;
    uint32_t expires_sec;
    char     mime[32];
    char     source_app[32];
    char     preview[96];
} sys_clip_hist_slot_t;

static sys_clip_unit_t      g_clip_units[CLIP_MAX_UNITS];
static sys_clip_hist_slot_t g_clip_hist[CLIP_HIST_MAX];
static int                  g_clip_hist_cnt = 0;
static uint32_t             g_clip_next_id = 1U;
static struct SysClipPrefs  g_clip_prefs;
static BOOL                 g_clip_inited = FALSE;
static void               (*g_clip_hook)(int unit, const void *data, ULONG len) = NULL;

void sys_clip_set_hook(void (*fn)(int unit, const void *data, ULONG len)) {
    g_clip_hook = fn;
}

static uint32_t clip_now_sec(void) {
    return k68_rtc_now_sec();
}

static void clip_prefs_defaults(struct SysClipPrefs *p) {
    k68_memset(p, 0, sizeof(*p));
    p->enabled = 1U;
    p->max_history = 64U;
    p->max_item_kb = 1024U;
    p->default_unit = 0U;
    p->monitor_all_units = 1U;
    p->persist_history = 1U;
    p->dedupe = 1U;
    p->auto_ftxt_wrap = 0U;
    p->auto_ftxt_unwrap = 1U;
    p->strip_formatting = 0U;
    p->trim_whitespace = 0U;
    p->sync_posix_x11 = 1U;
    p->paused = 0U;
    p->clear_sensitive_sec = 0U;
    p->theme = 0U;
    k68_strncpy(p->hotkey, "ctrl alt v", sizeof(p->hotkey) - 1);
    k68_strncpy(p->ignored_apps, "Keychain,PasswordMgr", sizeof(p->ignored_apps) - 1);
}

static void clip_make_preview(const uint8_t *data, ULONG len, uint32_t fmt, char *out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!data || len == 0) return;
    if (fmt == CLIP_FMT_PNG) {
        k68_snprintf(out, cap, "[PNG Image %lu bytes]", (unsigned long)len);
        return;
    }
    if (fmt == CLIP_FMT_JPEG) {
        k68_snprintf(out, cap, "[JPEG Image %lu bytes]", (unsigned long)len);
        return;
    }
    if (fmt == CLIP_FMT_ILBM) {
        k68_snprintf(out, cap, "[IFF/ILBM Picture %lu bytes]", (unsigned long)len);
        return;
    }
    if (fmt == CLIP_FMT_AUDIO) {
        k68_snprintf(out, cap, "[Audio Clip %lu bytes]", (unsigned long)len);
        return;
    }
    if (fmt == CLIP_FMT_PDF) {
        k68_snprintf(out, cap, "[PDF Document %lu bytes]", (unsigned long)len);
        return;
    }
    if (fmt == CLIP_FMT_BINARY) {
        k68_snprintf(out, cap, "[Binary Data %lu bytes]", (unsigned long)len);
        return;
    }
    /* Skip FTXT header for preview if present */
    const uint8_t *p = data;
    ULONG plen = len;
    if (fmt == CLIP_FMT_FTXT && len >= 20U &&
        k68_memcmp(data, "FORM", 4) == 0 && k68_memcmp(data + 8, "FTXT", 4) == 0) {
        ULONG off = 12U;
        while (off + 8U <= len) {
            ULONG csz = ((ULONG)data[off + 4] << 24) | ((ULONG)data[off + 5] << 16) |
                        ((ULONG)data[off + 6] << 8) | (ULONG)data[off + 7];
            if (k68_memcmp(data + off, "CHRS", 4) == 0) {
                p = data + off + 8U;
                plen = (off + 8U + csz <= len) ? csz : (len - off - 8U);
                break;
            }
            off += 8U + csz + (csz & 1U);
        }
    }
    size_t oi = 0;
    for (ULONG i = 0; i < plen && oi + 1 < cap; i++) {
        uint8_t c = p[i];
        if (c == '\r' || c == '\n' || c == '\t') c = ' ';
        if (c == ' ' && oi > 0 && out[oi - 1] == ' ') continue;
        if (c < 0x20U || c > 0x7EU) c = '.';
        out[oi++] = (char)c;
    }
    while (oi > 0 && out[oi - 1] == ' ') oi--;
    out[oi] = '\0';
}

static uint32_t clip_detect_format(const uint8_t *data, ULONG len, char *mime_out, size_t mime_sz) {
    if (!data || len == 0) {
        if (mime_out && mime_sz) k68_strncpy(mime_out, "empty", mime_sz - 1);
        return CLIP_FMT_EMPTY;
    }
    if (len >= 12U && k68_memcmp(data, "FORM", 4) == 0) {
        if (k68_memcmp(data + 8, "FTXT", 4) == 0) {
            if (mime_out && mime_sz) k68_strncpy(mime_out, "application/x-iff-ftxt", mime_sz - 1);
            return CLIP_FMT_FTXT;
        }
        if (k68_memcmp(data + 8, "ILBM", 4) == 0 || k68_memcmp(data + 8, "ANIM", 4) == 0) {
            if (mime_out && mime_sz) k68_strncpy(mime_out, "image/x-ilbm", mime_sz - 1);
            return CLIP_FMT_ILBM;
        }
        if (k68_memcmp(data + 8, "8SVX", 4) == 0 || k68_memcmp(data + 8, "AIFF", 4) == 0) {
            if (mime_out && mime_sz) k68_strncpy(mime_out, "audio/x-8svx", mime_sz - 1);
            return CLIP_FMT_AUDIO;
        }
    }
    if (len >= 8U && data[0] == 0x89U && data[1] == 'P' && data[2] == 'N' && data[3] == 'G') {
        if (mime_out && mime_sz) k68_strncpy(mime_out, "image/png", mime_sz - 1);
        return CLIP_FMT_PNG;
    }
    if (len >= 3U && data[0] == 0xFFU && data[1] == 0xD8U && data[2] == 0xFFU) {
        if (mime_out && mime_sz) k68_strncpy(mime_out, "image/jpeg", mime_sz - 1);
        return CLIP_FMT_JPEG;
    }
    if (len >= 4U && k68_memcmp(data, "RIFF", 4) == 0) {
        if (mime_out && mime_sz) k68_strncpy(mime_out, "audio/wav", mime_sz - 1);
        return CLIP_FMT_AUDIO;
    }
    if (len >= 4U && k68_memcmp(data, "%PDF", 4) == 0) {
        if (mime_out && mime_sz) k68_strncpy(mime_out, "application/pdf", mime_sz - 1);
        return CLIP_FMT_PDF;
    }
    /* Check text vs binary */
    ULONG scan = (len < 256U) ? len : 256U;
    ULONG bad = 0U;
    for (ULONG i = 0; i < scan; i++) {
        uint8_t c = data[i];
        if (c == 0U) { bad = scan; break; }
        if (c < 0x09U || (c > 0x0DU && c < 0x20U)) bad++;
    }
    if (bad > scan / 8U) {
        if (mime_out && mime_sz) k68_strncpy(mime_out, "application/octet-stream", mime_sz - 1);
        return CLIP_FMT_BINARY;
    }
    /* HTML snippet check */
    if (len >= 6U) {
        ULONG hlen = (len < 128U) ? len : 128U;
        for (ULONG i = 0; i + 4U <= hlen; i++) {
            if (data[i] == '<' && (k68_strnicmp((const char *)data + i, "<html", 5) == 0 ||
                                   k68_strnicmp((const char *)data + i, "<div", 4) == 0 ||
                                   k68_strnicmp((const char *)data + i, "<p>", 3) == 0 ||
                                   k68_strnicmp((const char *)data + i, "<a ", 3) == 0 ||
                                   k68_strnicmp((const char *)data + i, "<body", 5) == 0 ||
                                   k68_strnicmp((const char *)data + i, "<span", 5) == 0)) {
                if (mime_out && mime_sz) k68_strncpy(mime_out, "text/html", mime_sz - 1);
                return CLIP_FMT_HTML;
            }
        }
    }
    /* File path / Amiga assign detection */
    if ((len >= 4U && data[0] == '/' && (k68_strnicmp((const char *)data, "/sys/", 5) == 0 ||
                                         k68_strnicmp((const char *)data, "/ram/", 5) == 0 ||
                                         k68_strnicmp((const char *)data, "/usr/", 5) == 0)) ||
        (len >= 4U && (k68_strnicmp((const char *)data, "SYS:", 4) == 0 ||
                       k68_strnicmp((const char *)data, "RAM:", 4) == 0 ||
                       k68_strnicmp((const char *)data, "DH0:", 4) == 0))) {
        if (mime_out && mime_sz) k68_strncpy(mime_out, "text/uri-list", mime_sz - 1);
        return CLIP_FMT_FILES;
    }
    if (mime_out && mime_sz) k68_strncpy(mime_out, "text/plain", mime_sz - 1);
    return CLIP_FMT_TEXT;
}

static ULONG clip_unwrap_ftxt(const uint8_t *src, ULONG len, uint8_t *dst, ULONG cap) {
    if (!src || len < 12U || !dst || cap == 0U) return 0U;
    if (k68_memcmp(src, "FORM", 4) != 0 || k68_memcmp(src + 8, "FTXT", 4) != 0) return 0U;
    ULONG off = 12U, out = 0U;
    while (off + 8U <= len && out < cap) {
        ULONG csz = ((ULONG)src[off + 4] << 24) | ((ULONG)src[off + 5] << 16) |
                    ((ULONG)src[off + 6] << 8) | (ULONG)src[off + 7];
        if (k68_memcmp(src + off, "CHRS", 4) == 0) {
            ULONG avail = (off + 8U + csz <= len) ? csz : (len - off - 8U);
            ULONG take = (avail < cap - out) ? avail : (cap - out);
            k68_memcpy(dst + out, src + off + 8U, take);
            out += take;
        }
        off += 8U + csz + (csz & 1U);
    }
    return out;
}

static uint8_t *clip_wrap_ftxt(const uint8_t *src, ULONG len, ULONG *out_len) {
    ULONG pad = len & 1U;
    ULONG total = 20U + len + pad;
    ULONG form_sz = 12U + len + pad;
    uint8_t *b = (uint8_t *)exec_alloc_mem(total, MEMF_PUBLIC);
    if (!b) return NULL;
    b[0] = 'F'; b[1] = 'O'; b[2] = 'R'; b[3] = 'M';
    b[4] = (uint8_t)(form_sz >> 24); b[5] = (uint8_t)(form_sz >> 16);
    b[6] = (uint8_t)(form_sz >> 8);  b[7] = (uint8_t)form_sz;
    b[8] = 'F'; b[9] = 'T'; b[10] = 'X'; b[11] = 'T';
    b[12] = 'C'; b[13] = 'H'; b[14] = 'R'; b[15] = 'S';
    b[16] = (uint8_t)(len >> 24); b[17] = (uint8_t)(len >> 16);
    b[18] = (uint8_t)(len >> 8);  b[19] = (uint8_t)len;
    k68_memcpy(b + 20, src, len);
    if (pad) b[20 + len] = 0;
    *out_len = total;
    return b;
}

static BOOL clip_is_ignored_app(const char *app) {
    if (!app || !app[0] || !g_clip_prefs.ignored_apps[0]) return FALSE;
    const char *p = g_clip_prefs.ignored_apps;
    size_t al = k68_strlen(app);
    while (*p) {
        while (*p == ' ' || *p == ',') p++;
        if (!*p) break;
        const char *s = p;
        while (*p && *p != ',') p++;
        size_t tl = (size_t)(p - s);
        while (tl > 0 && s[tl - 1] == ' ') tl--;
        if (tl == al && k68_strnicmp(s, app, tl) == 0) return TRUE;
    }
    return FALSE;
}

static void clip_sweep_expired(void) {
    uint32_t now = clip_now_sec();
    for (int i = 0; i < g_clip_hist_cnt; ) {
        sys_clip_hist_slot_t *s = &g_clip_hist[i];
        if (s->used && (s->flags & CLIPF_SENSITIVE) && s->expires_sec > 0U && now >= s->expires_sec) {
            if (s->buf && s->len > 0U) exec_free_mem(s->buf, s->len);
            for (int j = i; j + 1 < g_clip_hist_cnt; j++) g_clip_hist[j] = g_clip_hist[j + 1];
            k68_memset(&g_clip_hist[g_clip_hist_cnt - 1], 0, sizeof(g_clip_hist[0]));
            g_clip_hist_cnt--;
            continue;
        }
        i++;
    }
}

static void clip_hist_push_internal(int unit, const uint8_t *data, ULONG len, uint32_t fmt,
                                    const char *mime, uint32_t flags, const char *src_app, BOOL allow_dedupe) {
    if (!g_clip_prefs.enabled || g_clip_prefs.paused) return;
    if (flags & CLIPF_NO_HISTORY) return;
    if (!g_clip_prefs.monitor_all_units && unit != (int)g_clip_prefs.default_unit) return;
    if (clip_is_ignored_app(src_app)) return;
    if (!data || len == 0U) return;

    clip_sweep_expired();
    int max_h = (int)g_clip_prefs.max_history;
    if (max_h < 4) max_h = 4;
    if (max_h > CLIP_HIST_MAX) max_h = CLIP_HIST_MAX;

    /* Deduplication against existing history */
    if (allow_dedupe && g_clip_prefs.dedupe) {
        for (int i = 0; i < g_clip_hist_cnt; i++) {
            sys_clip_hist_slot_t *s = &g_clip_hist[i];
            if (s->used && s->len == len && s->buf && k68_memcmp(s->buf, data, len) == 0) {
                if (i == 0) {
                    s->timestamp = clip_now_sec();
                    return;
                }
                sys_clip_hist_slot_t keep = *s;
                keep.timestamp = clip_now_sec();
                for (int j = i; j > 0; j--) g_clip_hist[j] = g_clip_hist[j - 1];
                g_clip_hist[0] = keep;
                return;
            }
        }
    }

    /* Evict oldest unpinned entry if full */
    while (g_clip_hist_cnt >= max_h) {
        int ev = -1;
        for (int i = g_clip_hist_cnt - 1; i >= 0; i--) {
            if (!(g_clip_hist[i].flags & CLIPF_PINNED)) { ev = i; break; }
        }
        if (ev < 0) ev = g_clip_hist_cnt - 1;
        if (g_clip_hist[ev].buf && g_clip_hist[ev].len > 0U) {
            exec_free_mem(g_clip_hist[ev].buf, g_clip_hist[ev].len);
        }
        for (int j = ev; j + 1 < g_clip_hist_cnt; j++) g_clip_hist[j] = g_clip_hist[j + 1];
        k68_memset(&g_clip_hist[g_clip_hist_cnt - 1], 0, sizeof(g_clip_hist[0]));
        g_clip_hist_cnt--;
    }

    uint8_t *copy = (uint8_t *)exec_alloc_mem(len, MEMF_PUBLIC);
    if (!copy) return;
    k68_memcpy(copy, data, len);

    for (int j = g_clip_hist_cnt; j > 0; j--) g_clip_hist[j] = g_clip_hist[j - 1];
    g_clip_hist_cnt++;
    sys_clip_hist_slot_t *ns = &g_clip_hist[0];
    k68_memset(ns, 0, sizeof(*ns));
    ns->used = TRUE;
    ns->entry_id = g_clip_next_id++;
    ns->unit = (uint32_t)unit;
    ns->buf = copy;
    ns->len = len;
    ns->format = fmt;
    ns->flags = flags | ((fmt == CLIP_FMT_FTXT || fmt == CLIP_FMT_ILBM) ? CLIPF_IFF : 0U);
    ns->timestamp = clip_now_sec();
    if ((flags & CLIPF_SENSITIVE) && g_clip_prefs.clear_sensitive_sec > 0U) {
        ns->expires_sec = ns->timestamp + g_clip_prefs.clear_sensitive_sec;
    }
    if (mime) k68_strncpy(ns->mime, mime, sizeof(ns->mime) - 1);
    k68_strncpy(ns->source_app, (src_app && src_app[0]) ? src_app : "System", sizeof(ns->source_app) - 1);
    clip_make_preview(data, len, fmt, ns->preview, sizeof(ns->preview));
}

static void clip_seed_defaults(void) {
    static const char *const s_txt1 = "Welcome to AmI x64 OS Enhanced System Clipboard (16 units, up to 4 MiB, IFF FTXT + DataTypes)";
    static const char *const s_txt2 = "SYS:Tools/ClipManager  |  SYS:Prefs/Clipboard  |  CLIP:0..15";
    static const char *const s_html = "<div class=\"badge\"><b>AmI x64 Clipboard</b> supports <i>HTML</i>, FTXT, PNG &amp; WAV!</div>";
    static const char *const s_ftxt_body = "EA IFF-85 FTXT Clipboard Chunk (CHRS) shared with 68k apps!";

    ULONG blen = (ULONG)k68_strlen(s_ftxt_body);
    ULONG flen = 0U;
    uint8_t *fbuf = clip_wrap_ftxt((const uint8_t *)s_ftxt_body, blen, &flen);
    if (fbuf) {
        clip_hist_push_internal(1, fbuf, flen, CLIP_FMT_FTXT, "application/x-iff-ftxt", CLIPF_IFF, "iffparse", FALSE);
        exec_free_mem(fbuf, flen);
    }
    clip_hist_push_internal(0, (const uint8_t *)s_html, (ULONG)k68_strlen(s_html), CLIP_FMT_HTML, "text/html", 0U, "AmigaWeb", FALSE);
    clip_hist_push_internal(0, (const uint8_t *)s_txt2, (ULONG)k68_strlen(s_txt2), CLIP_FMT_FILES, "text/uri-list", CLIPF_PINNED, "Workbench", FALSE);
    (void)sys_clip_write_ex(0, 0, s_txt1, (ULONG)k68_strlen(s_txt1), 0U, "AmI x64 OS");
}

static void clip_load_prefs_disk(void) {
    uint8_t *raw = (uint8_t *)exec_alloc_mem(2048U, MEMF_PUBLIC | MEMF_CLEAR);
    if (!raw) return;
    uint32_t got = 0U;
    if (vfs_read_all(CLIP_PREFS_PATH, raw, 2047U, &got) == 0 && got > 0U) {
        raw[got] = '\0';
        char *p = (char *)raw;
        while (*p) {
            char line[200];
            size_t li = 0;
            while (*p && *p != '\n' && *p != '\r' && li + 1 < sizeof(line)) line[li++] = *p++;
            line[li] = '\0';
            while (*p == '\n' || *p == '\r') p++;
            if (!line[0] || line[0] == '#' || line[0] == '[') continue;
            char *eq = k68_strchr(line, '=');
            if (!eq) continue;
            *eq++ = '\0';
            uint32_t val = 0U;
            for (const char *vp = eq; *vp >= '0' && *vp <= '9'; vp++) {
                val = val * 10U + (uint32_t)(*vp - '0');
            }
            if (k68_strcmp(line, "enabled") == 0) g_clip_prefs.enabled = val ? 1U : 0U;
            else if (k68_strcmp(line, "max_history") == 0 && val >= 4U && val <= CLIP_HIST_MAX) g_clip_prefs.max_history = val;
            else if (k68_strcmp(line, "max_item_kb") == 0 && val >= 64U && val <= 4096U) g_clip_prefs.max_item_kb = val;
            else if (k68_strcmp(line, "default_unit") == 0 && val < CLIP_MAX_UNITS) g_clip_prefs.default_unit = val;
            else if (k68_strcmp(line, "monitor_all_units") == 0) g_clip_prefs.monitor_all_units = val ? 1U : 0U;
            else if (k68_strcmp(line, "persist_history") == 0) g_clip_prefs.persist_history = val ? 1U : 0U;
            else if (k68_strcmp(line, "dedupe") == 0) g_clip_prefs.dedupe = val ? 1U : 0U;
            else if (k68_strcmp(line, "auto_ftxt_wrap") == 0) g_clip_prefs.auto_ftxt_wrap = val ? 1U : 0U;
            else if (k68_strcmp(line, "auto_ftxt_unwrap") == 0) g_clip_prefs.auto_ftxt_unwrap = val ? 1U : 0U;
            else if (k68_strcmp(line, "strip_formatting") == 0) g_clip_prefs.strip_formatting = val ? 1U : 0U;
            else if (k68_strcmp(line, "trim_whitespace") == 0) g_clip_prefs.trim_whitespace = val ? 1U : 0U;
            else if (k68_strcmp(line, "sync_posix_x11") == 0) g_clip_prefs.sync_posix_x11 = val ? 1U : 0U;
            else if (k68_strcmp(line, "clear_sensitive_sec") == 0) g_clip_prefs.clear_sensitive_sec = val;
            else if (k68_strcmp(line, "theme") == 0 && val <= 2U) g_clip_prefs.theme = val;
            else if (k68_strcmp(line, "hotkey") == 0) k68_strncpy(g_clip_prefs.hotkey, eq, sizeof(g_clip_prefs.hotkey) - 1);
            else if (k68_strcmp(line, "ignored_apps") == 0) k68_strncpy(g_clip_prefs.ignored_apps, eq, sizeof(g_clip_prefs.ignored_apps) - 1);
        }
    }
    exec_free_mem(raw, 2048U);
}

static int clip_save_prefs_disk(void) {
    (void)vfs_mkdir("/sys/Prefs/Env-Archive");
    (void)vfs_mkdir(CLIP_PREFS_DIR);
    char *buf = (char *)exec_alloc_mem(1024U, MEMF_PUBLIC | MEMF_CLEAR);
    if (!buf) return -1;
    k68_snprintf(buf, 1024U,
                 "[clipboard]\n"
                 "enabled=%lu\nmax_history=%lu\nmax_item_kb=%lu\ndefault_unit=%lu\n"
                 "monitor_all_units=%lu\npersist_history=%lu\ndedupe=%lu\n"
                 "auto_ftxt_wrap=%lu\nauto_ftxt_unwrap=%lu\nstrip_formatting=%lu\n"
                 "trim_whitespace=%lu\nsync_posix_x11=%lu\nclear_sensitive_sec=%lu\n"
                 "theme=%lu\nhotkey=%s\nignored_apps=%s\n",
                 (unsigned long)g_clip_prefs.enabled,
                 (unsigned long)g_clip_prefs.max_history,
                 (unsigned long)g_clip_prefs.max_item_kb,
                 (unsigned long)g_clip_prefs.default_unit,
                 (unsigned long)g_clip_prefs.monitor_all_units,
                 (unsigned long)g_clip_prefs.persist_history,
                 (unsigned long)g_clip_prefs.dedupe,
                 (unsigned long)g_clip_prefs.auto_ftxt_wrap,
                 (unsigned long)g_clip_prefs.auto_ftxt_unwrap,
                 (unsigned long)g_clip_prefs.strip_formatting,
                 (unsigned long)g_clip_prefs.trim_whitespace,
                 (unsigned long)g_clip_prefs.sync_posix_x11,
                 (unsigned long)g_clip_prefs.clear_sensitive_sec,
                 (unsigned long)g_clip_prefs.theme,
                 g_clip_prefs.hotkey,
                 g_clip_prefs.ignored_apps);
    int rc = vfs_write_all(CLIP_PREFS_PATH, buf, (uint32_t)k68_strlen(buf));
    exec_free_mem(buf, 1024U);
    return rc;
}

int sys_clip_sync_disk(BOOL save) {
    if (!g_clip_inited) return -1;
    if (save) {
        (void)vfs_mkdir("/sys/Prefs/Env-Archive");
        (void)vfs_mkdir(CLIP_PREFS_DIR);
        /* Persist compact binary history (entries up to 32 KiB each, max 256 KiB total) */
        ULONG cap = 262144U;
        uint8_t *out = (uint8_t *)exec_alloc_mem(cap, MEMF_PUBLIC | MEMF_CLEAR);
        if (!out) return -1;
        ULONG pos = 8U;
        uint32_t saved = 0U;
        for (int i = g_clip_hist_cnt - 1; i >= 0; i--) {
            sys_clip_hist_slot_t *s = &g_clip_hist[i];
            if (!s->used || !s->buf || s->len == 0U || s->len > 32768U) continue;
            if ((s->flags & CLIPF_SENSITIVE) != 0U) continue;
            if (pos + 20U + 64U + s->len > cap) break;
            uint32_t hdr[5];
            hdr[0] = s->unit; hdr[1] = s->format; hdr[2] = s->flags; hdr[3] = s->timestamp; hdr[4] = s->len;
            k68_memcpy(out + pos, hdr, 20U); pos += 20U;
            k68_memcpy(out + pos, s->mime, 32U); pos += 32U;
            k68_memcpy(out + pos, s->source_app, 32U); pos += 32U;
            k68_memcpy(out + pos, s->buf, s->len); pos += s->len;
            saved++;
        }
        uint32_t magic = 0x434C5031U; /* CLP1 */
        k68_memcpy(out, &magic, 4U);
        k68_memcpy(out + 4U, &saved, 4U);
        int rc = vfs_write_all(CLIP_HIST_PATH, out, pos);
        exec_free_mem(out, cap);
        return rc;
    } else {
        uint8_t *raw = (uint8_t *)exec_alloc_mem(262144U, MEMF_PUBLIC | MEMF_CLEAR);
        if (!raw) return -1;
        uint32_t got = 0U;
        if (vfs_read_all(CLIP_HIST_PATH, raw, 262144U, &got) != 0 || got < 8U) {
            exec_free_mem(raw, 262144U);
            return -1;
        }
        uint32_t magic = 0U, cnt = 0U;
        k68_memcpy(&magic, raw, 4U);
        k68_memcpy(&cnt, raw + 4U, 4U);
        if (magic != 0x434C5031U) { exec_free_mem(raw, 262144U); return -1; }
        ULONG pos = 8U;
        for (uint32_t i = 0; i < cnt && pos + 84U <= got; i++) {
            uint32_t hdr[5];
            k68_memcpy(hdr, raw + pos, 20U); pos += 20U;
            char mime[32], src[32];
            k68_memcpy(mime, raw + pos, 32U); mime[31] = '\0'; pos += 32U;
            k68_memcpy(src, raw + pos, 32U); src[31] = '\0'; pos += 32U;
            if (pos + hdr[4] > got) break;
            clip_hist_push_internal((int)hdr[0], raw + pos, hdr[4], hdr[1], mime, hdr[2], src, TRUE);
            pos += hdr[4];
        }
        exec_free_mem(raw, 262144U);
        return 0;
    }
}

static void clip_ensure_init(void) {
    if (g_clip_inited) return;
    g_clip_inited = TRUE;
    k68_memset(g_clip_units, 0, sizeof(g_clip_units));
    k68_memset(g_clip_hist, 0, sizeof(g_clip_hist));
    g_clip_hist_cnt = 0;
    g_clip_next_id = 1U;
    clip_prefs_defaults(&g_clip_prefs);
    clip_load_prefs_disk();
    if (g_clip_prefs.persist_history) (void)sys_clip_sync_disk(FALSE);
    if (g_clip_hist_cnt == 0) clip_seed_defaults();
}

ULONG sys_clip_size(int unit) {
    clip_ensure_init();
    if (unit < 0 || unit >= CLIP_MAX_UNITS) return 0U;
    return g_clip_units[unit].len;
}

ULONG sys_clip_write_ex(int unit, ULONG offset, const void *data, ULONG len, ULONG flags, const char *source_app) {
    clip_ensure_init();
    if (unit < 0 || unit >= CLIP_MAX_UNITS || !data) return 0U;
    ULONG max_b = g_clip_prefs.max_item_kb * 1024U;
    if (max_b < 65536U) max_b = 65536U;
    if (max_b > CLIP_HARD_MAX_BYTES) max_b = CLIP_HARD_MAX_BYTES;
    if (offset >= max_b) return 0U;

    const uint8_t *wdata = (const uint8_t *)data;
    ULONG wlen = len;
    uint8_t *wrapped = NULL;
    if (offset == 0U && ((flags & CLIPF_WRAP_FTXT) || g_clip_prefs.auto_ftxt_wrap)) {
        char tmime[32];
        if (clip_detect_format(wdata, wlen, tmime, sizeof(tmime)) == CLIP_FMT_TEXT) {
            ULONG flen = 0U;
            wrapped = clip_wrap_ftxt(wdata, wlen, &flen);
            if (wrapped) { wdata = wrapped; wlen = flen; flags |= CLIPF_IFF; }
        }
    }
    if (offset + wlen > max_b) wlen = max_b - offset;

    sys_clip_unit_t *u = &g_clip_units[unit];
    ULONG need = offset + wlen;
    if (need > u->cap || !u->buf) {
        ULONG ncap = u->cap ? u->cap : 4096U;
        while (ncap < need && ncap < max_b) ncap <<= 1;
        if (ncap < need) ncap = need;
        if (ncap > max_b) ncap = max_b;
        uint8_t *nb = (uint8_t *)exec_alloc_mem(ncap, MEMF_PUBLIC | MEMF_CLEAR);
        if (!nb) {
            if (wrapped) exec_free_mem(wrapped, wlen);
            return 0U;
        }
        if (u->buf && offset > 0U && u->len > 0U) {
            ULONG cp = (u->len < offset) ? u->len : offset;
            k68_memcpy(nb, u->buf, cp);
        }
        if (u->buf && u->cap > 0U) exec_free_mem(u->buf, u->cap);
        u->buf = nb;
        u->cap = ncap;
    }

    if (wlen > 0U) k68_memcpy(u->buf + offset, wdata, wlen);
    if (offset == 0U) u->len = wlen;
    else if (offset + wlen > u->len) u->len = offset + wlen;
    if (wrapped) exec_free_mem(wrapped, wlen);

    u->clip_id++;
    u->timestamp = clip_now_sec();
    u->flags = flags;
    u->format = clip_detect_format(u->buf, u->len, u->mime, sizeof(u->mime));
    if (u->format == CLIP_FMT_FTXT || u->format == CLIP_FMT_ILBM) u->flags |= CLIPF_IFF;
    k68_strncpy(u->source_app, (source_app && source_app[0]) ? source_app : "System", sizeof(u->source_app) - 1);
    clip_make_preview(u->buf, u->len, u->format, u->preview, sizeof(u->preview));

    if (offset == 0U && u->len > 0U) {
        clip_hist_push_internal(unit, u->buf, u->len, u->format, u->mime, u->flags, u->source_app, TRUE);
    }
    if (g_clip_hook && wlen > 0U) g_clip_hook(unit, data, len);
    return wlen;
}

ULONG sys_clip_write(int unit, ULONG offset, const void *data, ULONG len) {
    return sys_clip_write_ex(unit, offset, data, len, 0U, "System");
}

ULONG sys_clip_read_ex(int unit, ULONG offset, void *data, ULONG len, ULONG flags, struct SysClipInfo *out_info) {
    clip_ensure_init();
    if (unit < 0 || unit >= CLIP_MAX_UNITS || !data) return 0U;
    sys_clip_unit_t *u = &g_clip_units[unit];
    if (out_info) (void)sys_clip_get_info(unit, out_info);
    if (!u->buf || u->len == 0U) return 0U;

    if (offset == 0U && u->format == CLIP_FMT_FTXT &&
        ((flags & CLIPF_UNWRAP_FTXT) || g_clip_prefs.auto_ftxt_unwrap)) {
        ULONG got = clip_unwrap_ftxt(u->buf, u->len, (uint8_t *)data, len);
        if (got > 0U) return got;
    }
    if (offset >= u->len) return 0U;
    ULONG n = len;
    if (offset + n > u->len) n = u->len - offset;
    k68_memcpy(data, u->buf + offset, n);
    return n;
}

ULONG sys_clip_read(int unit, ULONG offset, void *data, ULONG len) {
    return sys_clip_read_ex(unit, offset, data, len, 0U, NULL);
}

void sys_clip_clear(int unit) {
    clip_ensure_init();
    int lo = (unit < 0) ? 0 : unit;
    int hi = (unit < 0) ? (CLIP_MAX_UNITS - 1) : unit;
    if (lo >= CLIP_MAX_UNITS || hi < 0) return;
    for (int i = lo; i <= hi; i++) {
        g_clip_units[i].len = 0U;
        g_clip_units[i].format = CLIP_FMT_EMPTY;
        g_clip_units[i].flags = 0U;
        g_clip_units[i].clip_id++;
        g_clip_units[i].mime[0] = '\0';
        g_clip_units[i].preview[0] = '\0';
    }
}

int sys_clip_get_info(int unit, struct SysClipInfo *out) {
    clip_ensure_init();
    if (!out || unit < 0 || unit >= CLIP_MAX_UNITS) return -1;
    clip_sweep_expired();
    k68_memset(out, 0, sizeof(*out));
    sys_clip_unit_t *u = &g_clip_units[unit];
    out->unit = (uint32_t)unit;
    out->clip_id = (int32_t)u->clip_id;
    out->len = (uint32_t)u->len;
    out->format = u->format;
    out->flags = u->flags;
    out->timestamp = u->timestamp;
    out->hist_count = (uint32_t)g_clip_hist_cnt;
    out->paused = g_clip_prefs.paused;
    ULONG mem = 0U;
    for (int i = 0; i < CLIP_MAX_UNITS; i++) mem += g_clip_units[i].cap;
    for (int i = 0; i < g_clip_hist_cnt; i++) mem += g_clip_hist[i].len;
    out->total_mem_bytes = (uint32_t)mem;
    k68_strncpy(out->mime, u->mime, sizeof(out->mime) - 1);
    k68_strncpy(out->source_app, u->source_app, sizeof(out->source_app) - 1);
    k68_strncpy(out->preview, u->preview, sizeof(out->preview) - 1);
    return 0;
}

int sys_clip_hist_count(void) {
    clip_ensure_init();
    clip_sweep_expired();
    return g_clip_hist_cnt;
}

int sys_clip_hist_get_meta(int idx, struct SysClipHistEntry *out) {
    clip_ensure_init();
    clip_sweep_expired();
    if (!out || idx < 0 || idx >= g_clip_hist_cnt) return -1;
    sys_clip_hist_slot_t *s = &g_clip_hist[idx];
    k68_memset(out, 0, sizeof(*out));
    out->entry_id = s->entry_id;
    out->unit = s->unit;
    out->len = (uint32_t)s->len;
    out->format = s->format;
    out->flags = s->flags;
    out->timestamp = s->timestamp;
    out->expires_sec = s->expires_sec;
    k68_strncpy(out->mime, s->mime, sizeof(out->mime) - 1);
    k68_strncpy(out->source_app, s->source_app, sizeof(out->source_app) - 1);
    k68_strncpy(out->preview, s->preview, sizeof(out->preview) - 1);
    return 0;
}

static int clip_find_hist_idx(uint32_t entry_id) {
    for (int i = 0; i < g_clip_hist_cnt; i++) {
        if (g_clip_hist[i].used && g_clip_hist[i].entry_id == entry_id) return i;
    }
    return -1;
}

ULONG sys_clip_hist_read_data(uint32_t entry_id, void *dst, ULONG cap) {
    clip_ensure_init();
    int i = clip_find_hist_idx(entry_id);
    if (i < 0 || !dst || cap == 0U || !g_clip_hist[i].buf) return 0U;
    ULONG take = (g_clip_hist[i].len < cap) ? g_clip_hist[i].len : cap;
    k68_memcpy(dst, g_clip_hist[i].buf, take);
    return take;
}

int sys_clip_hist_activate(uint32_t entry_id, int target_unit) {
    clip_ensure_init();
    int i = clip_find_hist_idx(entry_id);
    if (i < 0 || !g_clip_hist[i].buf) return -1;
    if (target_unit < 0 || target_unit >= CLIP_MAX_UNITS) target_unit = (int)g_clip_prefs.default_unit;
    sys_clip_hist_slot_t *s = &g_clip_hist[i];
    (void)sys_clip_write_ex(target_unit, 0, s->buf, s->len, s->flags | CLIPF_NO_HISTORY, s->source_app);
    return 0;
}

int sys_clip_hist_set_pin(uint32_t entry_id, BOOL pinned) {
    clip_ensure_init();
    int i = clip_find_hist_idx(entry_id);
    if (i < 0) return -1;
    if (pinned) g_clip_hist[i].flags |= CLIPF_PINNED;
    else g_clip_hist[i].flags &= ~CLIPF_PINNED;
    return 0;
}

int sys_clip_hist_delete(int32_t entry_id) {
    clip_ensure_init();
    if (entry_id == -2) {
        for (int i = 0; i < g_clip_hist_cnt; i++) {
            if (g_clip_hist[i].buf && g_clip_hist[i].len > 0U) exec_free_mem(g_clip_hist[i].buf, g_clip_hist[i].len);
        }
        k68_memset(g_clip_hist, 0, sizeof(g_clip_hist));
        g_clip_hist_cnt = 0;
        return 0;
    }
    if (entry_id == -1) {
        for (int i = 0; i < g_clip_hist_cnt; ) {
            if (!(g_clip_hist[i].flags & CLIPF_PINNED)) {
                if (g_clip_hist[i].buf && g_clip_hist[i].len > 0U) exec_free_mem(g_clip_hist[i].buf, g_clip_hist[i].len);
                for (int j = i; j + 1 < g_clip_hist_cnt; j++) g_clip_hist[j] = g_clip_hist[j + 1];
                k68_memset(&g_clip_hist[g_clip_hist_cnt - 1], 0, sizeof(g_clip_hist[0]));
                g_clip_hist_cnt--;
                continue;
            }
            i++;
        }
        return 0;
    }
    int i = clip_find_hist_idx((uint32_t)entry_id);
    if (i < 0) return -1;
    if (g_clip_hist[i].buf && g_clip_hist[i].len > 0U) exec_free_mem(g_clip_hist[i].buf, g_clip_hist[i].len);
    for (int j = i; j + 1 < g_clip_hist_cnt; j++) g_clip_hist[j] = g_clip_hist[j + 1];
    k68_memset(&g_clip_hist[g_clip_hist_cnt - 1], 0, sizeof(g_clip_hist[0]));
    g_clip_hist_cnt--;
    return 0;
}

void sys_clip_get_prefs(struct SysClipPrefs *out) {
    clip_ensure_init();
    if (out) *out = g_clip_prefs;
}

int sys_clip_set_prefs(const struct SysClipPrefs *in, BOOL save_envarc) {
    clip_ensure_init();
    if (!in) return -1;
    g_clip_prefs = *in;
    if (g_clip_prefs.max_history < 4U) g_clip_prefs.max_history = 4U;
    if (g_clip_prefs.max_history > CLIP_HIST_MAX) g_clip_prefs.max_history = CLIP_HIST_MAX;
    if (g_clip_prefs.max_item_kb < 64U) g_clip_prefs.max_item_kb = 64U;
    if (g_clip_prefs.max_item_kb > 4096U) g_clip_prefs.max_item_kb = 4096U;
    if (g_clip_prefs.default_unit >= CLIP_MAX_UNITS) g_clip_prefs.default_unit = 0U;
    g_clip_prefs.hotkey[sizeof(g_clip_prefs.hotkey) - 1] = '\0';
    g_clip_prefs.ignored_apps[sizeof(g_clip_prefs.ignored_apps) - 1] = '\0';
    if (save_envarc) (void)clip_save_prefs_disk();
    return 0;
}

int sys_clip_format_status(char *out, size_t cap) {
    clip_ensure_init();
    if (!out || cap == 0) return -1;
    int used_units = 0;
    ULONG mem = 0U;
    for (int i = 0; i < CLIP_MAX_UNITS; i++) {
        if (g_clip_units[i].len > 0U) used_units++;
        mem += g_clip_units[i].cap;
    }
    for (int i = 0; i < g_clip_hist_cnt; i++) mem += g_clip_hist[i].len;
    k68_snprintf(out, cap,
                 "Clipboard:   AmI x64 Enhanced System Clipboard v47.2\n"
                 "Units:       %d/%d active (max %lu KiB/item)\n"
                 "History:     %d/%lu entries (%s)\n"
                 "MemoryUsed:  %lu bytes\n"
                 "AutoFTXT:    wrap=%lu unwrap=%lu dedupe=%lu persist=%lu\n"
                 "Hotkey:      %s\n"
                 "IgnoredApps: %s\n",
                 used_units, CLIP_MAX_UNITS, (unsigned long)g_clip_prefs.max_item_kb,
                 g_clip_hist_cnt, (unsigned long)g_clip_prefs.max_history,
                 g_clip_prefs.paused ? "Paused" : (g_clip_prefs.enabled ? "Active" : "Disabled"),
                 (unsigned long)mem,
                 (unsigned long)g_clip_prefs.auto_ftxt_wrap,
                 (unsigned long)g_clip_prefs.auto_ftxt_unwrap,
                 (unsigned long)g_clip_prefs.dedupe,
                 (unsigned long)g_clip_prefs.persist_history,
                 g_clip_prefs.hotkey,
                 g_clip_prefs.ignored_apps[0] ? g_clip_prefs.ignored_apps : "(none)");
    return 0;
}

/* ==================== timer.device LVOs (-42..-66) ==================== */
void timer_AddTime(struct k68_timeval *dest, const struct k68_timeval *src) {
    if (!dest || !src) return;
    dest->tv_secs += src->tv_secs;
    dest->tv_micro += src->tv_micro;
    if (dest->tv_micro >= 1000000U) {
        dest->tv_secs++;
        dest->tv_micro -= 1000000U;
    }
}

void timer_SubTime(struct k68_timeval *dest, const struct k68_timeval *src) {
    if (!dest || !src) return;
    if (dest->tv_micro < src->tv_micro) {
        dest->tv_secs--;
        dest->tv_micro += 1000000U;
    }
    dest->tv_micro -= src->tv_micro;
    dest->tv_secs  -= src->tv_secs;
}

LONG timer_CmpTime(const struct k68_timeval *dest, const struct k68_timeval *src) {
    if (!dest || !src) return 0;
    if (dest->tv_secs < src->tv_secs) return 1;
    if (dest->tv_secs > src->tv_secs) return -1;
    if (dest->tv_micro < src->tv_micro) return 1;
    if (dest->tv_micro > src->tv_micro) return -1;
    return 0;
}

ULONG timer_ReadEClock(struct EClockVal *dest) {
    ULONG ms = pv_r32(KPV_RTC_BASE + 0x08);
    uint64_t ticks = (uint64_t)ms * 715U;
    if (dest) {
        dest->ev_hi = (ULONG)(ticks >> 32);
        dest->ev_lo = (ULONG)(ticks & 0xFFFFFFFFU);
    }
    return 715909U; /* NTSC Amiga E-clock Hz */
}

static LONG g_timer_sec_offset = 0;

void timer_GetSysTime(struct k68_timeval *dest) {
    if (!dest) return;
    uint32_t unix_s = k68_rtc_now_sec();
    ULONG am = (unix_s > 252460800U) ? (unix_s - 252460800U) : unix_s;
    dest->tv_secs = (ULONG)((LONG)am + g_timer_sec_offset);
    dest->tv_micro = (pv_r32(KPV_RTC_BASE + 0x08) % 1000U) * 1000U;
}

/* ==================== console.device LVO (-48) ==================== */
LONG console_RawKeyConvert(APTR ie_p, STRPTR buf, LONG len, const struct KeyMap *km) {
    if (!ie_p || !buf || len <= 0) return 0;
    uint8_t *ie = (uint8_t *)ie_p;
    UWORD code = (UWORD)(((UWORD)ie[6] << 8) | ie[7]);
    UWORD qual = (UWORD)(((UWORD)ie[8] << 8) | ie[9]);
    return (LONG)MapRawKey(code, qual, buf, len, km);
}

/* ==================== NSD Query Helper (NDK 3.2R4 devices/newstyle.h) ==================== */
static LONG fill_nsd_query(struct IOStdReq *io, UWORD dev_type, UWORD sub_type, const UWORD *cmds) {
    if (!io->io_Data || io->io_Length < 16U) {
        io->io_Error = (BYTE)IOERR_BADLENGTH;
        return IOERR_BADLENGTH;
    }
    uint8_t *q = (uint8_t *)io->io_Data;
    k68_memset(q, 0, 16);
    fs_wr32be(q + 0,  0U);                               /* nsdqr_DevQueryFormat = 0 */
    fs_wr32be(q + 4,  16U);                              /* nsdqr_SizeAvailable = 16 */
    fs_wr16be(q + 8,  dev_type);                         /* nsdqr_DeviceType */
    fs_wr16be(q + 10, sub_type);                         /* nsdqr_DeviceSubType */
    fs_wr32be(q + 12, (uint32_t)(uintptr_t)cmds);        /* nsdqr_SupportedCommands */
    io->io_Actual = 16U;
    return 0;
}

static int is_64bit_blk_cmd(UWORD cmd) {
    return (cmd == TD_READ64 || cmd == TD_WRITE64 || cmd == TD_SEEK64 || cmd == TD_FORMAT64 ||
            cmd == NSCMD_TD_READ64 || cmd == NSCMD_TD_WRITE64 ||
            cmd == NSCMD_TD_SEEK64 || cmd == NSCMD_TD_FORMAT64);
}
static int is_etd_cmd(UWORD cmd) {
    /* TDF_EXTCOM is bit 15 (0x8000), while NSD64 commands are 0xC000..0xC003 (bits 15&14 set). */
    return ((cmd & 0xC000U) == 0x8000U);
}

/* ==================== Central Exec Device I/O Dispatcher ==================== */
static uint8_t g_ramdrive_buf[65536];
static uint8_t g_mfm_buf[65536];
extern ULONG card_CardChangeCount(void);
extern int hmem_rad_unit0_rw(bool is_write, uint64_t byte_off, void *buf, uint32_t len, uint32_t *out_done);
extern uint64_t hmem_rad_unit0_size(void);

static uint8_t g_port_bounce[256];
static ULONG pv_port_xfer(uint32_t base, uint8_t is_prn, int is_rd, void *buf, ULONG len) {
    if (!buf || !len) return 0;
    uint8_t *p = (uint8_t *)buf;
    uint32_t off = is_prn ? 0x08U : KPV_USBSER_BUF_PA;
    if (is_rd) {
        ULONG want = (len > 256U) ? 256U : len;
        pv_w32(base + off, (uint32_t)(uintptr_t)g_port_bounce);
        pv_w32(base + off + 4U, want);
        pv_w32(base + (is_prn ? 0x10U : KPV_USBSER_CMD), is_prn ? 5U : 2U);
        ULONG got = pv_r32(base + (is_prn ? 0x1CU : KPV_USBSER_RES));
        if ((LONG)got <= 0) return 0;
        if (got > want) got = want;
        k68_memcpy(p, g_port_bounce, got);
        return got;
    }
    ULONG done = 0;
    while (done < len) {
        ULONG ch = len - done;
        if (ch > 256U) ch = 256U;
        k68_memcpy(g_port_bounce, p + done, ch);
        pv_w32(base + off, (uint32_t)(uintptr_t)g_port_bounce);
        pv_w32(base + off + 4U, ch);
        pv_w32(base + (is_prn ? 0x10U : KPV_USBSER_CMD), 1U);
        done += ch;
    }
    return len;
}

static void write_geometry(uint8_t *g, uint32_t sec_sz, uint32_t tot_sec,
                           uint32_t cyls, uint32_t heads, uint32_t spt,
                           uint8_t dev_type, uint8_t flags) {
    k68_memset(g, 0, 32);
    fs_wr32be(g + 0,  sec_sz);       /* dg_SectorSize */
    fs_wr32be(g + 4,  tot_sec);      /* dg_TotalSectors */
    fs_wr32be(g + 8,  cyls);         /* dg_Cylinders */
    fs_wr32be(g + 12, heads * spt);  /* dg_CylSectors */
    fs_wr32be(g + 16, heads);        /* dg_Heads */
    fs_wr32be(g + 20, spt);          /* dg_TrackSectors */
    fs_wr32be(g + 24, MEMF_PUBLIC);  /* dg_BufMemType */
    g[28] = dev_type;                /* dg_DeviceType (0=DG_DIRECT_ACCESS, 5=DG_CDROM) */
    g[29] = flags;                   /* dg_Flags (1=DGF_REMOVABLE) */
}

/* ==================== audio.device Spec-Compliant Channel Manager ==================== */
#define AUDIO_MAX_CHANS   4
#define AUDIO_MAX_WAITERS 8

static struct {
    UWORD key[AUDIO_MAX_CHANS];
    BYTE  prec[AUDIO_MAX_CHANS];
    UWORD per[AUDIO_MAX_CHANS];
    UWORD vol[AUDIO_MAX_CHANS];
    UBYTE stopped[AUDIO_MAX_CHANS];
    UBYTE locked_sync_mask;
    struct IORequest *lock_req[AUDIO_MAX_CHANS];
    struct IORequest *last_write[AUDIO_MAX_CHANS];
    UWORD next_key;
    struct IORequest *waiters[AUDIO_MAX_WAITERS];
} g_aud = {
    .key = { 0, 0, 0, 0 },
    .prec = { ADALLOC_MINPREC, ADALLOC_MINPREC, ADALLOC_MINPREC, ADALLOC_MINPREC },
    .per = { 322, 322, 322, 322 },
    .vol = { 64, 64, 64, 64 },
    .stopped = { 0, 0, 0, 0 },
    .locked_sync_mask = 0,
    .lock_req = { NULL, NULL, NULL, NULL },
    .last_write = { NULL, NULL, NULL, NULL },
    .next_key = 1,
    .waiters = { NULL }
};

static UWORD audio_alloc_key(void) {
    for (ULONG tries = 0; tries < 65535U; tries++) {
        UWORD k = g_aud.next_key++;
        if (g_aud.next_key == 0U) g_aud.next_key = 1U;
        if (k == 0U) continue;
        int used = 0;
        for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
            if (g_aud.key[c] == k) { used = 1; break; }
        }
        if (!used) return k;
    }
    return 1U;
}

static void audio_stop_chan(int c) {
    pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG0, (ULONG)(1U << c));
    pv_w32(KPV_CHIPSET_BASE + KPV_CS_CMD, 7U);
}

static void audio_reply_req(struct IORequest *ior, LONG err) {
    if (!ior) return;
    ior->io_Error = (BYTE)err;
    ior->io_Flags &= (UBYTE)~IOF_QUICK;
    ior->io_Message.mn_Node.ln_Type = NT_REPLYMSG;
    if (ior->io_Message.mn_ReplyPort) {
        exec_reply_msg(&ior->io_Message);
    }
}

static void audio_detach_and_reply_lock(struct IORequest *lr, LONG err) {
    if (!lr) return;
    for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
        if (g_aud.lock_req[c] == lr) g_aud.lock_req[c] = NULL;
    }
    audio_reply_req(lr, err);
}

static void audio_release_lock_chan(int c) {
    struct IORequest *lr = g_aud.lock_req[c];
    if (!lr) return;
    g_aud.lock_req[c] = NULL;
    for (int i = 0; i < AUDIO_MAX_CHANS; i++) {
        if (g_aud.lock_req[i] == lr) return;
    }
    audio_reply_req(lr, 0);
}

static LONG audio_try_allocate(struct IORequest *ior, int allow_queue, int is_waiter) {
    const UBYTE *raw = (const UBYTE *)ior;
    UBYTE *raw_rw = (UBYTE *)ior;
    UWORD mn_len = ior->io_Message.mn_Length;
    int len_ok_key = (mn_len == 0U || mn_len >= 34U);
    int len_ok_map = (mn_len == 0U || mn_len >= 42U);
    UWORD caller_key = len_ok_key ? fs_rd16be(raw + 32) : 0U;
    BYTE req_prec = ior->io_Message.mn_Node.ln_Pri;
    const UBYTE *maps = len_ok_map ? (const UBYTE *)(uintptr_t)fs_rd32be(raw + 34) : NULL;
    ULONG nmaps = len_ok_map ? fs_rd32be(raw + 38) : 0U;

    int found = 0;
    UBYTE mask = 0;

    if (!maps || nmaps == 0U) {
        found = 1;
        mask = 0;
    } else {
        /* Pass 1: free or already owned by caller_key (no stealing) */
        for (ULONG i = 0; i < nmaps; i++) {
            UBYTE m = (UBYTE)(maps[i] & 0x0FU);
            if (m == 0U) { found = 1; mask = 0; break; }
            int ok = 1;
            for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
                if ((m & (1U << c)) &&
                    !(g_aud.key[c] == 0U || (caller_key != 0U && g_aud.key[c] == caller_key))) {
                    ok = 0;
                    break;
                }
            }
            if (ok) { found = 1; mask = m; break; }
        }
        /* Pass 2: steal unlocked lower-precedence channels (minimize max victim prec) */
        if (!found) {
            int best_max_prec = 1000;
            for (ULONG i = 0; i < nmaps; i++) {
                UBYTE m = (UBYTE)(maps[i] & 0x0FU);
                if (m == 0U) continue;
                int ok = 1;
                int max_p = -1000;
                for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
                    if (!(m & (1U << c))) continue;
                    if (g_aud.key[c] == 0U || (caller_key != 0U && g_aud.key[c] == caller_key)) continue;
                    if (g_aud.lock_req[c] != NULL || (g_aud.locked_sync_mask & (1U << c)) ||
                        g_aud.prec[c] >= req_prec) {
                        ok = 0;
                        break;
                    }
                    if ((int)g_aud.prec[c] > max_p) max_p = (int)g_aud.prec[c];
                }
                if (ok && max_p < best_max_prec) {
                    best_max_prec = max_p;
                    mask = m;
                    found = 1;
                }
            }
        }
        /* Pass 3: notify async ADCMD_LOCK holders of lower-precedence steal attempt */
        if (!found && !is_waiter) {
            UBYTE notify_mask = 0;
            for (ULONG i = 0; i < nmaps; i++) {
                UBYTE m = (UBYTE)(maps[i] & 0x0FU);
                if (m == 0U) continue;
                int ok = 1;
                UBYTE lk_m = 0;
                for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
                    if (!(m & (1U << c))) continue;
                    if (g_aud.key[c] == 0U || (caller_key != 0U && g_aud.key[c] == caller_key)) continue;
                    if (g_aud.lock_req[c] != NULL && g_aud.prec[c] < req_prec) {
                        lk_m |= (UBYTE)(1U << c);
                    } else if (g_aud.lock_req[c] == NULL && !(g_aud.locked_sync_mask & (1U << c)) &&
                               g_aud.prec[c] < req_prec) {
                        continue;
                    } else {
                        ok = 0;
                        break;
                    }
                }
                if (ok && lk_m != 0U) {
                    notify_mask |= lk_m;
                }
            }
            for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
                if ((notify_mask & (1U << c)) && g_aud.lock_req[c] != NULL) {
                    audio_detach_and_reply_lock(g_aud.lock_req[c], ADIOERR_CHANNELSTOLEN);
                }
            }
        }
    }

    if (found) {
        UWORD key = caller_key ? caller_key : audio_alloc_key();
        for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
            if (!(mask & (1U << c))) continue;
            if (g_aud.key[c] != 0U && g_aud.key[c] != key) {
                audio_stop_chan(c);
                g_aud.last_write[c] = NULL;
            }
            g_aud.key[c] = key;
            g_aud.prec[c] = req_prec;
            g_aud.stopped[c] = 0;
            if (g_aud.per[c] == 0U) g_aud.per[c] = 322U;
            if (g_aud.vol[c] == 0U) g_aud.vol[c] = 64U;
        }
        ior->io_Unit = (struct Unit *)(uintptr_t)mask;
        if (len_ok_key) fs_wr16be(raw_rw + 32, key);
        ior->io_Error = 0;
        return 0;
    }

    if (allow_queue && !(ior->io_Flags & ADIOF_NOWAIT) && !(ior->io_Flags & IOF_QUICK) &&
        ior->io_Message.mn_ReplyPort != NULL) {
        for (int i = 0; i < AUDIO_MAX_WAITERS; i++) {
            if (g_aud.waiters[i] == NULL) {
                g_aud.waiters[i] = ior;
                ior->io_Flags &= (UBYTE)~IOF_QUICK;
                ior->io_Message.mn_Node.ln_Type = NT_MESSAGE;
                ior->io_Error = 0;
                return 0;
            }
        }
    }
    if (!is_waiter) {
        ior->io_Unit = NULL;
        ior->io_Error = (BYTE)ADIOERR_ALLOCFAILED;
    }
    return ADIOERR_ALLOCFAILED;
}

static void audio_service_waiters(void) {
    for (;;) {
        int best_idx = -1;
        int best_pri = -1000;
        for (int i = 0; i < AUDIO_MAX_WAITERS; i++) {
            struct IORequest *w = g_aud.waiters[i];
            if (!w) continue;
            if ((int)w->io_Message.mn_Node.ln_Pri > best_pri) {
                /* Probe eligibility without mutating other waiters on failure */
                best_pri = (int)w->io_Message.mn_Node.ln_Pri;
                best_idx = i;
            }
        }
        if (best_idx < 0) break;
        int woke = 0;
        /* Try all waiters in descending priority order */
        UBYTE tried[AUDIO_MAX_WAITERS] = { 0 };
        for (;;) {
            int idx = -1;
            int pri = -1000;
            for (int i = 0; i < AUDIO_MAX_WAITERS; i++) {
                if (tried[i] || !g_aud.waiters[i]) continue;
                int p = (int)g_aud.waiters[i]->io_Message.mn_Node.ln_Pri;
                if (p > pri) { pri = p; idx = i; }
            }
            if (idx < 0) break;
            tried[idx] = 1;
            struct IORequest *w = g_aud.waiters[idx];
            if (audio_try_allocate(w, 0, 1) == 0) {
                g_aud.waiters[idx] = NULL;
                audio_reply_req(w, 0);
                woke = 1;
                break;
            }
        }
        if (!woke) break;
    }
}

static void audio_free_channels(struct IORequest *ior, int clear_unit) {
    if (!ior) return;
    const UBYTE *raw = (const UBYTE *)ior;
    UWORD mn_len = ior->io_Message.mn_Length;
    UBYTE mask = (UBYTE)((uintptr_t)ior->io_Unit & 0x0FU);
    UWORD key = (mn_len == 0U || mn_len >= 34U) ? fs_rd16be(raw + 32) : 0U;
    if (key != 0U && mask != 0U) {
        for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
            if ((mask & (1U << c)) && g_aud.key[c] == key) {
                audio_stop_chan(c);
                g_aud.key[c] = 0U;
                g_aud.prec[c] = ADALLOC_MINPREC;
                g_aud.stopped[c] = 0U;
                g_aud.locked_sync_mask &= (UBYTE)~(1U << c);
                g_aud.last_write[c] = NULL;
                audio_release_lock_chan(c);
            }
        }
    }
    if (clear_unit) ior->io_Unit = NULL;
    audio_service_waiters();
}

static UBYTE audio_owned_mask(const struct IORequest *ior) {
    if (!ior) return 0;
    const UBYTE *raw = (const UBYTE *)ior;
    UWORD mn_len = ior->io_Message.mn_Length;
    UBYTE mask = (UBYTE)((uintptr_t)ior->io_Unit & 0x0FU);
    UWORD key = (mn_len == 0U || mn_len >= 34U) ? fs_rd16be(raw + 32) : 0U;
    if (key == 0U || mask == 0U) return 0;
    UBYTE owned = 0;
    for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
        if ((mask & (1U << c)) && g_aud.key[c] == key) owned |= (UBYTE)(1U << c);
    }
    return owned;
}

void audio_dev_close(struct IORequest *ior) {
    audio_free_channels(ior, 0);
}

LONG audio_dev_abort_io(struct IORequest *ior) {
    if (!ior) return 0;
    for (int i = 0; i < AUDIO_MAX_WAITERS; i++) {
        if (g_aud.waiters[i] == ior) {
            g_aud.waiters[i] = NULL;
            audio_reply_req(ior, IOERR_ABORTED);
            return 0;
        }
    }
    for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
        if (g_aud.lock_req[c] == ior) {
            audio_detach_and_reply_lock(ior, IOERR_ABORTED);
            audio_service_waiters();
            return 0;
        }
    }
    return 0;
}

/* ==================== Heap-Backed Exec Device & Unit Registry ==================== */
#define MAX_DEV_UNIT_SLOTS 64
#define UKIND_GEN  1U
#define UKIND_TDU  2U
#define UKIND_CLIP 3U
#define UKIND_CON  4U
#define UKIND_PRN  5U

typedef struct {
    struct Device *dev;
    APTR           ptr;
    ULONG          unit_num;
    ULONG          kind;
} dev_unit_slot_t;

static dev_unit_slot_t g_dev_units[MAX_DEV_UNIT_SLOTS];
static struct NDKKeyMap g_con_def_km_struct;

typedef struct {
    struct ClipboardUnitPartial cu;
    ULONG open_cnt;
} clip_unit_wrap_t;

static int is_trackdisk_family(const char *devName) {
    return (k68_stricmp(devName, "trackdisk.device") == 0 ||
            k68_stricmp(devName, "scsi.device") == 0 ||
            k68_stricmp(devName, "pcblk.device") == 0 ||
            k68_stricmp(devName, "ahci.device") == 0 ||
            k68_stricmp(devName, "nvme.device") == 0 ||
            k68_stricmp(devName, "usbscsi.device") == 0 ||
            k68_stricmp(devName, "ramdrive.device") == 0 ||
            k68_stricmp(devName, "trackfile.device") == 0 ||
            k68_stricmp(devName, "cd.device") == 0 ||
            k68_stricmp(devName, "mfm.device") == 0 ||
            k68_stricmp(devName, "carddisk.device") == 0);
}

static dev_unit_slot_t *dev_unit_find_ptr(const void *ptr) {
    if (!ptr) return NULL;
    for (int i = 0; i < MAX_DEV_UNIT_SLOTS; i++) {
        if (g_dev_units[i].ptr == ptr) return &g_dev_units[i];
    }
    return NULL;
}

static dev_unit_slot_t *dev_unit_find(struct Device *dev, ULONG unitNum) {
    for (int i = 0; i < MAX_DEV_UNIT_SLOTS; i++) {
        if (g_dev_units[i].ptr && g_dev_units[i].dev == dev && g_dev_units[i].unit_num == unitNum) {
            return &g_dev_units[i];
        }
    }
    return NULL;
}

ULONG sys_dev_unit_num(const struct Unit *u) {
    if (!u) return 0U;
    if ((uintptr_t)u < 0x1000UL) return (ULONG)(uintptr_t)u;
    const dev_unit_slot_t *s = dev_unit_find_ptr(u);
    return s ? s->unit_num : 0U;
}

static void td_sync_unit_counter(struct Unit *u, ULONG chgnum) {
    const dev_unit_slot_t *s = dev_unit_find_ptr(u);
    if (s && s->kind == UKIND_TDU && u) {
        ((struct TDU_PublicUnit *)u)->tdu_Counter = chgnum;
    }
}

void sys_dev_init_base(const char *devName, struct Device *dev) {
    if (!devName || !dev) return;
    if (k68_stricmp(devName, "printer.device") == 0) {
        struct PrinterData *pd = (struct PrinterData *)dev;
        pd->pd_Device.dd_ExecBase = g_sysbase;
        pd->pd_Device.dd_NumCommands = 22U;
        pd->pd_Unit.mp_Node.ln_Type = NT_MSGPORT;
        pd->pd_Unit.mp_Node.ln_Name = (char *)"printer.unit";
        exec_new_list(&pd->pd_Unit.mp_MsgList, NT_MESSAGE);
        struct PrinterSegment *seg = (struct PrinterSegment *)exec_alloc_mem(sizeof(struct PrinterSegment), MEMF_PUBLIC | MEMF_CLEAR);
        if (seg) {
            seg->ps_runAlert = 0x70004E75U; /* MOVEQ #0,D0 ; RTS */
            seg->ps_Version = 47U;
            seg->ps_Revision = 2U;
            seg->ps_PED.ped_PrinterName = (char *)"AmI x64 PDF/PostScript";
            seg->ps_PED.ped_PrinterClass = (UBYTE)(PPC_COLORGFX | PPCF_EXTENDED);
            seg->ps_PED.ped_ColorClass = (UBYTE)PCC_YMCB;
            seg->ps_PED.ped_MaxColumns = 80U;
            seg->ps_PED.ped_NumCharSets = 1U;
            seg->ps_PED.ped_NumRows = 24U;
            seg->ps_PED.ped_MaxXDots = 2400U;
            seg->ps_PED.ped_MaxYDots = 3300U;
            seg->ps_PED.ped_XDotsInch = 300U;
            seg->ps_PED.ped_YDotsInch = 300U;
            seg->ps_PED.ped_TimeoutSecs = 30;
            pd->pd_SegmentData = seg;
        }
        pd->pd_PrinterType = 0U;
        pd->pd_DriverName = (char *)"PDF/PostScript";
        pd->pd_UnitNumber = 0U;
        UBYTE *pr = pd->pd_Preferences;
        k68_memset(pr, 0, sizeof(pd->pd_Preferences));
        k68_strcpy((char *)(pr + 128), "Generic");
        fs_wr16be(pr + 158, 0U);      /* PrintPitch = PICA */
        fs_wr16be(pr + 160, 0x0100U); /* PrintQuality = LETTER */
        fs_wr16be(pr + 162, 0U);      /* PrintSpacing = SIX_LPI */
        fs_wr16be(pr + 164, 1U);      /* PrintLeftMargin */
        fs_wr16be(pr + 166, 80U);     /* PrintRightMargin */
        fs_wr16be(pr + 168, 0U);      /* PrintImage = IMAGE_POSITIVE */
        fs_wr16be(pr + 170, 0U);      /* PrintAspect = ASPECT_HORIZ */
        fs_wr16be(pr + 172, 2U);      /* PrintShade = SHADE_COLOR */
        pr[174] = 7U;                 /* PrintThreshold */
        fs_wr16be(pr + 176, 0x0080U); /* PaperSize = US_LETTER */
        fs_wr16be(pr + 178, 66U);     /* PaperLength */
        fs_wr16be(pr + 180, 0x0080U); /* PaperType = SINGLE */
        fs_wr16be(pr + 218, 0x0002U); /* PrintFlags = BOUNDED_DIMENSIONS */
        fs_wr16be(pr + 220, 80U);     /* PrintMaxWidth */
        fs_wr16be(pr + 222, 100U);    /* PrintMaxHeight */
        pr[224] = 1U;                 /* PrintDensity */
        pr[225] = 0U;                 /* PrintXOffset */
    }
}

static void dev_init_ior_defaults(const char *devName, struct IORequest *ior, ULONG flags) {
    UWORD mn_len = ior->io_Message.mn_Length;
    UBYTE *raw = (UBYTE *)ior;
    if (k68_stricmp(devName, "serial.device") == 0 ||
        k68_stricmp(devName, "nullmodem.device") == 0 ||
        k68_stricmp(devName, "telser.device") == 0) {
        if (mn_len >= 82U) {
            if (fs_rd32be(raw + 48) == 0U) fs_wr32be(raw + 48, SER_DEFAULT_CTLCHAR);
            if (fs_rd32be(raw + 52) == 0U) fs_wr32be(raw + 52, 512U);
            if (fs_rd32be(raw + 60) == 0U) fs_wr32be(raw + 60, 9600U);
            if (fs_rd32be(raw + 64) == 0U) fs_wr32be(raw + 64, 250000U);
            if (raw[76] == 0U) raw[76] = 8U;
            if (raw[77] == 0U) raw[77] = 8U;
            if (raw[78] == 0U) raw[78] = 1U;
            raw[79] |= (UBYTE)(flags & 0xFFU);
            raw[80] = 0U; raw[81] = 0U;
        }
    } else if (k68_stricmp(devName, "parallel.device") == 0) {
        if (mn_len >= 62U) {
            raw[52] = 0U;
            raw[53] |= (UBYTE)(flags & 0xFFU);
        }
    } else if (k68_stricmp(devName, "narrator.device") == 0) {
        if (mn_len >= 88U) {
            if (fs_rd16be(raw + 48) == 0U) fs_wr16be(raw + 48, DEFRATE);
            if (fs_rd16be(raw + 50) == 0U) fs_wr16be(raw + 50, DEFPITCH);
            if (fs_rd16be(raw + 62) == 0U) fs_wr16be(raw + 62, DEFVOL);
            if (fs_rd16be(raw + 64) == 0U) fs_wr16be(raw + 64, DEFFREQ);
            if (raw[70] == 0U) raw[70] = (UBYTE)DEFF0ENTHUS;
            if (raw[78] == 0U) raw[78] = (UBYTE)DEFARTIC;
            if (raw[86] == 0U) raw[86] = (UBYTE)DEFPRIORITY;
        }
    }
}

LONG sys_dev_open_unit(const char *devName, struct Device *dev, ULONG unitNum, struct IORequest *ior, ULONG flags) {
    if (!devName || !dev || !ior) return IOERR_OPENFAIL;
    if (k68_stricmp(devName, "timer.device") == 0 && unitNum > UNIT_WAITECLOCK) {
        return IOERR_OPENFAIL;
    }
    if (k68_stricmp(devName, "gameport.device") == 0 && unitNum >= 2U) {
        return IOERR_OPENFAIL;
    }
    if (k68_stricmp(devName, "printer.device") == 0) {
        struct PrinterData *pd = (struct PrinterData *)dev;
        ior->io_Unit = (struct Unit *)&pd->pd_Unit;
        pd->pd_UnitNumber = unitNum;
        /* NOTE: Never write unit_OpenCnt at offset +36 of pd_Unit (it overlaps pd_PrinterSegment!). */
        return 0;
    }
    if (k68_stricmp(devName, "console.device") == 0) {
        if ((LONG)unitNum == CONU_LIBRARY) {
            ior->io_Unit = NULL;
            return 0;
        }
        struct ConUnit *cu = (struct ConUnit *)exec_alloc_mem(sizeof(struct ConUnit), MEMF_PUBLIC | MEMF_CLEAR);
        if (!cu) return IOERR_OPENFAIL;
        cu->cu_MP.mp_Node.ln_Type = NT_MSGPORT;
        cu->cu_MP.mp_Node.ln_Name = (char *)"console.unit";
        exec_new_list(&cu->cu_MP.mp_MsgList, NT_MESSAGE);
        cu->cu_Window = ((struct IOStdReq *)ior)->io_Data;
        cu->cu_XMax = 79;
        cu->cu_YMax = 24;
        cu->cu_XRSize = 8;
        cu->cu_YRSize = 8;
        cu->cu_FgPen = 1;
        cu->cu_BgPen = 0;
        cu->cu_DrawMode = 1;
        cu->cu_TxHeight = 8;
        cu->cu_TxWidth = 8;
        cu->cu_TxBaseline = 6;
        cu->cu_KeyMapStruct = g_con_def_km_struct;
        for (int i = 0; i < 9 && i < CONUNIT_MAXTABS; i++) {
            cu->cu_TabStops[i] = (UWORD)(i * 8);
        }
        cu->cu_TabStops[9] = 0xFFFFU;
        for (int i = 0; i < MAX_DEV_UNIT_SLOTS; i++) {
            if (!g_dev_units[i].ptr) {
                g_dev_units[i].dev = dev;
                g_dev_units[i].ptr = cu;
                g_dev_units[i].unit_num = unitNum;
                g_dev_units[i].kind = UKIND_CON;
                break;
            }
        }
        ior->io_Unit = (struct Unit *)cu;
        return 0;
    }

    dev_unit_slot_t *s = dev_unit_find(dev, unitNum);
    if (!s) {
        int free_idx = -1;
        for (int i = 0; i < MAX_DEV_UNIT_SLOTS; i++) {
            if (!g_dev_units[i].ptr) { free_idx = i; break; }
        }
        if (free_idx < 0) return IOERR_OPENFAIL;
        s = &g_dev_units[free_idx];
        s->dev = dev;
        s->unit_num = unitNum;
        if (k68_stricmp(devName, "clipboard.device") == 0) {
            clip_unit_wrap_t *cw = (clip_unit_wrap_t *)exec_alloc_mem(sizeof(clip_unit_wrap_t), MEMF_PUBLIC | MEMF_CLEAR);
            if (!cw) return IOERR_OPENFAIL;
            cw->cu.cu_Node.ln_Type = 0U;
            cw->cu.cu_Node.ln_Name = dev->dd_Library.lib_Node.ln_Name;
            cw->cu.cu_UnitNum = unitNum;
            s->ptr = cw;
            s->kind = UKIND_CLIP;
        } else if (is_trackdisk_family(devName)) {
            struct TDU_PublicUnit *tdu = (struct TDU_PublicUnit *)exec_alloc_mem(sizeof(struct TDU_PublicUnit), MEMF_PUBLIC | MEMF_CLEAR);
            if (!tdu) return IOERR_OPENFAIL;
            tdu->tdu_Unit.unit_MsgPort.mp_Node.ln_Type = NT_MSGPORT;
            tdu->tdu_Unit.unit_MsgPort.mp_Node.ln_Name = dev->dd_Library.lib_Node.ln_Name;
            exec_new_list(&tdu->tdu_Unit.unit_MsgPort.mp_MsgList, NT_MESSAGE);
            tdu->tdu_StepDelay = 3000U;
            tdu->tdu_SettleDelay = 15000U;
            tdu->tdu_RetryCnt = 10U;
            tdu->tdu_Counter = 1U;
            s->ptr = tdu;
            s->kind = UKIND_TDU;
        } else {
            struct Unit *u = (struct Unit *)exec_alloc_mem(sizeof(struct Unit), MEMF_PUBLIC | MEMF_CLEAR);
            if (!u) return IOERR_OPENFAIL;
            u->unit_MsgPort.mp_Node.ln_Type = NT_MSGPORT;
            u->unit_MsgPort.mp_Node.ln_Name = dev->dd_Library.lib_Node.ln_Name;
            exec_new_list(&u->unit_MsgPort.mp_MsgList, NT_MESSAGE);
            s->ptr = u;
            s->kind = UKIND_GEN;
        }
    }
    if (s->kind == UKIND_CLIP) {
        ((clip_unit_wrap_t *)s->ptr)->open_cnt++;
    } else if (s->kind == UKIND_TDU || s->kind == UKIND_GEN) {
        ((struct Unit *)s->ptr)->unit_OpenCnt++;
    }
    ior->io_Unit = (struct Unit *)s->ptr;
    dev_init_ior_defaults(devName, ior, flags);
    return 0;
}

void sys_dev_close_unit(const char *devName, struct Device *dev, struct IORequest *ior) {
    (void)dev;
    if (!devName || !ior || !ior->io_Unit) return;
    if (k68_stricmp(devName, "printer.device") == 0) return;
    dev_unit_slot_t *s = dev_unit_find_ptr(ior->io_Unit);
    if (!s) return;
    if (s->kind == UKIND_CON) {
        exec_free_mem(s->ptr, sizeof(struct ConUnit));
        k68_memset(s, 0, sizeof(*s));
    } else if (s->kind == UKIND_CLIP) {
        clip_unit_wrap_t *cw = (clip_unit_wrap_t *)s->ptr;
        if (cw->open_cnt > 0U) cw->open_cnt--;
    } else if (s->kind == UKIND_TDU || s->kind == UKIND_GEN) {
        struct Unit *u = (struct Unit *)s->ptr;
        if (u->unit_OpenCnt > 0U) u->unit_OpenCnt--;
    }
}

static int dev_uses_nonstd_offset32(const char *devName, UWORD cmd) {
    if (k68_stricmp(devName, "audio.device") == 0) return 1;
    if (k68_stricmp(devName, "timer.device") == 0) return 1;
    if (k68_stricmp(devName, "amiganet.device") == 0) return 1;
    if (k68_stricmp(devName, "printer.device") == 0 &&
        (cmd == PRD_PRTCOMMAND || cmd == PRD_DUMPRPORT || cmd == PRD_DUMPRPORTTAGS ||
         cmd == PRD_EDITPREFS || cmd == PRD_SETERRHOOK)) {
        return 1;
    }
    if (k68_stricmp(devName, "input.device") == 0 &&
        (cmd == IND_SETTHRESH || cmd == IND_SETPERIOD)) {
        return 1;
    }
    return 0;
}

LONG sys_dev_dispatch(const char *devName, struct IORequest *ior) {
    if (!devName || !ior) return IOERR_OPENFAIL;
    ior->io_Error = 0;

    if (k68_stricmp(devName, "timer.device") == 0) {
        struct timerequest *tr = (struct timerequest *)ior;
        UWORD cmd = ior->io_Command;
        ULONG unit = sys_dev_unit_num(ior->io_Unit);
        if (cmd == TR_GETSYSTIME) {
            timer_GetSysTime(&tr->tr_time);
            return 0;
        } else if (cmd == TR_SETSYSTIME) {
            uint32_t unix_s = k68_rtc_now_sec();
            ULONG am = (unix_s > 252460800U) ? (unix_s - 252460800U) : unix_s;
            g_timer_sec_offset = (LONG)(tr->tr_time.tv_secs - am);
            return 0;
        } else if (cmd == TR_ADDREQUEST) {
            uint32_t ms = 0U;
            if (unit == UNIT_WAITUNTIL) {
                struct k68_timeval now;
                timer_GetSysTime(&now);
                if (tr->tr_time.tv_secs > now.tv_secs ||
                    (tr->tr_time.tv_secs == now.tv_secs && tr->tr_time.tv_micro > now.tv_micro)) {
                    uint32_t ds = tr->tr_time.tv_secs - now.tv_secs;
                    int32_t dm = (int32_t)tr->tr_time.tv_micro - (int32_t)now.tv_micro;
                    if (dm < 0) { ds--; dm += 1000000; }
                    ms = ds * 1000U + (uint32_t)(dm / 1000);
                }
            } else if (unit == UNIT_WAITECLOCK) {
                struct EClockVal ev;
                (void)timer_ReadEClock(&ev);
                uint64_t cur = ((uint64_t)ev.ev_hi << 32) | (uint64_t)ev.ev_lo;
                uint64_t tgt = ((uint64_t)tr->tr_time.tv_secs << 32) | (uint64_t)tr->tr_time.tv_micro;
                if (tgt > cur) ms = (uint32_t)((tgt - cur) / 715ULL);
            } else {
                ms = tr->tr_time.tv_secs * 1000U + tr->tr_time.tv_micro / 1000U;
            }
            if (ms > 2000U) ms = 2000U;
            uint32_t st = pv_r32(KPV_RTC_BASE + 0x08);
            while ((pv_r32(KPV_RTC_BASE + 0x08) - st) < ms) { }
            tr->tr_time.tv_secs = 0U;
            tr->tr_time.tv_micro = 0U;
            return 0;
        } else if (cmd == NSCMD_DEVICEQUERY) {
            static const UWORD cmds[] = { TR_ADDREQUEST, TR_GETSYSTIME, TR_SETSYSTIME, NSCMD_DEVICEQUERY, 0 };
            return fill_nsd_query((struct IOStdReq *)ior, (UWORD)NSDEVTYPE_TIMER, 0, cmds);
        } else if (cmd == CMD_RESET || cmd == CMD_CLEAR || cmd == CMD_FLUSH || cmd == CMD_STOP || cmd == CMD_START) {
            return 0;
        }
        ior->io_Error = (BYTE)IOERR_NOCMD;
        return IOERR_NOCMD;
    }

    struct IOStdReq *io = (struct IOStdReq *)ior;
    UWORD raw_cmd = ior->io_Command;
    ULONG hi_off = is_64bit_blk_cmd(raw_cmd) ? io->io_Actual : 0U;
    if (!dev_uses_nonstd_offset32(devName, raw_cmd)) io->io_Actual = 0;

    if (k68_stricmp(devName, "clipboard.device") == 0) {
        static APTR g_clip_hooks[CLIP_MAX_UNITS][8];
        struct IOClipReq *cr = (struct IOClipReq *)ior;
        int unit = (int)sys_dev_unit_num(ior->io_Unit);
        if (unit < 0 || unit >= CLIP_MAX_UNITS) unit = 0;
        clip_ensure_init();
        switch (raw_cmd) {
            case CMD_WRITE:
                io->io_Actual = sys_clip_write_ex(unit, io->io_Offset, io->io_Data, io->io_Length, 0U, "clipboard.device");
                io->io_Offset += io->io_Actual;
                cr->io_ClipID = g_clip_units[unit].clip_id;
                return 0;
            case CMD_READ:
                io->io_Actual = sys_clip_read(unit, io->io_Offset, io->io_Data, io->io_Length);
                io->io_Offset += io->io_Actual;
                return 0;
            case CMD_UPDATE:
                g_clip_units[unit].clip_id++;
                cr->io_ClipID = g_clip_units[unit].clip_id;
                return 0;
            case CMD_RESET:
            case CMD_FLUSH:
                return 0;
            case CMD_CLEAR:
                sys_clip_clear(unit);
                return 0;
            case CBD_POST:
                g_clip_units[unit].clip_id++;
                cr->io_ClipID = g_clip_units[unit].clip_id;
                return 0;
            case CBD_CURRENTREADID:
            case CBD_CURRENTWRITEID:
                cr->io_ClipID = g_clip_units[unit].clip_id;
                return 0;
            case CBD_CHANGEHOOK:
                if (io->io_Length == 0U) {
                    for (int i = 0; i < 8; i++) {
                        if (g_clip_hooks[unit][i] == io->io_Data) { g_clip_hooks[unit][i] = NULL; break; }
                    }
                } else if (io->io_Data) {
                    for (int i = 0; i < 8; i++) {
                        if (!g_clip_hooks[unit][i]) { g_clip_hooks[unit][i] = io->io_Data; break; }
                    }
                }
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_WRITE, CMD_UPDATE, CMD_CLEAR, CMD_FLUSH,
                    CBD_POST, CBD_CURRENTREADID, CBD_CURRENTWRITEID, CBD_CHANGEHOOK,
                    NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_CLIPBOARD, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "console.device") == 0) {
        static UWORD g_con_sb_lines = 0;
        struct ConUnit *cu = (struct ConUnit *)ior->io_Unit;
        switch (raw_cmd) {
            case CMD_WRITE:
                if (io->io_Data) {
                    const char *s = (const char *)io->io_Data;
                    for (ULONG i = 0; i < io->io_Length; i++) kcon_putc(s[i]);
                    io->io_Actual = io->io_Length;
                }
                return 0;
            case CMD_READ:
                if (io->io_Data) {
                    char *d = (char *)io->io_Data;
                    ULONG n = 0;
                    while (n < io->io_Length) {
                        int c = kcon_try_getc();
                        if (c < 0) break;
                        d[n++] = (char)c;
                    }
                    io->io_Actual = n;
                }
                return 0;
            case CMD_CLEAR:
                kcon_puts("\033[2J\033[H");
                return 0;
            case CMD_RESET:
            case CMD_FLUSH:
                return 0;
            case CD_ASKKEYMAP:
                if (io->io_Data && io->io_Length >= sizeof(struct NDKKeyMap)) {
                    const struct NDKKeyMap *src = cu ? &cu->cu_KeyMapStruct : &g_con_def_km_struct;
                    k68_memcpy(io->io_Data, src, sizeof(struct NDKKeyMap));
                    io->io_Actual = (ULONG)sizeof(struct NDKKeyMap);
                } else {
                    ior->io_Error = (BYTE)IOERR_BADLENGTH;
                    return IOERR_BADLENGTH;
                }
                return 0;
            case CD_SETKEYMAP:
                if (io->io_Data && io->io_Length >= sizeof(struct NDKKeyMap)) {
                    if (cu) k68_memcpy(&cu->cu_KeyMapStruct, io->io_Data, sizeof(struct NDKKeyMap));
                    io->io_Actual = (ULONG)sizeof(struct NDKKeyMap);
                } else {
                    ior->io_Error = (BYTE)IOERR_BADLENGTH;
                    return IOERR_BADLENGTH;
                }
                return 0;
            case CD_ASKDEFAULTKEYMAP:
                if (io->io_Data && io->io_Length >= sizeof(struct NDKKeyMap)) {
                    k68_memcpy(io->io_Data, &g_con_def_km_struct, sizeof(struct NDKKeyMap));
                    io->io_Actual = (ULONG)sizeof(struct NDKKeyMap);
                } else {
                    ior->io_Error = (BYTE)IOERR_BADLENGTH;
                    return IOERR_BADLENGTH;
                }
                return 0;
            case CD_SETDEFAULTKEYMAP:
                if (io->io_Data && io->io_Length >= sizeof(struct NDKKeyMap)) {
                    k68_memcpy(&g_con_def_km_struct, io->io_Data, sizeof(struct NDKKeyMap));
                    io->io_Actual = (ULONG)sizeof(struct NDKKeyMap);
                } else {
                    ior->io_Error = (BYTE)IOERR_BADLENGTH;
                    return IOERR_BADLENGTH;
                }
                return 0;
            case CD_SETUPSCROLLBACK:
                if (io->io_Data && io->io_Length >= 6U) {
                    g_con_sb_lines = fs_rd16be((const uint8_t *)io->io_Data + 4);
                    io->io_Actual = 6U;
                }
                return 0;
            case CD_SETSCROLLBACKPOSITION:
                (void)g_con_sb_lines;
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_WRITE, CMD_CLEAR, CMD_FLUSH,
                    CD_ASKKEYMAP, CD_SETKEYMAP, CD_ASKDEFAULTKEYMAP, CD_SETDEFAULTKEYMAP,
                    CD_SETUPSCROLLBACK, CD_SETSCROLLBACKPOSITION, NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_CONSOLE, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "printer.device") == 0) {
        static APTR g_prn_err_hook = NULL;
        switch (raw_cmd) {
            case CMD_RESET: {
                char st[96];
                return prn_reset(st, sizeof(st));
            }
            case CMD_FLUSH:
            case CMD_STOP:
            case CMD_START:
            case CMD_CLEAR:
                return 0;
            case CMD_WRITE:
            case PRD_RAWWRITE:
                if (io->io_Data) {
                    char msg[160];
                    int rc = prn_write_job(NULL, (const uint8_t *)io->io_Data, io->io_Length, msg, sizeof(msg));
                    io->io_Actual = (rc == 0) ? io->io_Length : 0;
                    return rc;
                }
                return 0;
            case PRD_PRTCOMMAND:
            case PRD_EDITPREFS:
                return 0;
            case PRD_SETERRHOOK:
                g_prn_err_hook = ((struct IOPrtErrReq *)ior)->io_Hook;
                (void)g_prn_err_hook;
                return 0;
            case PRD_DUMPRPORT:
            case PRD_DUMPRPORTTAGS: {
                struct IODRPReq *drp = (struct IODRPReq *)ior;
                if (ior->io_Message.mn_Length >= sizeof(struct IODRPReq) &&
                    (drp->io_Special & SPECIAL_NOPRINT)) {
                    UWORD sw = drp->io_SrcWidth ? drp->io_SrcWidth : 640U;
                    UWORD sh = drp->io_SrcHeight ? drp->io_SrcHeight : 400U;
                    if (drp->io_DestCols <= 0) drp->io_DestCols = (LONG)sw;
                    if (drp->io_DestRows <= 0) drp->io_DestRows = (LONG)sh;
                }
                return 0;
            }
            case PRD_QUERY:
                if (io->io_Data && io->io_Length >= 2U) {
                    uint8_t *q = (uint8_t *)io->io_Data;
                    q[0] = 0; q[1] = 0; /* parallel printer ready, online */
                    io->io_Actual = 2;
                }
                return 0;
            case PRD_READPREFS:
                if (io->io_Data && io->io_Length >= sizeof(k68_prn_prefs_t)) {
                    prn_get_prefs((k68_prn_prefs_t *)io->io_Data);
                    io->io_Actual = (ULONG)sizeof(k68_prn_prefs_t);
                }
                return 0;
            case PRD_WRITEPREFS:
                if (io->io_Data && io->io_Length >= sizeof(k68_prn_prefs_t)) {
                    prn_set_prefs((const k68_prn_prefs_t *)io->io_Data);
                    io->io_Actual = (ULONG)sizeof(k68_prn_prefs_t);
                }
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_WRITE, CMD_CLEAR, CMD_STOP, CMD_START, CMD_FLUSH,
                    PRD_RAWWRITE, PRD_PRTCOMMAND, PRD_DUMPRPORT, PRD_QUERY,
                    PRD_READPREFS, PRD_WRITEPREFS, PRD_EDITPREFS, PRD_SETERRHOOK,
                    PRD_DUMPRPORTTAGS, NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_PRINTER, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "ramdrive.device") == 0) {
        static ULONG g_rad_chgnum = 1;
        static ULONG g_rad_motor = 0;
        UWORD cmd = is_etd_cmd(raw_cmd) ? (UWORD)(raw_cmd & ~TDF_EXTCOM) : raw_cmd;
        if (is_etd_cmd(raw_cmd) && ior->io_Message.mn_Length >= 52U) {
            ULONG cnt = fs_rd32be((const uint8_t *)ior + 48);
            if (cnt != g_rad_chgnum) { ior->io_Error = (BYTE)TDERR_DiskChanged; return TDERR_DiskChanged; }
        }
        switch (cmd) {
            case CMD_READ:
            case TD_READ64:
            case NSCMD_TD_READ64:
            case CMD_WRITE:
            case TD_WRITE64:
            case NSCMD_TD_WRITE64:
            case TD_FORMAT:
            case TD_FORMAT64:
            case NSCMD_TD_FORMAT64:
                if (io->io_Data) {
                    bool wr = (cmd == CMD_WRITE || cmd == TD_WRITE64 || cmd == NSCMD_TD_WRITE64 ||
                               cmd == TD_FORMAT || cmd == TD_FORMAT64 || cmd == NSCMD_TD_FORMAT64);
                    uint64_t off64 = ((uint64_t)hi_off << 32) | io->io_Offset;
                    uint32_t done = 0;
                    if (hmem_rad_unit0_rw(wr, off64, io->io_Data, io->io_Length, &done) == 0) {
                        io->io_Actual = done;
                        return 0;
                    }
                    if (off64 < sizeof(g_ramdrive_buf)) {
                        ULONG n = io->io_Length;
                        if (off64 + n > sizeof(g_ramdrive_buf)) n = (ULONG)(sizeof(g_ramdrive_buf) - off64);
                        if (wr) k68_memcpy(g_ramdrive_buf + (size_t)off64, io->io_Data, n);
                        else    k68_memcpy(io->io_Data, g_ramdrive_buf + (size_t)off64, n);
                        io->io_Actual = n;
                    }
                }
                return 0;
            case TD_SEEK:
            case TD_SEEK64:
            case NSCMD_TD_SEEK64:
                return 0;
            case TD_MOTOR:
                io->io_Actual = g_rad_motor;
                g_rad_motor = io->io_Length ? 1U : 0U;
                return 0;
            case TD_CHANGENUM:
                io->io_Actual = g_rad_chgnum;
                td_sync_unit_counter(ior->io_Unit, g_rad_chgnum);
                return 0;
            case TD_CHANGESTATE:
                io->io_Actual = 0U; /* always present */
                return 0;
            case TD_PROTSTATUS:
                io->io_Actual = 0U; /* writable */
                return 0;
            case TD_GETDRIVETYPE:
                io->io_Actual = 1U; /* DRIVE3_5 */
                return 0;
            case TD_GETNUMTRACKS: {
                uint64_t sz = hmem_rad_unit0_size();
                if (!sz) sz = sizeof(g_ramdrive_buf);
                io->io_Actual = (ULONG)(sz / (512ULL * 11ULL));
                return 0;
            }
            case TD_GETGEOMETRY:
                if (io->io_Data && io->io_Length >= 32U) {
                    uint64_t sz = hmem_rad_unit0_size();
                    if (!sz) sz = sizeof(g_ramdrive_buf);
                    uint32_t tot = (uint32_t)(sz / 512ULL);
                    write_geometry((uint8_t *)io->io_Data, 512U, tot, (tot / 64U) ? (tot / 64U) : 1U, 1U, 64U, 0U, 0U);
                    io->io_Actual = 32U;
                }
                return 0;
            case CMD_UPDATE:
            case CMD_CLEAR:
            case CMD_RESET:
            case CMD_FLUSH:
            case TD_ADDCHANGEINT:
            case TD_REMCHANGEINT:
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_WRITE, CMD_UPDATE, CMD_CLEAR, CMD_FLUSH,
                    TD_MOTOR, TD_SEEK, TD_FORMAT, TD_CHANGENUM, TD_CHANGESTATE, TD_PROTSTATUS,
                    TD_GETDRIVETYPE, TD_GETNUMTRACKS, TD_GETGEOMETRY,
                    TD_READ64, TD_WRITE64, TD_SEEK64, TD_FORMAT64,
                    NSCMD_TD_READ64, NSCMD_TD_WRITE64, NSCMD_TD_SEEK64, NSCMD_TD_FORMAT64,
                    NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_TRACKDISK, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "trackfile.device") == 0) {
        static ULONG g_tf_motor[8];
        int unit = (int)sys_dev_unit_num(ior->io_Unit);
        if (unit < 0 || unit >= 8) unit = 0;
        int has_media = 0, is_ro = 0;
        uint32_t msz = 0, chgnum = 0;
        (void)tf_unit_get_info(unit, &has_media, &is_ro, &msz, &chgnum);
        td_sync_unit_counter(ior->io_Unit, chgnum);
        UWORD cmd = is_etd_cmd(raw_cmd) ? (UWORD)(raw_cmd & ~TDF_EXTCOM) : raw_cmd;
        if (is_etd_cmd(raw_cmd) && ior->io_Message.mn_Length >= 52U) {
            ULONG cnt = fs_rd32be((const uint8_t *)ior + 48);
            if (cnt != chgnum) { ior->io_Error = (BYTE)TDERR_DiskChanged; return TDERR_DiskChanged; }
        }
        switch (cmd) {
            case CMD_READ:
            case TD_READ64:
            case NSCMD_TD_READ64:
            case CMD_WRITE:
            case TD_WRITE64:
            case NSCMD_TD_WRITE64:
            case TD_FORMAT:
            case TD_FORMAT64:
            case NSCMD_TD_FORMAT64:
                if (io->io_Data) {
                    int wr = (cmd == CMD_WRITE || cmd == TD_WRITE64 || cmd == NSCMD_TD_WRITE64 ||
                              cmd == TD_FORMAT || cmd == TD_FORMAT64 || cmd == NSCMD_TD_FORMAT64);
                    uint64_t off64 = ((uint64_t)hi_off << 32) | io->io_Offset;
                    uint32_t done = 0;
                    int rrc = tf_unit_rw(unit, wr, off64, io->io_Data, io->io_Length, &done);
                    if (rrc == 0) {
                        io->io_Actual = done;
                        return 0;
                    }
                    if (rrc == TDERR_WriteProt || rrc == TDERR_DiskChanged) {
                        ior->io_Error = (BYTE)rrc;
                        return rrc;
                    }
                    if (off64 < sizeof(g_ramdrive_buf)) {
                        ULONG n = io->io_Length;
                        if (off64 + n > sizeof(g_ramdrive_buf)) n = (ULONG)(sizeof(g_ramdrive_buf) - off64);
                        if (wr) k68_memcpy(g_ramdrive_buf + (size_t)off64, io->io_Data, n);
                        else    k68_memcpy(io->io_Data, g_ramdrive_buf + (size_t)off64, n);
                        io->io_Actual = n;
                    }
                }
                return 0;
            case TD_SEEK:
            case TD_SEEK64:
            case NSCMD_TD_SEEK64:
                return 0;
            case TD_MOTOR:
                io->io_Actual = g_tf_motor[unit];
                g_tf_motor[unit] = io->io_Length ? 1U : 0U;
                return 0;
            case TD_CHANGENUM:
                io->io_Actual = chgnum;
                td_sync_unit_counter(ior->io_Unit, chgnum);
                return 0;
            case TD_CHANGESTATE:
                io->io_Actual = has_media ? 0U : 1U;
                return 0;
            case TD_PROTSTATUS:
                io->io_Actual = is_ro ? 1U : 0U;
                return 0;
            case TD_GETDRIVETYPE:
                io->io_Actual = 1U; /* DRIVE3_5 */
                return 0;
            case TD_GETNUMTRACKS: {
                uint32_t sz = msz ? msz : 901120U;
                io->io_Actual = (sz >= 1802240U) ? 160U : (sz / (512U * 11U));
                return 0;
            }
            case TD_GETGEOMETRY:
                if (io->io_Data && io->io_Length >= 32U) {
                    uint32_t sz = msz ? msz : 901120U;
                    uint32_t tot = sz / 512U;
                    uint32_t spt = (sz == 1802240U) ? 22U : 11U;
                    uint32_t cyls = (tot / (2U * spt)) ? (tot / (2U * spt)) : 80U;
                    write_geometry((uint8_t *)io->io_Data, 512U, tot, cyls, 2U, spt, 0U, 1U /* DGF_REMOVABLE */);
                    io->io_Actual = 32U;
                }
                return 0;
            case TD_EJECT:
                tf_unit_eject_notify(unit);
                (void)tf_unit_get_info(unit, &has_media, &is_ro, &msz, &chgnum);
                td_sync_unit_counter(ior->io_Unit, chgnum);
                return 0;
            case CMD_UPDATE:
            case CMD_CLEAR:
            case CMD_RESET:
            case CMD_FLUSH:
            case TD_ADDCHANGEINT:
            case TD_REMCHANGEINT:
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_WRITE, CMD_UPDATE, CMD_CLEAR, CMD_FLUSH,
                    TD_MOTOR, TD_SEEK, TD_FORMAT, TD_CHANGENUM, TD_CHANGESTATE, TD_PROTSTATUS,
                    TD_GETDRIVETYPE, TD_GETNUMTRACKS, TD_ADDCHANGEINT, TD_REMCHANGEINT,
                    TD_GETGEOMETRY, TD_EJECT, TD_READ64, TD_WRITE64, TD_SEEK64, TD_FORMAT64,
                    NSCMD_TD_READ64, NSCMD_TD_WRITE64, NSCMD_TD_SEEK64, NSCMD_TD_FORMAT64,
                    NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_TRACKDISK, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "cd.device") == 0) {
        static ULONG g_cd_motor = 0;
        static ULONG g_cd_chgnum = 1;
        static UWORD g_cd_playspeed = 75, g_cd_readspeed = 150, g_cd_xl = 75, g_cd_xlecc = 0, g_cd_ejrst = 0;
        static UBYTE g_cd_paused = 0;
        UWORD cmd = is_etd_cmd(raw_cmd) ? (UWORD)(raw_cmd & ~TDF_EXTCOM) : raw_cmd;
        switch (cmd) {
            case CMD_RESET:
            case CMD_CLEAR:
            case CMD_FLUSH:
            case CMD_STOP:
            case CMD_START:
            case 10U /* CD_SEEK */:
            case 20U /* CD_ADDCHANGEINT */:
            case 21U /* CD_REMCHANGEINT */:
            case 45U /* CD_ADDFRAMEINT */:
            case 46U /* CD_REMFRAMEINT */:
                return 0;
            case CMD_READ:
            case 36U /* CD_READXL */:
                io->io_Actual = 0;
                return 0;
            case 9U /* CD_MOTOR */:
                io->io_Actual = g_cd_motor;
                g_cd_motor = io->io_Length ? 1U : 0U;
                return 0;
            case 13U /* CD_CHANGENUM */:
                io->io_Actual = g_cd_chgnum;
                return 0;
            case 14U /* CD_CHANGESTATE */:
                io->io_Actual = 1U; /* no disc inserted by default */
                return 0;
            case 15U /* CD_PROTSTATUS */:
                io->io_Actual = 1U; /* read-only */
                return 0;
            case 18U /* CD_GETDRIVETYPE */:
                io->io_Actual = 0x10U; /* CD-ROM */
                return 0;
            case 19U /* CD_GETNUMTRACKS */:
                io->io_Actual = 0U;
                return 0;
            case 22U /* CD_GETGEOMETRY */:
                if (io->io_Data && io->io_Length >= 32U) {
                    write_geometry((uint8_t *)io->io_Data, 2048U, 333000U, 1000U, 1U, 333U, 5U /* DG_CDROM */, 1U /* DGF_REMOVABLE */);
                    io->io_Actual = 32U;
                }
                return 0;
            case 23U /* CD_EJECT */:
                g_cd_chgnum++;
                io->io_Actual = 0U;
                return 0;
            case 32U /* CD_INFO */:
                if (io->io_Data && io->io_Length >= 34U) {
                    uint8_t *ci = (uint8_t *)io->io_Data;
                    k68_memset(ci, 0, 34);
                    fs_wr16be(ci + 0,  g_cd_playspeed);
                    fs_wr16be(ci + 2,  g_cd_readspeed);
                    fs_wr16be(ci + 4,  g_cd_xl);
                    fs_wr16be(ci + 6,  2048U);
                    fs_wr16be(ci + 8,  g_cd_xlecc);
                    fs_wr16be(ci + 10, g_cd_ejrst);
                    fs_wr16be(ci + 20, 150U); /* MaxSpeed */
                    fs_wr16be(ci + 22, 0U);   /* AudioPrecision */
                    UWORD st = CDSTSF_CLOSED | (g_cd_motor ? CDSTSF_SPIN : 0U) | (g_cd_paused ? CDSTSF_PAUSED : 0U);
                    fs_wr16be(ci + 24, st); /* Status */
                    io->io_Actual = 34U;
                }
                return 0;
            case 33U /* CD_CONFIG */:
                if (io->io_Data) {
                    /* NDK devices/cd.h: TAGCD_* values are 1..6 (NOT TAG_USER-based),
                     * so do NOT interpret 1/2/3 as utility TAG_IGNORE/TAG_MORE/TAG_SKIP. */
                    const struct TagItem *ti = (const struct TagItem *)io->io_Data;
                    while (ti->ti_Tag != TAG_DONE) {
                        switch (ti->ti_Tag) {
                            case TAGCD_PLAYSPEED:   g_cd_playspeed = (UWORD)ti->ti_Data; break;
                            case TAGCD_READSPEED:   g_cd_readspeed = (UWORD)ti->ti_Data; break;
                            case TAGCD_READXLSPEED: g_cd_xl        = (UWORD)ti->ti_Data; break;
                            case TAGCD_XLECC:       g_cd_xlecc     = (UWORD)ti->ti_Data; break;
                            case TAGCD_EJECTRESET:  g_cd_ejrst     = (UWORD)ti->ti_Data; break;
                            default: break;
                        }
                        ti++;
                    }
                }
                io->io_Actual = 0U;
                return 0;
            case 34U /* CD_TOCMSF */:
            case 35U /* CD_TOCLSN */:
                if (io->io_Data && io->io_Length >= 6U) {
                    k68_memset(io->io_Data, 0, 6);
                    io->io_Actual = 6U;
                }
                return 0;
            case 37U /* CD_PLAYTRACK */:
            case 38U /* CD_PLAYMSF */:
            case 39U /* CD_PLAYLSN */:
            case 41U /* CD_SEARCH */:
                g_cd_paused = 0;
                return 0;
            case 40U /* CD_PAUSE */:
                io->io_Actual = g_cd_paused;
                g_cd_paused = io->io_Length ? 1U : 0U;
                return 0;
            case 42U /* CD_QCODEMSF */:
            case 43U /* CD_QCODELSN */:
                if (io->io_Data && io->io_Length >= 12U) {
                    k68_memset(io->io_Data, 0, 12);
                    io->io_Actual = 12U;
                }
                return 0;
            case 44U /* CD_ATTENUATE */:
                io->io_Actual = io->io_Length;
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_CLEAR, CMD_STOP, CMD_START, CMD_FLUSH,
                    9U, 10U, 13U, 14U, 15U, 18U, 19U, 20U, 21U, 22U, 23U,
                    32U, 33U, 34U, 35U, 36U, 37U, 38U, 39U, 40U, 41U, 42U, 43U, 44U, 45U, 46U,
                    NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_TRACKDISK, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "carddisk.device") == 0) {
        static ULONG g_crd_motor = 0;
        UWORD cmd = is_etd_cmd(raw_cmd) ? (UWORD)(raw_cmd & ~TDF_EXTCOM) : raw_cmd;
        switch (cmd) {
            case CMD_RESET:
            case CMD_CLEAR:
            case CMD_FLUSH:
            case CMD_UPDATE:
            case TD_SEEK:
            case TD_SEEK64:
            case NSCMD_TD_SEEK64:
            case TD_ADDCHANGEINT:
            case TD_REMCHANGEINT:
                return 0;
            case TD_MOTOR:
                io->io_Actual = g_crd_motor;
                g_crd_motor = io->io_Length ? 1U : 0U;
                return 0;
            case TD_CHANGENUM:
                io->io_Actual = card_CardChangeCount();
                td_sync_unit_counter(ior->io_Unit, io->io_Actual);
                return 0;
            case TD_CHANGESTATE:
                io->io_Actual = 1U; /* no PCMCIA card inserted */
                return 0;
            case TD_PROTSTATUS:
                io->io_Actual = 0U;
                return 0;
            case TD_GETDRIVETYPE:
                io->io_Actual = 0U; /* DRIVE_NEWSTYLE / card */
                return 0;
            case TD_GETNUMTRACKS:
                io->io_Actual = 0U;
                return 0;
            case TD_GETGEOMETRY:
                if (io->io_Data && io->io_Length >= 32U) {
                    write_geometry((uint8_t *)io->io_Data, 512U, 0U, 0U, 1U, 1U, 0U, 1U /* DGF_REMOVABLE */);
                    io->io_Actual = 32U;
                }
                return 0;
            case CMD_READ:
            case CMD_WRITE:
            case TD_FORMAT:
            case TD_READ64:
            case TD_WRITE64:
            case TD_FORMAT64:
            case NSCMD_TD_READ64:
            case NSCMD_TD_WRITE64:
            case NSCMD_TD_FORMAT64:
                ior->io_Error = (BYTE)TDERR_DiskChanged;
                return TDERR_DiskChanged;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_WRITE, CMD_UPDATE, CMD_CLEAR, CMD_FLUSH,
                    TD_MOTOR, TD_SEEK, TD_FORMAT, TD_CHANGENUM, TD_CHANGESTATE, TD_PROTSTATUS,
                    TD_GETDRIVETYPE, TD_GETNUMTRACKS, TD_ADDCHANGEINT, TD_REMCHANGEINT,
                    TD_GETGEOMETRY, TD_READ64, TD_WRITE64, TD_SEEK64, TD_FORMAT64,
                    NSCMD_TD_READ64, NSCMD_TD_WRITE64, NSCMD_TD_SEEK64, NSCMD_TD_FORMAT64,
                    NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_TRACKDISK, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "mfm.device") == 0) {
        static ULONG g_mfm_motor[4];
        static ULONG g_mfm_chgnum = 1;
        int unit = (int)sys_dev_unit_num(ior->io_Unit);
        if (unit < 0 || unit >= 4) unit = 0;
        UWORD cmd = is_etd_cmd(raw_cmd) ? (UWORD)(raw_cmd & ~TDF_EXTCOM) : raw_cmd;
        if (is_etd_cmd(raw_cmd) && ior->io_Message.mn_Length >= 52U) {
            ULONG cnt = fs_rd32be((const uint8_t *)ior + 48);
            if (cnt != g_mfm_chgnum) { ior->io_Error = (BYTE)TDERR_DiskChanged; return TDERR_DiskChanged; }
        }
        switch (cmd) {
            case CMD_READ:
            case TD_READ64:
            case NSCMD_TD_READ64:
            case CMD_WRITE:
            case TD_WRITE64:
            case NSCMD_TD_WRITE64:
            case TD_FORMAT:
            case TD_FORMAT64:
            case NSCMD_TD_FORMAT64:
                if (io->io_Data) {
                    int wr = (cmd == CMD_WRITE || cmd == TD_WRITE64 || cmd == NSCMD_TD_WRITE64 ||
                              cmd == TD_FORMAT || cmd == TD_FORMAT64 || cmd == NSCMD_TD_FORMAT64);
                    uint64_t off64 = ((uint64_t)hi_off << 32) | io->io_Offset;
                    if (off64 < sizeof(g_mfm_buf)) {
                        ULONG n = io->io_Length;
                        if (off64 + n > sizeof(g_mfm_buf)) n = (ULONG)(sizeof(g_mfm_buf) - off64);
                        if (wr) k68_memcpy(g_mfm_buf + (size_t)off64, io->io_Data, n);
                        else    k68_memcpy(io->io_Data, g_mfm_buf + (size_t)off64, n);
                        io->io_Actual = n;
                    }
                }
                return 0;
            case TD_MOTOR:
                io->io_Actual = g_mfm_motor[unit];
                g_mfm_motor[unit] = io->io_Length ? 1U : 0U;
                return 0;
            case TD_SEEK:
            case TD_SEEK64:
            case NSCMD_TD_SEEK64:
            case CMD_RESET:
            case CMD_UPDATE:
            case CMD_CLEAR:
            case CMD_FLUSH:
            case TD_REMOVE:
            case TD_ADDCHANGEINT:
            case TD_REMCHANGEINT:
                return 0;
            case TD_CHANGENUM:
                io->io_Actual = g_mfm_chgnum;
                td_sync_unit_counter(ior->io_Unit, g_mfm_chgnum);
                return 0;
            case TD_CHANGESTATE:
                io->io_Actual = 0U;
                return 0;
            case TD_PROTSTATUS:
                io->io_Actual = 0U;
                return 0;
            case TD_GETDRIVETYPE:
                io->io_Actual = 1U; /* DRIVE3_5 */
                return 0;
            case TD_GETNUMTRACKS:
                io->io_Actual = 160U;
                return 0;
            case TD_GETGEOMETRY:
                if (io->io_Data && io->io_Length >= 32U) {
                    /* Standard 720 KiB MS-DOS DD floppy geometry (512 * 1440, 80x2x9) */
                    write_geometry((uint8_t *)io->io_Data, 512U, 1440U, 80U, 2U, 9U, 0U, 1U /* DGF_REMOVABLE */);
                    io->io_Actual = 32U;
                }
                return 0;
            case TD_EJECT:
                g_mfm_chgnum++;
                td_sync_unit_counter(ior->io_Unit, g_mfm_chgnum);
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_WRITE, CMD_UPDATE, CMD_CLEAR, CMD_FLUSH,
                    TD_MOTOR, TD_SEEK, TD_FORMAT, TD_REMOVE, TD_CHANGENUM, TD_CHANGESTATE,
                    TD_PROTSTATUS, TD_GETDRIVETYPE, TD_GETNUMTRACKS, TD_ADDCHANGEINT,
                    TD_REMCHANGEINT, TD_GETGEOMETRY, TD_EJECT,
                    TD_READ64, TD_WRITE64, TD_SEEK64, TD_FORMAT64,
                    NSCMD_TD_READ64, NSCMD_TD_WRITE64, NSCMD_TD_SEEK64, NSCMD_TD_FORMAT64,
                    NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_TRACKDISK, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "scsi.device") == 0 ||
        k68_stricmp(devName, "pcblk.device") == 0 ||
        k68_stricmp(devName, "trackdisk.device") == 0 ||
        k68_stricmp(devName, "ahci.device") == 0 ||
        k68_stricmp(devName, "nvme.device") == 0 ||
        k68_stricmp(devName, "usbscsi.device") == 0) {
        static ULONG g_td_motor[8];
        static ULONG g_td_chgnum[8] = { 1, 1, 1, 1, 1, 1, 1, 1 };
        int unit = (int)sys_dev_unit_num(ior->io_Unit);
        int ui = (unit >= 0 && unit < 8) ? unit : 0;
        k68_disk_t *dk = k68_blk_get(unit);
        if (!dk) dk = k68_blk_get(0);
        UWORD cmd = is_etd_cmd(raw_cmd) ? (UWORD)(raw_cmd & ~TDF_EXTCOM) : raw_cmd;
        if (is_etd_cmd(raw_cmd) && ior->io_Message.mn_Length >= 52U) {
            ULONG cnt = fs_rd32be((const uint8_t *)ior + 48);
            if (cnt != g_td_chgnum[ui]) { ior->io_Error = (BYTE)TDERR_DiskChanged; return TDERR_DiskChanged; }
        }
        switch (cmd) {
            case CMD_RESET:
            case CMD_UPDATE:
            case CMD_CLEAR:
            case CMD_FLUSH:
            case TD_SEEK:
            case TD_SEEK64:
            case NSCMD_TD_SEEK64:
            case TD_REMOVE:
            case TD_ADDCHANGEINT:
            case TD_REMCHANGEINT:
            case TD_RAWREAD:
            case TD_RAWWRITE:
                return 0;
            case TD_EJECT:
                g_td_chgnum[ui]++;
                td_sync_unit_counter(ior->io_Unit, g_td_chgnum[ui]);
                return 0;
            case TD_GETGEOMETRY:
                if (io->io_Data && io->io_Length >= 32U && dk) {
                    uint32_t ss = dk->sector_size ? dk->sector_size : 512U;
                    uint32_t tot = (uint32_t)dk->total_sectors;
                    uint8_t fl = (k68_stricmp(devName, "trackdisk.device") == 0) ? 1U : 0U;
                    write_geometry((uint8_t *)io->io_Data, ss, tot, (tot / 64U) ? (tot / 64U) : 1U, 1U, 64U, 0U, fl);
                    io->io_Actual = 32U;
                }
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_WRITE, CMD_UPDATE, CMD_CLEAR, CMD_FLUSH,
                    TD_MOTOR, TD_SEEK, TD_FORMAT, TD_REMOVE, TD_CHANGENUM, TD_CHANGESTATE,
                    TD_PROTSTATUS, TD_RAWREAD, TD_RAWWRITE, TD_GETDRIVETYPE, TD_GETNUMTRACKS,
                    TD_ADDCHANGEINT, TD_REMCHANGEINT, TD_GETGEOMETRY, TD_EJECT,
                    TD_READ64, TD_WRITE64, TD_SEEK64, TD_FORMAT64, HD_SCSICMD,
                    NSCMD_TD_READ64, NSCMD_TD_WRITE64, NSCMD_TD_SEEK64, NSCMD_TD_FORMAT64,
                    NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_TRACKDISK, 0, cmds);
            }
            case TD_MOTOR:
                io->io_Actual = g_td_motor[ui];
                g_td_motor[ui] = io->io_Length ? 1U : 0U;
                return 0;
            case TD_CHANGENUM:
                io->io_Actual = g_td_chgnum[ui];
                td_sync_unit_counter(ior->io_Unit, g_td_chgnum[ui]);
                return 0;
            case TD_CHANGESTATE:
                io->io_Actual = dk ? 0U : 1U;
                return 0;
            case TD_PROTSTATUS:
                io->io_Actual = 0U;
                return 0;
            case TD_GETDRIVETYPE:
                io->io_Actual = 1U; /* DRIVE3_5 */
                return 0;
            case TD_GETNUMTRACKS:
                io->io_Actual = dk ? (ULONG)(dk->total_sectors / 64ULL) : 0U;
                return 0;
            case CMD_READ:
            case TD_READ64:
            case NSCMD_TD_READ64:
                if (io->io_Data && dk) {
                    uint64_t lba = (((uint64_t)hi_off << 32) | io->io_Offset) / 512ULL;
                    uint32_t secs = io->io_Length / 512U;
                    if (secs > 0 && dk->bdev.read(&dk->bdev, lba, secs, io->io_Data) == 0) {
                        io->io_Actual = secs * 512U;
                        return 0;
                    }
                }
                ior->io_Error = (BYTE)IOERR_OPENFAIL;
                return IOERR_OPENFAIL;
            case CMD_WRITE:
            case TD_WRITE64:
            case NSCMD_TD_WRITE64:
            case TD_FORMAT:
            case TD_FORMAT64:
            case NSCMD_TD_FORMAT64:
                if (io->io_Data && dk) {
                    uint64_t lba = (((uint64_t)hi_off << 32) | io->io_Offset) / 512ULL;
                    uint32_t secs = io->io_Length / 512U;
                    if (secs > 0 && dk->bdev.write && dk->bdev.write(&dk->bdev, lba, secs, io->io_Data) == 0) {
                        io->io_Actual = secs * 512U;
                        return 0;
                    }
                }
                ior->io_Error = (BYTE)IOERR_OPENFAIL;
                return IOERR_OPENFAIL;
            case HD_SCSICMD:
                if (io->io_Data && dk) {
                    uint8_t *sc = (uint8_t *)io->io_Data;
                    uint8_t *sdata = (uint8_t *)(uintptr_t)fs_rd32be(sc + 0);
                    uint32_t slen = fs_rd32be(sc + 4);
                    const uint8_t *cdb = (const uint8_t *)(uintptr_t)fs_rd32be(sc + 12);
                    uint16_t clen = fs_rd16be(sc + 16);
                    uint8_t sflags = sc[20];
                    fs_wr32be(sc + 8, 0);
                    fs_wr16be(sc + 18, clen);
                    sc[21] = 0; /* GOOD */
                    if (io->io_Length >= 30U) fs_wr16be(sc + 28, 0);
                    io->io_Actual = (ULONG)sizeof(struct SCSICmd);
                    if (!cdb || clen == 0) { ior->io_Error = 45; return 45; }
                    uint8_t op = cdb[0];
                    if (op == 0x00U) { /* TEST UNIT READY */
                        return 0;
                    } else if (op == 0x03U && sdata && slen >= 18U) { /* REQUEST SENSE */
                        k68_memset(sdata, 0, 18);
                        sdata[0] = 0x70;
                        sdata[7] = 10;
                        fs_wr32be(sc + 8, 18);
                        return 0;
                    } else if (op == 0x12U && sdata && slen >= 36U) { /* INQUIRY */
                        k68_memset(sdata, 0, 36);
                        sdata[0] = 0x00; sdata[2] = 0x02; sdata[3] = 0x02; sdata[4] = 31;
                        k68_memcpy(sdata + 8,  "AMIGA68K", 8);
                        k68_memcpy(sdata + 16, "VIRTUAL SCSI HD ", 16);
                        k68_memcpy(sdata + 32, "4710", 4);
                        fs_wr32be(sc + 8, 36);
                        return 0;
                    } else if (op == 0x1AU && sdata && slen >= 4U) { /* MODE SENSE(6) */
                        k68_memset(sdata, 0, slen < 12U ? slen : 12U);
                        sdata[0] = 3;
                        fs_wr32be(sc + 8, 4);
                        return 0;
                    } else if (op == 0x25U && sdata && slen >= 8U) { /* READ CAPACITY */
                        uint32_t last_lba = dk->total_sectors ? (uint32_t)(dk->total_sectors - 1ULL) : 0U;
                        uint32_t blk_sz = dk->sector_size ? dk->sector_size : 512U;
                        fs_wr32be(sdata + 0, last_lba);
                        fs_wr32be(sdata + 4, blk_sz);
                        fs_wr32be(sc + 8, 8);
                        return 0;
                    } else if (op == 0x28U && sdata && clen >= 10U) { /* READ(10) */
                        uint32_t lba = fs_rd32be(cdb + 2);
                        uint32_t cnt = fs_rd16be(cdb + 7);
                        if (cnt > 0 && slen >= cnt * 512U && dk->bdev.read(&dk->bdev, lba, cnt, sdata) == 0) {
                            fs_wr32be(sc + 8, cnt * 512U);
                            return 0;
                        }
                        sc[21] = 2;
                        if (io->io_Length >= 30U && (sflags & SCSIF_AUTOSENSE)) {
                            uint8_t *sd = (uint8_t *)(uintptr_t)fs_rd32be(sc + 22);
                            uint16_t sdl = fs_rd16be(sc + 26);
                            if (sd && sdl >= 18U) {
                                k68_memset(sd, 0, 18);
                                sd[0] = 0x70; sd[2] = 0x03; sd[7] = 10; sd[12] = 0x11;
                                fs_wr16be(sc + 28, 18);
                            }
                        }
                        ior->io_Error = 45;
                        return 45;
                    } else if (op == 0x2AU && sdata && clen >= 10U) { /* WRITE(10) */
                        uint32_t lba = fs_rd32be(cdb + 2);
                        uint32_t cnt = fs_rd16be(cdb + 7);
                        if (cnt > 0 && slen >= cnt * 512U && dk->bdev.write && dk->bdev.write(&dk->bdev, lba, cnt, sdata) == 0) {
                            fs_wr32be(sc + 8, cnt * 512U);
                            return 0;
                        }
                        sc[21] = 2;
                        if (io->io_Length >= 30U && (sflags & SCSIF_AUTOSENSE)) {
                            uint8_t *sd = (uint8_t *)(uintptr_t)fs_rd32be(sc + 22);
                            uint16_t sdl = fs_rd16be(sc + 26);
                            if (sd && sdl >= 18U) {
                                k68_memset(sd, 0, 18);
                                sd[0] = 0x70; sd[2] = 0x03; sd[7] = 10; sd[12] = 0x0C;
                                fs_wr16be(sc + 28, 18);
                            }
                        }
                        ior->io_Error = 45;
                        return 45;
                    }
                    sc[21] = 2; /* CHECK CONDITION */
                    if (io->io_Length >= 30U && (sflags & SCSIF_AUTOSENSE)) {
                        uint8_t *sd = (uint8_t *)(uintptr_t)fs_rd32be(sc + 22);
                        uint16_t sdl = fs_rd16be(sc + 26);
                        if (sd && sdl >= 18U) {
                            k68_memset(sd, 0, 18);
                            sd[0] = 0x70; sd[2] = 0x05; /* ILLEGAL REQUEST */
                            sd[7] = 10;   sd[12] = 0x20; /* INVALID COMMAND OP CODE */
                            fs_wr16be(sc + 28, 18);
                        }
                    }
                    ior->io_Error = 45;
                    return 45;
                }
                ior->io_Error = (BYTE)IOERR_BADADDRESS;
                return IOERR_BADADDRESS;
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "input.device") == 0) {
        static APTR g_inp_handlers[16];
        static struct k68_timeval g_inp_thresh = { 0, 0 }, g_inp_period = { 0, 0 };
        static APTR g_inp_mport = NULL;
        static UBYTE g_inp_mtype = 1;
        static UBYTE g_inp_mtrig[8];
        switch (raw_cmd) {
            case CMD_RESET:
            case CMD_FLUSH:
                return 0;
            case 9U /* IND_ADDHANDLER */:
                if (io->io_Data) {
                    for (int i = 0; i < 16; i++) {
                        if (!g_inp_handlers[i]) { g_inp_handlers[i] = io->io_Data; break; }
                    }
                }
                return 0;
            case 10U /* IND_REMHANDLER */:
                if (io->io_Data) {
                    for (int i = 0; i < 16; i++) {
                        if (g_inp_handlers[i] == io->io_Data) { g_inp_handlers[i] = NULL; break; }
                    }
                }
                return 0;
            case 11U /* IND_WRITEEVENT */:
            case 24U /* IND_ADDEVENT (V47) */:
                return 0;
            case 12U /* IND_SETTHRESH */:
                if (ior->io_Message.mn_Length >= 40U) {
                    g_inp_thresh = ((const struct timerequest *)ior)->tr_time;
                }
                (void)g_inp_thresh;
                return 0;
            case 13U /* IND_SETPERIOD */:
                if (ior->io_Message.mn_Length >= 40U) {
                    g_inp_period = ((const struct timerequest *)ior)->tr_time;
                }
                (void)g_inp_period;
                return 0;
            case 14U /* IND_SETMPORT */:
                g_inp_mport = io->io_Data;
                (void)g_inp_mport;
                return 0;
            case 15U /* IND_SETMTYPE */:
                if (io->io_Data && io->io_Length >= 1U) {
                    g_inp_mtype = *(const UBYTE *)io->io_Data;
                } else {
                    g_inp_mtype = (UBYTE)(io->io_Length & 0xFFU);
                }
                (void)g_inp_mtype;
                return 0;
            case 16U /* IND_SETMTRIG */:
                if (io->io_Data && io->io_Length >= 8U) k68_memcpy(g_inp_mtrig, io->io_Data, 8);
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_FLUSH,
                    9U, 10U, 11U, 12U, 13U, 14U, 15U, 16U, 24U,
                    NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_INPUT, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "keyboard.device") == 0) {
        static APTR g_kbd_reset_h[8];
        switch (raw_cmd) {
            case CMD_RESET:
            case CMD_CLEAR:
            case CMD_FLUSH:
                return 0;
            case 9U /* KBD_READEVENT */:
                io->io_Actual = 0;
                return 0;
            case 10U /* KBD_READMATRIX */:
                if (io->io_Data) {
                    ULONG n = io->io_Length < 16U ? io->io_Length : 16U;
                    UBYTE km[16];
                    fs_wr32be(km + 0,  pv_r32(KPV_CHIPSET_BASE + KPV_CS_KEYMAP0 + 0U));
                    fs_wr32be(km + 4,  pv_r32(KPV_CHIPSET_BASE + KPV_CS_KEYMAP0 + 4U));
                    fs_wr32be(km + 8,  pv_r32(KPV_CHIPSET_BASE + KPV_CS_KEYMAP0 + 8U));
                    fs_wr32be(km + 12, pv_r32(KPV_CHIPSET_BASE + KPV_CS_KEYMAP0 + 12U));
                    k68_memcpy(io->io_Data, km, n);
                    io->io_Actual = n;
                }
                return 0;
            case 11U /* KBD_ADDRESETHANDLER */:
                if (io->io_Data) {
                    for (int i = 0; i < 8; i++) {
                        if (!g_kbd_reset_h[i]) { g_kbd_reset_h[i] = io->io_Data; break; }
                    }
                }
                return 0;
            case 12U /* KBD_REMRESETHANDLER */:
                if (io->io_Data) {
                    for (int i = 0; i < 8; i++) {
                        if (g_kbd_reset_h[i] == io->io_Data) { g_kbd_reset_h[i] = NULL; break; }
                    }
                }
                return 0;
            case 13U /* KBD_RESETHANDLERDONE */:
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_CLEAR, CMD_FLUSH,
                    9U, 10U, 11U, 12U, 13U, NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_KEYBOARD, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "gameport.device") == 0) {
        static uint8_t g_gp_ctype[2] = { 1, 0 }; /* unit 0 = GPCT_MOUSE, unit 1 = GPCT_NOCONTROLLER */
        static uint8_t g_gp_trig[2][8];
        int u = (int)sys_dev_unit_num(ior->io_Unit);
        if (u < 0 || u >= 2) u = 0;
        switch (raw_cmd) {
            case CMD_RESET:
            case CMD_CLEAR:
            case CMD_FLUSH:
                return 0;
            case 9U /* GPD_READEVENT */:
                io->io_Actual = 0;
                if (io->io_Data && io->io_Length >= 22U) {
                    UBYTE *ev = (UBYTE *)io->io_Data;
                    k68_memset(ev, 0, 22U);
                    ULONG jp = pv_r32(KPV_CHIPSET_BASE + (u == 0 ? KPV_CS_JOY0 : KPV_CS_JOY1));
                    ev[4] = (u == 0) ? 2U : 1U; /* IECLASS_RAWMOUSE / IECLASS_RAWKEY */
                    UWORD code = 0x00FFU; /* IECODE_NOBUTTON */
                    if (jp & (1U << 22)) code = 0x68U; /* LBUTTON */
                    else if (jp & (1U << 23)) code = 0x69U; /* RBUTTON */
                    fs_wr16be(ev + 6, code);
                    fs_wr16be(ev + 10, (UWORD)(jp & 0xFFU));
                    fs_wr16be(ev + 12, (UWORD)((jp >> 8) & 0xFFU));
                    struct k68_timeval tv;
                    timer_GetSysTime(&tv);
                    fs_wr32be(ev + 14, tv.tv_secs);
                    fs_wr32be(ev + 18, tv.tv_micro);
                    io->io_Actual = 22U;
                }
                return 0;
            case 10U /* GPD_ASKCTYPE */:
                if (io->io_Data && io->io_Length >= 1U) {
                    *(uint8_t *)io->io_Data = g_gp_ctype[u];
                    io->io_Actual = 1U;
                }
                return 0;
            case 11U /* GPD_SETCTYPE */:
                if (io->io_Data && io->io_Length >= 1U) {
                    g_gp_ctype[u] = *(const uint8_t *)io->io_Data;
                    io->io_Actual = 1U;
                }
                return 0;
            case 12U /* GPD_ASKTRIGGER */:
                if (io->io_Data && io->io_Length >= 8U) {
                    k68_memcpy(io->io_Data, g_gp_trig[u], 8);
                    io->io_Actual = 8U;
                }
                return 0;
            case 13U /* GPD_SETTRIGGER */:
                if (io->io_Data && io->io_Length >= 8U) {
                    k68_memcpy(g_gp_trig[u], io->io_Data, 8);
                    io->io_Actual = 8U;
                }
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_CLEAR, CMD_FLUSH,
                    9U, 10U, 11U, 12U, 13U, NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_GAMEPORT, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    {
        int is_ser = (k68_stricmp(devName, "serial.device") == 0);
        if (is_ser || k68_stricmp(devName, "parallel.device") == 0) {
            int u = (int)sys_dev_unit_num(ior->io_Unit);
            if (u < 0 || u >= 4) u = 0;
            int use_prn = (!is_ser) || (u == 1);
            uint32_t base = use_prn ? KPV_PRN_BASE : KPV_USBSER_BASE;
            if (!use_prn) pv_w32(KPV_USBSER_BASE + KPV_USBSER_UNIT, (uint32_t)u);
            switch (raw_cmd) {
                case CMD_WRITE:
                    io->io_Actual = pv_port_xfer(base, (uint8_t)use_prn, 0, io->io_Data, io->io_Length);
                    if (!is_ser) pv_w32(KPV_PRN_BASE + 0x10U, 3U);
                    return 0;
                case CMD_READ:
                    io->io_Actual = (is_ser && u == 1) ? 0
                        : pv_port_xfer(base, (uint8_t)use_prn, 1, io->io_Data, io->io_Length);
                    return 0;
                case CMD_RESET:
                case CMD_FLUSH:
                    pv_w32(base + (use_prn ? 0x10U : KPV_USBSER_CMD),
                           use_prn ? ((raw_cmd == CMD_RESET) ? 2U : 3U)
                                   : ((raw_cmd == CMD_RESET) ? 4U : 5U));
                    io->io_Actual = 0;
                    return 0;
                case CMD_CLEAR:
                case CMD_STOP:
                case CMD_START:
                    io->io_Actual = 0;
                    return 0;
                case 9U /* SDCMD_QUERY / PDCMD_QUERY */:
                    if (is_ser) {
                        if (ior->io_Message.mn_Length >= 82U) {
                            ((uint8_t *)ior)[80] = 0U;
                            ((uint8_t *)ior)[81] = 0U;
                        }
                        io->io_Actual = use_prn ? 0 : pv_r32(KPV_USBSER_BASE + KPV_USBSER_RX_AVAIL);
                    } else {
                        if (ior->io_Message.mn_Length >= 53U) {
                            ((uint8_t *)ior)[52] = (pv_r32(KPV_PRN_BASE + 0x04U) == 0U) ? 0U : 3U;
                        }
                        io->io_Actual = 0;
                    }
                    return 0;
                case 10U /* SDCMD_BREAK / PDCMD_SETPARAMS */:
                    if (is_ser && !use_prn) {
                        ULONG brk_us = (ior->io_Message.mn_Length >= 68U)
                            ? fs_rd32be((const uint8_t *)ior + 64) : 250000U;
                        ULONG brk_ms = brk_us ? (brk_us / 1000U) : 250U;
                        if (brk_ms == 0U) brk_ms = 1U;
                        pv_w32(KPV_USBSER_BASE + KPV_USBSER_ARG0, brk_ms);
                        pv_w32(KPV_USBSER_BASE + KPV_USBSER_CMD, 6U);
                    }
                    io->io_Actual = 0;
                    return 0;
                case 11U /* SDCMD_SETPARAMS */:
                    if (!is_ser) { ior->io_Error = (BYTE)IOERR_NOCMD; return IOERR_NOCMD; }
                    if (ior->io_Message.mn_Length >= 80U) {
                        const uint8_t *raw = (const uint8_t *)ior;
                        ULONG baud = fs_rd32be(raw + 60);
                        if (baud == 0U) {
                            ior->io_Error = (BYTE)SerErr_BaudMismatch;
                            return SerErr_BaudMismatch;
                        }
                        if (!use_prn) {
                            uint8_t par = (raw[79] & SERF_PARTY_ON)
                                ? ((raw[79] & SERF_PARTY_ODD) ? 1U : 2U) : 0U;
                            pv_w32(KPV_USBSER_BASE + KPV_USBSER_BAUD, baud);
                            pv_w32(KPV_USBSER_BASE + KPV_USBSER_LINE,
                                   (uint32_t)(raw[77] ? raw[77] : 8U) | ((uint32_t)par << 8) |
                                   ((uint32_t)(raw[78] ? raw[78] : 1U) << 16) | 0x03000000U);
                            pv_w32(KPV_USBSER_BASE + KPV_USBSER_CMD, 3U);
                        }
                    }
                    return 0;
                case NSCMD_DEVICEQUERY: {
                    static const UWORD ser_cmds[] = {
                        CMD_RESET, CMD_READ, CMD_WRITE, CMD_CLEAR, CMD_STOP, CMD_START, CMD_FLUSH,
                        9U, 10U, 11U, NSCMD_DEVICEQUERY, 0
                    };
                    static const UWORD par_cmds[] = {
                        CMD_RESET, CMD_READ, CMD_WRITE, CMD_CLEAR, CMD_STOP, CMD_START, CMD_FLUSH,
                        9U, 10U, NSCMD_DEVICEQUERY, 0
                    };
                    return fill_nsd_query(io, (UWORD)(is_ser ? NSDEVTYPE_SERIAL : NSDEVTYPE_PARALLEL),
                                          0, is_ser ? ser_cmds : par_cmds);
                }
                default:
                    ior->io_Error = (BYTE)IOERR_NOCMD;
                    return IOERR_NOCMD;
            }
        }
    }

    if (k68_stricmp(devName, "amiganet.device") == 0) {
        static BOOL g_s2_online = TRUE;
        static ULONG g_s2_tx_pkts = 0, g_s2_rx_pkts = 0, g_s2_reconfigs = 0;
        static struct k68_timeval g_s2_last_start = { 0, 0 };
        uint8_t *raw = (uint8_t *)ior;
        UWORD mn_len = ior->io_Message.mn_Length;
        APTR stat_ptr = (mn_len >= 84U) ? ((struct IOSana2Req *)ior)->ios2_StatData : io->io_Data;
        if (mn_len >= 36U) fs_wr32be(raw + 32, 0U); /* clear ios2_WireError */
        switch (raw_cmd) {
            case CMD_RESET:
            case CMD_FLUSH:
            case S2_CONFIGINTERFACE:
                g_s2_online = TRUE;
                g_s2_reconfigs++;
                timer_GetSysTime(&g_s2_last_start);
                return 0;
            case S2_ONLINE:
                g_s2_online = TRUE;
                timer_GetSysTime(&g_s2_last_start);
                return 0;
            case S2_OFFLINE:
                g_s2_online = FALSE;
                return 0;
            case S2_DEVICEQUERY:
                if (stat_ptr) {
                    uint8_t *q = (uint8_t *)stat_ptr;
                    uint32_t avail = fs_rd32be(q + 0);
                    if (avail >= 30U) {
                        uint32_t sup = (avail >= 34U) ? 34U : 30U;
                        fs_wr32be(q + 4, sup);         /* SizeSupplied */
                        fs_wr32be(q + 8, 0U);          /* DevQueryFormat */
                        fs_wr32be(q + 12, 2U);         /* DeviceLevel = SANA-II Rev 2 */
                        fs_wr16be(q + 16, 48U);        /* AddrFieldSize (bits) */
                        fs_wr32be(q + 18, 1500U);      /* MTU */
                        fs_wr32be(q + 22, 100000000U); /* BPS (100 Mbps) */
                        fs_wr32be(q + 26, S2WireType_Ethernet);
                        if (avail >= 34U) fs_wr32be(q + 30, 1514U); /* RawMTU */
                    } else {
                        ior->io_Error = (BYTE)S2ERR_BAD_ARGUMENT;
                        if (mn_len >= 36U) fs_wr32be(raw + 32, S2WERR_BAD_STATDATA);
                        return S2ERR_BAD_ARGUMENT;
                    }
                } else {
                    ior->io_Error = (BYTE)S2ERR_BAD_ARGUMENT;
                    if (mn_len >= 36U) fs_wr32be(raw + 32, S2WERR_NULL_POINTER);
                    return S2ERR_BAD_ARGUMENT;
                }
                return 0;
            case S2_GETSTATIONADDRESS: {
                uint32_t mlo = pv_r32(KPV_NET_BASE + 0x04);
                uint32_t mhi = pv_r32(KPV_NET_BASE + 0x08);
                uint8_t mac[6];
                mac[0] = (uint8_t)(mlo >> 24); mac[1] = (uint8_t)(mlo >> 16);
                mac[2] = (uint8_t)(mlo >> 8);  mac[3] = (uint8_t)mlo;
                mac[4] = (uint8_t)(mhi >> 8);  mac[5] = (uint8_t)mhi;
                if (mn_len >= 72U) {
                    k68_memset(raw + 40, 0, 16);
                    k68_memset(raw + 56, 0, 16);
                    k68_memcpy(raw + 40, mac, 6); /* ios2_SrcAddr */
                    k68_memcpy(raw + 56, mac, 6); /* ios2_DstAddr */
                }
                return 0;
            }
            case S2_ADDMULTICASTADDRESS:
            case S2_DELMULTICASTADDRESS:
            case S2_TRACKTYPE:
            case S2_UNTRACKTYPE:
            case S2_ONEVENT:
            case S2_READORPHAN:
            case S2_ADDMULTICASTADDRESSES:
            case S2_DELMULTICASTADDRESSES:
                return 0;
            case S2_GETTYPESTATS:
                if (stat_ptr) {
                    k68_memset(stat_ptr, 0, sizeof(struct Sana2PacketTypeStats));
                }
                return 0;
            case S2_GETSPECIALSTATS:
                if (stat_ptr) {
                    struct Sana2SpecialStatHeader *hdr = (struct Sana2SpecialStatHeader *)stat_ptr;
                    hdr->RecordCountSupplied = 0U;
                }
                return 0;
            case S2_GETGLOBALSTATS:
                if (stat_ptr) {
                    uint8_t *st = (uint8_t *)stat_ptr;
                    k68_memset(st, 0, sizeof(struct Sana2DeviceStats));
                    k68_net_info_t ni;
                    net_get_info(&ni);
                    fs_wr32be(st + 0,  ni.rx_pkts + g_s2_rx_pkts);
                    fs_wr32be(st + 4,  ni.tx_pkts + g_s2_tx_pkts);
                    fs_wr32be(st + 24, g_s2_reconfigs);
                    fs_wr32be(st + 28, g_s2_last_start.tv_secs);
                    fs_wr32be(st + 32, g_s2_last_start.tv_micro);
                }
                return 0;
            case S2_GETEXTENDEDGLOBALSTATS:
                if (stat_ptr) {
                    uint8_t *st = (uint8_t *)stat_ptr;
                    uint32_t req_len = fs_rd32be(st + 0);
                    if (req_len == 0U) req_len = sizeof(struct Sana2ExtDeviceStats);
                    uint32_t sup = (req_len < sizeof(struct Sana2ExtDeviceStats))
                        ? req_len : (uint32_t)sizeof(struct Sana2ExtDeviceStats);
                    k68_memset(st, 0, sup);
                    fs_wr32be(st + 0, req_len);
                    fs_wr32be(st + 4, sup);
                    k68_net_info_t ni;
                    net_get_info(&ni);
                    if (sup >= 16U) fs_wr32be(st + 12, ni.rx_pkts + g_s2_rx_pkts);
                    if (sup >= 24U) fs_wr32be(st + 20, ni.tx_pkts + g_s2_tx_pkts);
                    if (sup >= 56U) fs_wr32be(st + 52, g_s2_reconfigs);
                    if (sup >= 64U) {
                        fs_wr32be(st + 56, g_s2_last_start.tv_secs);
                        fs_wr32be(st + 60, g_s2_last_start.tv_micro);
                    }
                }
                return 0;
            case CMD_WRITE:
            case S2_BROADCAST:
            case S2_MULTICAST:
                if (!g_s2_online) {
                    ior->io_Error = (BYTE)S2ERR_OUTOFSERVICE;
                    if (mn_len >= 36U) fs_wr32be(raw + 32, S2WERR_UNIT_OFFLINE);
                    return S2ERR_OUTOFSERVICE;
                }
                g_s2_tx_pkts++;
                return 0;
            case CMD_READ:
                if (!g_s2_online) {
                    ior->io_Error = (BYTE)S2ERR_OUTOFSERVICE;
                    if (mn_len >= 36U) fs_wr32be(raw + 32, S2WERR_UNIT_OFFLINE);
                    return S2ERR_OUTOFSERVICE;
                }
                if (mn_len >= 76U) fs_wr32be(raw + 72, 0U); /* ios2_DataLength = 0 */
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_WRITE, CMD_FLUSH,
                    S2_DEVICEQUERY, S2_GETSTATIONADDRESS, S2_CONFIGINTERFACE,
                    S2_ADDMULTICASTADDRESS, S2_DELMULTICASTADDRESS,
                    S2_MULTICAST, S2_BROADCAST, S2_TRACKTYPE, S2_UNTRACKTYPE,
                    S2_GETTYPESTATS, S2_GETSPECIALSTATS, S2_GETGLOBALSTATS,
                    S2_ONEVENT, S2_READORPHAN, S2_ONLINE, S2_OFFLINE,
                    S2_GETEXTENDEDGLOBALSTATS, NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_SANA2, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "usbhid.device") == 0) {
        switch (raw_cmd) {
            case CMD_RESET:
            case CMD_CLEAR:
            case CMD_FLUSH:
                return 0;
            case CMD_READ:
                io->io_Actual = 0;
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = { CMD_RESET, CMD_READ, CMD_CLEAR, CMD_FLUSH, NSCMD_DEVICEQUERY, 0 };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_INPUT, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "lpr.device") == 0) {
        switch (raw_cmd) {
            case CMD_RESET:
            case CMD_FLUSH:
                return 0;
            case CMD_WRITE:
                if (io->io_Data && io->io_Length > 0) {
                    char msg[96];
                    (void)prn_write_job(NULL, (const uint8_t *)io->io_Data, io->io_Length, msg, sizeof(msg));
                    io->io_Actual = io->io_Length;
                }
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = { CMD_RESET, CMD_WRITE, CMD_FLUSH, NSCMD_DEVICEQUERY, 0 };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_PRINTER, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "nullmodem.device") == 0) {
        static uint8_t  g_nm_buf[2][1024];
        static uint32_t g_nm_r[2], g_nm_w[2], g_nm_cnt[2];
        uint32_t u = sys_dev_unit_num(ior->io_Unit) & 1U;
        uint32_t peer = u ^ 1U;
        switch (raw_cmd) {
            case CMD_RESET:
            case CMD_CLEAR:
            case CMD_FLUSH:
                g_nm_r[u] = g_nm_w[u] = g_nm_cnt[u] = 0U;
                return 0;
            case CMD_STOP:
            case CMD_START:
            case 10U /* SDCMD_BREAK */:
                io->io_Actual = 0U;
                return 0;
            case CMD_WRITE:
                if (io->io_Data && io->io_Length > 0) {
                    const uint8_t *src = (const uint8_t *)io->io_Data;
                    ULONG wr = 0U;
                    while (wr < io->io_Length && g_nm_cnt[peer] < sizeof(g_nm_buf[0])) {
                        g_nm_buf[peer][g_nm_w[peer]] = src[wr++];
                        g_nm_w[peer] = (g_nm_w[peer] + 1U) % sizeof(g_nm_buf[0]);
                        g_nm_cnt[peer]++;
                    }
                    io->io_Actual = wr;
                }
                return 0;
            case CMD_READ:
                if (io->io_Data && io->io_Length > 0) {
                    uint8_t *dst = (uint8_t *)io->io_Data;
                    ULONG rd = 0U;
                    while (rd < io->io_Length && g_nm_cnt[u] > 0U) {
                        dst[rd++] = g_nm_buf[u][g_nm_r[u]];
                        g_nm_r[u] = (g_nm_r[u] + 1U) % sizeof(g_nm_buf[0]);
                        g_nm_cnt[u]--;
                    }
                    io->io_Actual = rd;
                }
                return 0;
            case 9U /* SDCMD_QUERY */:
                io->io_Actual = g_nm_cnt[u];
                if (ior->io_Message.mn_Length >= 82U) {
                    ((uint8_t *)ior)[80] = 0; ((uint8_t *)ior)[81] = 0;
                }
                return 0;
            case 11U /* SDCMD_SETPARAMS */:
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_WRITE, CMD_CLEAR, CMD_STOP, CMD_START, CMD_FLUSH,
                    9U, 10U, 11U, NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_SERIAL, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "telser.device") == 0) {
        static uint8_t  g_ts_buf[512];
        static uint32_t g_ts_r = 0, g_ts_w = 0, g_ts_cnt = 0;
        static int      g_ts_sock = -1;
        switch (raw_cmd) {
            case CMD_RESET:
            case CMD_CLEAR:
            case CMD_FLUSH:
                if (g_ts_sock >= 0) { (void)bsd_close_socket(g_ts_sock); g_ts_sock = -1; }
                g_ts_r = g_ts_w = g_ts_cnt = 0U;
                return 0;
            case CMD_STOP:
            case CMD_START:
            case 10U /* SDCMD_BREAK */:
                io->io_Actual = 0U;
                return 0;
            case CMD_WRITE:
                if (io->io_Data && io->io_Length > 0) {
                    const uint8_t *src = (const uint8_t *)io->io_Data;
                    if (g_ts_sock >= 0) {
                        int s = bsd_send(g_ts_sock, src, io->io_Length, 0);
                        io->io_Actual = (s > 0) ? (ULONG)s : 0U;
                        return (s >= 0) ? 0 : 1;
                    }
                    char cmdbuf[128];
                    ULONG cl = (io->io_Length < sizeof(cmdbuf) - 1U) ? io->io_Length : (sizeof(cmdbuf) - 1U);
                    k68_memcpy(cmdbuf, src, cl);
                    cmdbuf[cl] = '\0';
                    const char *rep = "\r\nOK\r\n";
                    if (k68_strnicmp(cmdbuf, "ATI", 3) == 0) rep = "\r\nAmigaOS68k Telser 47.1\r\nOK\r\n";
                    else if (k68_strnicmp(cmdbuf, "ATDT", 4) == 0) {
                        const char *hp = cmdbuf + 4;
                        while (*hp == ' ' || *hp == '\t') hp++;
                        char host[64]; size_t hi = 0;
                        while (*hp && *hp != ':' && *hp != '\r' && *hp != '\n' && *hp != ' ' && hi + 1 < sizeof(host)) host[hi++] = *hp++;
                        host[hi] = '\0';
                        uint32_t port = 23U;
                        if (*hp == ':') { hp++; port = 0; while (*hp >= '0' && *hp <= '9') port = port * 10U + (uint32_t)(*hp++ - '0'); }
                        uint32_t ip_be = 0U;
                        int ok = 0;
                        if (host[0] && port > 0U && port <= 65535U && net_dns_resolve(host, &ip_be) == 0) {
                            int s = bsd_socket(2, 1, 0);
                            if (s >= 0) {
                                k68_sockaddr_in_t sa; k68_memset(&sa, 0, sizeof(sa));
                                sa.sin_family = 2;
                                sa.sin_port = (uint16_t)(((port & 0xFFU) << 8) | ((port >> 8) & 0xFFU));
                                sa.sin_addr = ip_be;
                                if (bsd_connect(s, &sa, sizeof(sa)) == 0) { g_ts_sock = s; ok = 1; }
                                else bsd_close_socket(s);
                            }
                        }
                        rep = ok ? "\r\nCONNECT 115200\r\n" : "\r\nNO CARRIER\r\n";
                    }
                    for (const char *p = rep; *p && g_ts_cnt < sizeof(g_ts_buf); p++) {
                        g_ts_buf[g_ts_w] = (uint8_t)*p;
                        g_ts_w = (g_ts_w + 1U) % sizeof(g_ts_buf);
                        g_ts_cnt++;
                    }
                    io->io_Actual = io->io_Length;
                }
                return 0;
            case CMD_READ:
                if (io->io_Data && io->io_Length > 0) {
                    uint8_t *dst = (uint8_t *)io->io_Data;
                    if (g_ts_sock >= 0 && g_ts_cnt == 0U) {
                        int r = bsd_recv(g_ts_sock, dst, io->io_Length, 0);
                        io->io_Actual = (r > 0) ? (ULONG)r : 0U;
                        return (r >= 0) ? 0 : 1;
                    }
                    ULONG rd = 0U;
                    while (rd < io->io_Length && g_ts_cnt > 0U) {
                        dst[rd++] = g_ts_buf[g_ts_r];
                        g_ts_r = (g_ts_r + 1U) % sizeof(g_ts_buf);
                        g_ts_cnt--;
                    }
                    io->io_Actual = rd;
                }
                return 0;
            case 9U /* SDCMD_QUERY */:
                io->io_Actual = g_ts_cnt;
                if (ior->io_Message.mn_Length >= 82U) {
                    /* Active-low CIA-B bits: bit 5 = DCD (0 when connected, 1 when offline) */
                    UWORD st = (g_ts_sock >= 0) ? 0x0000U : 0x0020U;
                    fs_wr16be((uint8_t *)ior + 80, st);
                }
                return 0;
            case 11U /* SDCMD_SETPARAMS */:
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_WRITE, CMD_CLEAR, CMD_STOP, CMD_START, CMD_FLUSH,
                    9U, 10U, 11U, NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_SERIAL, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "ahi.device") == 0) {
        return ahi_dev_dispatch(ior);
    }

    if (k68_stricmp(devName, "midi.device") == 0) {
        extern LONG midi_dev_dispatch(struct IORequest *ior);
        return midi_dev_dispatch(ior);
    }
    if (k68_stricmp(devName, "scanner.device") == 0) {
        extern LONG scanner_dev_dispatch(struct IORequest *ior);
        return scanner_dev_dispatch(ior);
    }

    if (k68_stricmp(devName, "audio.device") == 0) {
        /* Exact NDK 3.2R4 struct IOAudio offsets (sizeof == 68):
         *   ioa_AllocKey@32 (UWORD), ioa_Data@34 (UBYTE*), ioa_Length@38 (ULONG),
         *   ioa_Period@42 (UWORD), ioa_Volume@44 (UWORD), ioa_Cycles@46 (UWORD),
         *   ioa_WriteMsg@48 (struct Message, 20 bytes) */
        const UBYTE *raw = (const UBYTE *)ior;
        UWORD mn_len = ior->io_Message.mn_Length;
        int len_ok_key = (mn_len == 0U || mn_len >= 34U);
        int len_ok_map = (mn_len == 0U || mn_len >= 42U);
        int len_ok_pv  = (mn_len == 0U || mn_len >= 46U);
        UWORD key = len_ok_key ? fs_rd16be(raw + 32) : 0U;
        UBYTE req_mask = (UBYTE)((uintptr_t)ior->io_Unit & 0x0FU);
        switch (raw_cmd) {
            case 32U /* ADCMD_ALLOCATE */:
                return audio_try_allocate(ior, 1, 0);
            case 9U /* ADCMD_FREE */:
                audio_free_channels(ior, 1);
                return 0;
            case 10U /* ADCMD_SETPREC */: {
                UBYTE owned = audio_owned_mask(ior);
                if (req_mask != 0U && owned == 0U) {
                    ior->io_Error = (BYTE)ADIOERR_NOALLOCATION;
                    return ADIOERR_NOALLOCATION;
                }
                for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
                    if (owned & (1U << c)) {
                        g_aud.prec[c] = ior->io_Message.mn_Node.ln_Pri;
                    }
                }
                audio_service_waiters();
                return 0;
            }
            case 11U /* ADCMD_FINISH */: {
                UBYTE owned = audio_owned_mask(ior);
                if (owned == 0U) {
                    ior->io_Error = (BYTE)ADIOERR_NOALLOCATION;
                    return ADIOERR_NOALLOCATION;
                }
                for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
                    if (owned & (1U << c)) g_aud.last_write[c] = NULL;
                }
                pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG0, (ULONG)owned);
                pv_w32(KPV_CHIPSET_BASE + KPV_CS_CMD, 7U);
                return 0;
            }
            case 12U /* ADCMD_PERVOL */: {
                UBYTE owned = audio_owned_mask(ior);
                if (owned == 0U) {
                    ior->io_Error = (BYTE)ADIOERR_NOALLOCATION;
                    return ADIOERR_NOALLOCATION;
                }
                if (len_ok_pv) {
                    UWORD p = fs_rd16be(raw + 42);
                    UWORD v = fs_rd16be(raw + 44);
                    if (v > 64U) v = 64U;
                    for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
                        if (!(owned & (1U << c))) continue;
                        if (p) g_aud.per[c] = p;
                        g_aud.vol[c] = v;
                        pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG0, (ULONG)(1U << c));
                        pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG1, ((ULONG)g_aud.per[c] << 16) | (ULONG)g_aud.vol[c]);
                        pv_w32(KPV_CHIPSET_BASE + KPV_CS_CMD, 8U);
                    }
                }
                return 0;
            }
            case 13U /* ADCMD_LOCK */: {
                if (req_mask == 0U || key == 0U) {
                    ior->io_Error = (BYTE)ADIOERR_NOALLOCATION;
                    return ADIOERR_NOALLOCATION;
                }
                for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
                    if ((req_mask & (1U << c)) && g_aud.key[c] != key) {
                        ior->io_Error = (BYTE)ADIOERR_NOALLOCATION;
                        return ADIOERR_NOALLOCATION;
                    }
                }
                if (!(ior->io_Flags & IOF_QUICK) && ior->io_Message.mn_ReplyPort != NULL) {
                    for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
                        if (req_mask & (1U << c)) {
                            g_aud.lock_req[c] = ior;
                        }
                    }
                    ior->io_Flags &= (UBYTE)~IOF_QUICK;
                    ior->io_Message.mn_Node.ln_Type = NT_MESSAGE;
                    ior->io_Error = 0;
                    return 0;
                }
                g_aud.locked_sync_mask |= req_mask;
                return 0;
            }
            case 14U /* ADCMD_WAITCYCLE */: {
                UBYTE owned = audio_owned_mask(ior);
                if (owned == 0U) {
                    ior->io_Error = (BYTE)ADIOERR_NOALLOCATION;
                    return ADIOERR_NOALLOCATION;
                }
                return 0;
            }
            case CMD_READ: {
                /* AmigaOS 3.1/3.2 spec: do NOT touch io_Actual (overlaps ioa_AllocKey@32..33).
                 * Return pointer to current active write IOAudio in ioa_Data@34. */
                int first = -1;
                for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
                    if (req_mask & (1U << c)) { first = c; break; }
                }
                if (mn_len == 0U || mn_len >= 38U) {
                    fs_wr32be((UBYTE *)ior + 34,
                              (ULONG)(uintptr_t)((first >= 0) ? g_aud.last_write[first] : NULL));
                }
                return 0;
            }
            case CMD_WRITE: {
                UBYTE owned = audio_owned_mask(ior);
                if (owned == 0U) {
                    ior->io_Error = (BYTE)ADIOERR_NOALLOCATION;
                    return ADIOERR_NOALLOCATION;
                }
                if (len_ok_map) {
                    const signed char *s8 = (const signed char *)(uintptr_t)fs_rd32be(raw + 34);
                    ULONG len = fs_rd32be(raw + 38);
                    UWORD period = len_ok_pv ? fs_rd16be(raw + 42) : 0U;
                    UWORD vol = len_ok_pv ? fs_rd16be(raw + 44) : 64U;
                    if (vol > 64U) vol = 64U;
                    if (s8 && len > 0U) {
                        ULONG pa = k68_pv_buf_to_pa(s8);
                        ULONG plen = (len > 65536U) ? 65536U : len;
                        for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
                            if (!(owned & (1U << c))) continue;
                            g_aud.last_write[c] = ior;
                            if ((ior->io_Flags & ADIOF_PERVOL) || g_aud.per[c] == 0U) {
                                if (period) g_aud.per[c] = period;
                                g_aud.vol[c] = vol;
                            }
                            pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG0, (ULONG)c);
                            pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG1, pa);
                            pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG2, plen);
                            pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG3, ((ULONG)g_aud.per[c] << 16) | (ULONG)g_aud.vol[c]);
                            pv_w32(KPV_CHIPSET_BASE + KPV_CS_CMD, 6U);
                        }
                        pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG0, 512U);
                        pv_w32(KPV_CHIPSET_BASE + KPV_CS_CMD, 4U);
                    }
                    if ((ior->io_Flags & ADIOF_WRITEMESSAGE) && (mn_len == 0U || mn_len >= 68U)) {
                        struct Message *wm = (struct Message *)(void *)((UBYTE *)ior + 48);
                        if (wm->mn_ReplyPort) {
                            wm->mn_Node.ln_Type = NT_REPLYMSG;
                            exec_reply_msg(wm);
                        }
                    }
                }
                return 0;
            }
            case CMD_STOP:
            case CMD_FLUSH:
            case CMD_RESET:
            case CMD_START: {
                UBYTE owned = audio_owned_mask(ior);
                if (req_mask != 0U && key != 0U && owned == 0U) {
                    ior->io_Error = (BYTE)ADIOERR_NOALLOCATION;
                    return ADIOERR_NOALLOCATION;
                }
                UBYTE target = owned ? owned : 0x0FU;
                for (int c = 0; c < AUDIO_MAX_CHANS; c++) {
                    if (target & (1U << c)) {
                        g_aud.stopped[c] = (raw_cmd == CMD_STOP) ? 1U : 0U;
                        if (raw_cmd == CMD_FLUSH || raw_cmd == CMD_RESET) {
                            g_aud.last_write[c] = NULL;
                        }
                    }
                }
                if (raw_cmd != CMD_START) {
                    pv_w32(KPV_CHIPSET_BASE + KPV_CS_ARG0, (ULONG)target);
                    pv_w32(KPV_CHIPSET_BASE + KPV_CS_CMD, 7U);
                    if (target == 0x0FU) pv_w32(KPV_AUD_BASE + 0x00, 4);
                }
                return 0;
            }
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_WRITE, CMD_STOP, CMD_START, CMD_FLUSH,
                    9U, 10U, 11U, 12U, 13U, 14U, 32U, NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_AUDIOARD, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    if (k68_stricmp(devName, "narrator.device") == 0) {
        switch (raw_cmd) {
            case CMD_WRITE:
                if (io->io_Data && io->io_Length > 0) {
                    int speed_pct = 100, pitch_pct = 100, mode = NARRATOR_MODE_NATURAL, vol_64 = 64;
                    ULONG play_rate = NARRATOR_SAMPLE_RATE;
                    BOOL female = FALSE;
                    if (ior->io_Message.mn_Length >= 56U) {
                        const UBYTE *raw = (const UBYTE *)ior;
                        UWORD nrate  = fs_rd16be(raw + 48);
                        UWORD npitch = fs_rd16be(raw + 50);
                        UWORD nmode  = fs_rd16be(raw + 52);
                        UWORD nsex   = fs_rd16be(raw + 54);
                        if (nrate < 40U || nrate > 400U) { ior->io_Error = (BYTE)ND_RateErr; return ND_RateErr; }
                        if (npitch < 65U || npitch > 320U) { ior->io_Error = (BYTE)ND_PitchErr; return ND_PitchErr; }
                        if (nmode > 2U) { ior->io_Error = (BYTE)ND_ModeErr; return ND_ModeErr; }
                        if (nsex > 1U) { ior->io_Error = (BYTE)ND_SexErr; return ND_SexErr; }
                        speed_pct = (int)(((ULONG)nrate * 100U) / 150U);
                        pitch_pct = (int)(((ULONG)npitch * 100U) / 110U);
                        mode = (int)nmode;
                        female = (nsex == 1U) ? TRUE : FALSE;
                        if (ior->io_Message.mn_Length >= 64U) {
                            UWORD nvol = fs_rd16be(raw + 62);
                            if (nvol > 64U) { ior->io_Error = (BYTE)ND_VolErr; return ND_VolErr; }
                            if (nvol > 0U) vol_64 = (int)nvol;
                        }
                        if (ior->io_Message.mn_Length >= 66U) {
                            UWORD nfreq = fs_rd16be(raw + 64);
                            if (nfreq != 0U && (nfreq < 5000U || nfreq > 28000U)) {
                                ior->io_Error = (BYTE)ND_FreqErr;
                                return ND_FreqErr;
                            }
                            if (nfreq >= 5000U && nfreq != 22200U) {
                                ULONG scaled = ((ULONG)NARRATOR_SAMPLE_RATE * (ULONG)nfreq) / 22200U;
                                if (scaled >= 8000U && scaled <= 32000U) play_rate = scaled;
                            }
                        }
                    }
                    ULONG len = io->io_Length;
                    if (len > 511U) len = 511U;
                    char ph[512];
                    k68_memcpy(ph, io->io_Data, len);
                    ph[len] = '\0';
                    int16_t *pcm = (int16_t *)k68_malloc((size_t)NARRATOR_MAX_SAMPLES * sizeof(int16_t));
                    if (pcm) {
                        ULONG n = narrator_synth_phonemes_ex(ph, pitch_pct, speed_pct, female, mode, vol_64, pcm, NARRATOR_MAX_SAMPLES);
                        if (n > 0U) narrator_play_pcm16(pcm, n, play_rate);
                        k68_free(pcm);
                    }
                    io->io_Actual = io->io_Length;
                }
                return 0;
            case CMD_READ:
                /* Exact NDK 3.2R4 struct mouth_rb: width@88, height@89, shape@90, sync@91 */
                if (ior->io_Message.mn_Length >= 92U) {
                    UBYTE *raw = (UBYTE *)ior;
                    raw[88] = 0U; /* mouth width */
                    raw[89] = 0U; /* mouth height */
                    raw[90] = 0U; /* mouth shape */
                    raw[91] = 0U; /* sync */
                    io->io_Actual = 4U;
                } else if (ior->io_Message.mn_Length >= 90U) {
                    UBYTE *raw = (UBYTE *)ior;
                    raw[88] = 0U;
                    raw[89] = 0U;
                    io->io_Actual = 2U;
                }
                return 0;
            case CMD_STOP:
            case CMD_FLUSH:
            case CMD_RESET:
            case CMD_START:
                if (raw_cmd != CMD_START) pv_w32(KPV_AUD_BASE + 0x00, 4);
                return 0;
            case NSCMD_DEVICEQUERY: {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_READ, CMD_WRITE, CMD_STOP, CMD_START, CMD_FLUSH,
                    NSCMD_DEVICEQUERY, 0
                };
                return fill_nsd_query(io, (UWORD)NSDEVTYPE_UNKNOWN, 0, cmds);
            }
            default:
                ior->io_Error = (BYTE)IOERR_NOCMD;
                return IOERR_NOCMD;
        }
    }

    ior->io_Error = (BYTE)IOERR_NOCMD;
    return IOERR_NOCMD;
}

/* ==================== Resources ==================== */
static uint8_t g_battmem_store[32];
static uint32_t g_potgo_bits = 0xFFFFU;
static char *g_misc_owners[4] = { NULL, NULL, NULL, NULL };
static ULONG g_battclock_offset = 0;
static struct FileSysResource g_fsr;

void  bc_ResetBattClock(void) { g_battclock_offset = 0; }
ULONG bc_ReadBattClock(void) {
    uint32_t u = k68_rtc_now_sec();
    ULONG am = (u > 252460800U) ? (u - 252460800U) : u;
    return am + g_battclock_offset;
}
void  bc_WriteBattClock(ULONG secs) {
    uint32_t u = k68_rtc_now_sec();
    ULONG am = (u > 252460800U) ? (u - 252460800U) : u;
    g_battclock_offset = secs - am;
}

static UWORD g_inp_qual = 0;
UWORD inp_PeekQualifier(void) { return g_inp_qual; }

static LONG g_bm_sem_cnt = 0;
void bm_ObtainSemaphore(void)  { g_bm_sem_cnt++; }
void bm_ReleaseSemaphore(void) { if (g_bm_sem_cnt > 0) g_bm_sem_cnt--; }
ULONG bm_ReadBattMem(APTR buf, ULONG offset, ULONG len) {
    if (!buf || offset + len > (ULONG)(sizeof(g_battmem_store) * 8U)) return 1;
    uint8_t *d = (uint8_t *)buf;
    ULONG nbytes = (len + 7U) / 8U;
    k68_memset(d, 0, nbytes);
    for (ULONG i = 0; i < len; i++) {
        ULONG sbit = offset + i;
        uint8_t bit = (uint8_t)((g_battmem_store[sbit >> 3] >> (7U - (sbit & 7U))) & 1U);
        if (bit) d[i >> 3] |= (uint8_t)(1U << (7U - (i & 7U)));
    }
    return 0;
}
ULONG bm_WriteBattMem(CONST_APTR buf, ULONG offset, ULONG len) {
    if (!buf || offset + len > (ULONG)(sizeof(g_battmem_store) * 8U)) return 1;
    const uint8_t *s = (const uint8_t *)buf;
    for (ULONG i = 0; i < len; i++) {
        ULONG dbit = offset + i;
        uint8_t bit = (uint8_t)((s[i >> 3] >> (7U - (i & 7U))) & 1U);
        uint8_t mask = (uint8_t)(1U << (7U - (dbit & 7U)));
        if (bit) g_battmem_store[dbit >> 3] |= mask;
        else     g_battmem_store[dbit >> 3] &= (uint8_t)~mask;
    }
    return 0;
}

char *misc_AllocMiscResource(ULONG unitNum, const char *name) {
    if (unitNum >= 4) return (char *)"INVALID";
    if (g_misc_owners[unitNum]) return g_misc_owners[unitNum];
    g_misc_owners[unitNum] = (char *)(name ? name : "owner");
    return NULL;
}
void misc_FreeMiscResource(ULONG unitNum) {
    if (unitNum < 4) g_misc_owners[unitNum] = NULL;
}

static UWORD g_potgo_alloc = 0;
UWORD potgo_AllocPotBits(ULONG bits) {
    UWORD req = (UWORD)(bits & 0xFFFFU);
    UWORD got = (UWORD)(req & (UWORD)~g_potgo_alloc);
    g_potgo_alloc |= got;
    return got;
}
void  potgo_FreePotBits(ULONG bits) {
    g_potgo_alloc &= (UWORD)~(bits & 0xFFFFU);
}
void  potgo_WritePotgo(ULONG word, ULONG mask) {
    g_potgo_bits = (g_potgo_bits & ~mask) | (word & mask);
#ifdef PFS3_FREESTANDING
    *(volatile UWORD *)(uintptr_t)0x00DFF034U = (UWORD)(g_potgo_bits & 0xFFFFU);
#endif
}

static APTR  g_cia_vec[5];
static UBYTE g_cia_mask = 0;
static UBYTE g_cia_icr = 0;
APTR  cia_AddICRVector(LONG icrBit, APTR interrupt) {
    if (icrBit < 0 || icrBit >= 5) return interrupt;
    if (g_cia_vec[icrBit]) return g_cia_vec[icrBit];
    g_cia_vec[icrBit] = interrupt;
    g_cia_mask |= (UBYTE)(1U << icrBit);
#ifdef PFS3_FREESTANDING
    *(volatile UBYTE *)(uintptr_t)0x00BFED01U = (UBYTE)(0x80U | (1U << icrBit));
#endif
    return NULL;
}
void  cia_RemICRVector(LONG icrBit, APTR interrupt) {
    if (icrBit >= 0 && icrBit < 5 && g_cia_vec[icrBit] == interrupt) {
        g_cia_vec[icrBit] = NULL;
        g_cia_mask &= (UBYTE)~(1U << icrBit);
#ifdef PFS3_FREESTANDING
        *(volatile UBYTE *)(uintptr_t)0x00BFED01U = (UBYTE)(1U << icrBit);
#endif
    }
}
static WORD cia_mask_op(UBYTE *reg, LONG mask) {
    WORD old = (WORD)*reg;
    if (mask & 0x80L) *reg |= (UBYTE)(mask & 0x1FL);
    else if (mask)    *reg &= (UBYTE)~(mask & 0x1FL);
    return old;
}
WORD  cia_AbleICR(LONG mask) {
#ifdef PFS3_FREESTANDING
    *(volatile UBYTE *)(uintptr_t)0x00BFED01U = (UBYTE)(mask & 0x9FL);
#endif
    return cia_mask_op(&g_cia_mask, mask);
}
WORD  cia_SetICR(LONG mask)  { return cia_mask_op(&g_cia_icr, mask); }

static UBYTE g_disk_alloc = 0;
BOOL  disk_AllocUnit(LONG unitNum) {
    if (unitNum < 0 || unitNum >= 4) return FALSE;
    UBYTE bit = (UBYTE)(1U << unitNum);
    if (g_disk_alloc & bit) return FALSE;
    g_disk_alloc |= bit;
    return TRUE;
}
void  disk_FreeUnit(LONG unitNum) {
    if (unitNum >= 0 && unitNum < 4) g_disk_alloc &= (UBYTE)~(1U << unitNum);
}
static APTR g_disk_owner = NULL;
APTR  disk_GetUnit(APTR uptr)      { g_disk_owner = uptr; return uptr; }
void  disk_GiveUnit(void)          { g_disk_owner = NULL; }
LONG  disk_GetUnitID(LONG unitNum) { return (unitNum >= 0 && unitNum < 4) ? 0 : -1L; } /* DRT_AMIGA / DRT_EMPTY */
LONG  disk_ReadUnitID(LONG unitNum){ return disk_GetUnitID(unitNum); }

struct FileSysResource *sys_get_filesysres(void) {
    if (!g_fsr.fsr_Creator) {
        g_fsr.fsr_Node.ln_Type = NT_RESOURCE;
        g_fsr.fsr_Node.ln_Name = "FileSystem.resource";
        g_fsr.fsr_Creator = "AmI x64 Rom v.07 (KS 40.68 compat)";
        exec_new_list(&g_fsr.fsr_FileSysEntries, NT_RESOURCE);
    }
    return &g_fsr;
}

static APTR g_card_owner = NULL;
ULONG card_OwnCard(APTR handle) {
    if (!handle) return 1U;
    if (g_card_owner && g_card_owner != handle) return 1U;
    return 1U; /* no physical PCMCIA card inserted in QEMU/host */
}
void  card_ReleaseCard(APTR handle, ULONG flags) { (void)flags; if (g_card_owner == handle) g_card_owner = NULL; }
APTR  card_GetCardMap(void) { return NULL; }
ULONG card_IfAmigaXIP(APTR handle) { (void)handle; return 0; }

/* ==================== expansion.library v40.2 ==================== */
#define MAX_CONFIG_DEVS 8
static uint8_t *g_cfgdevs[MAX_CONFIG_DEVS];
static int g_cfgdev_cnt = 0;
static APTR g_cur_binding = NULL;
static APTR g_exp_dosnodes[8];
static int g_exp_dosnode_cnt = 0;

APTR exp_AllocConfigDev(void) {
    return exec_alloc_mem(68, MEMF_PUBLIC | MEMF_CLEAR);
}
void exp_FreeConfigDev(APTR cd) {
    if (cd) exec_free_mem(cd, 68);
}
void exp_AddConfigDev(APTR cd) {
    if (cd && g_cfgdev_cnt < MAX_CONFIG_DEVS) g_cfgdevs[g_cfgdev_cnt++] = (uint8_t *)cd;
}
APTR exp_FindConfigDev(APTR oldcd, LONG man, LONG prod) {
    int start = 0;
    if (oldcd) {
        for (int i = 0; i < g_cfgdev_cnt; i++) {
            if (g_cfgdevs[i] == (uint8_t *)oldcd) { start = i + 1; break; }
        }
    }
    for (int i = start; i < g_cfgdev_cnt; i++) {
        uint8_t *cd = g_cfgdevs[i];
        LONG cm = (LONG)(((UWORD)cd[18] << 8) | cd[19]);
        LONG cp = (LONG)cd[17];
        if ((man < 0 || cm == man) && (prod < 0 || cp == prod)) return cd;
    }
    return NULL;
}
APTR exp_MakeDosNode(const ULONG *parm) {
    (void)parm;
    return exec_alloc_mem(44, MEMF_PUBLIC | MEMF_CLEAR);
}
BOOL exp_AddDosNode(LONG pri, ULONG flags, APTR node) {
    (void)pri; (void)flags;
    if (!node || g_exp_dosnode_cnt >= 8) return FALSE;
    g_exp_dosnodes[g_exp_dosnode_cnt++] = node;
    return TRUE;
}
ULONG exp_GetCurrentBinding(APTR cb, ULONG sz) {
    if (cb && g_cur_binding && sz > 0) k68_memcpy(cb, g_cur_binding, sz < 16 ? sz : 16);
    return sz;
}
void exp_SetCurrentBinding(APTR cb, ULONG sz) {
    (void)sz;
    g_cur_binding = cb;
}

/* ==================== lowlevel.library v40.1 ==================== */
static ULONG g_ll_last_ms = 0;
typedef struct ll_int_slot {
    APTR  routine;
    APTR  data;
    ULONG interval;
    UBYTE used;
    UBYTE active;
    UBYTE cont;
    UBYTE pad;
} ll_int_slot_t;
static ll_int_slot_t g_ll_tmr[4], g_ll_kb[4], g_ll_vb[4];

static APTR ll_alloc_slot(ll_int_slot_t *arr, APTR r, APTR d) {
    if (!r) return NULL;
    for (int i = 0; i < 4; i++) {
        if (!arr[i].used) {
            arr[i].routine = r; arr[i].data = d;
            arr[i].interval = 0; arr[i].used = 1;
            arr[i].active = 0; arr[i].cont = 0;
            return &arr[i];
        }
    }
    return NULL;
}
static void ll_free_slot(ll_int_slot_t *arr, APTR h) {
    for (int i = 0; i < 4; i++) {
        if (h == &arr[i]) { arr[i].used = 0; arr[i].active = 0; arr[i].routine = NULL; }
    }
}

ULONG ll_ReadJoyPort(ULONG port) {
    if (port == 0U) return pv_r32(KPV_CHIPSET_BASE + KPV_CS_JOY0);
    if (port == 1U) return pv_r32(KPV_CHIPSET_BASE + KPV_CS_JOY1);
    return 0U;
}
UBYTE ll_GetLanguageSelection(void) {
    extern const char *locale_current_name(void);
    const char *nm = locale_current_name();
    if (!nm) return 1;
    if (k68_stricmp(nm, "deutsch") == 0 || k68_stricmp(nm, "german") == 0) return 3;
    if (k68_stricmp(nm, "francais") == 0 || k68_stricmp(nm, "french") == 0) return 4;
    if (k68_stricmp(nm, "espanol") == 0 || k68_stricmp(nm, "spanish") == 0) return 5;
    if (k68_stricmp(nm, "italiano") == 0 || k68_stricmp(nm, "italian") == 0) return 6;
    if (k68_strstr(nm, "UK") || k68_strstr(nm, "GB")) return 2;
    return 1; /* LANG_ENGLISH */
}
ULONG ll_GetKey(void) {
    return pv_r32(KPV_CHIPSET_BASE + KPV_CS_LASTKEY);
}
void ll_QueryKeys(APTR queryArr, ULONG arrSize) {
    if (!queryArr || !arrSize) return;
    ULONG kmap[4];
    for (int i = 0; i < 4; i++) {
        kmap[i] = pv_r32(KPV_CHIPSET_BASE + KPV_CS_KEYMAP0 + (ULONG)(i * 4));
    }
    UBYTE *raw = (UBYTE *)queryArr;
    for (ULONG i = 0; i < arrSize; i++) {
        UWORD code = fs_rd16be(raw + i * 4U);
        UWORD pressed = 0U;
        if (code < 128U) {
            pressed = (kmap[code >> 5] & (1U << (code & 31U))) ? 1U : 0U;
        }
        fs_wr16be(raw + i * 4U + 2U, pressed);
    }
}
ULONG ll_ElapsedTime(struct EClockVal *ctx) {
    ULONG now = pv_r32(KPV_RTC_BASE + 0x08);
    ULONG diff = now - g_ll_last_ms;
    g_ll_last_ms = now;
    if (ctx) { ctx->ev_hi = 0; ctx->ev_lo = diff * 715U; }
    return (ULONG)((diff * 65536ULL) / 1000ULL);
}
static ULONG g_ll_sysctrl_flags = 0;
ULONG ll_SystemControlA(const struct TagItem *tags) {
    if (!tags) return 0;
    ULONG res = 0;
    const struct TagItem *t = tags;
    for (int g = 0; g < 32 && t->ti_Tag != TAG_DONE; g++) {
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += 1 + (ULONG)t->ti_Data; continue; }
        g_ll_sysctrl_flags = (ULONG)t->ti_Data;
        res = t->ti_Tag;
        t++;
    }
    return res;
}
APTR  ll_AddTimerInt(APTR intRoutine, APTR intData) { return ll_alloc_slot(g_ll_tmr, intRoutine, intData); }
void  ll_RemTimerInt(APTR h) { ll_free_slot(g_ll_tmr, h); }
void  ll_StartTimerInt(APTR h, ULONG timeInterval, BOOL continuous) {
    for (int i = 0; i < 4; i++) {
        if (h == &g_ll_tmr[i] && g_ll_tmr[i].used) {
            g_ll_tmr[i].interval = timeInterval;
            g_ll_tmr[i].cont = continuous ? 1U : 0U;
            g_ll_tmr[i].active = 1U;
        }
    }
}
void  ll_StopTimerInt(APTR h) {
    for (int i = 0; i < 4; i++) {
        if (h == &g_ll_tmr[i]) g_ll_tmr[i].active = 0U;
    }
}
APTR  ll_AddKBInt(APTR r, APTR d) { return ll_alloc_slot(g_ll_kb, r, d); }
void  ll_RemKBInt(APTR h) { ll_free_slot(g_ll_kb, h); }
APTR  ll_AddVBlankInt(APTR r, APTR d) { return ll_alloc_slot(g_ll_vb, r, d); }
void  ll_RemVBlankInt(APTR h) { ll_free_slot(g_ll_vb, h); }

/* ==================== nonvolatile.library v40.1 (backed by ENVARC:NV/) ==================== */
static void nv_build_path(const char *app, const char *item, char *out, size_t sz) {
    k68_snprintf(out, sz, "ENVARC:NV/%s_%s.nv", app ? app : "app", item ? item : "item");
}
APTR nv_GetCopyNV(const char *app, const char *item, BOOL killReq) {
    (void)killReq;
    char path[160]; nv_build_path(app, item, path, sizeof(path));
    fs_stat_t st;
    if (vfs_stat(path, &st) != 0 || st.size == 0 || st.size > 65536U) return NULL;
    APTR buf = exec_alloc_vec((ULONG)st.size + 1U, MEMF_PUBLIC | MEMF_CLEAR);
    if (!buf) return NULL;
    uint32_t rd = 0;
    if (vfs_read_all(path, buf, (uint32_t)st.size, &rd) != 0) {
        exec_free_vec(buf);
        return NULL;
    }
    return buf;
}
void nv_FreeNVData(APTR data) { if (data) exec_free_vec(data); }
UWORD nv_StoreNV(const char *app, const char *item, CONST_APTR data, ULONG len, BOOL killReq) {
    (void)killReq;
    if (!app || !item || !data) return 1; /* NVERR_BADNAME */
    fs_stat_t st;
    if (vfs_stat("ENVARC:NV", &st) != 0) (void)vfs_mkdir("ENVARC:NV");
    char path[160]; nv_build_path(app, item, path, sizeof(path));
    return (vfs_write_all(path, data, len * 10U) == 0) ? 0 : 3; /* length in 10-byte units per NDK */
}
BOOL nv_DeleteNV(const char *app, const char *item, BOOL killReq) {
    (void)killReq;
    char path[160]; nv_build_path(app, item, path, sizeof(path));
    return vfs_unlink(path) == 0;
}
APTR nv_GetNVInfo(BOOL killReq) {
    (void)killReq;
    ULONG *info = (ULONG *)exec_alloc_vec(8, MEMF_PUBLIC | MEMF_CLEAR);
    if (info) { info[0] = 65536U; info[1] = 32768U; }
    return info;
}
APTR nv_GetNVList(const char *app, BOOL killReq) {
    (void)app; (void)killReq;
    struct MinList *ml = (struct MinList *)exec_alloc_vec((ULONG)sizeof(struct MinList), MEMF_PUBLIC | MEMF_CLEAR);
    if (!ml) return NULL;
    exec_new_minlist(ml);
    return ml;
}
BOOL nv_SetNVProtection(const char *app, const char *item, LONG mask, BOOL killReq) {
    (void)killReq;
    char path[160]; nv_build_path(app, item, path, sizeof(path));
    fs_stat_t st;
    if (vfs_stat(path, &st) != 0) return FALSE;
    return (vfs_chmod(path, (uint32_t)(mask & 0777)) == 0) || TRUE;
}

/* ==================== realtime.library v40.2 ==================== */
typedef struct rt_player {
    struct Node pl_Node;
    ULONG       pl_State;
    LONG        pl_Time;
    LONG        pl_MinTime;
    LONG        pl_MaxTime;
    APTR        pl_Conductor;
} rt_player_t;
typedef struct rt_conductor {
    struct Node cdt_Node;
    char        cdt_Name[32];
    ULONG       cdt_State;
    LONG        cdt_ClockTime;
    int         used;
} rt_conductor_t;
static LONG g_rt_lock_nest = 0;
static rt_conductor_t g_rt_conds[4];
static int g_rt_cond_inited = 0;
static void rt_ensure_conds(void) {
    if (g_rt_cond_inited) return;
    k68_memset(g_rt_conds, 0, sizeof(g_rt_conds));
    k68_strcpy(g_rt_conds[0].cdt_Name, "Main");
    g_rt_conds[0].cdt_Node.ln_Name = g_rt_conds[0].cdt_Name;
    g_rt_conds[0].used = 1;
    g_rt_cond_inited = 1;
}
APTR rt_LockRealTime(ULONG lockType) { (void)lockType; rt_ensure_conds(); g_rt_lock_nest++; return &g_rt_lock_nest; }
void rt_UnlockRealTime(APTR lock)   { (void)lock; if (g_rt_lock_nest > 0) g_rt_lock_nest--; }
BOOL rt_SetPlayerAttrsA(APTR player, const struct TagItem *tags);
APTR rt_CreatePlayerA(const struct TagItem *tags) {
    rt_ensure_conds();
    rt_player_t *pl = (rt_player_t *)exec_alloc_mem((ULONG)sizeof(rt_player_t), MEMF_PUBLIC | MEMF_CLEAR);
    if (!pl) return NULL;
    pl->pl_Conductor = &g_rt_conds[0];
    if (tags) rt_SetPlayerAttrsA(pl, tags);
    return pl;
}
void rt_DeletePlayer(APTR player)   { if (player) exec_free_mem(player, (ULONG)sizeof(rt_player_t)); }
BOOL rt_SetPlayerAttrsA(APTR player, const struct TagItem *tags) {
    rt_player_t *pl = (rt_player_t *)player;
    if (!pl || !tags) return FALSE;
    const struct TagItem *t = tags;
    for (int g = 0; g < 32 && t->ti_Tag != TAG_DONE; g++) {
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += 1 + (ULONG)t->ti_Data; continue; }
        if (t->ti_Tag == (TAG_USER + 64U) && t->ti_Data) pl->pl_Node.ln_Name = (char *)(uintptr_t)t->ti_Data;
        t++;
    }
    return TRUE;
}
LONG rt_SetConductorState(APTR player, ULONG state, LONG time) {
    rt_player_t *pl = (rt_player_t *)player;
    if (!pl) return -1;
    pl->pl_State = state;
    pl->pl_Time = time;
    if (pl->pl_Conductor) {
        ((rt_conductor_t *)pl->pl_Conductor)->cdt_State = state;
        ((rt_conductor_t *)pl->pl_Conductor)->cdt_ClockTime = time;
    }
    return 0;
}
APTR rt_NextConductor(APTR prev) {
    rt_ensure_conds();
    int start = 0;
    if (prev) {
        for (int i = 0; i < 4; i++) if (&g_rt_conds[i] == prev) { start = i + 1; break; }
    }
    for (int i = start; i < 4; i++) if (g_rt_conds[i].used) return &g_rt_conds[i];
    return NULL;
}
APTR rt_FindConductor(const char *name) {
    rt_ensure_conds();
    if (!name) return NULL;
    for (int i = 0; i < 4; i++) {
        if (g_rt_conds[i].used && k68_stricmp(g_rt_conds[i].cdt_Name, name) == 0) return &g_rt_conds[i];
    }
    return NULL;
}
ULONG rt_GetPlayerAttrsA(APTR player, const struct TagItem *tags) {
    rt_player_t *pl = (rt_player_t *)player;
    if (!pl || !tags) return 0U;
    ULONG n = 0;
    const struct TagItem *t = tags;
    for (int g = 0; g < 32 && t->ti_Tag != TAG_DONE; g++) {
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; if (!t) break; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += 1 + (ULONG)t->ti_Data; continue; }
        if (t->ti_Tag == (TAG_USER + 64U) && t->ti_Data) { *(char **)(uintptr_t)t->ti_Data = pl->pl_Node.ln_Name; n++; }
        t++;
    }
    return n;
}

/* ==================== translator.library v43.1 ==================== */
LONG trans_Translate(const char *in, LONG inlen, STRPTR out, LONG outlen) {
    return narrator_translate_english(in, inlen, out, outlen);
}

/* ==================== colorwheel.library NDK ABI Adapters ==================== */
void cw_ConvertHSBToRGB_lvo(const struct ColorWheelHSB *hsb, struct ColorWheelRGB *rgb) {
    if (!hsb || !rgb) return;
    ULONG h = (ULONG)(((uint64_t)hsb->cw_Hue * 360ULL) >> 32);
    ULONG s = hsb->cw_Saturation >> 24;
    ULONG b = hsb->cw_Brightness >> 24;
    ULONG packed = ConvertHSBToRGB(h, s, b);
    rgb->cw_Red   = ((packed >> 16) & 0xFFU) * 0x01010101U;
    rgb->cw_Green = ((packed >> 8)  & 0xFFU) * 0x01010101U;
    rgb->cw_Blue  = (packed & 0xFFU) * 0x01010101U;
}

void cw_ConvertRGBToHSB_lvo(const struct ColorWheelRGB *rgb, struct ColorWheelHSB *hsb) {
    if (!rgb || !hsb) return;
    ULONG packed = 0xFF000000U | ((rgb->cw_Red >> 24) << 16) | ((rgb->cw_Green >> 24) << 8) | (rgb->cw_Blue >> 24);
    ULONG h = 0, s = 0, b = 0;
    ConvertRGBToHSB(packed, &h, &s, &b);
    hsb->cw_Hue        = (ULONG)(((uint64_t)(h % 360U) << 32) / 360ULL);
    hsb->cw_Saturation = s * 0x01010101U;
    hsb->cw_Brightness = b * 0x01010101U;
}

/* ==================== OS 3.2 ReAction / BOOPSI Class Libraries (implemented in reaction_classes.c) ==================== */
extern struct IClass *reaction_get_class(int idx);
extern struct IClass *PAGE_GetClass(void);

static const struct {
    const char *name;
    UWORD       neg_sz;
} g_rx_lib_defs[39] = {
    { "window.class",                60 },
    { "requester.class",             60 },
    { "gadgets/layout.gadget",       84 },
    { "gadgets/button.gadget",       60 },
    { "gadgets/string.gadget",       60 },
    { "gadgets/checkbox.gadget",     60 },
    { "gadgets/chooser.gadget",      78 },
    { "gadgets/listbrowser.gadget", 132 },
    { "gadgets/integer.gadget",      60 },
    { "gadgets/clicktab.gadget",     66 },
    { "gadgets/scroller.gadget",     60 },
    { "gadgets/slider.gadget",       60 },
    { "images/bevel.image",          60 },
    { "images/label.image",          60 },
    { "images/bitmap.image",         60 },
    { "images/penmap.image",         60 },
    { "gadgets/fuelgauge.gadget",    60 },
    { "gadgets/radiobutton.gadget",  66 },
    { "gadgets/space.gadget",        60 },
    { "gadgets/speedbar.gadget",     66 },
    { "gadgets/getfile.gadget",      60 },
    { "gadgets/getfont.gadget",      60 },
    { "gadgets/getscreenmode.gadget",60 },
    { "gadgets/texteditor.gadget",   60 },
    { "images/glyph.image",          60 },
    { "arexx.class",                 60 },
    { "gadgets/page.gadget",         48 },
    { "gadgets/datebrowser.gadget",  60 },
    { "gadgets/virtual.gadget",      54 },
    { "images/drawlist.image",       48 },
    { "gadgets/getcolor.gadget",     48 },
    { "gadgets/palette.gadget",      48 },
    { "gadgets/sketchboard.gadget",  48 },
    { "gadgets/colorwheel.gadget",   48 },
    { "gadgets/gradientslider.gadget",48 },
    { "gadgets/tapedeck.gadget",     48 },
    { "gadgets/tabs.gadget",         48 },
    { "gadgets/listview.gadget",     48 },
    { "images/led.image",            48 },
};

void sys_libs_register_all(void) {
    /* Seed default Autoconfig expansion device (AmigaOS68k Virtual PCI Bridge) */
    uint8_t *cd = (uint8_t *)exp_AllocConfigDev();
    if (cd) {
        cd[17] = 1;       /* er_Product */
        cd[18] = 0x07;    /* er_Manufacturer = 2011 (0x07DB) */
        cd[19] = 0xDB;
        exp_AddConfigDev(cd);
    }
    /* Register PicassoIV Zorro III RTG board (Village Tronic: Manuf 2167, Prod 24, 16 MiB VRAM) */
    uint8_t *piv = (uint8_t *)exp_AllocConfigDev();
    if (piv) {
        piv[16] = 0x80;   /* er_Type = ERT_ZORROIII */
        piv[17] = (uint8_t)PICASSOIV_PROD_ID;
        piv[18] = (uint8_t)(PICASSOIV_MANUF_ID >> 8);
        piv[19] = (uint8_t)(PICASSOIV_MANUF_ID & 0xFF);
        fs_wr32be(piv + 32, PICASSOIV_VRAM_BASE);
        fs_wr32be(piv + 36, PICASSOIV_VRAM_SIZE);
        exp_AddConfigDev(piv);
    }
    rtg_seed_picasso_modes();
#ifdef PFS3_FREESTANDING
    {
        extern void intuition_register_base_classes(void);
        intuition_register_base_classes();
    }
#endif
    /* Pre-register all 39 OS 3.2 ReAction/BOOPSI class libraries with exact LVO jump table sizes */
    for (int i = 0; i < 39; i++) {
        exec_register_library(g_rx_lib_defs[i].name, 47, 10, g_rx_lib_defs[i].name, NULL, g_rx_lib_defs[i].neg_sz);
        (void)reaction_get_class(i);
    }
#ifdef PFS3_FREESTANDING
    mui_init();
#endif
}
