#include "libraries/iffparse.h"
#include "wb_prefs_iff.h"

#ifdef PFS3_FREESTANDING
#include "wb_port.h"
#include "k68_kernel.h"
#define pf_memset  wb_memset
#define pf_memcpy  wb_memcpy
#define pf_strlen  wb_strlen
#define pf_strncpy wb_strncpy
#define pf_malloc  wb_malloc
#define pf_free    wb_free
#else
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#define pf_memset  memset
#define pf_memcpy  memcpy
#define pf_strlen  strlen
#define pf_strncpy strncpy
#define pf_malloc  malloc
#define pf_free    free
#endif

/* Big-endian serialization helpers (host-endian independent, strict C11) */
static void put_be16(UBYTE *p, UWORD v) {
    p[0] = (UBYTE)((v >> 8) & 0xFFU);
    p[1] = (UBYTE)(v & 0xFFU);
}

static void put_be32(UBYTE *p, ULONG v) {
    p[0] = (UBYTE)((v >> 24) & 0xFFU);
    p[1] = (UBYTE)((v >> 16) & 0xFFU);
    p[2] = (UBYTE)((v >> 8) & 0xFFU);
    p[3] = (UBYTE)(v & 0xFFU);
}

static UWORD get_be16(const UBYTE *p) {
    return (UWORD)(((UWORD)p[0] << 8) | (UWORD)p[1]);
}

static ULONG get_be32(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | (ULONG)p[3];
}

static void put_str(UBYTE *dst, ULONG cap, const char *src) {
    if (!dst || cap == 0) return;
    pf_memset(dst, 0, cap);
    if (!src) return;
    size_t n = pf_strlen(src);
    if (n >= cap) n = cap - 1;
    if (n > 0) pf_memcpy(dst, src, n);
}

static void get_str(char *dst, ULONG cap, const UBYTE *src, ULONG slen) {
    if (!dst || cap == 0) return;
    ULONG n = slen < (cap - 1) ? slen : (cap - 1);
    ULONG i;
    for (i = 0; i < n && src[i] != 0; i++) dst[i] = (char)src[i];
    dst[i] = '\0';
}

static ULONG argb_to_cspec_c(ULONG chan) {
    chan &= 0xFFU;
    return (chan << 8) | chan;
}

static ULONG cspec_to_argb_c(UWORD v) {
    if (v > 0x00FFU) return (ULONG)((v >> 8) & 0xFFU);
    return (ULONG)(v & 0xFFU);
}

static void write_pattern_bitmap(UBYTE *dst, int pat_id) {
    /* 16x16 2-plane planar bitmap (32 bytes plane 0 + 32 bytes plane 1 = 64 bytes) */
    int y;
    pf_memset(dst, 0, WB_SZ_PTRN_DATA);
    for (y = 0; y < 16; y++) {
        UWORD p0 = 0, p1 = 0;
        switch (pat_id % 5) {
        case 0: p0 = 0x0000U; p1 = 0x0000U; break; /* solid */
        case 1: p0 = (y & 1) ? 0xAAAAU : 0x5555U; p1 = 0x0000U; break; /* grid/dither */
        case 2: p0 = (y & 1) ? 0x8888U : 0x2222U; p1 = (y & 2) ? 0x4444U : 0x1111U; break; /* dither2 */
        case 3: p0 = (y == 0 || y == 8) ? 0xFFFFU : 0x8080U; p1 = 0x0000U; break; /* linen */
        case 4: p0 = (y & 2) ? 0xFFFFU : 0x0000U; p1 = (y & 1) ? 0x0F0FU : 0xF0F0U; break; /* stripes */
        }
        put_be16(dst + (ULONG)(y * 2), p0);
        put_be16(dst + 32U + (ULONG)(y * 2), p1);
    }
}

int wb_pref_ensure_parent_dir(const char *path) {
#ifdef PFS3_FREESTANDING
    fs_stat_t st;
    if (!path) return -1;
    if (wb_strnicmp(path, "ENVARC:", 7) == 0) {
        if (vfs_stat("ENVARC:Sys", &st) != 0) (void)vfs_mkdir("ENVARC:Sys");
    } else if (wb_strnicmp(path, "ENV:", 4) == 0) {
        if (vfs_stat("ENV:Sys", &st) != 0) (void)vfs_mkdir("ENV:Sys");
    }
#else
    (void)path;
#endif
    return 0;
}

LONG wb_pref_write_prhd(struct IFFHandle *iff, UBYTE ver, UBYTE type, ULONG flags) {
    UBYTE hdr[WB_SZ_PRHD];
    if (!iff) return -1;
    hdr[0] = ver;
    hdr[1] = type;
    put_be32(hdr + 2, flags);
    if (PushChunk(iff, 0, WB_ID_PRHD, (LONG)WB_SZ_PRHD) != 0) return -1;
    LONG w = WriteChunkBytes(iff, hdr, (LONG)WB_SZ_PRHD);
    PopChunk(iff);
    return (w == (LONG)WB_SZ_PRHD) ? 0 : -1;
}

static struct IFFHandle *pref_open_write(const char *path) {
    struct IFFHandle *iff;
    if (!path || !path[0]) return NULL;
    wb_pref_ensure_parent_dir(path);
    iff = AllocIFF();
    if (!iff) return NULL;
    if (!InitIFFasFile(iff, path, TRUE) || OpenIFF(iff, IFFF_WRITE) != 0) {
        FreeIFF(iff);
        return NULL;
    }
    if (PushChunk(iff, WB_ID_PREF, ID_FORM, IFFSIZE_UNKNOWN) != 0 ||
        wb_pref_write_prhd(iff, 0, 0, 0) != 0) {
        CloseIFF(iff);
        FreeIFF(iff);
        return NULL;
    }
    return iff;
}

static int pref_write_chunk(struct IFFHandle *iff, ULONG id, const void *data, ULONG sz) {
    if (PushChunk(iff, 0, (LONG)id, (LONG)sz) != 0) return -1;
    LONG w = WriteChunkBytes(iff, data, (LONG)sz);
    if (PopChunk(iff) != 0) return -1;
    return (w == (LONG)sz) ? 0 : -1;
}

static void pref_close_write(struct IFFHandle *iff) {
    if (!iff) return;
    PopChunk(iff); /* close FORM PREF */
    CloseIFF(iff);
    FreeIFF(iff);
}

static struct IFFHandle *pref_open_read(const char *path) {
    struct IFFHandle *iff;
    if (!path || !path[0]) return NULL;
    iff = AllocIFF();
    if (!iff) return NULL;
    if (!InitIFFasFile(iff, path, FALSE) || OpenIFF(iff, IFFF_READ) != 0) {
        FreeIFF(iff);
        return NULL;
    }
    return iff;
}

static void pref_close_read(struct IFFHandle *iff) {
    if (!iff) return;
    CloseIFF(iff);
    FreeIFF(iff);
}

/* Reads first chunk matching id from path into buf (up to cap). Returns bytes read or -1. */
static LONG read_single_chunk(const char *path, ULONG id, UBYTE *buf, ULONG cap) {
    struct IFFHandle *iff = pref_open_read(path);
    LONG got = -1;
    if (!iff) return -1;
    if (StopChunk(iff, WB_ID_PREF, (LONG)id) == 0 &&
        ParseIFF(iff, IFFPARSE_SCAN) == 0) {
        struct ContextNode *cn = CurrentChunk(iff);
        if (cn && cn->cn_Size >= 0) {
            ULONG want = (ULONG)cn->cn_Size < cap ? (ULONG)cn->cn_Size : cap;
            got = ReadChunkBytes(iff, buf, (LONG)want);
        }
    }
    pref_close_read(iff);
    return got;
}

