#include "wb_port.h"
#include "k68_kernel.h"
#include "workbench_apps.h"
#include "libraries/gadtools.h"
#include "intuition/intuition.h"

/* Unified AmI x64 Display & Graphics Preferences:
 *   - Mesa 3D / OpenGL 3.3 / GLES 3.0 / EGL 1.5 / Vulkan 1.3 / WebGL / Warp3D v4.3
 *   - All Mesa backends: Auto / Intel (Iris/ANV) / AMD (RadeonSI/RADV) /
 *     NVIDIA (Nouveau/NVK) / Software (llvmpipe/lavapipe)
 *   - X11 (XaiX) & Wayland (aixwayland) output modes:
 *     Scaled WB Window / Fixed WB Window / Fullscreen Z-Order Screen
 *   - Optional x86_64 host-bridge offload toggles & authorization for BOTH
 *     mesa3d.x64 (idx=4) and x11wayland.x64 (idx=5)
 *   - Persists ENVARC:Sys/mesa3d.ini AND ENVARC:Sys/x11wayland.ini
 *   - Pushes live config to PV_MESA_BASE (0xFF011000)
 */

#define MESA_PREFS_INI      "ENVARC:Sys/mesa3d.ini"
#define X11WL_PREFS_INI     "ENVARC:Sys/x11wayland.ini"
#define MP_PV_MESA_BASE     0xFF011000U
#define MP_PV_X64_BASE      0xFF00E000U
#define MP_MAGIC_VAL        0x4D455341U

#define MP_OFF_MAGIC        0x00U
#define MP_OFF_VID_PID      0x0CU
#define MP_OFF_ACT_DRV      0x10U
#define MP_OFF_MODE         0x14U
#define MP_OFF_PREF_DRV     0x18U
#define MP_OFF_FLAGS        0x1CU
#define MP_OFF_CMD          0x20U
#define MP_OFF_RES          0x24U
#define MP_OFF_AUTH         0x50U
#define MP_OFF_WB_OPS       0x64U
#define MP_OFF_W3D_OPS      0x68U
#define MP_OFF_VK_OPS       0x6CU
#define MP_OFF_BENCH_US     0x70U
#define MP_OFF_TRIS_S       0x74U
#define MP_OFF_X11WL_CFG    0x78U
#define MP_OFF_X11WL_AUTH   0x7CU
#define MP_OFF_X11_OPS      0x80U
#define MP_OFF_WL_OPS       0x84U

#define MP_FLAG_W3D         (1U << 0)
#define MP_FLAG_SW_FB       (1U << 1)
#define MP_FLAG_WEBGL       (1U << 2)
#define MP_FLAG_FORCE_SW    (1U << 4)

#define MP_XW_X11_X64       (1U << 0)
#define MP_XW_WL_X64        (1U << 1)
#define MP_XW_X11_MODE_SH   2U
#define MP_XW_WL_MODE_SH    4U
#define MP_XW_GLX_X64       (1U << 6)

static inline uint32_t mp_r32(uint32_t base, uint32_t off) {
    return *(volatile uint32_t *)(base + off);
}
static inline void mp_w32(uint32_t base, uint32_t off, uint32_t val) {
    *(volatile uint32_t *)(base + off) = val;
}

static const char *g_mp_modes[3] = {
    "Normal RTG Display",
    "Mesa3D Workbench & Screens",
    "Mesa3D Selected Apps Only"
};
static const char *g_mp_drvs[5] = {
    "Auto (Detect GPU)",
    "Intel (Iris / ANV)",
    "AMD (RadeonSI / RADV)",
    "NVIDIA (Nouveau / NVK)",
    "Software (llvmpipe / lavapipe)"
};
static const char *g_mp_disp_modes[3] = {
    "Scaled WB Window",
    "Fixed WB Window",
    "Fullscreen Z-Order"
};
static const char *g_mp_app_names[6] = {
    "AmigaWeb", "Mesa3DDemo", "XaiX", "aixwayland", "BoingBall", "ADoom"
};

typedef struct {
    struct Gadget *glist;
    struct Gadget *g_mode, *g_drv;
    struct Gadget *g_x11_mode, *g_wl_mode;
    uint32_t mode;
    uint32_t pref_drv;
    uint32_t flags;
    uint32_t app_mask;
    uint32_t x11_mode;
    uint32_t wl_mode;
    uint32_t xw_flags; /* MP_XW_X11_X64 | MP_XW_WL_X64 | MP_XW_GLX_X64 */
    uint32_t vid_pid;
    uint32_t act_drv;
    uint32_t auth;
    uint32_t xw_auth;
    uint32_t bench_us;
    uint32_t bench_tps;
    char status[112];
} mp_st_t;

