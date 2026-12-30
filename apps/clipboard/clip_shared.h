#ifndef AIX_CLIP_SHARED_H
#define AIX_CLIP_SHARED_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "bp_font_cp437.h"
#include "amigaos68k/amiga_lvo.h"

/* Ribbon built-in icon IDs (matches kickstart/include/libraries/ribbon.h) */
#define CLIP_RBI_NEW        1U
#define CLIP_RBI_OPEN       2U
#define CLIP_RBI_SAVE       3U
#define CLIP_RBI_PRINT      4U
#define CLIP_RBI_CUT        5U
#define CLIP_RBI_COPY       6U
#define CLIP_RBI_PASTE      7U
#define CLIP_RBI_UNDO       8U
#define CLIP_RBI_SEARCH     10U
#define CLIP_RBI_INFO       13U
#define CLIP_RBI_PREFS      14U
#define CLIP_RBI_RUN        15U
#define CLIP_RBI_LEFT       17U
#define CLIP_RBI_RIGHT      18U
#define CLIP_RBI_HOME       21U
#define CLIP_RBI_HELP       22U
#define CLIP_RBI_CLOSE      23U
#define CLIP_RBI_FOLDER     24U
#define CLIP_RBI_BOLD       25U
#define CLIP_RBI_ITALIC     26U
#define CLIP_RBI_HIGHLIGHT  36U
#define CLIP_RBI_PICTURE    38U
#define CLIP_RBI_LINK       39U
#define CLIP_RBI_CHART      40U
#define CLIP_RBI_SPELLCHECK 43U
#define CLIP_RBI_RULER      44U

typedef struct clip_palette {
    uint32_t bg;
    uint32_t panel;
    uint32_t panel_alt;
    uint32_t card;
    uint32_t border;
    uint32_t border_hi;
    uint32_t text;
    uint32_t text_dim;
    uint32_t text_inv;
    uint32_t accent;
    uint32_t accent_bg;
    uint32_t btn;
    uint32_t btn_hi;
    uint32_t btn_sh;
    uint32_t good;
    uint32_t warn;
    uint32_t bad;
    uint32_t pin;
    uint32_t status_bg;
} clip_palette_t;

static inline clip_palette_t clip_get_palette(int theme) {
    clip_palette_t p;
    if (theme == 1) { /* Crisp Light */
        p.bg        = 0xFFF2F4F8U;
        p.panel     = 0xFFFFFFFFU;
        p.panel_alt = 0xFFE9EEF5U;
        p.card      = 0xFFF7F9FCU;
        p.border    = 0xFFC5CEDBU;
        p.border_hi = 0xFF96A5BAU;
        p.text      = 0xFF1A2230U;
        p.text_dim  = 0xFF5A687DU;
        p.text_inv  = 0xFFFFFFFFU;
        p.accent    = 0xFF2563EBU;
        p.accent_bg = 0xFFDBEAFEU;
        p.btn       = 0xFFE8EDF5U;
        p.btn_hi    = 0xFFFFFFFFU;
        p.btn_sh    = 0xFFAEBACDU;
        p.good      = 0xFF15803DU;
        p.warn      = 0xFFB45309U;
        p.bad       = 0xFFDC2626U;
        p.pin       = 0xFFD97706U;
        p.status_bg = 0xFFE2E8F0U;
    } else if (theme == 2) { /* Classic AmigaOS 3.2 */
        p.bg        = 0xFFAAAAAAU;
        p.panel     = 0xFFBBBBBCU;
        p.panel_alt = 0xFF9E9EA2U;
        p.card      = 0xFFC8C8CAU;
        p.border    = 0xFF444448U;
        p.border_hi = 0xFFFFFFFFU;
        p.text      = 0xFF000000U;
        p.text_dim  = 0xFF3A3A44U;
        p.text_inv  = 0xFFFFFFFFU;
        p.accent    = 0xFF5577AAU;
        p.accent_bg = 0xFF6688BBU;
        p.btn       = 0xFFBBBBBCU;
        p.btn_hi    = 0xFFFFFFFFU;
        p.btn_sh    = 0xFF444448U;
        p.good      = 0xFF006622U;
        p.warn      = 0xFF885500U;
        p.bad       = 0xFF991111U;
        p.pin       = 0xFFAA6600U;
        p.status_bg = 0xFF99999CU;
    } else { /* Modern Dark Slate (default) */
        p.bg        = 0xFF181C24U;
        p.panel     = 0xFF1F2430U;
        p.panel_alt = 0xFF252B3AU;
        p.card      = 0xFF282F40U;
        p.border    = 0xFF343D52U;
        p.border_hi = 0xFF4B5876U;
        p.text      = 0xFFE8ECF4U;
        p.text_dim  = 0xFF94A3B8U;
        p.text_inv  = 0xFFFFFFFFU;
        p.accent    = 0xFF3B82F6U;
        p.accent_bg = 0xFF1E3A5FU;
        p.btn       = 0xFF2E3649U;
        p.btn_hi    = 0xFF475370U;
        p.btn_sh    = 0xFF141820U;
        p.good      = 0xFF22C55EU;
        p.warn      = 0xFFF59E0BU;
        p.bad       = 0xFFEF4444U;
        p.pin       = 0xFFFBBF24U;
        p.status_bg = 0xFF13161DU;
    }
    return p;
}