void wb_prefs_init_defaults(wb_prefs_state_t *st) {
    if (!st) return;
    pf_memset(st, 0, sizeof(*st));
    put_str((UBYTE *)st->icon_font_name, sizeof(st->icon_font_name), "DejaVuSans.ttf");
    st->icon_font_size = 12;
    st->icon_font_style = 0;
    st->icon_font_aa = TRUE;
    st->icon_font_shadow = TRUE;
    put_str((UBYTE *)st->sys_font_name, sizeof(st->sys_font_name), "topaz.font");
    st->sys_font_size = 8;
    st->sys_font_aa = TRUE;
    st->sys_font_shadow = FALSE;
    put_str((UBYTE *)st->scr_font_name, sizeof(st->scr_font_name), "DejaVuSans.ttf");
    st->scr_font_size = 12;
    st->menu_font_aa = TRUE;
    st->menu_font_shadow = FALSE;
    st->mm_enabled = TRUE;
    st->mm_sticky = TRUE;
    st->mm_style = 1; /* MagicMenu 3D */
    st->mm_drop_shadow = TRUE;
    st->mm_remember_last = TRUE;
    st->mm_keyboard_nav = TRUE;
    st->mm_highlight_style = 0; /* Accent Bar */
    st->mm_opacity_pct = 96;
    st->palette_preset = 0;
    st->palette[0] = 0xFFAAAAAAU; st->palette[1] = 0xFF000000U;
    st->palette[2] = 0xFFFFFFFFU; st->palette[3] = 0xFF6688BBU;
    st->palette[4] = 0xFFEE4444U; st->palette[5] = 0xFF44AA44U;
    st->palette[6] = 0xFFEEAA22U; st->palette[7] = 0xFF777777U;
    st->wb_pattern = 1;
    st->wb_pat_c0 = 0xFFAAAAAAU; st->wb_pat_c1 = 0xFF989898U;
    st->win_pattern = 0;
    st->scr_pattern = 0;
    st->pointer_preset = 0;
    st->mouse_speed = 1;
    st->dblclick_ms = 400;
    st->opaque_drag = TRUE;
    st->show_clock_in_bar = TRUE;
    put_str((UBYTE *)st->locale_name, sizeof(st->locale_name), "english_USA");
    st->mode_id = 0x50001300U;
    st->scr_w = 1024; st->scr_h = 768; st->scr_depth = 32;
    st->scr_flags = (1U << 6); /* GFX_MF_VESA_NATIVE */
    st->oscan_x = 0; st->oscan_y = 0;
    st->border_color = 0xFF0A0C10U;
    st->backdrop = TRUE;
    st->beep_freq_hz = 880;
    st->beep_ms = 120;
    st->serial_baud = 115200;
    st->reaction_style = 1;
    st->title_gradient = TRUE;
    st->asl_sort = 0;
    st->asl_drawers_first = TRUE;
    st->asl_show_hidden = FALSE;
    st->ps_dpi = 300;
    st->ps_paper = 0;
    st->ps_scale = 100;
    st->ps_margin = 36;
    /* IControl */
    st->ic_timeout = 50;
    st->ic_metadrag = 0x0040;
    st->ic_flags = 0x0000004DU;
    st->ic_wb_to_front = 'N';
    st->ic_front_to_back = 'M';
    st->ic_req_true = 'V';
    st->ic_req_false = 'B';
    /* Workbench */
    st->wb_default_stack = 8192;
    st->wb_type_restart_ms = 2000;
    st->wb_icon_precision = 0;
    st->wb_max_name_len = 30;
    st->wb_borderless = FALSE;
    st->wb_newicons = TRUE;
    st->wb_coloricons = TRUE;
    st->wb_disable_titlebar = FALSE;
    st->wb_show_pc_vols = TRUE;
    st->wb_title_delay = 1;
    st->wb_copy_buf_kb = 16;
    put_str((UBYTE *)st->wb_title_fmt, sizeof(st->wb_title_fmt), "%v% (%e %p%)");
    /* PrinterGfx */
    st->pg_aspect = 0;
    st->pg_shade = 2;
    st->pg_image = 0;
    st->pg_threshold = 8;
    st->pg_color_correct = 0;
    st->pg_dimensions = 0;
    st->pg_dithering = 0;
    st->pg_graphic_flags = 0;
    st->pg_density = 4;
    st->pg_max_width = 0;
    st->pg_max_height = 0;
    st->pg_x_offset = 0;
    st->pg_y_offset = 0;
    /* Sound */
    st->snd_display_flash = FALSE;
    st->snd_audio_beep = TRUE;
    st->snd_audio_type = 0;
    st->snd_volume = 48;
    st->snd_sample_path[0] = '\0';
    /* Serial */
    st->ser_bits = 8;
    st->ser_parity = 0;
    st->ser_stop = 1;
    st->ser_handshake = 1;
    st->ser_buf_size = 4096;
    /* Input */
    put_str((UBYTE *)st->inp_keymap, sizeof(st->inp_keymap), "usa1");
    st->inp_rpt_delay_ms = 500;
    st->inp_rpt_rate_ms = 40;
    st->inp_mouse_accel = TRUE;
    /* Locale */
    put_str((UBYTE *)st->loc_country, sizeof(st->loc_country), "United States");
    put_str((UBYTE *)st->loc_lang, sizeof(st->loc_lang), "english");
    st->loc_gmt_offset_min = 0;
    st->loc_measuring_sys = 1;
    st->loc_time_fmt = 0;
    /* ASL */
    st->asl_sort_order = 0;
    st->asl_sort_drawers_mode = 1;
    /* PrinterPS */
    st->ps_driver_mode = 0;
    st->ps_orientation = 0;
    st->ps_font = 0;
    st->ps_shading = 2;
    st->ps_centering = 3;
    st->ps_copies = 1;
    /* ReAction */
    st->reac_bevel = 1;
    st->reac_glyph = 0;
    st->reac_spacing = 2;
    st->reac_3d_prop = TRUE;
    st->reac_3d_label = TRUE;
    st->reac_simple_refresh = FALSE;
    st->reac_3d_look = TRUE;
    /* Pointer */
    st->ptr_size = 1;
    st->ptr_hot_x = 0;
    st->ptr_hot_y = 0;
    /* ScreenMode */
    st->scr_autoscroll = 1;
    /* Font pens */
    st->font_wb_front = 1; st->font_wb_back = 0;
    st->font_sys_front = 1; st->font_sys_back = 0;
    st->font_scr_front = 1; st->font_scr_back = 0;
    /* PrinterTxt / Unit / DeviceUnit */
    put_str((UBYTE *)st->prn_driver_name, sizeof(st->prn_driver_name), "generic");
    st->prn_port = 0;
    st->prn_unit_num = 0;
    put_str((UBYTE *)st->prn_device_name, sizeof(st->prn_device_name), "parallel.device");
    /* Theme Engine default: Workbench 3.1/3.2 */
    st->theme_id = 2;
    /* Icon Sets Selector default: AmigaOS 3.2 (GlowIcons) */
    st->iconset_id = 3;
    put_str((UBYTE *)st->iconset_slug, sizeof(st->iconset_slug), "os32");
    st->iconset_override = TRUE;
}

int wb_pref_has_valid_prhd(const char *path, ULONG expected_chunk_id, ULONG min_chunk_sz) {
    UBYTE prhd[WB_SZ_PRHD];
    LONG got;
    struct IFFHandle *iff;
    int ok = 0;
    pf_memset(prhd, 0, sizeof(prhd));
    got = read_single_chunk(path, WB_ID_PRHD, prhd, sizeof(prhd));
    if (got != (LONG)WB_SZ_PRHD) return -1;
    if (expected_chunk_id == 0) return 0;
    iff = pref_open_read(path);
    if (!iff) return -1;
    if (StopChunk(iff, WB_ID_PREF, (LONG)expected_chunk_id) == 0 &&
        ParseIFF(iff, IFFPARSE_SCAN) == 0) {
        struct ContextNode *cn = CurrentChunk(iff);
        if (cn && cn->cn_Size >= (LONG)min_chunk_sz) ok = 1;
    }
    pref_close_read(iff);
    return ok ? 0 : -1;
}

/* ==================== 1. FONT (font.prefs: 3x FONT 156B) ==================== */
static void fill_font_chunk(UBYTE buf[WB_SZ_FONT], UWORD type, UBYTE fp, UBYTE bp,
                            const char *name, UWORD ysize, UBYTE style, BOOL aa, BOOL shadow) {
    pf_memset(buf, 0, WB_SZ_FONT);
    put_be16(buf + 14, type);
    buf[16] = fp;
    buf[17] = bp;
    buf[18] = 0; /* JAM1 */
    put_be16(buf + 24, ysize);
    buf[26] = style;
    buf[27] = (UBYTE)(0x80U | (aa ? 0x01U : 0U) | (shadow ? 0x02U : 0U));
    put_str(buf + 28, 128, name);
}