static uint32_t mp_pack_xw_cfg(const mp_st_t *st) {
    return (st->xw_flags & (MP_XW_X11_X64 | MP_XW_WL_X64 | MP_XW_GLX_X64)) |
           ((st->x11_mode & 3U) << MP_XW_X11_MODE_SH) |
           ((st->wl_mode & 3U) << MP_XW_WL_MODE_SH);
}

static void mp_push_live(const mp_st_t *st) {
    if (mp_r32(MP_PV_MESA_BASE, MP_OFF_MAGIC) != MP_MAGIC_VAL) return;
    mp_w32(MP_PV_MESA_BASE, MP_OFF_MODE, st->mode);
    mp_w32(MP_PV_MESA_BASE, MP_OFF_PREF_DRV, st->pref_drv);
    mp_w32(MP_PV_MESA_BASE, MP_OFF_FLAGS, st->flags);
    mp_w32(MP_PV_MESA_BASE, MP_OFF_X11WL_CFG, mp_pack_xw_cfg(st));
}

static void mp_refresh(mp_st_t *st) {
    if (mp_r32(MP_PV_MESA_BASE, MP_OFF_MAGIC) != MP_MAGIC_VAL) {
        st->auth = 0; st->xw_auth = 0; st->vid_pid = 0; st->act_drv = 4;
        return;
    }
    st->vid_pid  = mp_r32(MP_PV_MESA_BASE, MP_OFF_VID_PID);
    st->act_drv  = mp_r32(MP_PV_MESA_BASE, MP_OFF_ACT_DRV);
    st->auth     = mp_r32(MP_PV_MESA_BASE, MP_OFF_AUTH);
    st->xw_auth  = mp_r32(MP_PV_MESA_BASE, MP_OFF_X11WL_AUTH);
    st->mode     = mp_r32(MP_PV_MESA_BASE, MP_OFF_MODE);
    st->pref_drv = mp_r32(MP_PV_MESA_BASE, MP_OFF_PREF_DRV);
    st->flags    = mp_r32(MP_PV_MESA_BASE, MP_OFF_FLAGS);
    uint32_t cfg = mp_r32(MP_PV_MESA_BASE, MP_OFF_X11WL_CFG);
    st->xw_flags = cfg & (MP_XW_X11_X64 | MP_XW_WL_X64 | MP_XW_GLX_X64);
    st->x11_mode = (cfg >> MP_XW_X11_MODE_SH) & 3U;
    st->wl_mode  = (cfg >> MP_XW_WL_MODE_SH) & 3U;
    if (st->x11_mode > 2U) st->x11_mode = 0U;
    if (st->wl_mode > 2U)  st->wl_mode  = 0U;
    st->bench_us  = mp_r32(MP_PV_MESA_BASE, MP_OFF_BENCH_US);
    st->bench_tps = mp_r32(MP_PV_MESA_BASE, MP_OFF_TRIS_S);
}

static void mp_ini_load(mp_st_t *st) {
    st->app_mask = 0x3FU;
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(MESA_PREFS_INI, &buf, &len) == 0 && buf) {
        char *p = (char *)buf;
        while (*p) {
            if (wb_strncmp(p, "mode=", 5) == 0) st->mode = (uint32_t)wb_atoi(p + 5) % 3U;
            else if (wb_strncmp(p, "driver=", 7) == 0) st->pref_drv = (uint32_t)wb_atoi(p + 7) % 5U;
            else if (wb_strncmp(p, "flags=", 6) == 0) st->flags = (uint32_t)wb_atoi(p + 6);
            else if (wb_strncmp(p, "app_mask=", 9) == 0) st->app_mask = (uint32_t)wb_atoi(p + 9);
            while (*p && *p != '\n') p++;
            if (*p == '\n') p++;
        }
        wb_free(buf);
    }
    buf = NULL; len = 0;
    if (wb_file_read_all(X11WL_PREFS_INI, &buf, &len) == 0 && buf) {
        char *p = (char *)buf;
        while (*p) {
            if (wb_strncmp(p, "x11_mode=", 9) == 0) st->x11_mode = (uint32_t)wb_atoi(p + 9) % 3U;
            else if (wb_strncmp(p, "wl_mode=", 8) == 0) st->wl_mode = (uint32_t)wb_atoi(p + 8) % 3U;
            else if (wb_strncmp(p, "x11_x64=", 8) == 0) { if (wb_atoi(p + 8)) st->xw_flags |= MP_XW_X11_X64; else st->xw_flags &= ~MP_XW_X11_X64; }
            else if (wb_strncmp(p, "wl_x64=", 7) == 0)  { if (wb_atoi(p + 7)) st->xw_flags |= MP_XW_WL_X64;  else st->xw_flags &= ~MP_XW_WL_X64; }
            else if (wb_strncmp(p, "glx_x64=", 8) == 0) { if (wb_atoi(p + 8)) st->xw_flags |= MP_XW_GLX_X64; else st->xw_flags &= ~MP_XW_GLX_X64; }
            while (*p && *p != '\n') p++;
            if (*p == '\n') p++;
        }
        wb_free(buf);
    }
    mp_push_live(st);
}

