/* Pascal SDK System, MMU, HighMem, DataTypes, Commodities, Locale, Keymap,
 * Devices, Printing, Scanning, USB (poseidon.library) & DriverKit (Wave 5). */
#include "bp7_sdk_common.h"

/* ==================== SystemExt / CPU / MMU / HighMem ==================== */
int32_t bp7_sys_query_cpu(uint32_t out_ptr) {
    if (!out_ptr) return -1;
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_cpu_query((amiga_cpu_info_t *)(uintptr_t)out_ptr);
#else
    uint32_t *w = (uint32_t *)(uintptr_t)out_ptr;
    w[0] = 68060U; w[1] = 1U; w[2] = 1U; w[3] = 0U; w[4] = 0x80008000U;
    w[5] = 0U; w[6] = 0U; w[7] = 0U; w[8] = 0U;
    return 0;
#endif
}

int32_t bp7_sys_query_mem(uint32_t out_ptr) {
    if (!out_ptr) return -1;
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_mem_query((amiga_mem_info_t *)(uintptr_t)out_ptr);
#else
    uint32_t *w = (uint32_t *)(uintptr_t)out_ptr;
    w[0] = bp7_amiga_avail_mem(0U);
    w[1] = bp7_amiga_avail_mem(4U);
    w[2] = 660U; w[3] = 640U; w[4] = 1U; w[5] = 0U;
    return 0;
#endif
}

void *bp7_mmu_open_lib(void) {
    static const uint8_t nm[] = { 11, 'm','m','u','.','l','i','b','r','a','r','y' };
    return (void *)(uintptr_t)bp7_amiga_open_lib(nm, 46U);
}

void *bp7_dt_open_lib(void) {
    static const uint8_t nm[] = { 17, 'd','a','t','a','t','y','p','e','s','.','l','i','b','r','a','r','y' };
    return (void *)(uintptr_t)bp7_amiga_open_lib(nm, 44U);
}

void *bp7_cx_open_lib(void) {
    static const uint8_t nm[] = { 19, 'c','o','m','m','o','d','i','t','i','e','s','.','l','i','b','r','a','r','y' };
    return (void *)(uintptr_t)bp7_amiga_open_lib(nm, 37U);
}

void *bp7_locale_open_lib(void) {
    static const uint8_t nm[] = { 14, 'l','o','c','a','l','e','.','l','i','b','r','a','r','y' };
    return (void *)(uintptr_t)bp7_amiga_open_lib(nm, 38U);
}

void *bp7_keymap_open_lib(void) {
    static const uint8_t nm[] = { 14, 'k','e','y','m','a','p','.','l','i','b','r','a','r','y' };
    return (void *)(uintptr_t)bp7_amiga_open_lib(nm, 37U);
}

void *bp7_exec_find_task(void) {
    uint32_t sb = bp7_amiga_sysbase();
    if (!sb) return NULL;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    return (void *)(uintptr_t)bp7sdk_call_lvo(sb, -294, r);
}

void *bp7_exec_alloc_vec(uint32_t sz, uint32_t reqs) {
    uint32_t sb = bp7_amiga_sysbase();
    if (!sb) return NULL;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[0] = sz; r[1] = reqs;
    return (void *)(uintptr_t)bp7sdk_call_lvo(sb, -684, r);
}

void bp7_exec_free_vec(uint32_t ptr) {
    uint32_t sb = bp7_amiga_sysbase();
    if (!sb || !ptr) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = ptr;
    (void)bp7sdk_call_lvo(sb, -690, r);
}

int32_t bp7_dt_probe_file(const uint8_t *path_sstr, uint32_t out_group_ptr) {
    char p[256]; bp7_sstr_to_cstr(path_sstr, p, sizeof(p));
#ifdef BP7_TARGET_POSIX
    amiga_dt_info_t info;
    int rc = amiga_dt_probe(p, &info);
    if (rc == 0 && out_group_ptr) *(uint32_t *)(uintptr_t)out_group_ptr = info.group_id;
    return (int32_t)rc;
#else
    (void)p;
    if (out_group_ptr) *(uint32_t *)(uintptr_t)out_group_ptr = 0U;
    return 0;
#endif
}

/* ==================== Printing (SYS_AMIGA_LVO op 34) ==================== */
int32_t bp7_prn_get_status(uint32_t out_ptr) {
    if (!out_ptr) return -1;
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_printer_ctl(0, (void *)(uintptr_t)out_ptr);
#else
    uint8_t *b = (uint8_t *)(uintptr_t)out_ptr;
    for (int i = 0; i < 12; i++) b[i] = 0;
    b[6] = 1; /* copies = 1 */
    b[7] = 1; /* online = 1 */
    return 0;
#endif
}

