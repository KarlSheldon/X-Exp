/* Clean-room System-Wide ARexx Host Ports for AmigaOS 68k
 * Exposes live ARexx scriptability across:
 *   WORKBENCH (extended OS 3.2 verbs), PREFS, COMMODITIES/EXCHANGE,
 *   AUDIO (AHI + Klatt Narrator), MIDI (USB-MIDI/CAMD),
 *   SCANNER (Canon/HP/Epson), HIGHMEM (2 GiB banks + RAD),
 *   GDRIVE (GDRIVE: connector), and DATATYPES (113-format registry).
 * Strict C11: zero VLAs, zero extensions, zero <math.h>.
 */
#include "arexx_int.h"
#include "workbench_apps.h"
#include "intuition/intuition.h"
#include "libraries/commodities.h"
#include "libraries/keymap.h"
#include "libraries/locale.h"
#include "datatypes/datatypes.h"
#include "devices/narrator_synth.h"
#include "devices/midi_api.h"
#include "libraries/scanner_vendors.h"
#include "k68_hmem.h"
#include "k68_net.h"

extern void intuition_redraw_all(void);
extern void DisplayBeep(struct Screen *scr);
extern struct Screen *intuition_get_wb_screen(void);
extern void CloseWindow(struct Window *win);
extern void WindowToFront(struct Window *win);
extern void ActivateWindow(struct Window *win);
extern LONG CopyBrokerList(struct List *blist);
extern void FreeBrokerList(struct List *list);
extern LONG BrokerCommand(const char *name, LONG id);
extern int  datatypes_count(void);
extern const struct DataType *datatypes_get(int idx);
extern struct DataType *ObtainDataTypeA(ULONG type, APTR handle, const struct TagItem *attrs);
extern void ReleaseDataType(struct DataType *dt);
extern void rx_set_theme(const rx_theme_t *theme);
extern void rx_get_theme(rx_theme_t *out);
extern int  wb_desktop_is_running(void);
extern void wb_desktop_open_drawer(const char *path);
extern void wb_desktop_apply_prefs(void);
extern void wb_desktop_open_file(const char *path);

static int rx_apply_theme_preset(const char *name) {
    rx_theme_t th;
    if (!name || !name[0]) return 0;
    if (k68_stricmp(name, "OS32") == 0 || k68_stricmp(name, "DEFAULT") == 0) {
        if (!theme_build_preset(THEME_WB31, &th)) return 0;
        theme_set_active_id(THEME_WB31);
    } else if (k68_stricmp(name, "RETRO13") == 0 || k68_stricmp(name, "OS13") == 0) {
        if (!theme_build_preset(THEME_WB13, &th)) return 0;
        theme_set_active_id(THEME_WB13);
    } else if (k68_stricmp(name, "MAGICWB") == 0) {
        if (!theme_build_preset(THEME_WB31, &th)) return 0;
        th.style = 1; th.bevel = 2; th.win_pattern = 2; th.desktop_pattern = 2; th.title_gradient = TRUE;
        th.palette[0] = 0xFF9EA2AAU; th.palette[1] = 0xFF111318U;
        th.palette[2] = 0xFFEAECEFU; th.palette[3] = 0xFF5678A8U;
        th.pat_c0 = 0xFF9EA2AAU; th.pat_c1 = 0xFF8C9098U;
        th.desktop_bg = 0xFF9EA2AAU; th.desktop_pat_c1 = 0xFF8C9098U;
        th.title_active_top = 0xFF6B8FB8U; th.title_active_bot = 0xFF476996U;
        th.title_inactive = 0xFF8F949EU;
        th.title_text_active = 0xFFFFFFFFU; th.title_text_inactive = 0xFF2B2F36U;
        th.menu_bg = 0xFFEAECEFU; th.menu_fg = 0xFF111318U;
        th.menu_hi_bg = 0xFF5678A8U; th.menu_hi_fg = 0xFFFFFFFFU;
        th.has_ext_colors = 1;
        k68_strncpy(th.name, "MagicWB", sizeof(th.name) - 1);
    } else if (k68_stricmp(name, "DARK") == 0) {
        if (!theme_build_preset(THEME_WB31, &th)) return 0;
        th.style = 2; th.bevel = 1; th.win_pattern = 1; th.desktop_pattern = 1; th.title_gradient = TRUE;
        th.chrome_style = CHROME_AMIGA;
        th.palette[0] = 0xFF2D333BU; th.palette[1] = 0xFFE6EDF3U;
        th.palette[2] = 0xFF545D68U; th.palette[3] = 0xFF316DCAU;
        th.pat_c0 = 0xFF2D333BU; th.pat_c1 = 0xFF24292FU;
        th.desktop_bg = 0xFF22272EU; th.desktop_pat_c1 = 0xFF1C2128U;
        th.title_active_top = 0xFF316DCAU; th.title_active_bot = 0xFF2554A3U;
        th.title_inactive = 0xFF373E47U;
        th.title_text_active = 0xFFFFFFFFU; th.title_text_inactive = 0xFFADBAC7U;
        th.menu_bg = 0xFF2D333BU; th.menu_fg = 0xFFE6EDF3U;
        th.menu_hi_bg = 0xFF316DCAU; th.menu_hi_fg = 0xFFFFFFFFU;
        th.has_ext_colors = 1;
        k68_strncpy(th.name, "Dark", sizeof(th.name) - 1);
    } else {
        int tid = theme_find_by_name(name);
        if (tid < 0 || !theme_build_preset(tid, &th)) return 0;
        theme_set_active_id(tid);
    }
    rx_set_theme(&th);
    if (wb_desktop_is_running()) {
        wb_desktop_apply_prefs();
        intuition_redraw_all();
    }
    return 1;
}