int wb_pref_save_font(const char *path, const wb_prefs_state_t *st) {
    struct IFFHandle *iff;
    UBYTE buf[WB_SZ_FONT];
    int rc = 0;
    if (!st) return -1;
    iff = pref_open_write(path);
    if (!iff) return -1;
    fill_font_chunk(buf, WB_FP_WBFONT, st->font_wb_front, st->font_wb_back,
                    st->icon_font_name, st->icon_font_size, st->icon_font_style,
                    st->icon_font_aa, st->icon_font_shadow);
    rc |= pref_write_chunk(iff, WB_ID_FONT, buf, WB_SZ_FONT);
    fill_font_chunk(buf, WB_FP_SYSFONT, st->font_sys_front, st->font_sys_back,
                    st->sys_font_name, st->sys_font_size, 0,
                    st->sys_font_aa, st->sys_font_shadow);
    rc |= pref_write_chunk(iff, WB_ID_FONT, buf, WB_SZ_FONT);
    fill_font_chunk(buf, WB_FP_SCREENFONT, st->font_scr_front, st->font_scr_back,
                    st->scr_font_name, st->scr_font_size, 0,
                    st->menu_font_aa, st->menu_font_shadow);
    rc |= pref_write_chunk(iff, WB_ID_FONT, buf, WB_SZ_FONT);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_font(const char *path, wb_prefs_state_t *st) {
    struct IFFHandle *iff;
    struct CollectionItem *ci;
    int loaded = 0;
    if (!st) return -1;
    iff = pref_open_read(path);
    if (!iff) return -1;
    if (CollectionChunk(iff, WB_ID_PREF, WB_ID_FONT) == 0) {
        (void)ParseIFF(iff, IFFPARSE_SCAN);
        for (ci = FindCollection(iff, WB_ID_PREF, WB_ID_FONT); ci; ci = ci->ci_Next) {
            const UBYTE *b = (const UBYTE *)ci->ci_Data;
            if (!b) continue;
            if (ci->ci_Size == (LONG)WB_SZ_FONT) {
                UWORD ftype = get_be16(b + 14);
                UWORD ysize = get_be16(b + 24);
                UBYTE fx = b[27];
                if (ftype == WB_FP_WBFONT && b[28] && ysize) {
                    st->font_wb_front = b[16]; st->font_wb_back = b[17];
                    st->icon_font_size = ysize; st->icon_font_style = b[26];
                    if (fx & 0x80U) { st->icon_font_aa = (fx & 1U) != 0; st->icon_font_shadow = (fx & 2U) != 0; }
                    get_str(st->icon_font_name, sizeof(st->icon_font_name), b + 28, 128);
                    loaded++;
                } else if (ftype == WB_FP_SYSFONT && b[28] && ysize) {
                    st->font_sys_front = b[16]; st->font_sys_back = b[17];
                    st->sys_font_size = ysize;
                    if (fx & 0x80U) { st->sys_font_aa = (fx & 1U) != 0; st->sys_font_shadow = (fx & 2U) != 0; }
                    get_str(st->sys_font_name, sizeof(st->sys_font_name), b + 28, 128);
                    loaded++;
                } else if (ftype == WB_FP_SCREENFONT && b[28] && ysize) {
                    st->font_scr_front = b[16]; st->font_scr_back = b[17];
                    st->scr_font_size = ysize;
                    if (fx & 0x80U) { st->menu_font_aa = (fx & 1U) != 0; st->menu_font_shadow = (fx & 2U) != 0; }
                    get_str(st->scr_font_name, sizeof(st->scr_font_name), b + 28, 128);
                    loaded++;
                }
            } else if (ci->ci_Size >= 204) {
                /* Legacy font_prefs_disk_t fallback */
                UWORD isz = get_be16(b + 64);
                UWORD ssz = get_be16(b + 132);
                UWORD csz = get_be16(b + 200);
                if (b[0] && isz) {
                    get_str(st->icon_font_name, sizeof(st->icon_font_name), b, 64);
                    st->icon_font_size = isz; st->icon_font_style = b[66];
                    loaded++;
                }
                if (b[68] && ssz) {
                    get_str(st->sys_font_name, sizeof(st->sys_font_name), b + 68, 64);
                    st->sys_font_size = ssz; loaded++;
                }
                if (b[136] && csz) {
                    get_str(st->scr_font_name, sizeof(st->scr_font_name), b + 136, 64);
                    st->scr_font_size = csz; loaded++;
                }
            }
        }
    }
    pref_close_read(iff);
    return loaded > 0 ? 0 : -1;
}

/* ==================== 2. PALETTE (palette.prefs: PALT 400B) ==================== */
int wb_pref_save_palette(const char *path, const wb_prefs_state_t *st) {
    static const UWORD def_pens[12] = { 0, 1, 1, 2, 1, 3, 1, 0, 2, 1, 2, 1 };
    UBYTE *buf;
    struct IFFHandle *iff;
    int i, rc;
    if (!st) return -1;
    buf = (UBYTE *)pf_malloc(WB_SZ_PALT);
    if (!buf) return -1;
    pf_memset(buf, 0, WB_SZ_PALT);
    for (i = 0; i < 12; i++) {
        put_be16(buf + 16U + (ULONG)(i * 2), def_pens[i]);
        put_be16(buf + 80U + (ULONG)(i * 2), def_pens[i]);
    }
    put_be16(buf + 16U + 24U, 0xFFFFU);
    put_be16(buf + 80U + 24U, 0xFFFFU);
    for (i = 0; i < 8; i++) {
        ULONG off = 144U + (ULONG)(i * 8);
        ULONG c = st->palette[i];
        put_be16(buf + off, (UWORD)i);
        put_be16(buf + off + 2U, (UWORD)argb_to_cspec_c(c >> 16));
        put_be16(buf + off + 4U, (UWORD)argb_to_cspec_c(c >> 8));
        put_be16(buf + off + 6U, (UWORD)argb_to_cspec_c(c));
    }
    /* Terminator ColorSpec at slot 8 */
    put_be16(buf + 144U + 64U, 0xFFFFU);
    iff = pref_open_write(path);
    if (!iff) { pf_free(buf); return -1; }
    rc = pref_write_chunk(iff, WB_ID_PALT, buf, WB_SZ_PALT);
    /* Optional preset tag */
    {
        UBYTE pr[4];
        put_be32(pr, (ULONG)st->palette_preset);
        (void)pref_write_chunk(iff, MAKE_ID('P','R','S','T'), pr, 4);
    }
    pref_close_write(iff);
    pf_free(buf);
    return rc;
}

int wb_pref_load_palette(const char *path, wb_prefs_state_t *st) {
    UBYTE *buf;
    LONG got;
    int i;
    if (!st) return -1;
    buf = (UBYTE *)pf_malloc(WB_SZ_PALT);
    if (!buf) return -1;
    got = read_single_chunk(path, WB_ID_PALT, buf, WB_SZ_PALT);
    if (got >= (LONG)WB_SZ_PALT) {
        for (i = 0; i < 8; i++) {
            ULONG off = 144U + (ULONG)(i * 8);
            WORD idx = (WORD)get_be16(buf + off);
            if (idx < 0 || idx >= 8) break;
            ULONG r = cspec_to_argb_c(get_be16(buf + off + 2U));
            ULONG g = cspec_to_argb_c(get_be16(buf + off + 4U));
            ULONG b = cspec_to_argb_c(get_be16(buf + off + 6U));
            st->palette[idx] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
        st->wb_pat_c0 = st->palette[0];
        {
            UBYTE pr[4];
            if (read_single_chunk(path, MAKE_ID('P','R','S','T'), pr, 4) == 4) {
                st->palette_preset = (int)(get_be32(pr) % 4U);
            }
        }
        pf_free(buf);
        return 0;
    } else if (got == 32) {
        /* Legacy ULONG palette[8] fallback */
        for (i = 0; i < 8; i++) st->palette[i] = get_be32(buf + (ULONG)(i * 4));
        st->wb_pat_c0 = st->palette[0];
        pf_free(buf);
        return 0;
    }
    pf_free(buf);
    return -1;
}

/* ==================== 3. WBPATTERN (wbpattern.prefs: PTRN 24B+64B) ==================== */
int wb_pref_save_wbpattern(const char *path, const wb_prefs_state_t *st) {
    struct IFFHandle *iff;
    UBYTE buf[WB_SZ_PTRN + WB_SZ_PTRN_DATA];
    UBYTE col[16];
    int which, rc = 0;
    if (!st) return -1;
    iff = pref_open_write(path);
    if (!iff) return -1;
    for (which = 0; which < 3; which++) {
        int pat = (which == 0) ? st->wb_pattern : (which == 1 ? st->win_pattern : st->scr_pattern);
        pf_memset(buf, 0, sizeof(buf));
        put_be16(buf + 16, (UWORD)which);
        put_be16(buf + 18, 0); /* WBPF_PATTERN */
        buf[20] = 0;           /* revision */
        buf[21] = 2;           /* depth 2 planes */
        put_be16(buf + 22, (UWORD)WB_SZ_PTRN_DATA);
        write_pattern_bitmap(buf + WB_SZ_PTRN, pat);
        rc |= pref_write_chunk(iff, WB_ID_PTRN, buf, (ULONG)sizeof(buf));
    }
    put_be32(col + 0, (ULONG)st->wb_pattern);
    put_be32(col + 4, (ULONG)st->win_pattern);
    put_be32(col + 8, st->wb_pat_c0);
    put_be32(col + 12, st->wb_pat_c1);
    (void)pref_write_chunk(iff, MAKE_ID('W','P','C','L'), col, 16);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_wbpattern(const char *path, wb_prefs_state_t *st) {
    UBYTE col[16];
    UBYTE hdr[WB_SZ_PTRN];
    int ok = 0;
    if (!st) return -1;
    if (read_single_chunk(path, WB_ID_PTRN, hdr, sizeof(hdr)) >= (LONG)WB_SZ_PTRN) {
        ok = 1;
    }
    if (read_single_chunk(path, MAKE_ID('W','P','C','L'), col, 16) == 16) {
        st->wb_pattern = (int)(get_be32(col + 0) % 5U);
        st->win_pattern = (int)(get_be32(col + 4) % 5U);
        if (get_be32(col + 8)) st->wb_pat_c0 = get_be32(col + 8);
        if (get_be32(col + 12)) st->wb_pat_c1 = get_be32(col + 12);
        return 0;
    }
    if (read_single_chunk(path, MAKE_ID('W','P','A','T'), col, 16) == 16) {
        st->wb_pattern = (int)(get_be32(col + 0) % 5U);
        st->win_pattern = (int)(get_be32(col + 4) % 5U);
        if (get_be32(col + 8)) st->wb_pat_c0 = get_be32(col + 8);
        if (get_be32(col + 12)) st->wb_pat_c1 = get_be32(col + 12);
        return 0;
    }
    return ok ? 0 : -1;
}

/* ==================== 4. SCREENMODE (screenmode.prefs: SCRM 28B) ==================== */
int wb_pref_save_screenmode(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_SCRM];
    struct IFFHandle *iff;
    int rc;
    if (!st) return -1;
    pf_memset(buf, 0, sizeof(buf));
    put_be32(buf + 16, st->mode_id);
    put_be16(buf + 20, (UWORD)st->scr_w);
    put_be16(buf + 22, (UWORD)st->scr_h);
    put_be16(buf + 24, (UWORD)(st->scr_depth ? st->scr_depth : 32));
    put_be16(buf + 26, (UWORD)(st->scr_autoscroll ? 1 : 0));
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_SCRM, buf, WB_SZ_SCRM);
    {
        UBYTE fl[4];
        put_be32(fl, st->scr_flags);
        (void)pref_write_chunk(iff, MAKE_ID('S','F','L','G'), fl, 4);
    }
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_screenmode(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_SCRM];
    LONG got;
    if (!st) return -1;
    got = read_single_chunk(path, WB_ID_SCRM, buf, sizeof(buf));
    if (got >= (LONG)WB_SZ_SCRM) {
        ULONG mid = get_be32(buf + 16);
        ULONG w = get_be16(buf + 20);
        ULONG h = get_be16(buf + 22);
        UWORD d = get_be16(buf + 24);
        if (w >= 320U && h >= 200U && w <= 1920U && h <= 1080U) {
            st->mode_id = mid;
            st->scr_w = w; st->scr_h = h;
            st->scr_depth = (UBYTE)(d ? d : 32);
            st->scr_autoscroll = get_be16(buf + 26);
        }
        {
            UBYTE fl[4];
            if (read_single_chunk(path, MAKE_ID('S','F','L','G'), fl, 4) == 4) {
                st->scr_flags = get_be32(fl);
            }
        }
        return 0;
    } else if (got == 20) {
        /* Legacy sm_disk_t fallback */
        ULONG w = get_be32(buf + 4);
        ULONG h = get_be32(buf + 8);
        if (w >= 320U && h >= 200U && w <= 1920U && h <= 1080U) {
            st->mode_id = get_be32(buf + 0);
            st->scr_w = w; st->scr_h = h;
            st->scr_flags = get_be32(buf + 12);
            st->scr_depth = buf[16] ? buf[16] : 32;
        }
        return 0;
    }
    return -1;
}

/* ==================== 5. OVERSCAN (overscan.prefs: OSCN 36B) ==================== */
int wb_pref_save_overscan(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_OSCN];
    UBYTE brd[4];
    struct IFFHandle *iff;
    int rc;
    if (!st) return -1;
    pf_memset(buf, 0, sizeof(buf));
    put_be32(buf + 4, WB_OSCAN_MAGIC);
    put_be16(buf + 8, (UWORD)st->oscan_x);
    put_be16(buf + 10, (UWORD)(st->scr_w ? st->scr_w : 1024));
    put_be16(buf + 12, (UWORD)st->oscan_y);
    put_be16(buf + 14, (UWORD)(st->scr_h ? st->scr_h : 768));
    put_be32(buf + 16, st->mode_id);
    put_be16(buf + 20, (UWORD)st->oscan_x);
    put_be16(buf + 22, (UWORD)st->oscan_y);
    put_be16(buf + 24, (UWORD)(st->scr_w ? st->scr_w : 1024));
    put_be16(buf + 26, (UWORD)(st->scr_h ? st->scr_h : 768));
    put_be16(buf + 28, (UWORD)(st->scr_w ? st->scr_w : 1024));
    put_be16(buf + 30, (UWORD)(st->scr_h ? st->scr_h : 768));
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_OSCN, buf, WB_SZ_OSCN);
    put_be32(brd, st->border_color);
    (void)pref_write_chunk(iff, MAKE_ID('O','B','R','D'), brd, 4);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_overscan(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_OSCN];
    UBYTE brd[4];
    LONG got;
    if (!st) return -1;
    got = read_single_chunk(path, WB_ID_OSCN, buf, sizeof(buf));
    if (got >= (LONG)WB_SZ_OSCN && get_be32(buf + 4) == WB_OSCAN_MAGIC) {
        WORD ox = (WORD)get_be16(buf + 20);
        WORD oy = (WORD)get_be16(buf + 22);
        if (ox >= 0 && ox <= 64) st->oscan_x = ox;
        if (oy >= 0 && oy <= 64) st->oscan_y = oy;
        if (read_single_chunk(path, MAKE_ID('O','B','R','D'), brd, 4) == 4) {
            ULONG bc = get_be32(brd);
            if (bc) st->border_color = bc;
        }
        return 0;
    } else if (got == 8) {
        /* Legacy oscan_disk_t fallback */
        WORD ox = (WORD)get_be16(buf + 0);
        WORD oy = (WORD)get_be16(buf + 2);
        ULONG bc = get_be32(buf + 4);
        if (ox >= 0 && ox <= 64) st->oscan_x = ox;
        if (oy >= 0 && oy <= 64) st->oscan_y = oy;
        if (bc) st->border_color = bc;
        return 0;
    }
    return -1;
}