int32_t bp7_prn_print_test(void) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_printer_ctl(1, NULL);
#else
    return 0;
#endif
}

/* ==================== Scanning (SYS_AMIGA_LVO op 35) ==================== */
int32_t bp7_scan_get_status(uint32_t out_ptr) {
    if (!out_ptr) return -1;
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_scanner_ctl(0, (void *)(uintptr_t)out_ptr);
#else
    uint8_t *b = (uint8_t *)(uintptr_t)out_ptr;
    for (int i = 0; i < 8; i++) b[i] = 0;
    b[4] = 0; b[5] = 150; /* dpi = 150 LE? keep host-safe via uint16_t */
    *(uint16_t *)(uintptr_t)(out_ptr + 4U) = 150U;
    return 0;
#endif
}

int32_t bp7_scan_preview_pixels(void) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_scanner_ctl(1, NULL);
#else
    return 320 * 240;
#endif
}

/* ==================== USB / poseidon.library (SYS_AMIGA_LVO op 36) ==================== */
static uint32_t g_psd_base = 0;

void *bp7_usb_open_poseidon(void) {
    if (!g_psd_base) {
        static const uint8_t nm[] = { 16, 'p','o','s','e','i','d','o','n','.','l','i','b','r','a','r','y' };
        g_psd_base = bp7_amiga_open_lib(nm, 4U);
    }
    return (void *)(uintptr_t)g_psd_base;
}

int32_t bp7_usb_device_count(void) {
    (void)bp7_usb_open_poseidon();
    if (g_psd_base) {
        uint32_t r[14]; bp7sdk_zero_regs(r);
        return (int32_t)bp7sdk_call_lvo(g_psd_base, -30, r);
    }
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_usb_enum(NULL, 0);
#else
    return 5;
#endif
}

uint32_t bp7_usb_device_ids(int32_t idx) {
    (void)bp7_usb_open_poseidon();
    if (g_psd_base) {
        uint32_t r[14]; bp7sdk_zero_regs(r);
        r[0] = (uint32_t)idx;
        return bp7sdk_call_lvo(g_psd_base, -36, r);
    }
    return 0U;
}

void bp7_usb_device_name(int32_t idx, uint8_t *out_sstr) {
    (void)bp7_usb_open_poseidon();
    if (g_psd_base) {
        uint32_t r[14]; bp7sdk_zero_regs(r);
        r[0] = (uint32_t)idx;
        const char *nm = (const char *)(uintptr_t)bp7sdk_call_lvo(g_psd_base, -42, r);
        bp7_sstr_from_cstr(out_sstr, 255, nm ? nm : "");
        return;
    }
    bp7_sstr_from_cstr(out_sstr, 255, "USB Device");
}

int32_t bp7_usb_enum_all(uint32_t out_ptr, int32_t max_devs) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_usb_enum((void *)(uintptr_t)out_ptr, (unsigned long)max_devs);
#else
    (void)out_ptr; (void)max_devs;
    return bp7_usb_device_count();
#endif
}

/* ==================== DriverKit & Shared Library Metadata Helpers ==================== */
void bp7_drv_build_romtag(uint32_t out_ptr, uint32_t pri, uint32_t ver, uint32_t ntype) {
    if (!out_ptr) return;
    uint32_t *w = (uint32_t *)(uintptr_t)out_ptr;
    w[0] = 0x4AFC0000U; /* RTC_MATCHWORD */
    w[1] = out_ptr;     /* rt_MatchTag */
    w[2] = out_ptr + 26U;
    w[3] = ((ver & 0xFFU) << 16) | ((ntype & 0xFFU) << 8) | (pri & 0xFFU);
}

int32_t bp7_drv_io_reply(uint32_t err_code, uint32_t actual) {
    (void)actual;
    return (int32_t)err_code;
}

/* ==================== Toolbar.pas (toolbar.library v47 & POSIX op 37) ==================== */
#define BP7_TB_DOCK_TOP     0U
#define BP7_TB_DOCK_BOTTOM  1U
#define BP7_TB_DOCK_LEFT    2U
#define BP7_TB_DOCK_RIGHT   3U
#define BP7_TB_DOCK_MENUBAR 4U

#define BP7_TBF_SEPARATOR   0x0001U
#define BP7_TBF_DISABLED    0x0002U
#define BP7_TBF_TOGGLE      0x0004U
#define BP7_TBF_CHECKED     0x0008U
#define BP7_TBF_SHOWLABEL   0x0010U

#define BP7_TBG_NONE        0U
#define BP7_TBG_ARGB32      1U
#define BP7_TBG_IMAGE       2U
#define BP7_TBG_BUILTIN     3U