static int rx_count_windows(struct Screen *scr) {
    int c = 0;
    if (!scr) return 0;
    for (struct Window *w = scr->FirstWindow; w; w = w->NextWindow) c++;
    return c;
}

static struct Window *rx_find_window(struct Screen *scr, const char *title) {
    if (!scr || !title || !title[0]) return NULL;
    for (struct Window *w = scr->FirstWindow; w; w = w->NextWindow) {
        if (w->Title && k68_stricmp((const char *)w->Title, title) == 0) return w;
    }
    for (struct Window *w = scr->FirstWindow; w; w = w->NextWindow) {
        if (w->Title && k68_strnicmp((const char *)w->Title, title, k68_strlen(title)) == 0) return w;
    }
    return NULL;
}

/* ==================== Extended WORKBENCH Port Verbs ==================== */
int arexx_wb_ext(const char *verb, const char *rest, char *res, size_t rsz) {
    struct Screen *scr = intuition_get_wb_screen();
    if (k68_stricmp(verb, "WINDOWS") == 0) {
        res[0] = '\0';
        for (struct Window *w = scr ? scr->FirstWindow : NULL; w; w = w->NextWindow) {
            const char *t = (w->Title && w->Title[0]) ? (const char *)w->Title : "Window";
            size_t cur = k68_strlen(res), add = k68_strlen(t) + (cur ? 2U : 0U);
            if (cur + add + 1U >= rsz) break;
            if (cur) k68_strcat(res, ", ");
            k68_strcat(res, t);
        }
        if (!res[0]) k68_strcpy(res, "NONE");
        return 0;
    }
    if (k68_stricmp(verb, "WINDOW") == 0 && rest[0]) {
        char sub[24]; const char *arg;
        rxs_split_cmd_pub(rest, sub, sizeof(sub), &arg);
        if (k68_stricmp(sub, "OPEN") == 0 && arg[0]) {
            if (wb_desktop_is_running()) wb_desktop_open_drawer(arg);
            k68_snprintf(res, rsz, "OK %s", arg);
            return 0;
        }
        struct Window *w = rx_find_window(scr, arg);
        if (!w) { k68_snprintf(res, rsz, "ERR window not found"); return 5; }
        if (k68_stricmp(sub, "CLOSE") == 0) { CloseWindow(w); k68_strcpy(res, "OK"); return 0; }
        if (k68_stricmp(sub, "TOFRONT") == 0) { WindowToFront(w); k68_strcpy(res, "OK"); return 0; }
        if (k68_stricmp(sub, "ACTIVATE") == 0) { ActivateWindow(w); WindowToFront(w); k68_strcpy(res, "OK"); return 0; }
        return 10;
    }
    if (k68_stricmp(verb, "GETATTR") == 0 && rest[0]) {
        rx_theme_t th; rx_get_theme(&th);
        k68_hmem_info_t hi; k68_hmem_get_info(&hi);
        if (k68_stricmp(rest, "APPLICATION.VERSION") == 0) k68_strcpy(res, "47.3");
        else if (k68_stricmp(rest, "APPLICATION.SCREEN") == 0) {
            k68_snprintf(res, rsz, "%dx%dx%d",
                         scr ? (int)scr->Width : 800,
                         scr ? (int)scr->Height : 600,
                         scr && scr->RastPort.BitMap ? (int)scr->RastPort.BitMap->Depth : 32);
        } else if (k68_stricmp(rest, "WINDOWS.COUNT") == 0) {
            k68_snprintf(res, rsz, "%d", rx_count_windows(scr));
        } else if (k68_stricmp(rest, "THEME.STYLE") == 0) {
            k68_snprintf(res, rsz, "%d", th.style);
        } else if (k68_stricmp(rest, "THEME.PATTERN") == 0) {
            k68_snprintf(res, rsz, "%d", th.win_pattern);
        } else if (k68_stricmp(rest, "THEME.PALETTE") == 0) {
            k68_snprintf(res, rsz, "%06X", (unsigned)(th.palette[0] & 0xFFFFFFU));
        } else if (k68_stricmp(rest, "MEM.EXEC") == 0) {
            k68_snprintf(res, rsz, "%u", (unsigned)exec_avail_mem(MEMF_ANY));
        } else if (k68_stricmp(rest, "MEM.HIGHMEM") == 0) {
            k68_snprintf(res, rsz, "%u", (unsigned)(hi.free_bytes / (1024ULL * 1024ULL)));
        } else if (k68_stricmp(rest, "PORTS.COUNT") == 0) {
            k68_snprintf(res, rsz, "%d", arexx_host_port_count());
        } else if (k68_stricmp(rest, "CPU.PROFILE") == 0) {
            ULONG p = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_PROFILE);
            k68_snprintf(res, rsz, "680%u0", (unsigned)(p <= 6U && p != 5U ? p : 6U));
        } else if (k68_stricmp(rest, "CPU.FPU") == 0) {
            ULONG f = pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_FPU_MODE);
            const char *fn = (f == 0U) ? "NONE" : (f == 1U) ? "68881" : (f == 2U) ? "68882" : (f == 4U) ? "68040" : "68060";
            k68_strcpy(res, fn);
        } else if (k68_stricmp(rest, "CPU.ENFORCER") == 0) {
            k68_snprintf(res, rsz, "%u", (unsigned)pv_r32(KPV_CPUCTL_BASE + KPV_CPUCTL_ENF_HITS));
        } else {
            k68_snprintf(res, rsz, "ERR unknown attr %s", rest);
            return 10;
        }
        return 0;
    }
    if (k68_stricmp(verb, "THEME") == 0 && rest[0]) {
        if (k68_stricmp(rest, "APPLY") == 0) {
            if (wb_desktop_is_running()) intuition_redraw_all();
            k68_strcpy(res, "OK"); return 0;
        }
        char sub[24]; const char *arg;
        rxs_split_cmd_pub(rest, sub, sizeof(sub), &arg);
        if (k68_stricmp(sub, "STYLE") == 0) {
            rx_theme_t th; rx_get_theme(&th);
            th.style = k68_atoi(arg);
            rx_set_theme(&th);
            if (wb_desktop_is_running()) intuition_redraw_all();
            k68_snprintf(res, rsz, "OK STYLE=%d", th.style);
            return 0;
        }
        if (k68_stricmp(sub, "PATTERN") == 0) {
            rx_theme_t th; rx_get_theme(&th);
            th.win_pattern = k68_atoi(arg);
            rx_set_theme(&th);
            if (wb_desktop_is_running()) intuition_redraw_all();
            k68_snprintf(res, rsz, "OK PATTERN=%d", th.win_pattern);
            return 0;
        }
        if (rx_apply_theme_preset(rest)) {
            k68_snprintf(res, rsz, "OK %s", rest);
            return 0;
        }
        k68_strcpy(res, "ERR unknown theme");
        return 10;
    }
    if (k68_stricmp(verb, "NEWDRAWER") == 0 && rest[0]) {
        int rc = vfs_mkdir(rest);
        k68_strcpy(res, rc == 0 ? "OK" : "ERR mkdir failed");
        return rc == 0 ? 0 : 10;
    }
    if (k68_stricmp(verb, "DELETE") == 0 && rest[0]) {
        int rc = vfs_unlink(rest);
        if (rc != 0) rc = vfs_rmdir(rest);
        k68_strcpy(res, rc == 0 ? "OK" : "ERR delete failed");
        return rc == 0 ? 0 : 10;
    }
    if (k68_stricmp(verb, "RENAME") == 0 && rest[0]) {
        char oldp[128]; const char *newp;
        rxs_split_cmd_pub(rest, oldp, sizeof(oldp), &newp);
        int rc = (oldp[0] && newp[0]) ? vfs_rename(oldp, newp) : -1;
        k68_strcpy(res, rc == 0 ? "OK" : "ERR rename failed");
        return rc == 0 ? 0 : 10;
    }
    if (k68_stricmp(verb, "MENUS") == 0) {
        (void)wb_desktop_get_menu_summary(res, rsz);
        return 0;
    }
    if (k68_stricmp(verb, "RELOADMENUS") == 0) {
        int cnt = wb_desktop_reload_menus();
        if (cnt < 0) { k68_strcpy(res, "ERR reload failed"); return 10; }
        k68_snprintf(res, rsz, "OK MENUS=%d", cnt);
        return 0;
    }
    if (k68_stricmp(verb, "RESETMENUS") == 0) {
        int cnt = wb_desktop_reset_menus(TRUE);
        if (cnt < 0) { k68_strcpy(res, "ERR reset failed"); return 10; }
        k68_snprintf(res, rsz, "OK MENUS=%d", cnt);
        return 0;
    }
    if (k68_stricmp(verb, "PICKMENU") == 0) {
        char s1[16], s2[16], s3[16]; const char *r1 = rest, *r2 = NULL, *r3 = NULL;
        rxs_split_cmd_pub(r1, s1, sizeof(s1), &r2);
        if (!s1[0]) { k68_strcpy(res, "ERR usage: PICKMENU <m> <it> [sub]"); return 10; }
        rxs_split_cmd_pub(r2 ? r2 : "", s2, sizeof(s2), &r3);
        if (!s2[0]) { k68_strcpy(res, "ERR usage: PICKMENU <m> <it> [sub]"); return 10; }
        char dmy[8]; const char *r4 = NULL;
        rxs_split_cmd_pub(r3 ? r3 : "", s3, sizeof(s3), &r4);
        (void)dmy; (void)r4;
        int mi = k68_atoi(s1), ii = k68_atoi(s2), si = s3[0] ? k68_atoi(s3) : -1;
        int rc = wb_desktop_trigger_menu(mi, ii, si);
        if (rc != 0) { k68_strcpy(res, "ERR menu item not found"); return 10; }
        k68_snprintf(res, rsz, "OK %d %d %d", mi, ii, si);
        return 0;
    }
    if (k68_stricmp(verb, "SHOWMENU") == 0) {
        int mi = rest[0] ? k68_atoi(rest) : -1;
        int rc = wb_desktop_show_menu(mi);
        if (rc != 0) { k68_strcpy(res, "ERR no menu strip"); return 10; }
        k68_snprintf(res, rsz, "OK SHOW=%d", mi);
        return 0;
    }
    if (k68_stricmp(verb, "FAULT") == 0) {
        int code = k68_atoi(rest);
        k68_snprintf(res, rsz, "Error %d", code);
        return 0;
    }
    return -1;
}