/* ==================== 6. POINTER (pointer.prefs: PNTR 32B) ==================== */
int wb_pref_save_pointer(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_PNTR];
    UBYTE pr[4];
    struct IFFHandle *iff;
    int rc;
    if (!st) return -1;
    pf_memset(buf, 0, sizeof(buf));
    put_be16(buf + 16, 0); /* POINTERA_Normal */
    put_be16(buf + 18, st->ptr_size);
    put_be16(buf + 20, 16);
    put_be16(buf + 22, 16);
    put_be16(buf + 24, 2);
    put_be16(buf + 26, 16);
    put_be16(buf + 28, (UWORD)st->ptr_hot_x);
    put_be16(buf + 30, (UWORD)st->ptr_hot_y);
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_PNTR, buf, WB_SZ_PNTR);
    put_be32(pr, (ULONG)st->pointer_preset);
    (void)pref_write_chunk(iff, MAKE_ID('P','R','S','T'), pr, 4);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_pointer(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_PNTR];
    UBYTE pr[4];
    LONG got;
    if (!st) return -1;
    got = read_single_chunk(path, WB_ID_PNTR, buf, sizeof(buf));
    if (got >= (LONG)WB_SZ_PNTR) {
        st->ptr_size = get_be16(buf + 18);
        st->ptr_hot_x = (WORD)get_be16(buf + 28);
        st->ptr_hot_y = (WORD)get_be16(buf + 30);
        if (read_single_chunk(path, MAKE_ID('P','R','S','T'), pr, 4) == 4) {
            st->pointer_preset = (int)(get_be32(pr) % 3U);
        }
        return 0;
    } else if (got == 4) {
        st->pointer_preset = (int)(get_be32(buf) % 3U);
        return 0;
    }
    return -1;
}