static void mp_ini_save(const mp_st_t *st) {
    char out[384], apps[128]; apps[0] = '\0'; int pos = 0;
    for (int i = 0; i < 6; i++) {
        if (st->app_mask & (1U << i)) {
            if (pos > 0 && pos < 120) apps[pos++] = ',';
            const char *nm = g_mp_app_names[i];
            while (*nm && pos < 126) apps[pos++] = *nm++;
        }
    }
    apps[pos] = '\0';
    int n = wb_snprintf(out, sizeof(out),
                        "[mesa3d]\nmode=%u\ndriver=%u\nflags=%u\napp_mask=%u\nselected_apps=%s\n",
                        st->mode, st->pref_drv, st->flags, st->app_mask, apps);
    if (n > 0) (void)wb_file_write_all(MESA_PREFS_INI, out, (ULONG)n);

    char xout[256];
    int xn = wb_snprintf(xout, sizeof(xout),
                         "[x11wayland]\nx11_mode=%u\nwl_mode=%u\nx11_x64=%u\nwl_x64=%u\nglx_x64=%u\n",
                         st->x11_mode, st->wl_mode,
                         (st->xw_flags & MP_XW_X11_X64) ? 1U : 0U,
                         (st->xw_flags & MP_XW_WL_X64) ? 1U : 0U,
                         (st->xw_flags & MP_XW_GLX_X64) ? 1U : 0U);
    if (xn > 0) (void)wb_file_write_all(X11WL_PREFS_INI, xout, (ULONG)xn);
    mp_push_live(st);
}

static void mp_toggle_x64(uint32_t app_idx, uint32_t cur_auth) {
    uint32_t next_auth = cur_auth ? 0U : 1U;
    mp_w32(MP_PV_X64_BASE, 0x0CU, app_idx);
    mp_w32(MP_PV_X64_BASE, 0x10U, next_auth);
    mp_w32(MP_PV_X64_BASE, 0x08U, 2U); /* AUTH */
    if (next_auth) {
        mp_w32(MP_PV_X64_BASE, 0x0CU, app_idx);
        mp_w32(MP_PV_X64_BASE, 0x10U, 0x35U); /* SYS|SCR|IPC|ARX */
        mp_w32(MP_PV_X64_BASE, 0x08U, 3U);
    }
}