#define BP7_TBA_DockEdge    0x8007B101U
#define BP7_TBA_TileWidth   0x8007B102U
#define BP7_TBA_TileHeight  0x8007B103U
#define BP7_TBA_Padding     0x8007B104U
#define BP7_TBA_Spacing     0x8007B105U

typedef struct bp7_tb_tag {
    uint32_t tag;
    uint32_t data;
} bp7_tb_tag_t;

typedef struct bp7_tb_tile {
    uint16_t tile_id;
    uint16_t menu_code;
    uint16_t flags;
    uint16_t gfx_type;
    uint32_t gfx_data;
    uint16_t gfx_w;
    uint16_t gfx_h;
    uint32_t label_ptr;
    uint32_t tip_ptr;
    uint32_t accent_argb;
} bp7_tb_tile_t;

static uint32_t g_tb_base = 0;

void *bp7_tb_open_lib(void) {
    static const uint8_t nm[] = { 15, 't','o','o','l','b','a','r','.','l','i','b','r','a','r','y' };
    if (!g_tb_base) g_tb_base = bp7_amiga_open_lib(nm, 47U);
    return (void *)(uintptr_t)g_tb_base;
}

void bp7_tb_close_lib(uint32_t base) {
    if (base) {
        bp7_amiga_close_lib(base);
        if (base == g_tb_base) g_tb_base = 0;
    }
}

void *bp7_tb_create(uint32_t dock_edge, uint32_t tile_w, uint32_t tile_h, uint32_t pad, uint32_t gap) {
    if (!g_tb_base) (void)bp7_tb_open_lib();
    if (!g_tb_base) return NULL;
    bp7_tb_tag_t tags[6];
    tags[0].tag = BP7_TBA_DockEdge;   tags[0].data = dock_edge;
    tags[1].tag = BP7_TBA_TileWidth;  tags[1].data = tile_w;
    tags[2].tag = BP7_TBA_TileHeight; tags[2].data = tile_h;
    tags[3].tag = BP7_TBA_Padding;    tags[3].data = pad;
    tags[4].tag = BP7_TBA_Spacing;    tags[4].data = gap;
    tags[5].tag = 0U;                 tags[5].data = 0U;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = (uint32_t)(uintptr_t)tags; /* A0 */
    return (void *)(uintptr_t)bp7sdk_call_lvo(g_tb_base, -30, r);
}

void bp7_tb_dispose(uint32_t strip) {
    if (!g_tb_base || !strip) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = strip;
    (void)bp7sdk_call_lvo(g_tb_base, -36, r);
}

int32_t bp7_tb_add_builtin(uint32_t strip, uint32_t tile_id, uint32_t menu_code,
                           uint32_t flags, uint32_t icon_id, const uint8_t *tip_sstr) {
    if (!g_tb_base || !strip) return 0;
    char tip[64];
    bp7_sstr_to_cstr(tip_sstr, tip, sizeof(tip));
    bp7_tb_tile_t t;
    t.tile_id = (uint16_t)tile_id;
    t.menu_code = (uint16_t)menu_code;
    t.flags = (uint16_t)flags;
    t.gfx_type = (uint16_t)BP7_TBG_BUILTIN;
    t.gfx_data = icon_id;
    t.gfx_w = 0; t.gfx_h = 0;
    t.label_ptr = (uint32_t)(uintptr_t)tip;
    t.tip_ptr = (uint32_t)(uintptr_t)tip;
    t.accent_argb = 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = strip; r[9] = (uint32_t)(uintptr_t)&t;
    return (int32_t)bp7sdk_call_lvo(g_tb_base, -48, r);
}

int32_t bp7_tb_add_argb(uint32_t strip, uint32_t tile_id, uint32_t menu_code, uint32_t flags,
                        uint32_t pix_ptr, uint32_t pw, uint32_t ph, const uint8_t *tip_sstr) {
    if (!g_tb_base || !strip || !pix_ptr) return 0;
    char tip[64];
    bp7_sstr_to_cstr(tip_sstr, tip, sizeof(tip));
    bp7_tb_tile_t t;
    t.tile_id = (uint16_t)tile_id;
    t.menu_code = (uint16_t)menu_code;
    t.flags = (uint16_t)flags;
    t.gfx_type = (uint16_t)BP7_TBG_ARGB32;
    t.gfx_data = pix_ptr;
    t.gfx_w = (uint16_t)pw; t.gfx_h = (uint16_t)ph;
    t.label_ptr = (uint32_t)(uintptr_t)tip;
    t.tip_ptr = (uint32_t)(uintptr_t)tip;
    t.accent_argb = 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = strip; r[9] = (uint32_t)(uintptr_t)&t;
    return (int32_t)bp7sdk_call_lvo(g_tb_base, -48, r);
}