/* ==================== 7. INPUT (input.prefs: INPT 44B) ==================== */
int wb_pref_save_input(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_INPT];
    struct IFFHandle *iff;
    int rc;
    ULONG dc_us, rd_us, rr_us;
    if (!st) return -1;
    pf_memset(buf, 0, sizeof(buf));
    put_str(buf + 0, 16, st->inp_keymap[0] ? st->inp_keymap : "usa1");
    put_be16(buf + 16, (UWORD)(st->mouse_speed >= 1 && st->mouse_speed <= 4 ? st->mouse_speed : 1));
    dc_us = (ULONG)(st->dblclick_ms > 0 ? st->dblclick_ms : 400) * 1000U;
    put_be32(buf + 18, dc_us / 1000000U);
    put_be32(buf + 22, dc_us % 1000000U);
    rd_us = (ULONG)(st->inp_rpt_delay_ms > 0 ? st->inp_rpt_delay_ms : 500) * 1000U;
    put_be32(buf + 26, rd_us / 1000000U);
    put_be32(buf + 30, rd_us % 1000000U);
    rr_us = (ULONG)(st->inp_rpt_rate_ms > 0 ? st->inp_rpt_rate_ms : 40) * 1000U;
    put_be32(buf + 34, rr_us / 1000000U);
    put_be32(buf + 38, rr_us % 1000000U);
    put_be16(buf + 42, st->inp_mouse_accel ? 1U : 0U);
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_INPT, buf, WB_SZ_INPT);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_input(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_INPT];
    LONG got;
    if (!st) return -1;
    got = read_single_chunk(path, WB_ID_INPT, buf, sizeof(buf));
    if (got >= (LONG)WB_SZ_INPT) {
        UWORD ticks = get_be16(buf + 16);
        ULONG dc_ms = get_be32(buf + 18) * 1000U + get_be32(buf + 22) / 1000U;
        ULONG rd_ms = get_be32(buf + 26) * 1000U + get_be32(buf + 30) / 1000U;
        ULONG rr_ms = get_be32(buf + 34) * 1000U + get_be32(buf + 38) / 1000U;
        if (buf[0]) get_str(st->inp_keymap, sizeof(st->inp_keymap), buf, 16);
        if (ticks >= 1 && ticks <= 4) st->mouse_speed = (int)ticks;
        if (dc_ms >= 150 && dc_ms <= 900) st->dblclick_ms = (int)dc_ms;
        if (rd_ms >= 50 && rd_ms <= 2000) st->inp_rpt_delay_ms = (int)rd_ms;
        if (rr_ms >= 10 && rr_ms <= 500) st->inp_rpt_rate_ms = (int)rr_ms;
        st->inp_mouse_accel = get_be16(buf + 42) != 0;
        return 0;
    } else if (got >= 8) {
        LONG sp = (LONG)get_be32(buf + 0);
        LONG dc = (LONG)get_be32(buf + 4);
        if (sp >= 1 && sp <= 4) st->mouse_speed = (int)sp;
        if (dc >= 150 && dc <= 900) st->dblclick_ms = (int)dc;
        if (got > 8 && buf[8]) get_str(st->inp_keymap, sizeof(st->inp_keymap), buf + 8, (ULONG)(got - 8));
        return 0;
    }
    return -1;
}

/* ==================== 8. LOCALE (locale.prefs: LCLE 860B) ==================== */
int wb_pref_save_locale(const char *path, const wb_prefs_state_t *st) {
    UBYTE *buf;
    struct IFFHandle *iff;
    int rc;
    if (!st) return -1;
    buf = (UBYTE *)pf_malloc(WB_SZ_LCLE);
    if (!buf) return -1;
    pf_memset(buf, 0, WB_SZ_LCLE);
    put_str(buf + 16, 32, st->loc_country[0] ? st->loc_country : "United States");
    put_str(buf + 48, 30, st->loc_lang[0] ? st->loc_lang : "english");
    put_be32(buf + 348, (ULONG)st->loc_gmt_offset_min);
    put_be32(buf + 352, st->loc_time_fmt ? 1U : 0U);
    /* Embedded CountryPrefs at offset 356 (504 bytes) */
    put_be32(buf + 356 + 16, MAKE_ID('U','S','A',' '));
    put_be32(buf + 356 + 20, 1);
    buf[356 + 24] = st->loc_measuring_sys;
    put_str(buf + 356 + 25, 48, st->loc_time_fmt ? "%d-%b-%y %I:%M %p" : "%d-%b-%y %H:%M:%S");
    buf[356 + 503] = 0;
    iff = pref_open_write(path);
    if (!iff) { pf_free(buf); return -1; }
    rc = pref_write_chunk(iff, WB_ID_LCLE, buf, WB_SZ_LCLE);
    pref_close_write(iff);
    pf_free(buf);
    return rc;
}

int wb_pref_load_locale(const char *path, wb_prefs_state_t *st) {
    UBYTE *buf;
    LONG got;
    if (!st) return -1;
    buf = (UBYTE *)pf_malloc(WB_SZ_LCLE);
    if (!buf) return -1;
    got = read_single_chunk(path, WB_ID_LCLE, buf, WB_SZ_LCLE);
    if (got >= (LONG)WB_SZ_LCLE) {
        if (buf[16]) get_str(st->loc_country, sizeof(st->loc_country), buf + 16, 32);
        if (buf[48]) get_str(st->loc_lang, sizeof(st->loc_lang), buf + 48, 30);
        st->loc_gmt_offset_min = (LONG)get_be32(buf + 348);
        st->loc_time_fmt = (UBYTE)(get_be32(buf + 352) & 1U);
        st->loc_measuring_sys = buf[356 + 24];
        if (st->loc_lang[0]) get_str(st->locale_name, sizeof(st->locale_name), (const UBYTE *)st->loc_lang, (ULONG)pf_strlen(st->loc_lang));
        pf_free(buf);
        return 0;
    }
    pf_free(buf);
    /* Legacy LOCL fallback */
    {
        UBYTE loc[32];
        got = read_single_chunk(path, MAKE_ID('L','O','C','L'), loc, sizeof(loc));
        if (got >= 2) {
            get_str(st->locale_name, sizeof(st->locale_name), loc, (ULONG)got);
            return 0;
        }
    }
    return -1;
}

/* ==================== 9. ICONTROL (icontrol.prefs: ICTL 38B) ==================== */
int wb_pref_save_icontrol(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_ICTL];
    struct IFFHandle *iff;
    int rc;
    if (!st) return -1;
    pf_memset(buf, 0, sizeof(buf));
    put_be16(buf + 16, st->ic_timeout ? st->ic_timeout : 50);
    put_be16(buf + 18, st->ic_metadrag ? st->ic_metadrag : 0x0040);
    put_be32(buf + 20, st->ic_flags);
    buf[24] = st->ic_wb_to_front ? st->ic_wb_to_front : 'N';
    buf[25] = st->ic_front_to_back ? st->ic_front_to_back : 'M';
    buf[26] = st->ic_req_true ? st->ic_req_true : 'V';
    buf[27] = st->ic_req_false ? st->ic_req_false : 'B';
    put_be16(buf + 28, 47); /* OS 3.2 version */
    put_be32(buf + 34, st->opaque_drag ? 1U : 0U);
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_ICTL, buf, WB_SZ_ICTL);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_icontrol(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_ICTL];
    LONG got;
    if (!st) return -1;
    got = read_single_chunk(path, WB_ID_ICTL, buf, sizeof(buf));
    if (got >= (LONG)WB_SZ_ICTL) {
        st->ic_timeout = get_be16(buf + 16);
        st->ic_metadrag = get_be16(buf + 18);
        st->ic_flags = get_be32(buf + 20);
        if (buf[24]) st->ic_wb_to_front = buf[24];
        if (buf[25]) st->ic_front_to_back = buf[25];
        if (buf[26]) st->ic_req_true = buf[26];
        if (buf[27]) st->ic_req_false = buf[27];
        st->opaque_drag = get_be32(buf + 34) != 0;
        return 0;
    } else if (got == 4) {
        /* Legacy ictl_disk_t fallback */
        st->opaque_drag = buf[0] != 0;
        st->show_clock_in_bar = buf[1] != 0;
        st->backdrop = buf[2] != 0;
        return 0;
    }
    return -1;
}

/* ==================== 10. WORKBENCH (workbench.prefs: WBNC 50B + WBTF) ==================== */
int wb_pref_save_workbench(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_WBNC];
    struct IFFHandle *iff;
    ULONG tlen;
    int rc;
    if (!st) return -1;
    pf_memset(buf, 0, sizeof(buf));
    put_be32(buf + 0, st->wb_default_stack ? st->wb_default_stack : 8192U);
    put_be32(buf + 4, st->wb_type_restart_ms ? st->wb_type_restart_ms : 2000U);
    put_be32(buf + 8, (ULONG)st->wb_icon_precision);
    put_be16(buf + 12, 3); put_be16(buf + 14, 3);
    put_be16(buf + 16, 3); put_be16(buf + 18, 3);
    put_be16(buf + 20, st->wb_borderless ? 1U : 0U);
    put_be32(buf + 22, st->wb_max_name_len ? st->wb_max_name_len : 30U);
    put_be16(buf + 26, st->wb_newicons ? 1U : 0U);
    put_be16(buf + 28, st->wb_coloricons ? 1U : 0U);
    put_be32(buf + 30, 0x00010000U); /* MEMF_ANY / Fast */
    put_be16(buf + 34, 1); /* lock pens */
    put_be16(buf + 36, st->wb_disable_titlebar ? 1U : 0U);
    put_be16(buf + 40, st->wb_title_delay ? st->wb_title_delay : 1U);
    put_be32(buf + 42, (ULONG)(st->wb_copy_buf_kb ? st->wb_copy_buf_kb : 16U));
    put_be32(buf + 46, (st->backdrop ? 1U : 0U) | (st->show_clock_in_bar ? 2U : 0U) | (st->wb_show_pc_vols ? 4U : 0U));
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_WBNC, buf, WB_SZ_WBNC);
    tlen = (ULONG)pf_strlen(st->wb_title_fmt) + 1U;
    rc |= pref_write_chunk(iff, WB_ID_WBTF, st->wb_title_fmt, tlen);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_workbench(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_WBNC];
    LONG got;
    if (!st) return -1;
    got = read_single_chunk(path, WB_ID_WBNC, buf, sizeof(buf));
    if (got >= 30) {
        ULONG stsz = get_be32(buf + 0);
        if (stsz >= 4096U) st->wb_default_stack = stsz;
        st->wb_type_restart_ms = get_be32(buf + 4);
        st->wb_icon_precision = (LONG)get_be32(buf + 8);
        st->wb_borderless = get_be16(buf + 20) != 0;
        st->wb_max_name_len = (UWORD)get_be32(buf + 22);
        st->wb_newicons = get_be16(buf + 26) != 0;
        st->wb_coloricons = get_be16(buf + 28) != 0;
        if (got >= (LONG)WB_SZ_WBNC) {
            ULONG fl = get_be32(buf + 46);
            st->wb_disable_titlebar = get_be16(buf + 36) != 0;
            st->wb_title_delay = get_be16(buf + 40);
            st->wb_copy_buf_kb = (UWORD)get_be32(buf + 42);
            st->backdrop = (fl & 1U) != 0;
            st->show_clock_in_bar = (fl & 2U) != 0;
            st->wb_show_pc_vols = (fl & 4U) != 0;
        }
        {
            UBYTE tf[96];
            LONG tg = read_single_chunk(path, WB_ID_WBTF, tf, sizeof(tf));
            if (tg > 0) get_str(st->wb_title_fmt, sizeof(st->wb_title_fmt), tf, (ULONG)tg);
        }
        return 0;
    }
    /* Legacy WBPR fallback */
    got = read_single_chunk(path, MAKE_ID('W','B','P','R'), buf, 4);
    if (got == 4) {
        st->opaque_drag = buf[0] != 0;
        st->show_clock_in_bar = buf[1] != 0;
        st->backdrop = buf[2] != 0;
        st->wb_show_pc_vols = (buf[3] == 0);
        return 0;
    }
    return -1;
}