/* Note: rp y=0 is below the 20px Intuition titlebar; NewGadget ng_TopEdge is window-relative */
static void mp_draw(struct Window *w, struct RastPort *rp) {
    mp_st_t *st = (mp_st_t *)w->UserData;
    if (!st) return;
    gfx_fill_rect_argb(rp, 0, 0, w->Width, w->Height, 0xFFBBBBBB);

    /* Live telemetry banner (rp y=6..66) */
    gfx_fill_rect_argb(rp, 12, 6, w->Width - 24, 62, 0xFF141B24);
    gfx_draw_bevel(rp, 12, 6, w->Width - 24, 62, TRUE, 0xFF555555, 0xFF111111);
    char l1[112], l2[112], l3[112];
    const char *dnm = (st->act_drv <= 4U) ? g_mp_drvs[st->act_drv] : "Software";
    wb_snprintf(l1, sizeof(l1), "Mesa 24.3 | GL 3.3 / GLES 3.0 / EGL 1.5 / VK 1.3 | GPU %04X:%04X",
                (unsigned)((st->vid_pid >> 16) & 0xFFFFU), (unsigned)(st->vid_pid & 0xFFFFU));
    wb_snprintf(l2, sizeof(l2), "Backend: %s | mesa3d.x64:%s  x11wl.x64:%s",
                dnm, st->auth ? "ON" : "SW", st->xw_auth ? "ON" : "SW");
    wb_snprintf(l3, sizeof(l3), "Ops: WB=%u W3D=%u VK=%u X11=%u WL=%u  | Bench: %u tris/s",
                mp_r32(MP_PV_MESA_BASE, MP_OFF_WB_OPS),
                mp_r32(MP_PV_MESA_BASE, MP_OFF_W3D_OPS),
                mp_r32(MP_PV_MESA_BASE, MP_OFF_VK_OPS),
                mp_r32(MP_PV_MESA_BASE, MP_OFF_X11_OPS),
                mp_r32(MP_PV_MESA_BASE, MP_OFF_WL_OPS),
                st->bench_tps);
    gfx_draw_text_argb(rp, 20, 22, l1, -1, 0xFF58A6FF, 0, FALSE);
    gfx_draw_text_argb(rp, 20, 40, l2, -1, (st->auth || st->xw_auth) ? 0xFF3FB950 : 0xFFD29922, 0, FALSE);
    gfx_draw_text_argb(rp, 20, 58, l3, -1, 0xFFC9D1D9, 0, FALSE);

    /* Section 1: Mesa 3D & Graphics Backends */
    gfx_draw_text_argb(rp, 16, 86,  "Mesa 3D Display:", -1, 0xFF111111, 0, FALSE);
    gfx_draw_text_argb(rp, 16, 114, "Mesa Backend:",    -1, 0xFF111111, 0, FALSE);
    gfx_draw_text_argb(rp, 16, 188, "Selected Apps (Mode = Selected Apps Only):", -1, 0xFF111111, 0, FALSE);

    /* Divider */
    gfx_fill_rect_argb(rp, 14, 246, w->Width - 28, 2, 0xFF777777);
    gfx_draw_text_argb(rp, 16, 262, "X11 (XaiX) & Wayland (aixwayland) Display Servers", -1, 0xFF0A3069, 0, FALSE);
    gfx_draw_text_argb(rp, 16, 287, "X11 Default Mode:", -1, 0xFF111111, 0, FALSE);
    gfx_draw_text_argb(rp, 16, 315, "Wayland Mode:",     -1, 0xFF111111, 0, FALSE);

    /* Status bar */
    gfx_fill_rect_argb(rp, 12, 392, w->Width - 24, 22, 0xFF20242A);
    gfx_draw_text_argb(rp, 18, 407, st->status, -1, 0xFFE6EDF3, 0, FALSE);
}

static void mp_close(struct Window *w) {
    mp_st_t *st = (mp_st_t *)w->UserData;
    if (st) { FreeGadgets(st->glist); wb_free(st); w->UserData = NULL; }
    CloseWindow(w);
}