int32_t bp7_tb_add_sep(uint32_t strip) {
    if (!g_tb_base || !strip) return 0;
    bp7_tb_tile_t t;
    t.tile_id = 0; t.menu_code = 0xFFFFU;
    t.flags = BP7_TBF_SEPARATOR;
    t.gfx_type = BP7_TBG_NONE;
    t.gfx_data = 0; t.gfx_w = 0; t.gfx_h = 0;
    t.label_ptr = 0; t.tip_ptr = 0; t.accent_argb = 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = strip; r[9] = (uint32_t)(uintptr_t)&t;
    return (int32_t)bp7sdk_call_lvo(g_tb_base, -48, r);
}

int32_t bp7_tb_attach(uint32_t win, uint32_t strip, uint32_t dock_edge) {
    if (!g_tb_base || !win || !strip) return 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = win; r[9] = strip; r[0] = dock_edge;
    return (int32_t)bp7sdk_call_lvo(g_tb_base, -54, r);
}

int32_t bp7_tb_detach(uint32_t win, uint32_t dock_edge) {
    if (!g_tb_base || !win) return 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = win; r[0] = dock_edge;
    return (int32_t)bp7sdk_call_lvo(g_tb_base, -60, r);
}

int32_t bp7_tb_set_win_menu(uint32_t win, uint32_t menu_strip, int32_t attach) {
    if (!g_tb_base || !win) return 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = win; r[9] = menu_strip; r[0] = attach ? 1U : 0U;
    return (int32_t)bp7sdk_call_lvo(g_tb_base, -78, r);
}

int32_t bp7_tb_get_win_menu(uint32_t win) {
    if (!g_tb_base || !win) return 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = win;
    return (int32_t)bp7sdk_call_lvo(g_tb_base, -84, r);
}

int32_t bp7_tb_trigger(uint32_t win, uint32_t dock_edge, uint32_t tile_id) {
    if (!g_tb_base || !win) return 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = win; r[0] = dock_edge; r[1] = tile_id;
    return (int32_t)bp7sdk_call_lvo(g_tb_base, -90, r);
}

int32_t bp7_tb_set_vis(uint32_t win, uint32_t dock_edge, int32_t visible) {
    if (!g_tb_base || !win) return 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = win; r[0] = dock_edge; r[1] = visible ? 1U : 0U;
    return (int32_t)bp7sdk_call_lvo(g_tb_base, -102, r);
}

int32_t bp7_tb_get_rect(uint32_t win, uint32_t dock_edge, uint32_t out_box) {
    if (!g_tb_base || !win || !out_box) return 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = win; r[0] = dock_edge; r[9] = out_box;
    return (int32_t)bp7sdk_call_lvo(g_tb_base, -96, r);
}