/* ==================== 11. PRINTER (printer.prefs: PTXT+PUNT+PDEV+PRNT) ==================== */
int wb_pref_save_printer_ex(const char *path, const wb_prefs_state_t *st,
                            UBYTE paper_size, UBYTE quality,
                            UBYTE left_margin, UBYTE right_margin,
                            const void *prnt_raw, ULONG prnt_sz) {
    UBYTE ptxt[WB_SZ_PTXT];
    UBYTE punt[WB_SZ_PUNT];
    UBYTE pdev[WB_SZ_PDEV];
    struct IFFHandle *iff;
    int rc;
    if (!st) return -1;
    pf_memset(ptxt, 0, sizeof(ptxt));
    pf_memset(punt, 0, sizeof(punt));
    pf_memset(pdev, 0, sizeof(pdev));
    put_str(ptxt + 16, 30, st->prn_driver_name[0] ? st->prn_driver_name : "generic");
    put_be16(ptxt + 46, st->prn_port);
    put_be16(ptxt + 48, 0); /* PT_FANFOLD/SINGLE */
    put_be16(ptxt + 50, paper_size);
    put_be16(ptxt + 52, 66);
    put_be16(ptxt + 54, 0);
    put_be16(ptxt + 56, 0);
    put_be16(ptxt + 58, left_margin ? left_margin : 5);
    put_be16(ptxt + 60, right_margin ? right_margin : 75);
    put_be16(ptxt + 62, quality);
    put_be32(punt + 16, st->prn_unit_num);
    put_be32(punt + 20, 0);
    put_str(punt + 24, 32, st->prn_device_name[0] ? st->prn_device_name : "parallel.device");
    put_be32(pdev + 16, st->prn_unit_num);
    put_str(pdev + 20, 32, "Unit 0");
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_PTXT, ptxt, WB_SZ_PTXT);
    rc |= pref_write_chunk(iff, WB_ID_PUNT, punt, WB_SZ_PUNT);
    rc |= pref_write_chunk(iff, WB_ID_PDEV, pdev, WB_SZ_PDEV);
    if (prnt_raw && prnt_sz > 0) {
        rc |= pref_write_chunk(iff, WB_ID_PRNT, prnt_raw, prnt_sz);
    }
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_printer_ex(const char *path, wb_prefs_state_t *st,
                            UBYTE *out_paper_size, UBYTE *out_quality,
                            void *prnt_raw_out, ULONG prnt_cap, ULONG *prnt_got) {
    UBYTE ptxt[WB_SZ_PTXT];
    UBYTE punt[WB_SZ_PUNT];
    int ok = 0;
    if (prnt_got) *prnt_got = 0;
    if (read_single_chunk(path, WB_ID_PTXT, ptxt, sizeof(ptxt)) >= (LONG)WB_SZ_PTXT) {
        if (st) {
            if (ptxt[16]) get_str(st->prn_driver_name, sizeof(st->prn_driver_name), ptxt + 16, 30);
            st->prn_port = (UBYTE)get_be16(ptxt + 46);
        }
        if (out_paper_size) *out_paper_size = (UBYTE)get_be16(ptxt + 50);
        if (out_quality) *out_quality = (UBYTE)get_be16(ptxt + 62);
        ok = 1;
    }
    if (read_single_chunk(path, WB_ID_PUNT, punt, sizeof(punt)) >= (LONG)WB_SZ_PUNT) {
        if (st) {
            st->prn_unit_num = (UWORD)get_be32(punt + 16);
            if (punt[24]) get_str(st->prn_device_name, sizeof(st->prn_device_name), punt + 24, 32);
        }
        ok = 1;
    }
    if (prnt_raw_out && prnt_cap > 0) {
        LONG got = read_single_chunk(path, WB_ID_PRNT, (UBYTE *)prnt_raw_out, prnt_cap);
        if (got >= 4) {
            if (prnt_got) *prnt_got = (ULONG)got;
            ok = 1;
        }
    }
    return ok ? 0 : -1;
}

/* ==================== 12. PRINTERGFX (printergfx.prefs: PGFX 38B) ==================== */
int wb_pref_save_printergfx(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_PGFX];
    struct IFFHandle *iff;
    int rc;
    if (!st) return -1;
    pf_memset(buf, 0, sizeof(buf));
    put_be16(buf + 16, st->pg_aspect);
    put_be16(buf + 18, st->pg_shade);
    put_be16(buf + 20, st->pg_image);
    put_be16(buf + 22, (UWORD)st->pg_threshold);
    buf[24] = st->pg_color_correct;
    buf[25] = st->pg_dimensions;
    put_be16(buf + 26, st->pg_dithering);
    put_be16(buf + 28, st->pg_graphic_flags);
    buf[30] = st->pg_density ? st->pg_density : 4;
    put_be16(buf + 32, st->pg_max_width);
    put_be16(buf + 34, st->pg_max_height);
    buf[36] = st->pg_x_offset;
    buf[37] = st->pg_y_offset;
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_PGFX, buf, WB_SZ_PGFX);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_printergfx(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_PGFX];
    if (!st) return -1;
    if (read_single_chunk(path, WB_ID_PGFX, buf, sizeof(buf)) < (LONG)WB_SZ_PGFX) return -1;
    st->pg_aspect = get_be16(buf + 16);
    st->pg_shade = get_be16(buf + 18);
    st->pg_image = get_be16(buf + 20);
    st->pg_threshold = (WORD)get_be16(buf + 22);
    st->pg_color_correct = buf[24];
    st->pg_dimensions = buf[25];
    st->pg_dithering = get_be16(buf + 26);
    st->pg_graphic_flags = get_be16(buf + 28);
    st->pg_density = buf[30] ? buf[30] : 4;
    st->pg_max_width = get_be16(buf + 32);
    st->pg_max_height = get_be16(buf + 34);
    st->pg_x_offset = buf[36];
    st->pg_y_offset = buf[37];
    return 0;
}