static void mp_ev(struct Window *w, struct IntuiMessage *im) {
    mp_st_t *st = (mp_st_t *)w->UserData;
    if (!st || !im) return;
    if (im->Class == IDCMP_CLOSEWINDOW) { mp_close(w); return; }
    if (im->Class == IDCMP_GADGETUP && im->IAddress) {
        UWORD gid = ((struct Gadget *)im->IAddress)->GadgetID;
        if (gid == 1) {
            st->mode = (st->mode + 1U) % 3U;
            struct TagItem t[] = { { GTCY_Active, st->mode }, { TAG_DONE, 0 } };
            GT_SetGadgetAttrsA(st->g_mode, w, NULL, t);
            wb_snprintf(st->status, sizeof(st->status), "Mesa mode -> %s", g_mp_modes[st->mode]);
        } else if (gid == 2) {
            st->pref_drv = (st->pref_drv + 1U) % 5U;
            struct TagItem t[] = { { GTCY_Active, st->pref_drv }, { TAG_DONE, 0 } };
            GT_SetGadgetAttrsA(st->g_drv, w, NULL, t);
            mp_push_live(st); mp_refresh(st);
            wb_snprintf(st->status, sizeof(st->status), "Mesa backend -> %s", g_mp_drvs[st->pref_drv]);
        } else if (gid >= 3 && gid <= 6) {
            uint32_t bit = (gid == 3) ? MP_FLAG_W3D : (gid == 4) ? MP_FLAG_SW_FB :
                           (gid == 5) ? MP_FLAG_WEBGL : MP_FLAG_FORCE_SW;
            st->flags ^= bit;
            mp_push_live(st); mp_refresh(st);
            wb_snprintf(st->status, sizeof(st->status), "Mesa flags updated (0x%x).", st->flags);
        } else if (gid >= 10 && gid <= 15) {
            st->app_mask ^= (1U << (gid - 10));
            wb_snprintf(st->status, sizeof(st->status), "Selected apps mask = 0x%x", st->app_mask);
        } else if (gid == 40) {
            st->x11_mode = (st->x11_mode + 1U) % 3U;
            struct TagItem t[] = { { GTCY_Active, st->x11_mode }, { TAG_DONE, 0 } };
            GT_SetGadgetAttrsA(st->g_x11_mode, w, NULL, t);
            mp_push_live(st);
            wb_snprintf(st->status, sizeof(st->status), "X11 mode -> %s", g_mp_disp_modes[st->x11_mode]);
        } else if (gid == 41) {
            st->wl_mode = (st->wl_mode + 1U) % 3U;
            struct TagItem t[] = { { GTCY_Active, st->wl_mode }, { TAG_DONE, 0 } };
            GT_SetGadgetAttrsA(st->g_wl_mode, w, NULL, t);
            mp_push_live(st);
            wb_snprintf(st->status, sizeof(st->status), "Wayland mode -> %s", g_mp_disp_modes[st->wl_mode]);
        } else if (gid == 42 || gid == 43 || gid == 44) {
            uint32_t bit = (gid == 42) ? MP_XW_X11_X64 : (gid == 43) ? MP_XW_WL_X64 : MP_XW_GLX_X64;
            st->xw_flags ^= bit;
            mp_push_live(st);
            wb_snprintf(st->status, sizeof(st->status), "X11/Wayland x64 flags = 0x%x.", st->xw_flags);
        } else if (gid == 20) {
            mp_toggle_x64(4U, st->auth);
            mp_refresh(st);
            wb_snprintf(st->status, sizeof(st->status), "mesa3d.x64 %s.", st->auth ? "AUTHORIZED" : "REVOKED");
        } else if (gid == 22) {
            mp_toggle_x64(5U, st->xw_auth);
            mp_refresh(st);
            wb_snprintf(st->status, sizeof(st->status), "x11wayland.x64 %s.", st->xw_auth ? "AUTHORIZED" : "REVOKED");
        } else if (gid == 21) {
            mp_push_live(st);
            mp_w32(MP_PV_MESA_BASE, MP_OFF_CMD, 8U);
            int32_t rc = (int32_t)mp_r32(MP_PV_MESA_BASE, MP_OFF_RES);
            mp_refresh(st);
            if (rc == 0) wb_snprintf(st->status, sizeof(st->status), "Bench OK: 256 tris in %u us (%u tris/s).", st->bench_us, st->bench_tps);
            else wb_snprintf(st->status, sizeof(st->status), "Bench failed (rc=%d).", (int)rc);
        } else if (gid == 30) { mp_ini_save(st); mp_close(w); return; }
        else if (gid == 31)   { mp_push_live(st); mp_close(w); return; }
        else if (gid == 32)   { mp_close(w); return; }
        intuition_redraw_window(w);
    }
}