static void bp7_tb_copy_cstr(char *dst, const char *src, uint32_t cap) {
    uint32_t i = 0;
    while (src && src[i] && i + 1U < cap) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

/* POSIX Workbench chrome bridge wrappers (SYS_AMIGA_LVO op 37) */
int32_t bp7_wb_chrome_demo_menu(int32_t handle, int32_t attach_to_win) {
#ifdef BP7_TARGET_POSIX
    amiga_wb_menu_spec_t spec;
    for (uint32_t i = 0; i < sizeof(spec); i++) ((uint8_t *)&spec)[i] = 0;
    spec.attach_to_win = attach_to_win ? 1U : 0U;
    spec.menu_count = 5U;
    bp7_tb_copy_cstr(spec.menu_titles[0], "File", 24);
    bp7_tb_copy_cstr(spec.menu_titles[1], "Edit", 24);
    bp7_tb_copy_cstr(spec.menu_titles[2], "View", 24);
    bp7_tb_copy_cstr(spec.menu_titles[3], "Tools", 24);
    bp7_tb_copy_cstr(spec.menu_titles[4], "Help", 24);
    uint32_t k = 0;
    /* File */
    spec.items[k].menu_idx = 0; spec.items[k].shortcut = 'N'; bp7_tb_copy_cstr(spec.items[k].label, "New Document", 40); k++;
    spec.items[k].menu_idx = 0; spec.items[k].shortcut = 'O'; bp7_tb_copy_cstr(spec.items[k].label, "Open...", 40); k++;
    spec.items[k].menu_idx = 0; spec.items[k].shortcut = 'S'; bp7_tb_copy_cstr(spec.items[k].label, "Save", 40); k++;
    spec.items[k].menu_idx = 0; spec.items[k].flags = 1U; k++;
    spec.items[k].menu_idx = 0; spec.items[k].shortcut = 'P'; bp7_tb_copy_cstr(spec.items[k].label, "Print Preview...", 40); k++;
    spec.items[k].menu_idx = 0; spec.items[k].flags = 1U; k++;
    spec.items[k].menu_idx = 0; spec.items[k].shortcut = 'Q'; bp7_tb_copy_cstr(spec.items[k].label, "Quit", 40); k++;
    /* Edit */
    spec.items[k].menu_idx = 1; spec.items[k].shortcut = 'Z'; bp7_tb_copy_cstr(spec.items[k].label, "Undo", 40); k++;
    spec.items[k].menu_idx = 1; spec.items[k].shortcut = 'X'; bp7_tb_copy_cstr(spec.items[k].label, "Cut", 40); k++;
    spec.items[k].menu_idx = 1; spec.items[k].shortcut = 'C'; bp7_tb_copy_cstr(spec.items[k].label, "Copy", 40); k++;
    spec.items[k].menu_idx = 1; spec.items[k].shortcut = 'V'; bp7_tb_copy_cstr(spec.items[k].label, "Paste", 40); k++;
    /* View */
    spec.items[k].menu_idx = 2; spec.items[k].flags = 4U | 8U | 16U; bp7_tb_copy_cstr(spec.items[k].label, "Top Toolbar", 40); k++;
    spec.items[k].menu_idx = 2; spec.items[k].flags = 4U | 8U | 16U; bp7_tb_copy_cstr(spec.items[k].label, "Side Toolbars", 40); k++;
    spec.items[k].menu_idx = 2; bp7_tb_copy_cstr(spec.items[k].label, "Zoom In", 40); k++;
    /* Tools */
    spec.items[k].menu_idx = 3; bp7_tb_copy_cstr(spec.items[k].label, "Run Script", 40); k++;
    spec.items[k].menu_idx = 3; bp7_tb_copy_cstr(spec.items[k].label, "Preferences...", 40); k++;
    /* Help */
    spec.items[k].menu_idx = 4; bp7_tb_copy_cstr(spec.items[k].label, "About Toolbar...", 40); k++;
    spec.item_count = k;
    return (int32_t)amiga_wb_win_chrome((int)handle, 0, &spec, 0);
#else
    (void)handle; (void)attach_to_win;
    return 0;
#endif
}

int32_t bp7_wb_chrome_demo_strip(int32_t handle, uint32_t dock_edge, uint32_t tile_w, uint32_t tile_h,
                                 uint32_t custom_argb, uint32_t cw, uint32_t ch) {
#ifdef BP7_TARGET_POSIX
    amiga_wb_tb_strip_spec_t ss;
    for (uint32_t i = 0; i < sizeof(ss); i++) ((uint8_t *)&ss)[i] = 0;
    ss.dock_edge = dock_edge;
    ss.tile_w = (uint16_t)tile_w;
    ss.tile_h = (uint16_t)tile_h;
    ss.pad = 3; ss.gap = 2;
    uint32_t k = 0;
    if (dock_edge == 0U) {
        /* TOP (36x32): File/Edit icons + separator + custom ARGB32 icon + toggle */
        ss.tiles[k].tile_id = 101; ss.tiles[k].menu_code = (0U << 5) | 0U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 1; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "New Document (File->New)", 48); k++;
        ss.tiles[k].tile_id = 102; ss.tiles[k].menu_code = (1U << 5) | 0U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 2; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Open (File->Open)", 48); k++;
        ss.tiles[k].tile_id = 103; ss.tiles[k].menu_code = (2U << 5) | 0U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 3; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Save (File->Save)", 48); k++;
        ss.tiles[k].tile_id = 104; ss.tiles[k].menu_code = (4U << 5) | 0U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 4; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Print Preview", 48); k++;
        ss.tiles[k].flags = BP7_TBF_SEPARATOR; ss.tiles[k].menu_code = 0xFFFFU; k++;
        ss.tiles[k].tile_id = 105; ss.tiles[k].menu_code = (1U << 5) | 1U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 5; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Cut (Edit->Cut)", 48); k++;
        ss.tiles[k].tile_id = 106; ss.tiles[k].menu_code = (2U << 5) | 1U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 6; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Copy (Edit->Copy)", 48); k++;
        ss.tiles[k].tile_id = 107; ss.tiles[k].menu_code = (3U << 5) | 1U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 7; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Paste (Edit->Paste)", 48); k++;
        ss.tiles[k].flags = BP7_TBF_SEPARATOR; ss.tiles[k].menu_code = 0xFFFFU; k++;
        if (custom_argb && cw && ch) {
            ss.tiles[k].tile_id = 108; ss.tiles[k].menu_code = (0U << 5) | 3U; ss.tiles[k].gfx_type = BP7_TBG_ARGB32; ss.tiles[k].gfx_ptr = custom_argb; ss.tiles[k].gfx_w = (uint16_t)cw; ss.tiles[k].gfx_h = (uint16_t)ch; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Custom ARGB32 Emblem", 48); k++;
        }
        ss.tiles[k].tile_id = 109; ss.tiles[k].menu_code = (0U << 5) | 2U; ss.tiles[k].flags = BP7_TBF_TOGGLE | BP7_TBF_CHECKED; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 10; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Search (Toggle)", 48); k++;
        ss.tiles[k].tile_id = 110; ss.tiles[k].menu_code = (1U << 5) | 3U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 14; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Preferences", 48); k++;
    } else if (dock_edge == 2U) {
        /* LEFT (32x32): Tools vertical palette */
        ss.tiles[k].tile_id = 201; ss.tiles[k].menu_code = (0U << 5) | 3U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 15; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Run (Tools->Run)", 48); k++;
        ss.tiles[k].tile_id = 202; ss.tiles[k].menu_code = (0U << 5) | 1U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 8; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Undo", 48); k++;
        ss.tiles[k].tile_id = 203; ss.tiles[k].menu_code = (0U << 5) | 1U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 9; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Redo", 48); k++;
        ss.tiles[k].flags = BP7_TBF_SEPARATOR; ss.tiles[k].menu_code = 0xFFFFU; k++;
        ss.tiles[k].tile_id = 204; ss.tiles[k].menu_code = (2U << 5) | 2U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 11; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Zoom In", 48); k++;
        ss.tiles[k].tile_id = 205; ss.tiles[k].menu_code = (2U << 5) | 2U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 12; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Zoom Out", 48); k++;
        ss.tiles[k].tile_id = 206; ss.tiles[k].menu_code = (0U << 5) | 4U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 13; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Info", 48); k++;
    } else if (dock_edge == 3U) {
        /* RIGHT (28x28): Navigation compact strip */
        ss.tiles[k].tile_id = 301; ss.tiles[k].menu_code = (0U << 5) | 2U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 19; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Up", 48); k++;
        ss.tiles[k].tile_id = 302; ss.tiles[k].menu_code = (1U << 5) | 2U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 20; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Down", 48); k++;
        ss.tiles[k].tile_id = 303; ss.tiles[k].menu_code = (0U << 5) | 2U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 17; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Back", 48); k++;
        ss.tiles[k].tile_id = 304; ss.tiles[k].menu_code = (0U << 5) | 2U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 18; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Forward", 48); k++;
        ss.tiles[k].tile_id = 305; ss.tiles[k].menu_code = (0U << 5) | 4U; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 22; bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Help", 48); k++;
    } else {
        /* BOTTOM (48x24): Wide action tiles with labels */
        ss.tiles[k].tile_id = 401; ss.tiles[k].menu_code = (0U << 5) | 0U; ss.tiles[k].flags = BP7_TBF_SHOWLABEL; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 21; bp7_tb_copy_cstr(ss.tiles[k].label, "Home", 24); bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Home", 48); k++;
        ss.tiles[k].tile_id = 402; ss.tiles[k].menu_code = (0U << 5) | 3U; ss.tiles[k].flags = BP7_TBF_SHOWLABEL; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 15; bp7_tb_copy_cstr(ss.tiles[k].label, "Run", 24); bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Run Script", 48); k++;
        ss.tiles[k].tile_id = 403; ss.tiles[k].menu_code = (0U << 5) | 3U; ss.tiles[k].flags = BP7_TBF_SHOWLABEL; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 16; bp7_tb_copy_cstr(ss.tiles[k].label, "Stop", 24); bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Stop", 48); k++;
        ss.tiles[k].tile_id = 404; ss.tiles[k].menu_code = (2U << 5) | 0U; ss.tiles[k].flags = BP7_TBF_SHOWLABEL; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 24; bp7_tb_copy_cstr(ss.tiles[k].label, "Dir", 24); bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Folder", 48); k++;
        ss.tiles[k].tile_id = 405; ss.tiles[k].menu_code = (0U << 5) | 4U; ss.tiles[k].flags = BP7_TBF_SHOWLABEL; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 22; bp7_tb_copy_cstr(ss.tiles[k].label, "Help", 24); bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Help", 48); k++;
        ss.tiles[k].tile_id = 406; ss.tiles[k].menu_code = (6U << 5) | 0U; ss.tiles[k].flags = BP7_TBF_SHOWLABEL; ss.tiles[k].gfx_type = BP7_TBG_BUILTIN; ss.tiles[k].gfx_ptr = 23; bp7_tb_copy_cstr(ss.tiles[k].label, "Quit", 24); bp7_tb_copy_cstr(ss.tiles[k].tooltip, "Quit", 48); k++;
    }
    ss.count = k;
    return (int32_t)amiga_wb_win_chrome((int)handle, 1, &ss, 0);
#else
    (void)handle; (void)dock_edge; (void)tile_w; (void)tile_h; (void)custom_argb; (void)cw; (void)ch;
    return 0;
#endif
}