/* ==================== 13. PRINTERPS (printerps.prefs: PSPD 124B) ==================== */
int wb_pref_save_printerps(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_PSPD];
    struct IFFHandle *iff;
    ULONG pw = 595275U, ph = 841889U; /* A4 in millipoints */
    ULONG margin_mp;
    int rc;
    if (!st) return -1;
    if (st->ps_paper == 1) { pw = 612000U; ph = 792000U; } /* US Letter */
    else if (st->ps_paper == 2) { pw = 612000U; ph = 1008000U; } /* US Legal */
    margin_mp = (ULONG)(st->ps_margin > 0 ? st->ps_margin : 36) * 1000U;
    pf_memset(buf, 0, sizeof(buf));
    buf[16] = st->ps_driver_mode;
    buf[17] = (UBYTE)st->ps_paper;
    put_be32(buf + 20, st->ps_copies ? st->ps_copies : 1U);
    put_be32(buf + 24, pw);
    put_be32(buf + 28, ph);
    put_be32(buf + 32, (ULONG)(st->ps_dpi ? st->ps_dpi : 300));
    put_be32(buf + 36, (ULONG)(st->ps_dpi ? st->ps_dpi : 300));
    buf[40] = st->ps_font;
    buf[41] = 0; /* PITCH_NORMAL */
    buf[42] = st->ps_orientation;
    buf[43] = 1; /* TAB_8 */
    put_be32(buf + 52, margin_mp);
    put_be32(buf + 56, margin_mp);
    put_be32(buf + 60, margin_mp);
    put_be32(buf + 64, margin_mp);
    put_be32(buf + 68, 10000U); /* 10pt */
    put_be32(buf + 72, 2000U);  /* 2pt leading */
    put_be32(buf + 84, margin_mp);
    put_be32(buf + 88, margin_mp);
    put_be32(buf + 92, pw > 2U * margin_mp ? pw - 2U * margin_mp : pw);
    put_be32(buf + 96, ph > 2U * margin_mp ? ph - 2U * margin_mp : ph);
    buf[100] = 0; /* IM_POSITIVE */
    buf[101] = st->ps_shading;
    buf[102] = 0; /* DITH_DEFAULT */
    buf[112] = 0; /* ASP_HORIZ */
    buf[113] = (UBYTE)(st->ps_scale <= 100 ? 6 : 3);
    buf[115] = st->ps_centering;
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_PSPD, buf, WB_SZ_PSPD);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_printerps(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_PSPD];
    LONG got;
    if (!st) return -1;
    got = read_single_chunk(path, WB_ID_PSPD, buf, sizeof(buf));
    if (got >= (LONG)WB_SZ_PSPD) {
        st->ps_driver_mode = buf[16];
        st->ps_paper = (int)buf[17];
        st->ps_copies = (UWORD)(get_be32(buf + 20) ? get_be32(buf + 20) : 1U);
        st->ps_dpi = (int)(get_be32(buf + 32) ? get_be32(buf + 32) : 300U);
        st->ps_font = buf[40];
        st->ps_orientation = buf[42];
        st->ps_margin = (int)(get_be32(buf + 52) / 1000U);
        st->ps_shading = buf[101];
        st->ps_centering = buf[115];
        return 0;
    }
    got = read_single_chunk(path, MAKE_ID('P','R','P','S'), buf, 16);
    if (got == 16) {
        st->ps_dpi = (int)get_be32(buf + 0);
        st->ps_paper = (int)get_be32(buf + 4);
        st->ps_scale = (int)get_be32(buf + 8);
        st->ps_margin = (int)get_be32(buf + 12);
        return 0;
    }
    return -1;
}

/* ==================== 14. SOUND (sound.prefs: SOND 284B) ==================== */
int wb_pref_save_sound(const char *path, const wb_prefs_state_t *st) {
    UBYTE *buf;
    struct IFFHandle *iff;
    ULONG period;
    int rc;
    if (!st) return -1;
    buf = (UBYTE *)pf_malloc(WB_SZ_SOND);
    if (!buf) return -1;
    pf_memset(buf, 0, WB_SZ_SOND);
    put_be16(buf + 16, st->snd_display_flash ? 1U : 0U);
    put_be16(buf + 18, st->snd_audio_beep ? 1U : 0U);
    put_be16(buf + 20, st->snd_audio_type);
    put_be16(buf + 22, st->snd_volume <= 64U ? st->snd_volume : 48U);
    /* Approximate Paula period for frequency: period ~ 3546895 / (freq * 16) clamped to UWORD */
    period = (st->beep_freq_hz >= 100) ? (ULONG)(3546895U / ((ULONG)st->beep_freq_hz * 16U)) : 252U;
    put_be16(buf + 24, (UWORD)period);
    put_be16(buf + 26, (UWORD)(st->beep_ms > 0 ? st->beep_ms : 120));
    put_str(buf + 28, 256, st->snd_sample_path);
    iff = pref_open_write(path);
    if (!iff) { pf_free(buf); return -1; }
    rc = pref_write_chunk(iff, WB_ID_SOND, buf, WB_SZ_SOND);
    {
        UBYTE fq[4];
        put_be32(fq, (ULONG)st->beep_freq_hz);
        (void)pref_write_chunk(iff, MAKE_ID('S','F','R','Q'), fq, 4);
    }
    pref_close_write(iff);
    pf_free(buf);
    return rc;
}

int wb_pref_load_sound(const char *path, wb_prefs_state_t *st) {
    UBYTE *buf;
    LONG got;
    if (!st) return -1;
    buf = (UBYTE *)pf_malloc(WB_SZ_SOND);
    if (!buf) return -1;
    got = read_single_chunk(path, WB_ID_SOND, buf, WB_SZ_SOND);
    if (got >= (LONG)WB_SZ_SOND) {
        UWORD period = get_be16(buf + 24);
        UWORD dur = get_be16(buf + 26);
        st->snd_display_flash = get_be16(buf + 16) != 0;
        st->snd_audio_beep = get_be16(buf + 18) != 0;
        st->snd_audio_type = get_be16(buf + 20);
        st->snd_volume = get_be16(buf + 22);
        if (dur >= 20 && dur <= 1000) st->beep_ms = (int)dur;
        if (period > 0) st->beep_freq_hz = (int)(3546895U / ((ULONG)period * 16U));
        get_str(st->snd_sample_path, sizeof(st->snd_sample_path), buf + 28, 256);
        {
            UBYTE fq[4];
            if (read_single_chunk(path, MAKE_ID('S','F','R','Q'), fq, 4) == 4) {
                ULONG f = get_be32(fq);
                if (f >= 100 && f <= 4000) st->beep_freq_hz = (int)f;
            }
        }
        pf_free(buf);
        return 0;
    } else if (got == 8) {
        LONG f = (LONG)get_be32(buf + 0);
        LONG d = (LONG)get_be32(buf + 4);
        if (f >= 100 && f <= 4000) st->beep_freq_hz = (int)f;
        if (d >= 20 && d <= 1000) st->beep_ms = (int)d;
        pf_free(buf);
        return 0;
    }
    pf_free(buf);
    return -1;
}

/* ==================== 15. SERIAL (serial.prefs: SERL 34B) ==================== */
int wb_pref_save_serial(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_SERL];
    struct IFFHandle *iff;
    int rc;
    if (!st) return -1;
    pf_memset(buf, 0, sizeof(buf));
    put_be32(buf + 12, 0);
    put_be32(buf + 16, (ULONG)(st->serial_baud >= 1200 ? st->serial_baud : 115200));
    put_be32(buf + 20, st->ser_buf_size ? st->ser_buf_size : 4096U);
    put_be32(buf + 24, st->ser_buf_size ? st->ser_buf_size : 4096U);
    buf[28] = st->ser_handshake;
    buf[29] = st->ser_handshake;
    buf[30] = st->ser_parity;
    buf[31] = (UBYTE)(st->ser_bits == 7 ? 7 : 8);
    buf[32] = (UBYTE)(st->ser_stop == 2 ? 2 : 1);
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_SERL, buf, WB_SZ_SERL);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_serial(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_SERL];
    LONG got;
    if (!st) return -1;
    got = read_single_chunk(path, WB_ID_SERL, buf, sizeof(buf));
    if (got >= (LONG)WB_SZ_SERL) {
        ULONG baud = get_be32(buf + 16);
        ULONG bsz = get_be32(buf + 20);
        if (baud >= 1200 && baud <= 921600) st->serial_baud = (int)baud;
        if (bsz >= 512 && bsz <= 65536) st->ser_buf_size = bsz;
        st->ser_handshake = buf[28];
        st->ser_parity = buf[30];
        st->ser_bits = (buf[31] == 7) ? 7 : 8;
        st->ser_stop = (buf[32] == 2) ? 2 : 1;
        return 0;
    } else if (got == 4) {
        ULONG baud = get_be32(buf);
        if (baud >= 1200 && baud <= 921600) st->serial_baud = (int)baud;
        return 0;
    }
    return -1;
}

/* ==================== 16. ASL (asl.prefs: ASL  26B) ==================== */
int wb_pref_save_asl(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_ASL];
    struct IFFHandle *iff;
    int rc;
    if (!st) return -1;
    pf_memset(buf, 0, sizeof(buf));
    buf[16] = (UBYTE)st->asl_sort;
    buf[17] = st->asl_sort_drawers_mode;
    buf[18] = st->asl_sort_order;
    buf[19] = (UBYTE)(st->asl_show_hidden ? 1 : 0);
    put_be16(buf + 20, 10); /* relative left % */
    put_be16(buf + 22, 10); /* relative top % */
    buf[24] = 50;           /* relative width % */
    buf[25] = 60;           /* relative height % */
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_ASL, buf, WB_SZ_ASL);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_asl(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_ASL];
    LONG got;
    if (!st) return -1;
    got = read_single_chunk(path, WB_ID_ASL, buf, sizeof(buf));
    if (got >= (LONG)WB_SZ_ASL) {
        st->asl_sort = (int)buf[16];
        st->asl_sort_drawers_mode = buf[17];
        st->asl_drawers_first = (buf[17] == 1);
        st->asl_sort_order = buf[18];
        st->asl_show_hidden = buf[19] != 0;
        return 0;
    }
    got = read_single_chunk(path, MAKE_ID('A','S','L','P'), buf, 8);
    if (got == 8) {
        st->asl_sort = (int)get_be32(buf + 0);
        st->asl_drawers_first = buf[4] != 0;
        st->asl_sort_drawers_mode = buf[4] ? 1 : 0;
        st->asl_show_hidden = buf[5] != 0;
        return 0;
    }
    return -1;
}

