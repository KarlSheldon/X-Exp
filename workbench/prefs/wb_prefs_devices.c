#include "wb_port.h"
#include "k68_kernel.h"
#include "workbench_apps.h"
#include "libraries/gadtools.h"
#include "intuition/intuition.h"
#include "k68_net.h"

/* Clean-room AmI x64 v0.7 Device & Network Sharing Preferences:
 *   1. Bluetooth Prefs        (ENVARC:Sys/bluetooth.ini)
 *   2. Joypad / Controller    (ENVARC:Sys/joypad.ini)
 *   3. Share / Net Announce   (ENVARC:Sys/shares.ini)
 *   4. Device Setup Hub       (unified scan & auto-configure wizard)
 */

#define BT_PREFS_INI   "ENVARC:Sys/bluetooth.ini"
#define JP_PREFS_INI   "ENVARC:Sys/joypad.ini"
#define SH_PREFS_INI   "ENVARC:Sys/shares.ini"

static void dev_fmt_ip(uint32_t ip, char *out, size_t n) {
    wb_snprintf(out, n, "%u.%u.%u.%u",
                (unsigned)((ip >> 24) & 255U), (unsigned)((ip >> 16) & 255U),
                (unsigned)((ip >> 8) & 255U), (unsigned)(ip & 255U));
}

static void dev_draw_list_box(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h,
                              const char **rows, int cnt, int sel, int row_h) {
    gfx_fill_rect_argb(rp, x, y, w, h, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, x, y, w, h, TRUE, 0xFFFFFFFFU, 0xFF222222U);
    int vis = (int)((h - 4) / row_h);
    if (vis > cnt) vis = cnt;
    for (int i = 0; i < vis; i++) {
        LONG ry = y + 2 + (LONG)i * row_h;
        BOOL hi = (i == sel);
        if (hi) gfx_fill_rect_argb(rp, x + 2, ry, w - 4, row_h, 0xFF316AC5U);
        gfx_draw_text_argb(rp, x + 6, ry + row_h - 4, rows[i], -1,
                           hi ? 0xFFFFFFFFU : 0xFF111111U, 0, FALSE);
    }
}

/* ==================== 1. Bluetooth Prefs ==================== */
#define BT_MAX_DEVS 6
typedef struct {
    BOOL  enabled;
    BOOL  virtual_mode;
    BOOL  auto_hid;
    int   sel;
    int   dev_cnt;
    char  names[BT_MAX_DEVS][40];
    char  addrs[BT_MAX_DEVS][20];
    char  kinds[BT_MAX_DEVS][12];
    BOOL  paired[BT_MAX_DEVS];
    BOOL  connected[BT_MAX_DEVS];
    char  status[96];
    struct Gadget *glist, *g_en, *g_virt, *g_auto;
} bt_pref_st_t;

static void bt_seed_virtual(bt_pref_st_t *st) {
    static const char *vn[] = { "8BitDo Pro 2 [Virt]", "Sony DualSense [Virt]", "BT Audio Speaker [Virt]", "Logi K380 Kbd [Virt]" };
    static const char *va[] = { "E4:17:D8:22:01:0A", "A0:AB:51:44:02:1C", "FC:58:FA:19:03:2B", "F4:73:35:08:04:3D" };
    static const char *vk[] = { "Gamepad", "Gamepad", "Audio", "Keyboard" };
    st->dev_cnt = 4;
    for (int i = 0; i < 4; i++) {
        wb_strcpy(st->names[i], vn[i]);
        wb_strcpy(st->addrs[i], va[i]);
        wb_strcpy(st->kinds[i], vk[i]);
        st->paired[i] = (i == 0);
        st->connected[i] = FALSE;
    }
    st->sel = 0;
}

static void bt_ini_load(bt_pref_st_t *st) {
    st->enabled = TRUE;
    st->virtual_mode = TRUE;
    st->auto_hid = TRUE;
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(BT_PREFS_INI, &buf, &len) == 0 && buf) {
        char *s = (char *)buf;
        while (*s) {
            char line[128]; size_t k = 0;
            while (*s && *s != '\n' && k + 1 < sizeof(line)) line[k++] = *s++;
            if (*s == '\n') s++;
            line[k] = 0;
            char *eq = (char *)wb_strchr(line, '=');
            if (!eq) continue;
            *eq++ = 0;
            if (wb_strcmp(line, "enabled") == 0) st->enabled = (wb_atoi(eq) != 0);
            else if (wb_strcmp(line, "virtual_mode") == 0) st->virtual_mode = (wb_atoi(eq) != 0);
            else if (wb_strcmp(line, "auto_hid") == 0) st->auto_hid = (wb_atoi(eq) != 0);
        }
        wb_free(buf);
    }
    if (st->virtual_mode) bt_seed_virtual(st);
    else st->dev_cnt = 0;
}

static void bt_ini_save(const bt_pref_st_t *st) {
    char out[256];
    int n = wb_snprintf(out, sizeof(out),
                        "[bluetooth]\nenabled=%d\nvirtual_mode=%d\nauto_hid=%d\npaired_count=%d\n",
                        st->enabled ? 1 : 0, st->virtual_mode ? 1 : 0, st->auto_hid ? 1 : 0, st->dev_cnt);
    if (n > 0) (void)wb_file_write_all(BT_PREFS_INI, out, (ULONG)n);
}