static inline const char *clip_fmt_label(uint32_t fmt) {
    switch (fmt) {
        case AMIGA_CLIP_FMT_EMPTY:  return "EMPTY";
        case AMIGA_CLIP_FMT_TEXT:   return "TEXT";
        case AMIGA_CLIP_FMT_FTXT:   return "FTXT";
        case AMIGA_CLIP_FMT_HTML:   return "HTML";
        case AMIGA_CLIP_FMT_ILBM:   return "ILBM";
        case AMIGA_CLIP_FMT_PNG:    return "PNG";
        case AMIGA_CLIP_FMT_JPEG:   return "JPEG";
        case AMIGA_CLIP_FMT_AUDIO:  return "AUDIO";
        case AMIGA_CLIP_FMT_PDF:    return "PDF";
        case AMIGA_CLIP_FMT_FILES:  return "FILES";
        case AMIGA_CLIP_FMT_BINARY: return "BIN";
        default:                    return "DATA";
    }
}

static inline uint32_t clip_fmt_color(uint32_t fmt) {
    switch (fmt) {
        case AMIGA_CLIP_FMT_TEXT:   return 0xFF2563EBU;
        case AMIGA_CLIP_FMT_FTXT:   return 0xFF4F46E5U;
        case AMIGA_CLIP_FMT_HTML:   return 0xFF0891B2U;
        case AMIGA_CLIP_FMT_ILBM:   return 0xFF9333EAU;
        case AMIGA_CLIP_FMT_PNG:    return 0xFF7C3AEDU;
        case AMIGA_CLIP_FMT_JPEG:   return 0xFFC026D3U;
        case AMIGA_CLIP_FMT_AUDIO:  return 0xFF059669U;
        case AMIGA_CLIP_FMT_PDF:    return 0xFFDC2626U;
        case AMIGA_CLIP_FMT_FILES:  return 0xFFD97706U;
        case AMIGA_CLIP_FMT_BINARY: return 0xFF475569U;
        default:                    return 0xFF334155U;
    }
}