/* ==================== 17. REACTION (reaction.prefs: RACT 546B) ==================== */
int wb_pref_save_reaction(const char *path, const wb_prefs_state_t *st) {
    UBYTE *buf;
    struct IFFHandle *iff;
    int rc;
    if (!st) return -1;
    buf = (UBYTE *)pf_malloc(WB_SZ_RACT);
    if (!buf) return -1;
    pf_memset(buf, 0, WB_SZ_RACT);
    put_be16(buf + 0, st->reac_bevel);
    put_be16(buf + 2, st->reac_glyph);
    put_be16(buf + 4, st->reac_spacing);
    put_be16(buf + 6, st->reac_3d_prop ? 1U : 0U);
    put_be16(buf + 8, 1); /* LabelPen */
    put_be16(buf + 10, 0);
    put_be16(buf + 12, st->reac_3d_label ? 1U : 0U);
    put_be16(buf + 14, st->reac_simple_refresh ? 1U : 0U);
    put_be16(buf + 16, st->reac_3d_look ? 1U : 0U);
    put_be16(buf + 22, st->sys_font_size ? st->sys_font_size : 8U);
    put_be16(buf + 30, st->scr_font_size ? st->scr_font_size : 12U);
    put_str(buf + 34, 128, st->sys_font_name[0] ? st->sys_font_name : "topaz.font");
    put_str(buf + 162, 128, st->scr_font_name[0] ? st->scr_font_name : "DejaVuSans.ttf");
    iff = pref_open_write(path);
    if (!iff) { pf_free(buf); return -1; }
    rc = pref_write_chunk(iff, WB_ID_RACT, buf, WB_SZ_RACT);
    {
        UBYTE ex[8];
        put_be32(ex + 0, (ULONG)st->reaction_style);
        ex[4] = st->title_gradient ? 1U : 0U;
        (void)pref_write_chunk(iff, MAKE_ID('R','X','E','X'), ex, 8);
    }
    pref_close_write(iff);
    pf_free(buf);
    return rc;
}

int wb_pref_load_reaction(const char *path, wb_prefs_state_t *st) {
    UBYTE *buf;
    LONG got;
    if (!st) return -1;
    buf = (UBYTE *)pf_malloc(WB_SZ_RACT);
    if (!buf) return -1;
    got = read_single_chunk(path, WB_ID_RACT, buf, WB_SZ_RACT);
    if (got >= (LONG)WB_SZ_RACT) {
        st->reac_bevel = get_be16(buf + 0);
        st->reac_glyph = get_be16(buf + 2);
        st->reac_spacing = get_be16(buf + 4);
        st->reac_3d_prop = get_be16(buf + 6) != 0;
        st->reac_3d_label = get_be16(buf + 12) != 0;
        st->reac_simple_refresh = get_be16(buf + 14) != 0;
        st->reac_3d_look = get_be16(buf + 16) != 0;
        {
            UBYTE ex[8];
            if (read_single_chunk(path, MAKE_ID('R','X','E','X'), ex, 8) == 8) {
                st->reaction_style = (int)get_be32(ex + 0);
                st->title_gradient = ex[4] != 0;
            }
        }
        pf_free(buf);
        return 0;
    }
    pf_free(buf);
    {
        UBYTE ex[8];
        if (read_single_chunk(path, MAKE_ID('R','E','A','C'), ex, 8) == 8) {
            st->reaction_style = (int)get_be32(ex + 0);
            st->title_gradient = ex[4] != 0;
            return 0;
        }
    }
    return -1;
}

/* ==================== 18. THEME (theme.prefs: THME 32B) ==================== */
int wb_pref_save_theme(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_THME];
    struct IFFHandle *iff;
    int rc;
    if (!st) return -1;
    pf_memset(buf, 0, sizeof(buf));
    put_be32(buf + 0, (ULONG)(st->theme_id >= 0 && st->theme_id < 13 ? st->theme_id : 2));
    put_be32(buf + 4, (ULONG)(st->title_gradient ? 1 : 0));
    put_be32(buf + 8, (ULONG)st->reac_bevel);
    put_be32(buf + 12, (ULONG)st->reac_spacing);
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_THME, buf, WB_SZ_THME);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_theme(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_THME];
    LONG got;
    if (!st) return -1;
    got = read_single_chunk(path, WB_ID_THME, buf, WB_SZ_THME);
    if (got >= 4) {
        ULONG tid = get_be32(buf + 0);
        if (tid < 13U) {
            st->theme_id = (int)tid;
            return 0;
        }
    }
    return -1;
}

/* ==================== 19. ICONSET (iconset.prefs: ICST 64B) ==================== */
int wb_pref_save_iconset(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_ICST];
    struct IFFHandle *iff;
    ULONG flags;
    int rc;
    if (!st) return -1;
    pf_memset(buf, 0, sizeof(buf));
    flags = (st->iconset_override ? 1U : 0U) | (st->wb_borderless ? 2U : 0U);
    put_be32(buf + 0, (ULONG)(st->iconset_id >= 0 ? st->iconset_id : 3));
    put_be32(buf + 4, flags);
    put_str(buf + 8, 32U, st->iconset_slug[0] ? st->iconset_slug : "os32");
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_ICST, buf, WB_SZ_ICST);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_iconset(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_ICST];
    LONG got;
    if (!st) return -1;
    got = read_single_chunk(path, WB_ID_ICST, buf, WB_SZ_ICST);
    if (got >= 8) {
        ULONG id = get_be32(buf + 0);
        ULONG flags = get_be32(buf + 4);
        st->iconset_id = (int)(id < 24U ? id : 3U);
        st->iconset_override = (flags & 1U) ? TRUE : FALSE;
        st->wb_borderless = (flags & 2U) ? TRUE : FALSE;
        if (got >= 40) {
            char tmp[32];
            pf_memset(tmp, 0, sizeof(tmp));
            pf_memcpy(tmp, buf + 8, 31);
            tmp[31] = '\0';
            if (tmp[0]) put_str((UBYTE *)st->iconset_slug, sizeof(st->iconset_slug), tmp);
        }
        return 0;
    }
    return -1;
}

/* ==================== 20. MAGICMENU (menu.prefs: MMNU 32B) ==================== */
int wb_pref_save_menu(const char *path, const wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_MMNU];
    struct IFFHandle *iff;
    ULONG flags = 0;
    int rc;
    if (!st) return -1;
    pf_memset(buf, 0, sizeof(buf));
    if (st->mm_enabled)       flags |= 1U;
    if (st->mm_sticky)        flags |= 2U;
    if (st->mm_drop_shadow)   flags |= 4U;
    if (st->mm_remember_last) flags |= 8U;
    if (st->mm_keyboard_nav)  flags |= 16U;
    put_be32(buf + 0, flags);
    buf[4] = (UBYTE)(st->mm_style <= 3 ? st->mm_style : 1);
    buf[5] = (UBYTE)(st->mm_highlight_style <= 2 ? st->mm_highlight_style : 0);
    buf[6] = (UBYTE)((st->mm_opacity_pct >= 50 && st->mm_opacity_pct <= 100) ? st->mm_opacity_pct : 96);
    iff = pref_open_write(path);
    if (!iff) return -1;
    rc = pref_write_chunk(iff, WB_ID_MMNU, buf, WB_SZ_MMNU);
    pref_close_write(iff);
    return rc;
}

int wb_pref_load_menu(const char *path, wb_prefs_state_t *st) {
    UBYTE buf[WB_SZ_MMNU];
    LONG got;
    if (!st) return -1;
    got = read_single_chunk(path, WB_ID_MMNU, buf, WB_SZ_MMNU);
    if (got >= 7) {
        ULONG flags = get_be32(buf + 0);
        st->mm_enabled       = (flags & 1U) != 0;
        st->mm_sticky        = (flags & 2U) != 0;
        st->mm_drop_shadow   = (flags & 4U) != 0;
        st->mm_remember_last = (flags & 8U) != 0;
        st->mm_keyboard_nav  = (flags & 16U) != 0;
        st->mm_style         = (buf[4] <= 3) ? buf[4] : 1;
        st->mm_highlight_style = (buf[5] <= 2) ? buf[5] : 0;
        st->mm_opacity_pct   = (buf[6] >= 50 && buf[6] <= 100) ? buf[6] : 96;
        return 0;
    }
    return -1;
}