int32_t bp7_wb_chrome_trigger(int32_t handle, uint32_t dock_edge, uint32_t tile_id) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_wb_win_chrome((int)handle, 5, (void *)(uintptr_t)dock_edge, tile_id);
#else
    (void)handle; (void)dock_edge; (void)tile_id; return 0;
#endif
}

int32_t bp7_wb_chrome_open_menu(int32_t handle, int32_t menu_idx) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_wb_win_chrome((int)handle, 6, NULL, (unsigned long)(int32_t)menu_idx);
#else
    (void)handle; (void)menu_idx; return 0;
#endif
}

int32_t bp7_wb_chrome_set_vis(int32_t handle, uint32_t dock_edge, int32_t visible) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_wb_win_chrome((int)handle, 3, (void *)(uintptr_t)dock_edge, visible ? 1UL : 0UL);
#else
    (void)handle; (void)dock_edge; (void)visible; return 0;
#endif
}

int32_t bp7_wb_chrome_get_rect(int32_t handle, uint32_t dock_edge, uint32_t out_rect4) {
#ifdef BP7_TARGET_POSIX
    return (int32_t)amiga_wb_win_chrome((int)handle, 7, (void *)(uintptr_t)out_rect4, dock_edge);
#else
    (void)handle; (void)dock_edge; (void)out_rect4; return 0;
#endif
}