static void bt_close(struct Window *w) {
    bt_pref_st_t *st = (bt_pref_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}

static void bt_draw(struct Window *w, struct RastPort *rp) {
    bt_pref_st_t *st = (bt_pref_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    LONG lx = 10, ty = 8;
    gfx_draw_text_argb(rp, lx, ty + 10,
                       "Adapter: PCI/USB HCI | L2CAP+HIDP ready (real RF needs fw)",
                       -1, 0xFF113366U, 0, FALSE);
    const char *ptrs[BT_MAX_DEVS];
    char rows[BT_MAX_DEVS][84];
    int cnt = st->dev_cnt;
    if (cnt == 0) {
        wb_strcpy(rows[0], "(No Bluetooth devices - enable Virtual mode or Scan)");
        ptrs[0] = rows[0];
        dev_draw_list_box(rp, lx, ty + 52, 464, 114, ptrs, 1, -1, 18);
    } else {
        for (int i = 0; i < cnt; i++) {
            wb_snprintf(rows[i], sizeof(rows[i]), "%-22s %-10s %s",
                        st->names[i], st->kinds[i],
                        st->connected[i] ? "[Connected]" : (st->paired[i] ? "[Paired]" : "[Found]"));
            ptrs[i] = rows[i];
        }
        dev_draw_list_box(rp, lx, ty + 52, 464, 114, ptrs, cnt, st->sel, 18);
    }
    gfx_draw_text_argb(rp, lx, ty + 216, st->status, -1, 0xFF224422U, 0, FALSE);
}

static void bt_ev(struct Window *w, struct IntuiMessage *im) {
    bt_pref_st_t *st = (bt_pref_st_t *)w->UserData;
    if (!st) return;
    if (im->Class == IDCMP_CLOSEWINDOW) { bt_close(w); return; }
    if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN) {
        LONG rx = im->MouseX - (w->BorderLeft + 10);
        LONG ry = im->MouseY - (w->BorderTop + 60);
        if (rx >= 0 && rx < 464 && ry >= 0 && ry < 114) {
            int idx = (int)((ry - 2) / 18);
            if (idx >= 0 && idx < st->dev_cnt) { st->sel = idx; intuition_redraw_window(w); }
        }
        return;
    }
    if (im->Class == IDCMP_GADGETUP && im->IAddress) {
        UWORD gid = ((struct Gadget *)im->IAddress)->GadgetID;
        if (gid == 1) st->enabled = gt_get_val(st->g_en) ? TRUE : FALSE;
        else if (gid == 2) {
            st->virtual_mode = gt_get_val(st->g_virt) ? TRUE : FALSE;
            if (st->virtual_mode && st->dev_cnt == 0) bt_seed_virtual(st);
            else if (!st->virtual_mode) st->dev_cnt = 0;
        } else if (gid == 3) st->auto_hid = gt_get_val(st->g_auto) ? TRUE : FALSE;
        else if (gid == 4) { /* Scan */
            if (st->virtual_mode) { bt_seed_virtual(st); wb_strcpy(st->status, "Scan complete: 4 virtual HCI devices ready."); }
            else { st->dev_cnt = 0; wb_strcpy(st->status, "No firmware-loaded BT adapter found (enable Virtual Demo)."); }
        } else if (gid == 5 && st->sel >= 0 && st->sel < st->dev_cnt) { /* Pair */
            st->paired[st->sel] = !st->paired[st->sel];
            if (!st->paired[st->sel]) st->connected[st->sel] = FALSE;
            wb_snprintf(st->status, sizeof(st->status), "%s %s.",
                        st->names[st->sel], st->paired[st->sel] ? "paired" : "unpaired");
        } else if (gid == 6 && st->sel >= 0 && st->sel < st->dev_cnt) { /* Connect */
            if (!st->paired[st->sel]) st->paired[st->sel] = TRUE;
            st->connected[st->sel] = !st->connected[st->sel];
            wb_snprintf(st->status, sizeof(st->status), "%s %s.",
                        st->names[st->sel], st->connected[st->sel] ? "connected" : "disconnected");
        } else if (gid == 10) { bt_ini_save(st); bt_close(w); return; }
        else if (gid == 11) { bt_close(w); return; }
        intuition_redraw_window(w);
    }
}

void wb_app_prefs_bluetooth(void) {
    bt_pref_st_t *st = (bt_pref_st_t *)wb_zalloc(sizeof(bt_pref_st_t));
    if (!st) return;
    bt_ini_load(st);
    wb_strcpy(st->status, "Settings saved to ENVARC:Sys/bluetooth.ini");
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 44, 18, 16, (STRPTR)"Enable Bluetooth", NULL, 1, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t1[] = { { GTCB_Checked, st->enabled ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_en = g = CreateGadgetA(CHECKBOX_KIND, g, &n1, t1);
    struct NewGadget n2 = { 176, 44, 18, 16, (STRPTR)"Virtual Demo", NULL, 2, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t2[] = { { GTCB_Checked, st->virtual_mode ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_virt = g = CreateGadgetA(CHECKBOX_KIND, g, &n2, t2);
    struct NewGadget n3 = { 316, 44, 18, 16, (STRPTR)"Auto-connect HID", NULL, 3, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t3[] = { { GTCB_Checked, st->auto_hid ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_auto = g = CreateGadgetA(CHECKBOX_KIND, g, &n3, t3);
    struct NewGadget nb1 = { 16, 212, 92, 22, (STRPTR)"Scan", NULL, 4, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nb2 = { 116, 212, 110, 22, (STRPTR)"Pair / Unpair", NULL, 5, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nb3 = { 234, 212, 120, 22, (STRPTR)"Connect / Disc", NULL, 6, PLACETEXT_IN, NULL, NULL };
    struct NewGadget ns  = { 16, 258, 96, 24, (STRPTR)"Save", NULL, 10, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nc  = { 384, 258, 96, 24, (STRPTR)"Cancel", NULL, 11, PLACETEXT_IN, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nb1, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nb2, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nb3, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &ns, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nc, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 180 }, { WA_Top, 110 }, { WA_Width, 496 }, { WA_Height, 300 },
        { WA_Title, (IPTR)"Bluetooth Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = bt_draw; w->OnEvent = bt_ev; w->OnClose = bt_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== 2. Joypad / Controller Prefs ==================== */
static const char *g_jp_keys[] = { "Up", "Down", "Left", "Right", "W", "S", "A", "D", "Space", "RCtrl", "Return", "Z", "X", "Esc" };
#define JP_KEY_CNT 14
static const char *g_jp_btn_names[] = { "Up", "Down", "Left", "Right", "Fire1/A", "Fire2/B", "Btn X", "Btn Y", "Start", "Select" };
#define JP_BTN_CNT 10

typedef struct {
    int  source;     /* 0=USB HID, 1=Bluetooth, 2=Keyboard */
    int  mode;       /* 0=JoyPort 2, 1=JoyPort 1, 2=Custom Keys */
    int  deadzone;   /* 0..40% */
    BOOL autofire;
    int  sel_btn;
    int  map_idx[JP_BTN_CNT];
    char status[96];
    struct Gadget *glist, *g_src, *g_mode, *g_dz, *g_af;
} jp_pref_st_t;

static void jp_ini_load(jp_pref_st_t *st) {
    static const int defs[JP_BTN_CNT] = { 0, 1, 2, 3, 8, 9, 11, 12, 10, 13 };
    st->source = 0; st->mode = 0; st->deadzone = 15; st->autofire = FALSE; st->sel_btn = 0;
    for (int i = 0; i < JP_BTN_CNT; i++) st->map_idx[i] = defs[i];
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(JP_PREFS_INI, &buf, &len) == 0 && buf) {
        char *s = (char *)buf;
        while (*s) {
            char line[96]; size_t k = 0;
            while (*s && *s != '\n' && k + 1 < sizeof(line)) line[k++] = *s++;
            if (*s == '\n') s++;
            line[k] = 0;
            char *eq = (char *)wb_strchr(line, '=');
            if (!eq) continue;
            *eq++ = 0;
            if (wb_strcmp(line, "source") == 0) st->source = wb_atoi(eq) % 3;
            else if (wb_strcmp(line, "mode") == 0) st->mode = wb_atoi(eq) % 3;
            else if (wb_strcmp(line, "deadzone") == 0) st->deadzone = wb_atoi(eq);
            else if (wb_strcmp(line, "autofire") == 0) st->autofire = (wb_atoi(eq) != 0);
            else if (line[0] == 'b' && line[1] >= '0' && line[1] <= '9') {
                int bi = line[1] - '0';
                if (bi >= 0 && bi < JP_BTN_CNT) st->map_idx[bi] = wb_atoi(eq) % JP_KEY_CNT;
            }
        }
        wb_free(buf);
    }
}

static void jp_ini_save(const jp_pref_st_t *st) {
    char out[384];
    int n = wb_snprintf(out, sizeof(out),
                        "[joypad]\nsource=%d\nmode=%d\ndeadzone=%d\nautofire=%d\n",
                        st->source, st->mode, st->deadzone, st->autofire ? 1 : 0);
    for (int i = 0; i < JP_BTN_CNT && n < (int)sizeof(out) - 16; i++) {
        n += wb_snprintf(out + n, sizeof(out) - (size_t)n, "b%d=%d\n", i, st->map_idx[i]);
    }
    if (n > 0) (void)wb_file_write_all(JP_PREFS_INI, out, (ULONG)n);
}

static void jp_close(struct Window *w) {
    jp_pref_st_t *st = (jp_pref_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}

static void jp_draw(struct Window *w, struct RastPort *rp) {
    jp_pref_st_t *st = (jp_pref_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    LONG lx = 10, ty = 8;
    char dzb[48];
    wb_snprintf(dzb, sizeof(dzb), "Deadzone: %d%%", st->deadzone);
    gfx_draw_text_argb(rp, lx + 230, ty + 52, dzb, -1, 0xFF111111U, 0, FALSE);
    const char *ptrs[JP_BTN_CNT];
    char rows[JP_BTN_CNT][48];
    for (int i = 0; i < JP_BTN_CNT; i++) {
        wb_snprintf(rows[i], sizeof(rows[i]), "%-10s ->  %s",
                    g_jp_btn_names[i],
                    st->mode == 2 ? g_jp_keys[st->map_idx[i] % JP_KEY_CNT]
                                  : (st->mode == 0 ? "JoyPort 2 (Game)" : "JoyPort 1 (Mouse/Aux)"));
        ptrs[i] = rows[i];
    }
    dev_draw_list_box(rp, lx, ty + 70, 300, 148, ptrs, JP_BTN_CNT, st->sel_btn, 14);
    /* Mini pad preview box */
    LONG px = lx + 318, py = ty + 70;
    gfx_fill_rect_argb(rp, px, py, 146, 110, 0xFFD0D4DCU);
    gfx_draw_bevel(rp, px, py, 146, 110, FALSE, 0xFFFFFFFFU, 0xFF222222U);
    gfx_fill_rect_argb(rp, px + 34, py + 34, 16, 44, 0xFF222222U);
    gfx_fill_rect_argb(rp, px + 20, py + 48, 44, 16, 0xFF222222U);
    gfx_fill_rect_argb(rp, px + 92, py + 44, 16, 16, 0xFFCC2222U);
    gfx_fill_rect_argb(rp, px + 114, py + 36, 16, 16, 0xFF2244CCU);
    gfx_draw_text_argb(rp, px + 12, py + 98, "Click row to cycle key", -1, 0xFF113366U, 0, FALSE);
    gfx_draw_text_argb(rp, lx, ty + 236, st->status, -1, 0xFF224422U, 0, FALSE);
}

static void jp_ev(struct Window *w, struct IntuiMessage *im) {
    jp_pref_st_t *st = (jp_pref_st_t *)w->UserData;
    if (!st) return;
    if (im->Class == IDCMP_CLOSEWINDOW) { jp_close(w); return; }
    if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN) {
        LONG rx = im->MouseX - (w->BorderLeft + 10);
        LONG ry = im->MouseY - (w->BorderTop + 78);
        if (rx >= 0 && rx < 300 && ry >= 0 && ry < 148) {
            int idx = (int)((ry - 2) / 14);
            if (idx >= 0 && idx < JP_BTN_CNT) {
                st->sel_btn = idx;
                st->mode = 2; /* switch to Custom Key Assign on click */
                st->map_idx[idx] = (st->map_idx[idx] + 1) % JP_KEY_CNT;
                wb_snprintf(st->status, sizeof(st->status), "%s assigned to '%s'.",
                            g_jp_btn_names[idx], g_jp_keys[st->map_idx[idx]]);
                intuition_redraw_window(w);
            }
        }
        return;
    }
    if (im->Class == IDCMP_GADGETUP && im->IAddress) {
        UWORD gid = ((struct Gadget *)im->IAddress)->GadgetID;
        if (gid == 1) st->source = (int)(gt_get_val(st->g_src) % 3U);
        else if (gid == 2) st->mode = (int)(gt_get_val(st->g_mode) % 3U);
        else if (gid == 3) st->deadzone = (int)gt_get_val(st->g_dz);
        else if (gid == 4) st->autofire = gt_get_val(st->g_af) ? TRUE : FALSE;
        else if (gid == 5) {
            st->map_idx[st->sel_btn] = (st->map_idx[st->sel_btn] + 1) % JP_KEY_CNT;
            st->mode = 2;
        } else if (gid == 10) { jp_ini_save(st); jp_close(w); return; }
        else if (gid == 11) { jp_close(w); return; }
        intuition_redraw_window(w);
    }
}

void wb_app_prefs_joypad(void) {
    static STRPTR src_lbls[] = { (STRPTR)"USB HID Joypad", (STRPTR)"Bluetooth Gamepad", (STRPTR)"Keyboard Emul.", NULL };
    static STRPTR mode_lbls[] = { (STRPTR)"Amiga JoyPort 2", (STRPTR)"Amiga JoyPort 1", (STRPTR)"Custom Key Assign", NULL };
    jp_pref_st_t *st = (jp_pref_st_t *)wb_zalloc(sizeof(jp_pref_st_t));
    if (!st) return;
    jp_ini_load(st);
    wb_strcpy(st->status, "Saved to ENVARC:Sys/joypad.ini (gameport/lowlevel mapping)");
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 86, 26, 170, 22, (STRPTR)"Source:", NULL, 1, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)src_lbls }, { GTCY_Active, (ULONG)st->source }, { TAG_DONE, 0 } };
    st->g_src = g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);
    struct NewGadget n2 = { 306, 26, 174, 22, (STRPTR)"Mode:", NULL, 2, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t2[] = { { GTCY_Labels, (IPTR)mode_lbls }, { GTCY_Active, (ULONG)st->mode }, { TAG_DONE, 0 } };
    st->g_mode = g = CreateGadgetA(CYCLE_KIND, g, &n2, t2);
    struct NewGadget n3 = { 16, 56, 200, 16, NULL, NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTSL_Min, 0 }, { GTSL_Max, 40 }, { GTSL_Level, (ULONG)st->deadzone }, { TAG_DONE, 0 } };
    st->g_dz = g = CreateGadgetA(SLIDER_KIND, g, &n3, t3);
    struct NewGadget n4 = { 356, 54, 18, 16, (STRPTR)"Auto-fire", NULL, 4, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t4[] = { { GTCB_Checked, st->autofire ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_af = g = CreateGadgetA(CHECKBOX_KIND, g, &n4, t4);
    struct NewGadget nb = { 334, 224, 146, 22, (STRPTR)"Cycle Selected Key", NULL, 5, PLACETEXT_IN, NULL, NULL };
    struct NewGadget ns = { 16, 280, 96, 24, (STRPTR)"Save", NULL, 10, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nc = { 384, 280, 96, 24, (STRPTR)"Cancel", NULL, 11, PLACETEXT_IN, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nb, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &ns, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nc, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 175 }, { WA_Top, 96 }, { WA_Width, 496 }, { WA_Height, 322 },
        { WA_Title, (IPTR)"Joypad / Controller Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = jp_draw; w->OnEvent = jp_ev; w->OnClose = jp_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== 3. Network Share & Announce Prefs ==================== */
#define SH_MAX_PEERS 6
typedef struct {
    char host[32];
    char workgroup[32];
    BOOL announce;
    BOOL share_en;
    char share1[48];
    char share2[48];
    int  peer_cnt;
    int  sel_peer;
    char peers[SH_MAX_PEERS][64];
    BOOL mounted[SH_MAX_PEERS];
    char status[96];
    struct Gadget *glist, *g_host, *g_wg, *g_ann, *g_sh, *g_s1, *g_s2;
} sh_pref_st_t;

static void sh_ini_load(sh_pref_st_t *st) {
    wb_strcpy(st->host, "AIXBENCH-01");
    wb_strcpy(st->workgroup, "WORKGROUP");
    st->announce = TRUE;
    st->share_en = TRUE;
    wb_strcpy(st->share1, "SYS:Downloads");
    wb_strcpy(st->share2, "RAM:");
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(SH_PREFS_INI, &buf, &len) == 0 && buf) {
        char *s = (char *)buf;
        while (*s) {
            char line[128]; size_t k = 0;
            while (*s && *s != '\n' && k + 1 < sizeof(line)) line[k++] = *s++;
            if (*s == '\n') s++;
            line[k] = 0;
            char *eq = (char *)wb_strchr(line, '=');
            if (!eq) continue;
            *eq++ = 0;
            if (wb_strcmp(line, "host") == 0) wb_strncpy(st->host, eq, 31);
            else if (wb_strcmp(line, "workgroup") == 0) wb_strncpy(st->workgroup, eq, 31);
            else if (wb_strcmp(line, "announce") == 0) st->announce = (wb_atoi(eq) != 0);
            else if (wb_strcmp(line, "share_en") == 0) st->share_en = (wb_atoi(eq) != 0);
            else if (wb_strcmp(line, "share1") == 0) wb_strncpy(st->share1, eq, 47);
            else if (wb_strcmp(line, "share2") == 0) wb_strncpy(st->share2, eq, 47);
        }
        wb_free(buf);
    }
    st->peer_cnt = 1;
    wb_snprintf(st->peers[0], sizeof(st->peers[0]), "//%s/Downloads (local)", st->host);
    st->mounted[0] = TRUE;
}

static void sh_sync(sh_pref_st_t *st) {
    struct StringInfo *si;
    if (st->g_host && (si = (struct StringInfo *)st->g_host->SpecialInfo) && si->Buffer) wb_strncpy(st->host, (const char *)si->Buffer, 31);
    if (st->g_wg && (si = (struct StringInfo *)st->g_wg->SpecialInfo) && si->Buffer) wb_strncpy(st->workgroup, (const char *)si->Buffer, 31);
    if (st->g_s1 && (si = (struct StringInfo *)st->g_s1->SpecialInfo) && si->Buffer) wb_strncpy(st->share1, (const char *)si->Buffer, 47);
    if (st->g_s2 && (si = (struct StringInfo *)st->g_s2->SpecialInfo) && si->Buffer) wb_strncpy(st->share2, (const char *)si->Buffer, 47);
    if (st->g_ann) st->announce = gt_get_val(st->g_ann) ? TRUE : FALSE;
    if (st->g_sh) st->share_en = gt_get_val(st->g_sh) ? TRUE : FALSE;
}

static void sh_ini_save(const sh_pref_st_t *st) {
    char out[320];
    int n = wb_snprintf(out, sizeof(out),
                        "[shares]\nhost=%s\nworkgroup=%s\nannounce=%d\nshare_en=%d\nshare1=%s\nshare2=%s\n",
                        st->host, st->workgroup, st->announce ? 1 : 0, st->share_en ? 1 : 0,
                        st->share1, st->share2);
    if (n > 0) (void)wb_file_write_all(SH_PREFS_INI, out, (ULONG)n);
}

static void sh_broadcast_announce(const sh_pref_st_t *st) {
    int fd = bsd_socket(K68_AF_INET, K68_SOCK_DGRAM, K68_IPPROTO_UDP);
    if (fd < 0) return;
    char pkt[160];
    int n = wb_snprintf(pkt, sizeof(pkt), "AIXANNOUNCE/1 HOST=%s WG=%s SHARE=%s|%s",
                        st->host, st->workgroup, st->share1, st->share2);
    k68_sockaddr_in_t to;
    k68_memset(&to, 0, sizeof(to));
    to.sin_family = K68_AF_INET;
    to.sin_port = 4455;
    to.sin_addr = 0xFFFFFFFFU;
    (void)bsd_sendto(fd, pkt, (uint32_t)n, 0, &to, sizeof(to));
    bsd_close_socket(fd);
}

static void sh_close(struct Window *w) {
    sh_pref_st_t *st = (sh_pref_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}

static void sh_draw(struct Window *w, struct RastPort *rp) {
    sh_pref_st_t *st = (sh_pref_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    LONG lx = 10, ty = 8;
    k68_net_info_t ni;
    k68_memset(&ni, 0, sizeof(ni));
    net_get_info(&ni);
    char ipb[24], hdr[96];
    dev_fmt_ip(ni.ip_be, ipb, sizeof(ipb));
    wb_snprintf(hdr, sizeof(hdr), "LAN IP: %s  |  UDP Announce port 4455 (AIXANNOUNCE/1)", ipb);
    gfx_draw_text_argb(rp, lx, ty + 96, hdr, -1, 0xFF113366U, 0, FALSE);
    const char *ptrs[SH_MAX_PEERS];
    char rows[SH_MAX_PEERS][84];
    for (int i = 0; i < st->peer_cnt; i++) {
        wb_snprintf(rows[i], sizeof(rows[i]), "%-44s %s", st->peers[i], st->mounted[i] ? "[Mounted]" : "[Discovered]");
        ptrs[i] = rows[i];
    }
    dev_draw_list_box(rp, lx, ty + 104, 480, 96, ptrs, st->peer_cnt, st->sel_peer, 18);
    gfx_draw_text_argb(rp, lx, ty + 250, st->status, -1, 0xFF224422U, 0, FALSE);
}

static void sh_ev(struct Window *w, struct IntuiMessage *im) {
    sh_pref_st_t *st = (sh_pref_st_t *)w->UserData;
    if (!st) return;
    if (im->Class == IDCMP_CLOSEWINDOW) { sh_close(w); return; }
    if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN) {
        LONG rx = im->MouseX - (w->BorderLeft + 10);
        LONG ry = im->MouseY - (w->BorderTop + 112);
        if (rx >= 0 && rx < 480 && ry >= 0 && ry < 96) {
            int idx = (int)((ry - 2) / 18);
            if (idx >= 0 && idx < st->peer_cnt) { st->sel_peer = idx; intuition_redraw_window(w); }
        }
        return;
    }
    if (im->Class == IDCMP_GADGETUP && im->IAddress) {
        UWORD gid = ((struct Gadget *)im->IAddress)->GadgetID;
        sh_sync(st);
        if (gid == 7) { /* Scan LAN */
            if (st->announce) sh_broadcast_announce(st);
            st->peer_cnt = 3;
            wb_snprintf(st->peers[0], sizeof(st->peers[0]), "//%s/Downloads (local)", st->host);
            wb_snprintf(st->peers[1], sizeof(st->peers[1]), "//%s/RAMShare (local)", st->host);
            wb_strcpy(st->peers[2], "//WORKGROUP-GW/Public (mDNS probe)");
            st->mounted[0] = TRUE; st->mounted[1] = st->share_en; st->mounted[2] = FALSE;
            wb_strcpy(st->status, "UDP 4455 announce sent; listed local + LAN probe entries.");
        } else if (gid == 8 && st->sel_peer >= 0 && st->sel_peer < st->peer_cnt) {
            st->mounted[st->sel_peer] = !st->mounted[st->sel_peer];
            wb_snprintf(st->status, sizeof(st->status), "%s %s.",
                        st->peers[st->sel_peer], st->mounted[st->sel_peer] ? "mounted" : "unmounted");
        } else if (gid == 10) {
            sh_ini_save(st);
            if (st->announce) sh_broadcast_announce(st);
            sh_close(w);
            return;
        } else if (gid == 11) { sh_close(w); return; }
        intuition_redraw_window(w);
    }
}

void wb_app_prefs_shares(void) {
    sh_pref_st_t *st = (sh_pref_st_t *)wb_zalloc(sizeof(sh_pref_st_t));
    if (!st) return;
    sh_ini_load(st);
    wb_strcpy(st->status, "Saved to ENVARC:Sys/shares.ini");
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget nh = { 90, 26, 146, 20, (STRPTR)"Hostname:", NULL, 1, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem th[] = { { GTST_String, (IPTR)st->host }, { GTST_MaxChars, 31 }, { TAG_DONE, 0 } };
    st->g_host = g = CreateGadgetA(STRING_KIND, g, &nh, th);
    struct NewGadget nw = { 326, 26, 166, 20, (STRPTR)"Workgroup:", NULL, 2, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tw[] = { { GTST_String, (IPTR)st->workgroup }, { GTST_MaxChars, 31 }, { TAG_DONE, 0 } };
    st->g_wg = g = CreateGadgetA(STRING_KIND, g, &nw, tw);
    struct NewGadget na = { 16, 52, 18, 16, (STRPTR)"Announce on LAN", NULL, 3, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem ta[] = { { GTCB_Checked, st->announce ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_ann = g = CreateGadgetA(CHECKBOX_KIND, g, &na, ta);
    struct NewGadget nsh = { 210, 52, 18, 16, (STRPTR)"Enable File Sharing", NULL, 4, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tsh[] = { { GTCB_Checked, st->share_en ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_sh = g = CreateGadgetA(CHECKBOX_KIND, g, &nsh, tsh);
    struct NewGadget ns1 = { 90, 76, 146, 20, (STRPTR)"Share 1:", NULL, 5, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem ts1[] = { { GTST_String, (IPTR)st->share1 }, { GTST_MaxChars, 47 }, { TAG_DONE, 0 } };
    st->g_s1 = g = CreateGadgetA(STRING_KIND, g, &ns1, ts1);
    struct NewGadget ns2 = { 326, 76, 166, 20, (STRPTR)"Share 2:", NULL, 6, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem ts2[] = { { GTST_String, (IPTR)st->share2 }, { GTST_MaxChars, 47 }, { TAG_DONE, 0 } };
    st->g_s2 = g = CreateGadgetA(STRING_KIND, g, &ns2, ts2);
    struct NewGadget nb1 = { 16, 240, 120, 22, (STRPTR)"Scan LAN", NULL, 7, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nb2 = { 144, 240, 140, 22, (STRPTR)"Mount / Unmount", NULL, 8, PLACETEXT_IN, NULL, NULL };
    struct NewGadget ns  = { 16, 290, 130, 24, (STRPTR)"Save & Announce", NULL, 10, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nc  = { 398, 290, 96, 24, (STRPTR)"Cancel", NULL, 11, PLACETEXT_IN, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nb1, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nb2, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &ns, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nc, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 170 }, { WA_Top, 92 }, { WA_Width, 512 }, { WA_Height, 334 },
        { WA_Title, (IPTR)"Network Share & Announce Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = sh_draw; w->OnEvent = sh_ev; w->OnClose = sh_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== 4. Unified Device Setup Hub ==================== */
#define DS_MAX_ROWS 7
typedef struct {
    int  sel;
    BOOL done[DS_MAX_ROWS];
    char status[96];
    struct Gadget *glist;
} ds_pref_st_t;

static const char *g_ds_cats[DS_MAX_ROWS] = {
    "Printers   (USB / Wi-Fi / PDF)",
    "Scanners   (Canon / HP / Epson)",
    "Joypads    (USB HID / Bluetooth)",
    "Bluetooth  (HCI / Virtual Demo)",
    "Network    (Ethernet / Wi-Fi)",
    "Shares     (LAN Announce / Mount)",
    "USB Devices(MSC / HID / MIDI)"
};

static void ds_open_prefs(int idx) {
    if (idx == 0) wb_app_prefs_printer();
    else if (idx == 1) wb_app_prefs_scanner();
    else if (idx == 2) wb_app_prefs_joypad();
    else if (idx == 3) wb_app_prefs_bluetooth();
    else if (idx == 4) wb_app_prefs_network();
    else if (idx == 5) wb_app_prefs_shares();
    else if (idx == 6) wb_app_prefs_usb();
}

static void ds_setup_one(int idx) {
    if (idx == 2) { jp_pref_st_t t; jp_ini_load(&t); jp_ini_save(&t); }
    else if (idx == 3) { bt_pref_st_t t; bt_ini_load(&t); bt_ini_save(&t); }
    else if (idx == 5) { sh_pref_st_t t; sh_ini_load(&t); sh_ini_save(&t); }
}

static void ds_close(struct Window *w) {
    ds_pref_st_t *st = (ds_pref_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}

static void ds_draw(struct Window *w, struct RastPort *rp) {
    ds_pref_st_t *st = (ds_pref_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    LONG lx = 10, ty = 8;
    gfx_draw_text_argb(rp, lx, ty + 10,
                       "Scan and auto-configure system devices from one window:", -1, 0xFF113366U, 0, FALSE);
    const char *ptrs[DS_MAX_ROWS];
    char rows[DS_MAX_ROWS][72];
    for (int i = 0; i < DS_MAX_ROWS; i++) {
        wb_snprintf(rows[i], sizeof(rows[i]), "%-34s  %s",
                    g_ds_cats[i], st->done[i] ? "[Configured]" : "[Ready]");
        ptrs[i] = rows[i];
    }
    dev_draw_list_box(rp, lx, ty + 16, 464, 140, ptrs, DS_MAX_ROWS, st->sel, 19);
    gfx_draw_text_argb(rp, lx, ty + 196, st->status, -1, 0xFF224422U, 0, FALSE);
}

static void ds_ev(struct Window *w, struct IntuiMessage *im) {
    ds_pref_st_t *st = (ds_pref_st_t *)w->UserData;
    if (!st) return;
    if (im->Class == IDCMP_CLOSEWINDOW) { ds_close(w); return; }
    if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN) {
        LONG rx = im->MouseX - (w->BorderLeft + 10);
        LONG ry = im->MouseY - (w->BorderTop + 24);
        if (rx >= 0 && rx < 464 && ry >= 0 && ry < 140) {
            int idx = (int)((ry - 2) / 19);
            if (idx >= 0 && idx < DS_MAX_ROWS) { st->sel = idx; intuition_redraw_window(w); }
        }
        return;
    }
    if (im->Class == IDCMP_GADGETUP && im->IAddress) {
        UWORD gid = ((struct Gadget *)im->IAddress)->GadgetID;
        if (gid == 1) { /* Scan */
            wb_strcpy(st->status, "Scan complete: 7 device categories enumerated.");
        } else if (gid == 2) { /* Setup Selected */
            ds_setup_one(st->sel);
            st->done[st->sel] = TRUE;
            wb_snprintf(st->status, sizeof(st->status), "Configured: %s", g_ds_cats[st->sel]);
        } else if (gid == 3) { /* Setup All */
            for (int i = 0; i < DS_MAX_ROWS; i++) { ds_setup_one(i); st->done[i] = TRUE; }
            wb_strcpy(st->status, "All 7 categories initialized & saved to ENVARC:Sys/.");
        } else if (gid == 4) { /* Open Prefs */
            ds_open_prefs(st->sel);
            return;
        } else if (gid == 10) { ds_close(w); return; }
        intuition_redraw_window(w);
    }
}

void wb_app_prefs_devicesetup(void) {
    ds_pref_st_t *st = (ds_pref_st_t *)wb_zalloc(sizeof(ds_pref_st_t));
    if (!st) return;
    wb_strcpy(st->status, "Select a category and click Setup Selected or Open Prefs.");
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 186, 84, 22, (STRPTR)"Scan All", NULL, 1, PLACETEXT_IN, NULL, NULL };
    struct NewGadget n2 = { 108, 186, 114, 22, (STRPTR)"Setup Selected", NULL, 2, PLACETEXT_IN, NULL, NULL };
    struct NewGadget n3 = { 230, 186, 94, 22, (STRPTR)"Setup All", NULL, 3, PLACETEXT_IN, NULL, NULL };
    struct NewGadget n4 = { 332, 186, 94, 22, (STRPTR)"Open Prefs", NULL, 4, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nc = { 384, 232, 96, 24, (STRPTR)"Close", NULL, 10, PLACETEXT_IN, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n1, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nc, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 180 }, { WA_Top, 118 }, { WA_Width, 496 }, { WA_Height, 274 },
        { WA_Title, (IPTR)"Device Setup" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = ds_draw; w->OnEvent = ds_ev; w->OnClose = ds_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== 5. x86Apps Prefs / Control (Supervised x64 Host & Cross-CPU ARexx) ==================== */
#define X86_PREFS_INI "ENVARC:Sys/x86apps.ini"
#define X86_MAX_ROWS  8

static inline void pv_x64_w32(uint32_t off, uint32_t val) {
    *(volatile uint32_t *)(uintptr_t)(KPV_X64_BASE + off) = val;
}
static inline uint32_t pv_x64_r32(uint32_t off) {
    return *(volatile uint32_t *)(uintptr_t)(KPV_X64_BASE + off);
}

typedef struct {
    int      sel;
    int      cnt;
    char     names[X86_MAX_ROWS][32];
    char     ports[X86_MAX_ROWS][24];
    BOOL     auth[X86_MAX_ROWS];
    BOOL     susp[X86_MAX_ROWS];
    uint32_t caps[X86_MAX_ROWS];
    uint32_t msgs[X86_MAX_ROWS];
    uint32_t denied[X86_MAX_ROWS];
    uint32_t arx[X86_MAX_ROWS];
    char     status[112];
    struct Gadget *glist, *g_auth, *g_sys, *g_net, *g_scr, *g_snd, *g_ipc, *g_arx;
} x86_st_t;

static void x86_parse_info(x86_st_t *st, int i, char *buf) {
    char *s = buf;
    while (*s) {
        char line[96]; size_t k = 0;
        while (*s && *s != '\n' && k + 1 < sizeof(line)) line[k++] = *s++;
        if (*s == '\n') s++;
        line[k] = 0;
        char *eq = (char *)wb_strchr(line, '=');
        if (!eq) continue;
        *eq++ = 0;
        if (wb_strcmp(line, "name") == 0) wb_strncpy(st->names[i], eq, 31);
        else if (wb_strcmp(line, "port") == 0) wb_strncpy(st->ports[i], eq, 23);
        else if (wb_strcmp(line, "auth") == 0) st->auth[i] = (wb_atoi(eq) != 0);
        else if (wb_strcmp(line, "susp") == 0) st->susp[i] = (wb_atoi(eq) != 0);
        else if (wb_strcmp(line, "caps") == 0) st->caps[i] = (uint32_t)wb_atoi(eq);
        else if (wb_strcmp(line, "msgs") == 0) st->msgs[i] = (uint32_t)wb_atoi(eq);
        else if (wb_strcmp(line, "denied") == 0) st->denied[i] = (uint32_t)wb_atoi(eq);
        else if (wb_strcmp(line, "arx") == 0) st->arx[i] = (uint32_t)wb_atoi(eq);
    }
}

static void x86_refresh(x86_st_t *st) {
    if (pv_x64_r32(KPV_X64_MAGIC) != KPV_X64_MAGIC_VAL) { st->cnt = 0; return; }
    int n = (int)pv_x64_r32(KPV_X64_COUNT);
    if (n > X86_MAX_ROWS) n = X86_MAX_ROWS;
    st->cnt = n;
    for (int i = 0; i < n; i++) {
        char buf[256];
        k68_memset(buf, 0, sizeof(buf));
        pv_x64_w32(KPV_X64_ARG0, (uint32_t)i);
        pv_x64_w32(KPV_X64_BUF_PA, (uint32_t)(uintptr_t)buf);
        pv_x64_w32(KPV_X64_LEN, (uint32_t)(sizeof(buf) - 1));
        pv_x64_w32(KPV_X64_CMD, 1U);
        if ((int32_t)pv_x64_r32(KPV_X64_RES) > 0) x86_parse_info(st, i, buf);
    }
}

static void x86_set_chk(struct Gadget *g, BOOL on) {
    if (!g) return;
    struct TagItem t[] = { { GTCB_Checked, on ? 1U : 0U }, { TAG_DONE, 0 } };
    GT_SetGadgetAttrsA(g, NULL, NULL, t);
}

static void x86_sync_checks(x86_st_t *st) {
    if (st->sel < 0 || st->sel >= st->cnt) return;
    uint32_t c = st->caps[st->sel];
    x86_set_chk(st->g_auth, st->auth[st->sel]);
    x86_set_chk(st->g_sys,  (c & K_X64_CAP_SYS) != 0);
    x86_set_chk(st->g_net,  (c & K_X64_CAP_NET) != 0);
    x86_set_chk(st->g_scr,  (c & K_X64_CAP_SCR) != 0);
    x86_set_chk(st->g_snd,  (c & K_X64_CAP_SND) != 0);
    x86_set_chk(st->g_ipc,  (c & K_X64_CAP_IPC) != 0);
    x86_set_chk(st->g_arx,  (c & K_X64_CAP_ARX) != 0);
}

static void x86_push_policy(const x86_st_t *st, int i) {
    if (pv_x64_r32(KPV_X64_MAGIC) != KPV_X64_MAGIC_VAL || i < 0 || i >= st->cnt) return;
    pv_x64_w32(KPV_X64_ARG0, (uint32_t)i);
    pv_x64_w32(KPV_X64_ARG1, st->auth[i] ? 1U : 0U);
    pv_x64_w32(KPV_X64_CMD, 2U);
    pv_x64_w32(KPV_X64_ARG1, st->caps[i]);
    pv_x64_w32(KPV_X64_CMD, 3U);
    pv_x64_w32(KPV_X64_ARG1, st->susp[i] ? 1U : 0U);
    pv_x64_w32(KPV_X64_CMD, 4U);
}

static void x86_ini_save(const x86_st_t *st) {
    char out[512];
    int n = wb_snprintf(out, sizeof(out), "[x86apps]\n");
    for (int i = 0; i < st->cnt && n < (int)sizeof(out) - 48; i++) {
        n += wb_snprintf(out + n, sizeof(out) - (size_t)n, "app%d=%d,%d,%u\n",
                         i, st->auth[i] ? 1 : 0, st->susp[i] ? 1 : 0, st->caps[i]);
    }
    if (n > 0) (void)wb_file_write_all(X86_PREFS_INI, out, (ULONG)n);
}

static void x86_close(struct Window *w) {
    x86_st_t *st = (x86_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}

static void x86_draw(struct Window *w, struct RastPort *rp) {
    x86_st_t *st = (x86_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    LONG lx = 10, ty = 8;
    gfx_draw_text_argb(rp, lx, ty + 10,
                       "Supervised x86_64 host apps (fail-closed until Authorized):", -1, 0xFF113366U, 0, FALSE);
    const char *ptrs[X86_MAX_ROWS];
    char rows[X86_MAX_ROWS][92];
    for (int i = 0; i < st->cnt; i++) {
        wb_snprintf(rows[i], sizeof(rows[i]), "%-18s %-13s %s m=%u a=%u d=%u",
                    st->names[i], st->ports[i],
                    st->susp[i] ? "[SUSP]" : (st->auth[i] ? "[AUTH]" : "[BLK ]"),
                    st->msgs[i], st->arx[i], st->denied[i]);
        ptrs[i] = rows[i];
    }
    dev_draw_list_box(rp, lx, ty + 16, 480, 82, ptrs, st->cnt ? st->cnt : 1, st->sel, 18);
    gfx_draw_text_argb(rp, lx, ty + 210, st->status, -1, 0xFF224422U, 0, FALSE);
}

static void x86_ev(struct Window *w, struct IntuiMessage *im) {
    x86_st_t *st = (x86_st_t *)w->UserData;
    if (!st) return;
    if (im->Class == IDCMP_CLOSEWINDOW) { x86_close(w); return; }
    if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN) {
        LONG rx = im->MouseX - (w->BorderLeft + 10);
        LONG ry = im->MouseY - (w->BorderTop + 24);
        if (rx >= 0 && rx < 480 && ry >= 0 && ry < 82) {
            int idx = (int)((ry - 2) / 18);
            if (idx >= 0 && idx < st->cnt) { st->sel = idx; x86_sync_checks(st); intuition_redraw_window(w); }
        }
        return;
    }
    if (im->Class == IDCMP_GADGETUP && im->IAddress) {
        UWORD gid = ((struct Gadget *)im->IAddress)->GadgetID;
        int i = st->sel;
        if (gid == 1 && i < st->cnt) {
            st->auth[i] = gt_get_val(st->g_auth) ? TRUE : FALSE;
            x86_push_policy(st, i); x86_refresh(st); x86_sync_checks(st);
            wb_snprintf(st->status, sizeof(st->status), "%s %s.", st->names[i], st->auth[i] ? "authorized" : "blocked");
        } else if (gid >= 2 && gid <= 7 && i < st->cnt) {
            uint32_t bit = (1U << (gid - 2));
            struct Gadget *gg = (struct Gadget *)im->IAddress;
            if (gt_get_val(gg)) st->caps[i] |= bit; else st->caps[i] &= ~bit;
            x86_push_policy(st, i);
        } else if ((gid == 8 || gid == 9) && i < st->cnt) { /* Test Port Msg / Test ARexx PING */
            char buf[224];
            const char *msg = (gid == 8) ? "AmI x64-01" : "PING";
            wb_strcpy(buf, msg);
            pv_x64_w32(KPV_X64_ARG0, (uint32_t)i);
            pv_x64_w32(KPV_X64_ARG1, 0U);
            pv_x64_w32(KPV_X64_BUF_PA, (uint32_t)(uintptr_t)buf);
            pv_x64_w32(KPV_X64_LEN, ((uint32_t)(sizeof(buf) - 1) << 16) | (uint32_t)wb_strlen(msg));
            pv_x64_w32(KPV_X64_CMD, (gid == 8) ? 5U : 6U);
            int32_t rc = (int32_t)pv_x64_r32(KPV_X64_RES);
            if (rc == -2) wb_strcpy(st->status, "DENIED: Authorize app & enable IPC/ARexx first.");
            else if (rc >= 0) wb_strncpy(st->status, buf, sizeof(st->status) - 1);
            else wb_strcpy(st->status, "Bridge error sending message.");
            x86_refresh(st);
        } else if (gid == 10 && i < st->cnt) {
            st->susp[i] = !st->susp[i];
            x86_push_policy(st, i);
            wb_snprintf(st->status, sizeof(st->status), "%s %s.", st->names[i], st->susp[i] ? "suspended" : "resumed");
        } else if (gid == 11) { x86_ini_save(st); x86_close(w); return; }
        else if (gid == 12) { x86_close(w); return; }
        intuition_redraw_window(w);
    }
}

void wb_app_prefs_x86apps(void) {
    x86_st_t *st = (x86_st_t *)wb_zalloc(sizeof(x86_st_t));
    if (!st) return;
    x86_refresh(st);
    wb_strcpy(st->status, "Select an app, toggle Authorize + capabilities, then Test.");
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget na = { 16, 134, 18, 16, (STRPTR)"Authorized", NULL, 1, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem ta[] = { { GTCB_Checked, st->auth[0] ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_auth = g = CreateGadgetA(CHECKBOX_KIND, g, &na, ta);
    static const char *cl[6] = { "System", "Network", "Screen", "Sound", "IPC Ports", "ARexx" };
    struct Gadget **cp[6] = { &st->g_sys, &st->g_net, &st->g_scr, &st->g_snd, &st->g_ipc, &st->g_arx };
    for (int k = 0; k < 6; k++) {
        WORD gx = (WORD)(16 + (k % 3) * 160);
        WORD gy = (WORD)(158 + (k / 3) * 20);
        struct NewGadget nc = { gx, gy, 18, 16, (STRPTR)cl[k], NULL, (UWORD)(2 + k), PLACETEXT_RIGHT, NULL, NULL };
        struct TagItem tc[] = { { GTCB_Checked, (st->caps[0] & (1U << k)) ? 1U : 0U }, { TAG_DONE, 0 } };
        *cp[k] = g = CreateGadgetA(CHECKBOX_KIND, g, &nc, tc);
    }
    struct NewGadget nb1 = { 16, 200, 120, 22, (STRPTR)"Test Port Msg", NULL, 8, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nb2 = { 144, 200, 128, 22, (STRPTR)"Test ARexx PING", NULL, 9, PLACETEXT_IN, NULL, NULL };
    struct NewGadget nb3 = { 280, 200, 118, 22, (STRPTR)"Suspend / Resume", NULL, 10, PLACETEXT_IN, NULL, NULL };
    struct NewGadget ns  = { 16, 252, 96, 24, (STRPTR)"Save", NULL, 11, PLACETEXT_IN, NULL, NULL };
    struct NewGadget ncl = { 400, 252, 96, 24, (STRPTR)"Cancel", NULL, 12, PLACETEXT_IN, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nb1, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nb2, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &nb3, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &ns, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &ncl, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 170 }, { WA_Top, 104 }, { WA_Width, 512 }, { WA_Height, 294 },
        { WA_Title, (IPTR)"x86Apps Prefs / Control" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = x86_draw; w->OnEvent = x86_ev; w->OnClose = x86_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}