static inline void clip_fb_rect(uint32_t *fb, int fw, int fh, int x, int y, int w, int h, uint32_t c) {
    if (!fb || w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > fw ? fw : x + w;
    int y1 = y + h > fh ? fh : y + h;
    for (int row = y0; row < y1; row++) {
        uint32_t *dst = fb + row * fw + x0;
        for (int col = x0; col < x1; col++) *dst++ = c;
    }
}

static inline void clip_fb_frame(uint32_t *fb, int fw, int fh, int x, int y, int w, int h, uint32_t c) {
    clip_fb_rect(fb, fw, fh, x, y, w, 1, c);
    clip_fb_rect(fb, fw, fh, x, y + h - 1, w, 1, c);
    clip_fb_rect(fb, fw, fh, x, y, 1, h, c);
    clip_fb_rect(fb, fw, fh, x + w - 1, y, 1, h, c);
}

static inline void clip_fb_bevel(uint32_t *fb, int fw, int fh, int x, int y, int w, int h,
                                 uint32_t fill, uint32_t hi, uint32_t sh) {
    clip_fb_rect(fb, fw, fh, x, y, w, h, fill);
    clip_fb_rect(fb, fw, fh, x, y, w, 1, hi);
    clip_fb_rect(fb, fw, fh, x, y, 1, h, hi);
    clip_fb_rect(fb, fw, fh, x, y + h - 1, w, 1, sh);
    clip_fb_rect(fb, fw, fh, x + w - 1, y, 1, h, sh);
}

static inline void clip_fb_char(uint32_t *fb, int fw, int fh, int x, int y, char ch, uint32_t col) {
    unsigned char uc = (unsigned char)ch;
    if (uc < 0x20U || uc > 0x7EU) return;
    const uint8_t *g = g_bp_ascii_8x16[uc - 0x20U];
    for (int r = 0; r < 16; r++) {
        int py = y + r;
        if (py < 0 || py >= fh) continue;
        uint8_t bits = g[r];
        if (!bits) continue;
        for (int c = 0; c < 8; c++) {
            int px = x + c;
            if (px < 0 || px >= fw) continue;
            if (bits & (0x80U >> c)) fb[py * fw + px] = col;
        }
    }
}

static inline void clip_fb_text(uint32_t *fb, int fw, int fh, int x, int y,
                                const char *s, uint32_t col, int max_chars) {
    if (!s) return;
    int cx = x;
    for (int i = 0; s[i] && (max_chars <= 0 || i < max_chars); i++) {
        if (cx + 8 > fw) break;
        clip_fb_char(fb, fw, fh, cx, y, s[i], col);
        cx += 8;
    }
}

static inline void clip_fb_text_center(uint32_t *fb, int fw, int fh, int x, int y, int w, int h,
                                       const char *s, uint32_t col) {
    if (!s) return;
    int len = (int)strlen(s);
    int tx = x + (w - len * 8) / 2;
    int ty = y + (h - 16) / 2;
    if (tx < x + 2) tx = x + 2;
    clip_fb_text(fb, fw, fh, tx, ty, s, col, (w - 4) / 8);
}

static inline void clip_fb_badge(uint32_t *fb, int fw, int fh, int x, int y,
                                 const char *label, uint32_t bg, uint32_t fg) {
    int len = (int)strlen(label);
    int bw = len * 8 + 8;
    clip_fb_rect(fb, fw, fh, x, y, bw, 18, bg);
    clip_fb_text(fb, fw, fh, x + 4, y + 1, label, fg, len);
}

static inline void clip_fb_btn(uint32_t *fb, int fw, int fh, int x, int y, int w, int h,
                               const char *label, const clip_palette_t *pal, int primary) {
    if (primary) {
        clip_fb_bevel(fb, fw, fh, x, y, w, h, pal->accent, pal->border_hi, pal->btn_sh);
        clip_fb_text_center(fb, fw, fh, x, y, w, h, label, pal->text_inv);
    } else {
        clip_fb_bevel(fb, fw, fh, x, y, w, h, pal->btn, pal->btn_hi, pal->btn_sh);
        clip_fb_text_center(fb, fw, fh, x, y, w, h, label, pal->text);
    }
}

static inline void clip_fmt_bytes(uint32_t bytes, char *out, size_t cap) {
    if (bytes < 1024U) snprintf(out, cap, "%u B", (unsigned)bytes);
    else if (bytes < 1024U * 1024U) snprintf(out, cap, "%.1f KiB", (double)bytes / 1024.0);
    else snprintf(out, cap, "%.2f MiB", (double)bytes / (1024.0 * 1024.0));
}

#endif /* AIX_CLIP_SHARED_H */