/* ==================== PREFS Port ==================== */
static int port_prefs(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud;
    char verb[32]; const char *rest;
    rxs_split_cmd_pub(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "STATUS") == 0 || k68_stricmp(verb, "INFO") == 0) {
        rx_theme_t th; rx_get_theme(&th);
        k68_snprintf(res, rsz, "STYLE=%d BEVEL=%d PATTERN=%d BG=%06X",
                     th.style, th.bevel, th.win_pattern, (unsigned)(th.palette[0] & 0xFFFFFFU));
        return 0;
    }
    if (k68_stricmp(verb, "LIST") == 0) {
        k68_snprintf(res, rsz, "AHI Downloads Font HighMem IControl Input Locale MIDI MUI Overscan Palette Pointer Printer ReAction Scanner ScreenMode Serial Sound Time WBPattern Workbench");
        return 0;
    }
    if (k68_stricmp(verb, "THEME") == 0 || k68_stricmp(verb, "PALETTE") == 0) {
        if (!rest[0]) {
            rx_theme_t th; rx_get_theme(&th);
            k68_snprintf(res, rsz, "STYLE=%d PATTERN=%d BG=%06X", th.style, th.win_pattern,
                         (unsigned)(th.palette[0] & 0xFFFFFFU));
            return 0;
        }
        if (rx_apply_theme_preset(rest)) {
            k68_snprintf(res, rsz, "OK %s", rest);
            return 0;
        }
        k68_strcpy(res, "ERR presets: OS32 MAGICWB RETRO13 DARK");
        return 10;
    }
    if (k68_stricmp(verb, "PATTERN") == 0) {
        rx_theme_t th; rx_get_theme(&th);
        th.win_pattern = k68_atoi(rest);
        rx_set_theme(&th);
        if (wb_desktop_is_running()) intuition_redraw_all();
        k68_snprintf(res, rsz, "OK PATTERN=%d", th.win_pattern);
        return 0;
    }
    if (k68_stricmp(verb, "OPEN") == 0 && rest[0]) {
        char path[96];
        k68_snprintf(path, sizeof(path), "SYS:Prefs/%s", rest);
        if (wb_desktop_is_running()) wb_desktop_open_file(path);
        k68_snprintf(res, rsz, "OK %s", path);
        return 0;
    }
    if (k68_stricmp(verb, "KEYMAP") == 0) {
        extern const struct KeyMap *keymap_load_by_name(const char *name);
        extern const char *keymap_current_name(void);
        if (!rest[0]) {
            k68_snprintf(res, rsz, "%s", keymap_current_name());
            return 0;
        }
        const struct KeyMap *km = keymap_load_by_name(rest);
        if (km) {
            k68_snprintf(res, rsz, "OK KEYMAP=%s", keymap_current_name());
            return 0;
        }
        k68_snprintf(res, rsz, "ERR keymap not found: %s", rest);
        return 10;
    }
    if (k68_stricmp(verb, "LOCALE") == 0) {
        extern void locale_set_default(const char *name);
        extern const char *locale_current_name(void);
        extern struct Locale *OpenLocale(const char *name);
        extern void CloseLocale(struct Locale *loc);
        if (!rest[0]) {
            k68_snprintf(res, rsz, "%s", locale_current_name());
            return 0;
        }
        locale_set_default(rest);
        struct Locale *loc = OpenLocale(rest);
        if (loc) {
            k68_snprintf(res, rsz, "OK LOCALE=%s LANG=%s DATE=%s",
                         loc->loc_LocaleName, loc->loc_LanguageName, loc->loc_DateFormat);
            CloseLocale(loc);
            return 0;
        }
        k68_snprintf(res, rsz, "OK LOCALE=%s", locale_current_name());
        return 0;
    }
    if (k68_stricmp(verb, "APPLY") == 0) {
        wb_desktop_apply_prefs();
        if (wb_desktop_is_running()) intuition_redraw_all();
        k68_strcpy(res, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_strcpy(res, "STATUS LIST THEME PALETTE PATTERN KEYMAP LOCALE OPEN APPLY HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown PREFS command: %s", verb);
    return 10;
}

/* ==================== COMMODITIES / EXCHANGE Port ==================== */
static int port_commodities(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud;
    char verb[32]; const char *rest;
    rxs_split_cmd_pub(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "LIST") == 0 || k68_stricmp(verb, "COUNT") == 0) {
        struct List bl;
        LONG n = CopyBrokerList(&bl);
        if (k68_stricmp(verb, "COUNT") == 0) {
            k68_snprintf(res, rsz, "%d", (int)n);
        } else {
            res[0] = '\0';
            for (struct Node *nd = bl.lh_Head; nd && nd->ln_Succ; nd = nd->ln_Succ) {
                const char *nm = nd->ln_Name ? nd->ln_Name : "";
                if (!nm[0]) continue;
                size_t cur = k68_strlen(res), add = k68_strlen(nm) + (cur ? 1U : 0U);
                if (cur + add + 1U >= rsz) break;
                if (cur) k68_strcat(res, " ");
                k68_strcat(res, nm);
            }
            if (!res[0]) k68_strcpy(res, "NONE");
        }
        FreeBrokerList(&bl);
        return 0;
    }
    if (k68_stricmp(verb, "STATUS") == 0 && rest[0]) {
        struct List bl;
        (void)CopyBrokerList(&bl);
        int found = 0;
        for (struct Node *nd = bl.lh_Head; nd && nd->ln_Succ; nd = nd->ln_Succ) {
            struct BrokerCopy *bc = (struct BrokerCopy *)nd;
            if (k68_stricmp(bc->bc_Name, rest) == 0) {
                k68_snprintf(res, rsz, "%s %s", bc->bc_Name,
                             (bc->bc_Flags & COF_ACTIVE) ? "ACTIVE" : "INACTIVE");
                found = 1; break;
            }
        }
        FreeBrokerList(&bl);
        if (!found) { k68_strcpy(res, "NOTFOUND"); return 5; }
        return 0;
    }
    if (k68_stricmp(verb, "ENABLE") == 0 && rest[0]) {
        LONG r = BrokerCommand(rest, CXCMD_ENABLE);
        k68_snprintf(res, rsz, "%s", r == 0 ? "OK" : "ERR"); return r == 0 ? 0 : 5;
    }
    if (k68_stricmp(verb, "DISABLE") == 0 && rest[0]) {
        LONG r = BrokerCommand(rest, CXCMD_DISABLE);
        k68_snprintf(res, rsz, "%s", r == 0 ? "OK" : "ERR"); return r == 0 ? 0 : 5;
    }
    if (k68_stricmp(verb, "REMOVE") == 0 && rest[0]) {
        LONG r = BrokerCommand(rest, CXCMD_KILL);
        k68_snprintf(res, rsz, "%s", r == 0 ? "OK" : "ERR"); return r == 0 ? 0 : 5;
    }
    if (k68_stricmp(verb, "SHOW") == 0 && rest[0]) {
        LONG r = BrokerCommand(rest, CXCMD_APPEAR);
        k68_snprintf(res, rsz, "%s", r == 0 ? "OK" : "ERR"); return r == 0 ? 0 : 5;
    }
    if (k68_stricmp(verb, "HIDE") == 0 && rest[0]) {
        LONG r = BrokerCommand(rest, CXCMD_DISAPPEAR);
        k68_snprintf(res, rsz, "%s", r == 0 ? "OK" : "ERR"); return r == 0 ? 0 : 5;
    }
    if (k68_stricmp(verb, "ENABLEALL") == 0 || k68_stricmp(verb, "DISABLEALL") == 0) {
        LONG cid = (k68_stricmp(verb, "ENABLEALL") == 0) ? CXCMD_ENABLE : CXCMD_DISABLE;
        struct List bl;
        LONG n = CopyBrokerList(&bl);
        for (struct Node *nd = bl.lh_Head; nd && nd->ln_Succ; nd = nd->ln_Succ) {
            if (nd->ln_Name) (void)BrokerCommand(nd->ln_Name, cid);
        }
        FreeBrokerList(&bl);
        k68_snprintf(res, rsz, "OK %d", (int)n);
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_strcpy(res, "LIST COUNT STATUS ENABLE DISABLE REMOVE SHOW HIDE ENABLEALL DISABLEALL HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown COMMODITIES command: %s", verb);
    return 10;
}

/* ==================== AUDIO Port (AHI + Klatt Narrator) ==================== */
static int port_audio(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud;
    char verb[32]; const char *rest;
    rxs_split_cmd_pub(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "STATUS") == 0) {
        k68_snprintf(res, rsz, "AHI=READY NARRATOR=KLATT RATE=%u", (unsigned)NARRATOR_SAMPLE_RATE);
        return 0;
    }
    if (k68_stricmp(verb, "BEEP") == 0) {
        DisplayBeep(NULL);
        k68_strcpy(res, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "SAY") == 0 && rest[0]) {
        int16_t *pcm = (int16_t *)k68_malloc(32000U * sizeof(int16_t));
        if (pcm) {
            ULONG n = narrator_synth_text(rest, 100, 100, FALSE, pcm, 32000U);
            if (n > 0U) narrator_play_pcm16(pcm, n, NARRATOR_SAMPLE_RATE);
            k68_free(pcm);
            k68_snprintf(res, rsz, "OK %u", (unsigned)n);
            return 0;
        }
        k68_strcpy(res, "ERR oom");
        return 20;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_strcpy(res, "STATUS BEEP SAY HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown AUDIO command: %s", verb);
    return 10;
}

/* ==================== MIDI Port (USB-MIDI / CAMD) ==================== */
static int port_midi(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud;
    char verb[32]; const char *rest;
    rxs_split_cmd_pub(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "STATUS") == 0) {
        midi_stats_t ms; midi_get_stats(&ms);
        k68_snprintf(res, rsz, "HW=%u THRU=%u TX=%u RX=%u",
                     (unsigned)ms.hw_present, (unsigned)ms.thru_on,
                     (unsigned)ms.tx_packets, (unsigned)ms.rx_packets);
        return 0;
    }
    if (k68_stricmp(verb, "PORTS") == 0) {
        k68_strcpy(res, "usbmidi.out usbmidi.in camd.thru");
        return 0;
    }
    if (k68_stricmp(verb, "THRU") == 0) {
        midi_prefs_t mp; midi_prefs_get(&mp);
        if (rest[0]) {
            mp.thru_enable = (uint8_t)((k68_stricmp(rest, "ON") == 0 || k68_stricmp(rest, "1") == 0) ? 1 : 0);
            midi_prefs_set(&mp);
        }
        k68_strcpy(res, mp.thru_enable ? "ON" : "OFF");
        return 0;
    }
    if (k68_stricmp(verb, "NOTEON") == 0 || k68_stricmp(verb, "NOTEOFF") == 0) {
        int is_on = (k68_stricmp(verb, "NOTEON") == 0);
        char s1[16], s2[16]; const char *r2, *r3;
        rxs_split_cmd_pub(rest, s1, sizeof(s1), &r2);
        rxs_split_cmd_pub(r2, s2, sizeof(s2), &r3);
        uint8_t ch = (uint8_t)(k68_atoi(s1) & 0x0F);
        uint8_t note = (uint8_t)(k68_atoi(s2) & 0x7F);
        uint8_t vel = (uint8_t)(is_on ? (r3[0] ? (k68_atoi(r3) & 0x7F) : 100) : 0);
        uint32_t pkt = usb_midi_pack_msg(0, (uint8_t)((is_on ? 0x90 : 0x80) | ch), note, vel);
        (void)midi_usb_send_packet(pkt);
        k68_snprintf(res, rsz, "OK %08X", (unsigned)pkt);
        return 0;
    }
    if (k68_stricmp(verb, "PANIC") == 0) {
        for (uint8_t ch = 0; ch < 16; ch++) {
            (void)midi_usb_send_packet(usb_midi_pack_msg(0, (uint8_t)(0xB0 | ch), 123, 0));
        }
        k68_strcpy(res, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "PLAY") == 0 && rest[0]) {
        uint8_t *buf = (uint8_t *)k68_malloc(32768U);
        if (!buf) { k68_strcpy(res, "ERR oom"); return 20; }
        uint32_t sz = 0, ev = 0;
        if (vfs_read_all(rest, buf, 32768U, &sz) != 0) {
            k68_free(buf);
            k68_strcpy(res, "ERR file not found");
            return 10;
        }
        int rc = midi_play_smf_to_usb(buf, sz, 0, &ev);
        k68_free(buf);
        k68_snprintf(res, rsz, "OK %u", (unsigned)ev);
        return rc == 0 ? 0 : 10;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_strcpy(res, "STATUS PORTS THRU NOTEON NOTEOFF PANIC PLAY HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown MIDI command: %s", verb);
    return 10;
}

/* ==================== SCANNER Port (Canon / HP / Epson) ==================== */
static int port_scanner(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud;
    char verb[32]; const char *rest;
    rxs_split_cmd_pub(cmd, verb, sizeof(verb), &rest);
    scan_prefs_t sp; scan_prefs_get(&sp);
    if (k68_stricmp(verb, "STATUS") == 0) {
        k68_snprintf(res, rsz, "DRV=%s TRANS=%s MODE=%s DPI=%u",
                     scan_driver_name(sp.driver_id),
                     scan_transport_name(sp.transport),
                     scan_mode_name(sp.color_mode),
                     (unsigned)sp.dpi);
        return 0;
    }
    if (k68_stricmp(verb, "DEVICES") == 0) {
        k68_strcpy(res, "EPSON-ESCI EPSON-ESCL HP-SCL HP-ESCL CANON-PIXMA CANON-ESCL");
        return 0;
    }
    if (k68_stricmp(verb, "SELECT") == 0 && rest[0]) {
        if (k68_stricmp(rest, "EPSON") == 0) sp.driver_id = SCAN_DRV_EPSON_ESCI;
        else if (k68_stricmp(rest, "HP") == 0) sp.driver_id = SCAN_DRV_HP_SCL;
        else if (k68_stricmp(rest, "CANON") == 0) sp.driver_id = SCAN_DRV_CANON_PIXMA;
        scan_prefs_set(&sp);
        k68_snprintf(res, rsz, "OK %s", scan_driver_name(sp.driver_id));
        return 0;
    }
    if (k68_stricmp(verb, "MODE") == 0 && rest[0]) {
        if (k68_stricmp(rest, "BW") == 0) sp.color_mode = SCAN_MODE_BW;
        else if (k68_stricmp(rest, "GRAY") == 0) sp.color_mode = SCAN_MODE_GRAY;
        else sp.color_mode = SCAN_MODE_COLOR;
        scan_prefs_set(&sp);
        k68_snprintf(res, rsz, "OK %s", scan_mode_name(sp.color_mode));
        return 0;
    }
    if (k68_stricmp(verb, "DPI") == 0 && rest[0]) {
        int d = k68_atoi(rest);
        if (d < 75) d = 75;
        if (d > 600) d = 600;
        sp.dpi = (uint16_t)d;
        scan_prefs_set(&sp);
        k68_snprintf(res, rsz, "OK %u", (unsigned)sp.dpi);
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_strcpy(res, "STATUS DEVICES SELECT MODE DPI HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown SCANNER command: %s", verb);
    return 10;
}

/* ==================== HIGHMEM Port (2 GiB Banks + RAD) ==================== */
static int port_highmem(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud;
    char verb[32]; const char *rest;
    rxs_split_cmd_pub(cmd, verb, sizeof(verb), &rest);
    k68_hmem_info_t hi; k68_hmem_get_info(&hi);
    if (k68_stricmp(verb, "INFO") == 0 || k68_stricmp(verb, "STATUS") == 0) {
        k68_snprintf(res, rsz, "PRESENT=%u TOTAL=%uMiB FREE=%uMiB BANKS=%u CUR=%u RAD=%u",
                     hi.present ? 1U : 0U,
                     (unsigned)(hi.total_bytes / (1024ULL * 1024ULL)),
                     (unsigned)(hi.free_bytes / (1024ULL * 1024ULL)),
                     (unsigned)hi.bank_count, (unsigned)hi.bank_sel, (unsigned)hi.rad_count);
        return 0;
    }
    if (k68_stricmp(verb, "BANKS") == 0) {
        k68_snprintf(res, rsz, "%u", (unsigned)k68_hmem_bank_count());
        return 0;
    }
    if (k68_stricmp(verb, "BANK") == 0 && rest[0]) {
        uint32_t b = (uint32_t)k68_atoi(rest);
        int rc = k68_hmem_select_bank(b);
        k68_snprintf(res, rsz, "%s %u", rc == 0 ? "OK" : "ERR", (unsigned)k68_hmem_current_bank());
        return rc == 0 ? 0 : 10;
    }
    if (k68_stricmp(verb, "RADLIST") == 0) {
        int n = hmem_rad_count();
        res[0] = '\0';
        for (int i = 0; i < n; i++) {
            k68_rad_info_t ri;
            if (hmem_rad_get(i, &ri) == 0) {
                char ent[64];
                k68_snprintf(ent, sizeof(ent), "%s(%uMiB)", ri.dev, (unsigned)ri.mib);
                if (res[0] && k68_strlen(res) + 1U < rsz) k68_strcat(res, " ");
                if (k68_strlen(res) + k68_strlen(ent) + 1U < rsz) k68_strcat(res, ent);
            }
        }
        if (!res[0]) k68_strcpy(res, "NONE");
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_strcpy(res, "INFO STATUS BANKS BANK RADLIST HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown HIGHMEM command: %s", verb);
    return 10;
}

/* ==================== GDRIVE Port ==================== */
static int port_gdrive(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud;
    char verb[32]; const char *rest;
    rxs_split_cmd_pub(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "STATUS") == 0 || k68_stricmp(verb, "INFO") == 0) {
        fs_stat_t st;
        int ok = (vfs_stat("GDRIVE:", &st) == 0);
        k68_snprintf(res, rsz, "%s", ok ? "MOUNTED" : "UNMOUNTED");
        return 0;
    }
    if (k68_stricmp(verb, "LIST") == 0) {
        fs_dirent_t ents[16];
        int n = vfs_readdir(rest[0] ? rest : "GDRIVE:", ents, 16);
        res[0] = '\0';
        for (int i = 0; i < n; i++) {
            if (k68_strcmp(ents[i].name, ".") == 0 || k68_strcmp(ents[i].name, "..") == 0) continue;
            if (res[0] && k68_strlen(res) + 1U < rsz) k68_strcat(res, " ");
            if (k68_strlen(res) + k68_strlen(ents[i].name) + 1U < rsz) k68_strcat(res, ents[i].name);
        }
        if (!res[0]) k68_strcpy(res, "EMPTY");
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_strcpy(res, "STATUS INFO LIST HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown GDRIVE command: %s", verb);
    return 10;
}

/* ==================== DATATYPES Port (113-format registry) ==================== */
static int port_datatypes(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud;
    char verb[32]; const char *rest;
    rxs_split_cmd_pub(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "COUNT") == 0) {
        k68_snprintf(res, rsz, "%d", datatypes_count());
        return 0;
    }
    if (k68_stricmp(verb, "LIST") == 0) {
        int n = datatypes_count();
        res[0] = '\0';
        for (int i = 0; i < n; i++) {
            const struct DataType *dt = datatypes_get(i);
            if (!dt) continue;
            const char *bn = dt->dtn_Header.dth_BaseName;
            size_t cur = k68_strlen(res), add = k68_strlen(bn) + (cur ? 1U : 0U);
            if (cur + add + 1U >= rsz) break;
            if (cur) k68_strcat(res, " ");
            k68_strcat(res, bn);
        }
        return 0;
    }
    if ((k68_stricmp(verb, "IDENTIFY") == 0 || k68_stricmp(verb, "INFO") == 0) && rest[0]) {
        struct DataType *dt = ObtainDataTypeA(DTST_FILE, (APTR)rest, NULL);
        if (!dt) { k68_strcpy(res, "UNKNOWN"); return 5; }
        k68_snprintf(res, rsz, "%s (%s)", dt->dtn_Header.dth_Name, dt->dtn_Header.dth_BaseName);
        ReleaseDataType(dt);
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_strcpy(res, "COUNT LIST IDENTIFY INFO HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown DATATYPES command: %s", verb);
    return 10;
}

/* ==================== NET Port ==================== */
static int port_net(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud;
    char verb[32]; const char *rest;
    rxs_split_cmd_pub(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "STATUS") == 0 || k68_stricmp(verb, "INFO") == 0) {
        k68_net_info_t ni;
        net_get_info(&ni);
        uint32_t ip = ni.ip_be;
        k68_snprintf(res, rsz, "PRESENT=%d LINK=%d IP=%u.%u.%u.%u TX=%u RX=%u",
                     ni.present ? 1 : 0, ni.link_up ? 1 : 0,
                     (unsigned)((ip >> 24) & 255U), (unsigned)((ip >> 16) & 255U),
                     (unsigned)((ip >> 8) & 255U), (unsigned)(ip & 255U),
                     (unsigned)ni.tx_pkts, (unsigned)ni.rx_pkts);
        return 0;
    }
    if (k68_stricmp(verb, "RESOLVE") == 0 && rest[0]) {
        uint32_t ip = 0;
        if (net_dns_resolve(rest, &ip) == 0) {
            k68_snprintf(res, rsz, "%u.%u.%u.%u",
                         (unsigned)((ip >> 24) & 255U), (unsigned)((ip >> 16) & 255U),
                         (unsigned)((ip >> 8) & 255U), (unsigned)(ip & 255U));
            return 0;
        }
        k68_strcpy(res, "ERR resolve failed");
        return 10;
    }
    if (k68_stricmp(verb, "PING") == 0 && rest[0]) {
        uint32_t ip = bsd_inet_addr(rest);
        if (ip == 0U || ip == 0xFFFFFFFFU) {
            if (net_dns_resolve(rest, &ip) != 0) {
                k68_strcpy(res, "ERR resolve failed");
                return 10;
            }
        }
        uint32_t rtt = 0;
        if (net_ping(ip, 1, 1500, &rtt) == 0) {
            k68_snprintf(res, rsz, "OK %u ms", (unsigned)rtt);
            return 0;
        }
        k68_strcpy(res, "ERR timeout");
        return 5;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_strcpy(res, "STATUS INFO RESOLVE PING HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown NET command: %s", verb);
    return 10;
}

/* ==================== CLOCK.1 Port ==================== */
static int port_clock(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud;
    char verb[32]; const char *rest;
    rxs_split_cmd_pub(cmd, verb, sizeof(verb), &rest);
    uint32_t now = k68_rtc_now_sec();
    if (k68_stricmp(verb, "TIMESTAMP") == 0) {
        k68_snprintf(res, rsz, "%u", (unsigned)now);
        return 0;
    }
    if (k68_stricmp(verb, "TIME") == 0) {
        uint32_t sec = now % 86400U;
        k68_snprintf(res, rsz, "%02u:%02u:%02u",
                     (unsigned)(sec / 3600U), (unsigned)((sec / 60U) % 60U), (unsigned)(sec % 60U));
        return 0;
    }
    if (k68_stricmp(verb, "DATE") == 0) {
        int64_t z = (int64_t)(now / 86400U) + 719468;
        int64_t era = (z >= 0 ? z : z - 146096) / 146097;
        uint64_t doe = (uint64_t)(z - era * 146097);
        uint64_t yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
        int64_t y = (int64_t)yoe + era * 400;
        uint64_t doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
        uint64_t mp = (5U * doy + 2U) / 153U;
        uint64_t d = doy - (153U * mp + 2U) / 5U + 1U;
        uint64_t m = mp < 10U ? mp + 3U : mp - 9U;
        if (m <= 2U) y += 1;
        k68_snprintf(res, rsz, "%04d-%02d-%02d", (int)y, (int)m, (int)d);
        return 0;
    }
    if (k68_stricmp(verb, "OPEN") == 0) {
        if (wb_desktop_is_running()) wb_app_clock();
        k68_strcpy(res, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_strcpy(res, "TIME DATE TIMESTAMP OPEN HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown CLOCK command: %s", verb);
    return 10;
}

/* ==================== STORAGE Port ==================== */
static int port_storage(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud;
    char verb[32]; const char *rest;
    rxs_split_cmd_pub(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "VOLUMES") == 0) {
        int nm = vfs_mount_count();
        res[0] = '\0';
        for (int i = 0; i < nm; i++) {
            k68_mount_t *m = vfs_get_mount(i);
            if (!m || !m->dev_name[0]) continue;
            if (res[0] && k68_strlen(res) + 1U < rsz) k68_strcat(res, " ");
            if (k68_strlen(res) + k68_strlen(m->dev_name) + 1U < rsz) k68_strcat(res, m->dev_name);
        }
        if (!res[0]) k68_strcpy(res, "NONE");
        return 0;
    }
    if (k68_stricmp(verb, "ASSIGNS") == 0) {
        k68_assign_t asg[16];
        int na = vfs_assign_list(asg, 16);
        res[0] = '\0';
        for (int i = 0; i < na; i++) {
            if (!asg[i].name[0]) continue;
            if (res[0] && k68_strlen(res) + 1U < rsz) k68_strcat(res, " ");
            if (k68_strlen(res) + k68_strlen(asg[i].name) + 1U < rsz) k68_strcat(res, asg[i].name);
        }
        if (!res[0]) k68_strcpy(res, "NONE");
        return 0;
    }
    if (k68_stricmp(verb, "INFO") == 0 || k68_stricmp(verb, "STATUS") == 0) {
        k68_assign_t asg[16];
        int na = vfs_assign_list(asg, 16);
        int nm = vfs_mount_count();
        k68_snprintf(res, rsz, "VOLUMES=%d ASSIGNS=%d", nm, na);
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_strcpy(res, "VOLUMES ASSIGNS INFO STATUS HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown STORAGE command: %s", verb);
    return 10;
}

void arexx_register_system_ports(void) {
    arexx_register_port("PREFS",       port_prefs,       NULL);
    arexx_register_port("COMMODITIES", port_commodities, NULL);
    arexx_register_port("EXCHANGE",    port_commodities, NULL);
    arexx_register_port("AUDIO",       port_audio,       NULL);
    arexx_register_port("MIDI",        port_midi,        NULL);
    arexx_register_port("SCANNER",     port_scanner,     NULL);
    arexx_register_port("HIGHMEM",     port_highmem,     NULL);
    arexx_register_port("GDRIVE",      port_gdrive,      NULL);
    arexx_register_port("DATATYPES",   port_datatypes,   NULL);
    arexx_register_port("NET",         port_net,         NULL);
    arexx_register_port("CLOCK.1",     port_clock,       NULL);
    arexx_register_port("STORAGE",     port_storage,     NULL);
}