void wb_app_prefs_mesa3d(void) {
    mp_st_t *st = (mp_st_t *)wb_zalloc(sizeof(mp_st_t));
    if (!st) return;
    mp_refresh(st);
    mp_ini_load(st);
    mp_refresh(st);
    wb_strcpy(st->status, "Configure X11, Wayland, Mesa backends, Warp3D & x64 bridges.");

    struct Gadget *glist = NULL, *g = CreateContext(&glist);

    /* Mesa section */
    struct NewGadget nmd = { 160, 91, 360, 22, NULL, NULL, 1, 0, NULL, NULL };
    struct TagItem tmd[] = { { GTCY_Labels, (IPTR)g_mp_modes }, { GTCY_Active, st->mode }, { TAG_DONE, 0 } };
    st->g_mode = g = CreateGadgetA(CYCLE_KIND, g, &nmd, tmd);

    struct NewGadget ndr = { 160, 119, 360, 22, NULL, NULL, 2, 0, NULL, NULL };
    struct TagItem tdr[] = { { GTCY_Labels, (IPTR)g_mp_drvs }, { GTCY_Active, st->pref_drv }, { TAG_DONE, 0 } };
    st->g_drv = g = CreateGadgetA(CYCLE_KIND, g, &ndr, tdr);

    struct NewGadget nw = { 16, 150, 18, 16, (STRPTR)"Warp3D Acceleration", NULL, 3, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tw[] = { { GTCB_Checked, (st->flags & MP_FLAG_W3D) ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &nw, tw);

    struct NewGadget nsfb = { 300, 150, 18, 16, (STRPTR)"Auto Software Fallback", NULL, 4, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tsfb[] = { { GTCB_Checked, (st->flags & MP_FLAG_SW_FB) ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &nsfb, tsfb);

    struct NewGadget nwg = { 16, 172, 18, 16, (STRPTR)"WebGL 1.0/2.0 (AmigaWeb)", NULL, 5, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem twg[] = { { GTCB_Checked, (st->flags & MP_FLAG_WEBGL) ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &nwg, twg);

    struct NewGadget nfsw = { 300, 172, 18, 16, (STRPTR)"Force Software Raster", NULL, 6, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tfsw[] = { { GTCB_Checked, (st->flags & MP_FLAG_FORCE_SW) ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &nfsw, tfsw);

    for (int i = 0; i < 6; i++) {
        WORD gx = (WORD)(16 + (i % 3) * 188);
        WORD gy = (WORD)(216 + (i / 3) * 20);
        struct NewGadget na = { gx, gy, 18, 16, (STRPTR)g_mp_app_names[i], NULL, (UWORD)(10 + i), PLACETEXT_RIGHT, NULL, NULL };
        struct TagItem ta[] = { { GTCB_Checked, (st->app_mask & (1U << i)) ? 1U : 0U }, { TAG_DONE, 0 } };
        g = CreateGadgetA(CHECKBOX_KIND, g, &na, ta);
    }

    /* X11 & Wayland section */
    struct NewGadget nxm = { 160, 292, 360, 22, NULL, NULL, 40, 0, NULL, NULL };
    struct TagItem txm[] = { { GTCY_Labels, (IPTR)g_mp_disp_modes }, { GTCY_Active, st->x11_mode }, { TAG_DONE, 0 } };
    st->g_x11_mode = g = CreateGadgetA(CYCLE_KIND, g, &nxm, txm);

    struct NewGadget nwm = { 160, 320, 360, 22, NULL, NULL, 41, 0, NULL, NULL };
    struct TagItem twm[] = { { GTCY_Labels, (IPTR)g_mp_disp_modes }, { GTCY_Active, st->wl_mode }, { TAG_DONE, 0 } };
    st->g_wl_mode = g = CreateGadgetA(CYCLE_KIND, g, &nwm, twm);

    struct NewGadget nxx = { 16, 350, 18, 16, (STRPTR)"X11 x64 Bridge", NULL, 42, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem txx[] = { { GTCB_Checked, (st->xw_flags & MP_XW_X11_X64) ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &nxx, txx);

    struct NewGadget nwx = { 206, 350, 18, 16, (STRPTR)"Wayland x64 Bridge", NULL, 43, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem twx[] = { { GTCB_Checked, (st->xw_flags & MP_XW_WL_X64) ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &nwx, twx);

    struct NewGadget ngx = { 414, 350, 18, 16, (STRPTR)"GLX/EGL via x64", NULL, 44, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tgx[] = { { GTCB_Checked, (st->xw_flags & MP_XW_GLX_X64) ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &ngx, tgx);

    /* Action buttons */
    struct NewGadget nauth = { 16,  376, 178, 24, (STRPTR)"Auth mesa3d.x64", NULL, 20, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nxwa  = { 206, 376, 186, 24, (STRPTR)"Auth x11wayland.x64", NULL, 22, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nbnc  = { 404, 376, 164, 24, (STRPTR)"Run 3D Bench", NULL, 21, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nsave = { 16,  438, 110, 24, (STRPTR)"Save", NULL, 30, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nuse  = { 255, 438, 110, 24, (STRPTR)"Use", NULL, 31, PLACETEXT_IN, NULL, NULL };
    struct NewGadget ncan  = { 494, 438, 110, 24, (STRPTR)"Cancel", NULL, 32, PLACETEXT_IN, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nauth, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nxwa, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nbnc, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nsave, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nuse, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &ncan, NULL);

    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 180 }, { WA_Top, 74 }, { WA_Width, 620 }, { WA_Height, 476 },
        { WA_Title, (IPTR)"X11 / Wayland / Mesa3D / Graphics Prefs" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = mp_draw; w->OnEvent = mp_ev; w->OnClose = mp_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

void wb_app_prefs_x11wayland(void) {
    wb_app_prefs_mesa3d();
}