/* Native AmigaDOS Hunk smoke test against on-disk toolbar.library v47 & intuition.library v39 */
int32_t bp7_tb_native_smoke(void) {
#ifdef BP7_TARGET_AMIGA
    static const uint8_t int_nm[] = { 17, 'i','n','t','u','i','t','i','o','n','.','l','i','b','r','a','r','y' };
    uint32_t ib = bp7_amiga_open_lib(int_nm, 39U);
    uint32_t tb = (uint32_t)(uintptr_t)bp7_tb_open_lib();
    uint32_t sb = bp7_amiga_sysbase();
    if (!ib || !tb || !sb) return -1;

    static const char ttl[] = "Toolbar Smoke";
    static const char m0n[] = "File";
    static const char m1n[] = "Edit";
    static const char i0n[] = "New";
    static const char i1n[] = "Copy";

    uint8_t m0[30], m1[30], it0[38], it1[38];
    for (int i = 0; i < 30; i++) { m0[i] = 0; m1[i] = 0; }
    for (int i = 0; i < 38; i++) { it0[i] = 0; it1[i] = 0; }
    /* Menu offsets: NextMenu=0, Flags=12 (UWORD), MenuName=14, FirstItem=18 */
    *(uint32_t *)(m0 + 0)  = (uint32_t)(uintptr_t)m1;
    *(uint16_t *)(m0 + 12) = 0x0001U; /* MENUENABLED */
    *(uint32_t *)(m0 + 14) = (uint32_t)(uintptr_t)m0n;
    *(uint32_t *)(m0 + 18) = (uint32_t)(uintptr_t)it0;
    *(uint16_t *)(m1 + 12) = 0x0001U;
    *(uint32_t *)(m1 + 14) = (uint32_t)(uintptr_t)m1n;
    *(uint32_t *)(m1 + 18) = (uint32_t)(uintptr_t)it1;
    /* MenuItem offsets: Flags=12 (UWORD), mi_Label=34 */
    *(uint16_t *)(it0 + 12) = 0x0052U; /* ITEMTEXT|ITEMENABLED|HIGHCOMP */
    *(uint32_t *)(it0 + 34) = (uint32_t)(uintptr_t)i0n;
    *(uint16_t *)(it1 + 12) = 0x0052U;
    *(uint32_t *)(it1 + 34) = (uint32_t)(uintptr_t)i1n;

    /* WA_Dummy = TAG_USER + 0x63000 = 0x80063000 */
    bp7_tb_tag_t wt[8];
    wt[0].tag = 0x80063001U; wt[0].data = 80U;  /* WA_Left */
    wt[1].tag = 0x80063002U; wt[1].data = 60U;  /* WA_Top */
    wt[2].tag = 0x80063003U; wt[2].data = 460U; /* WA_Width */
    wt[3].tag = 0x80063004U; wt[3].data = 280U; /* WA_Height */
    wt[4].tag = 0x80063007U; wt[4].data = 0x00000340U; /* IDCMP_MENUPICK|IDCMP_GADGETUP|IDCMP_CLOSEWINDOW */
    wt[5].tag = 0x8006300BU; wt[5].data = (uint32_t)(uintptr_t)ttl; /* WA_Title */
    wt[6].tag = 0x80063049U; wt[6].data = 1U;   /* WA_WindowMenu */
    wt[7].tag = 0U;          wt[7].data = 0U;

    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = 0U;
    r[9] = (uint32_t)(uintptr_t)wt;
    uint32_t win = bp7sdk_call_lvo(ib, -606, r); /* OpenWindowTagList */
    if (!win) { bp7_tb_close_lib(tb); bp7_amiga_close_lib(ib); return -2; }

    (void)bp7_tb_set_win_menu(win, (uint32_t)(uintptr_t)m0, 1);
    int32_t wmm = bp7_tb_get_win_menu(win);

    uint32_t argb[16 * 16];
    for (int i = 0; i < 256; i++) argb[i] = 0xFF2088EEU;

    uint32_t s_top = (uint32_t)(uintptr_t)bp7_tb_create(0, 36, 32, 3, 2);
    uint32_t s_bot = (uint32_t)(uintptr_t)bp7_tb_create(1, 48, 24, 3, 2);
    uint32_t s_lft = (uint32_t)(uintptr_t)bp7_tb_create(2, 32, 32, 3, 2);
    uint32_t s_rgt = (uint32_t)(uintptr_t)bp7_tb_create(3, 28, 28, 3, 2);

    static const uint8_t t_tip[] = { 3, 'N','e','w' };
    uint32_t mc_f0 = (0x1FU << 11) | (0U << 5) | 0U;
    uint32_t mc_e0 = (0x1FU << 11) | (0U << 5) | 1U;
    (void)bp7_tb_add_argb(s_top, 1, mc_f0, 0, (uint32_t)(uintptr_t)argb, 16, 16, t_tip);
    (void)bp7_tb_add_builtin(s_bot, 2, mc_e0, BP7_TBF_SHOWLABEL, 15, t_tip);
    (void)bp7_tb_add_builtin(s_lft, 3, mc_f0, 0, 2, t_tip);
    (void)bp7_tb_add_builtin(s_rgt, 4, mc_e0, 0, 3, t_tip);

    (void)bp7_tb_attach(win, s_top, 0);
    (void)bp7_tb_attach(win, s_bot, 1);
    (void)bp7_tb_attach(win, s_lft, 2);
    (void)bp7_tb_attach(win, s_rgt, 3);

    int32_t rects_ok = 0;
    for (uint32_t e = 0; e < 5U; e++) {
        int16_t bx[4] = { 0, 0, 0, 0 };
        if (bp7_tb_get_rect(win, e, (uint32_t)(uintptr_t)bx) && bx[2] > 0 && bx[3] > 0) rects_ok++;
    }

    (void)bp7_tb_trigger(win, 0, 1);
    (void)bp7_tb_trigger(win, 1, 2);
    (void)bp7_tb_trigger(win, 2, 3);
    (void)bp7_tb_trigger(win, 3, 4);

    int32_t picks = 0;
    uint32_t up = *(uint32_t *)(uintptr_t)(win + 86U); /* Window->UserPort */
    if (up) {
        for (int g = 0; g < 16; g++) {
            bp7sdk_zero_regs(r); r[8] = up;
            uint32_t msg = bp7sdk_call_lvo(sb, -372, r); /* GetMsg */
            if (!msg) break;
            uint32_t cls = *(uint32_t *)(uintptr_t)(msg + 20U);
            uint16_t code = *(uint16_t *)(uintptr_t)(msg + 24U);
            if (cls == 0x00000100U && (code == mc_f0 || code == mc_e0)) picks++;
            bp7sdk_zero_regs(r); r[9] = msg;
            (void)bp7sdk_call_lvo(sb, -378, r); /* ReplyMsg */
        }
    }

    bp7_tb_dispose(s_top);
    bp7_tb_dispose(s_bot);
    bp7_tb_dispose(s_lft);
    bp7_tb_dispose(s_rgt);
    bp7sdk_zero_regs(r); r[8] = win;
    (void)bp7sdk_call_lvo(ib, -72, r); /* CloseWindow */
    bp7_tb_close_lib(tb);
    bp7_amiga_close_lib(ib);
    return (wmm ? 100 : 0) + rects_ok * 10 + picks; /* expect 154 */
#else
    return 0;
#endif
}
