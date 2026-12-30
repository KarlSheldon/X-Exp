#include "wb_port.h"
#include "k68_kernel.h"
#include "workbench_apps.h"
#include "libraries/gadtools.h"
#include "intuition/intuition.h"

/* AmI x64 Internet & AmigaWeb Preferences (SYS:Prefs/Internet)
 *   - Browser User-Agent spoofing: AmigaWeb 2.1 / Chrome 131 / Firefox 133 / Edge 131
 *   - Search engine, JS engine, Home URL
 *   - HTTP/2, Full CA / Insecure TLS, Cache, Low-Memory profile
 *   - Internet stack: HTTP Proxy, Primary DNS, Connect/Transfer Timeouts
 *   - Persists ENVARC:Sys/internet.ini (read by AmigaWeb & stack tools)
 */

#define NET_INTERNET_INI   "ENVARC:Sys/internet.ini"
#define NET_AMIGAWEB_INI   "ENVARC:Sys/amigaweb.ini"

static const char *g_ip_ua_labels[4] = {
    "AmigaWeb 2.1 (Native)",
    "Google Chrome 131",
    "Mozilla Firefox 133",
    "Microsoft Edge 131"
};
static const char *g_ip_ua_keys[4] = { "AmigaWeb", "Chrome", "Firefox", "Edge" };
static const char *g_ip_ua_strings[4] = {
    "AmigaWeb/2.1 (AmI x64 v0.7; MC68060)",
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) ... Chrome/131.0.0.0 Safari/537.36",
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:133.0) Gecko/20100101 Firefox/133.0",
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) ... Chrome/131.0 ... Edg/131.0.0.0"
};

static const char *g_ip_search_labels[4] = { "Google", "DuckDuckGo", "Aminet", "Wikipedia" };
static const char *g_ip_js_labels[3]     = { "QuickJS-NG (ES2023)", "MuJS (AmiJS)", "Disabled" };
static const char *g_ip_js_keys[3]       = { "qjs", "mujs", "off" };

typedef struct {
    struct Gadget *glist;
    struct Gadget *g_ua, *g_search, *g_js;
    struct Gadget *g_home, *g_proxy, *g_dns, *g_cto, *g_xto;
    uint32_t ua_idx;
    uint32_t search_idx;
    uint32_t js_idx;
    uint32_t http2;
    uint32_t full_ca;
    uint32_t insecure_tls;
    uint32_t no_cache;
    uint32_t low_mem;
    char home_url[160];
    char proxy_url[160];
    char dns_srv[64];
    char conn_to[16];
    char xfer_to[16];
    char status[112];
} ip_st_t;

static void ip_defaults(ip_st_t *st) {
    st->ua_idx = 0;
    st->search_idx = 0;
    st->js_idx = 0;
    st->http2 = 0;
    st->full_ca = 0;
    st->insecure_tls = 0;
    st->no_cache = 0;
    st->low_mem = 0;
    wb_strcpy(st->home_url, "https://www.google.com/");
    st->proxy_url[0] = '\0';
    wb_strcpy(st->dns_srv, "10.0.2.3");
    wb_strcpy(st->conn_to, "15");
    wb_strcpy(st->xfer_to, "45");
}

static void ip_read_fields(ip_st_t *st) {
    if (st->g_home && st->g_home->SpecialInfo) {
        wb_strncpy(st->home_url, (const char *)((struct StringInfo *)st->g_home->SpecialInfo)->Buffer, sizeof(st->home_url) - 1);
    }
    if (st->g_proxy && st->g_proxy->SpecialInfo) {
        wb_strncpy(st->proxy_url, (const char *)((struct StringInfo *)st->g_proxy->SpecialInfo)->Buffer, sizeof(st->proxy_url) - 1);
    }
    if (st->g_dns && st->g_dns->SpecialInfo) {
        wb_strncpy(st->dns_srv, (const char *)((struct StringInfo *)st->g_dns->SpecialInfo)->Buffer, sizeof(st->dns_srv) - 1);
    }
    if (st->g_cto && st->g_cto->SpecialInfo) {
        wb_strncpy(st->conn_to, (const char *)((struct StringInfo *)st->g_cto->SpecialInfo)->Buffer, sizeof(st->conn_to) - 1);
    }
    if (st->g_xto && st->g_xto->SpecialInfo) {
        wb_strncpy(st->xfer_to, (const char *)((struct StringInfo *)st->g_xto->SpecialInfo)->Buffer, sizeof(st->xfer_to) - 1);
    }
}

static void ip_ini_load(ip_st_t *st) {
    UBYTE *buf = NULL;
    ULONG sz = 0;
    if (wb_file_read_all(NET_INTERNET_INI, &buf, &sz) != 0 || !buf) return;
    char *p = (char *)buf;
    while (*p) {
        char *eol = p;
        while (*eol && *eol != '\n' && *eol != '\r') eol++;
        char saved = *eol; *eol = '\0';
        if (wb_strncmp(p, "USER_AGENT=", 11) == 0) {
            const char *v = p + 11;
            for (int i = 0; i < 4; i++) {
                if (wb_stricmp(v, g_ip_ua_keys[i]) == 0 || (v[0] == '0' + i && v[1] == '\0')) {
                    st->ua_idx = (uint32_t)i;
                    break;
                }
            }
        } else if (wb_strncmp(p, "SEARCH_ENGINE=", 14) == 0) {
            for (int i = 0; i < 4; i++) {
                if (wb_stricmp(p + 14, g_ip_search_labels[i]) == 0) { st->search_idx = (uint32_t)i; break; }
            }
        } else if (wb_strncmp(p, "JS_ENGINE=", 10) == 0) {
            if (wb_stricmp(p + 10, "mujs") == 0) st->js_idx = 1;
            else if (wb_stricmp(p + 10, "off") == 0) st->js_idx = 2;
            else st->js_idx = 0;
        } else if (wb_strncmp(p, "HOME_URL=", 9) == 0 && p[9]) {
            wb_strncpy(st->home_url, p + 9, sizeof(st->home_url) - 1);
        } else if (wb_strncmp(p, "PROXY=", 6) == 0) {
            wb_strncpy(st->proxy_url, p + 6, sizeof(st->proxy_url) - 1);
        } else if (wb_strncmp(p, "DNS=", 4) == 0 && p[4]) {
            wb_strncpy(st->dns_srv, p + 4, sizeof(st->dns_srv) - 1);
        } else if (wb_strncmp(p, "CONNECT_TIMEOUT=", 16) == 0 && p[16]) {
            wb_strncpy(st->conn_to, p + 16, sizeof(st->conn_to) - 1);
        } else if (wb_strncmp(p, "TIMEOUT=", 8) == 0 && p[8]) {
            wb_strncpy(st->xfer_to, p + 8, sizeof(st->xfer_to) - 1);
        } else if (wb_strncmp(p, "HTTP2=", 6) == 0) {
            st->http2 = (p[6] == '1') ? 1U : 0U;
        } else if (wb_strncmp(p, "FULL_CA=", 8) == 0) {
            st->full_ca = (p[8] == '1') ? 1U : 0U;
        } else if (wb_strncmp(p, "INSECURE_TLS=", 13) == 0) {
            st->insecure_tls = (p[13] == '1') ? 1U : 0U;
        } else if (wb_strncmp(p, "NO_CACHE=", 9) == 0) {
            st->no_cache = (p[9] == '1') ? 1U : 0U;
        } else if (wb_strncmp(p, "LOW_MEM=", 8) == 0) {
            st->low_mem = (p[8] == '1') ? 1U : 0U;
        }
        *eol = saved;
        p = eol;
        while (*p == '\n' || *p == '\r') p++;
    }
    wb_free(buf);
}

static void ip_ini_save(ip_st_t *st) {
    ip_read_fields(st);
    int cto = wb_atoi(st->conn_to); if (cto < 2) cto = 8; if (cto > 60) cto = 60;
    int xto = wb_atoi(st->xfer_to); if (xto < 5) xto = 20; if (xto > 120) xto = 120;
    if (!st->home_url[0]) wb_strcpy(st->home_url, "https://www.google.com/");
    char out[1024];
    int n = wb_snprintf(out, sizeof(out),
        "USER_AGENT=%s\n"
        "SEARCH_ENGINE=%s\n"
        "JS_ENGINE=%s\n"
        "HOME_URL=%s\n"
        "HTTP2=%u\n"
        "FULL_CA=%u\n"
        "INSECURE_TLS=%u\n"
        "NO_CACHE=%u\n"
        "LOW_MEM=%u\n"
        "PROXY=%s\n"
        "DNS=%s\n"
        "CONNECT_TIMEOUT=%d\n"
        "TIMEOUT=%d\n",
        g_ip_ua_keys[st->ua_idx & 3U],
        g_ip_search_labels[st->search_idx & 3U],
        g_ip_js_keys[st->js_idx % 3U],
        st->home_url,
        st->http2 ? 1U : 0U,
        st->full_ca ? 1U : 0U,
        st->insecure_tls ? 1U : 0U,
        st->no_cache ? 1U : 0U,
        st->low_mem ? 1U : 0U,
        st->proxy_url,
        st->dns_srv,
        cto, xto);
    if (n > 0) (void)wb_file_write_all(NET_INTERNET_INI, out, (ULONG)n);

    char aw[256];
    int an = wb_snprintf(aw, sizeof(aw), "SEARCH_ENGINE=%s\nZOOM=100\nUSER_AGENT=%s\n",
                         g_ip_search_labels[st->search_idx & 3U],
                         g_ip_ua_keys[st->ua_idx & 3U]);
    if (an > 0) (void)wb_file_write_all(NET_AMIGAWEB_INI, aw, (ULONG)an);

    if (st->dns_srv[0]) {
        char rc[128];
        int rn = wb_snprintf(rc, sizeof(rc), "nameserver %s\n", st->dns_srv);
        if (rn > 0) (void)wb_file_write_all("/etc/resolv.conf", rc, (ULONG)rn);
    }
}

/* Note: rp y=0 is below the 20px Intuition titlebar; NewGadget ng_TopEdge is window-relative */
static void ip_draw(struct Window *w, struct RastPort *rp) {
    ip_st_t *st = (ip_st_t *)w->UserData;
    if (!st) return;
    gfx_fill_rect_argb(rp, 0, 0, w->Width, w->Height, 0xFFBBBBBB);

    /* Header banner (rp y=6..52) */
    gfx_fill_rect_argb(rp, 12, 6, w->Width - 24, 48, 0xFF141B24);
    gfx_draw_bevel(rp, 12, 6, w->Width - 24, 48, TRUE, 0xFF555555, 0xFF111111);
    gfx_draw_text_argb(rp, 20, 24, "Internet & AmigaWeb Preferences", -1, 0xFF58A6FF, 0, FALSE);
    gfx_draw_text_argb(rp, 20, 42, "User-Agent spoofing (Chrome/Firefox/Edge), Search, TLS, HTTP/2, Proxy & DNS.", -1, 0xFFC9D1D9, 0, FALSE);

    /* Section 1 labels (aligned to ng_TopEdge - 20) */
    gfx_draw_text_argb(rp, 16, 70,  "AmigaWeb Browser Identity & Engine", -1, 0xFF0A3069, 0, FALSE);
    gfx_draw_text_argb(rp, 16, 94,  "Report Browser As:", -1, 0xFF111111, 0, FALSE);
    gfx_draw_text_argb(rp, 16, 122, "Search Engine:",     -1, 0xFF111111, 0, FALSE);
    gfx_draw_text_argb(rp, 16, 150, "JS Engine:",         -1, 0xFF111111, 0, FALSE);
    gfx_draw_text_argb(rp, 16, 178, "Home Page URL:",     -1, 0xFF111111, 0, FALSE);

    /* Live UA preview box */
    gfx_fill_rect_argb(rp, 16, 194, w->Width - 32, 22, 0xFF20242A);
    gfx_draw_bevel(rp, 16, 194, w->Width - 32, 22, TRUE, 0xFF555555, 0xFF111111);
    gfx_draw_text_argb(rp, 22, 209, g_ip_ua_strings[st->ua_idx & 3U], -1, 0xFF3FB950, 0, FALSE);

    /* Section 2 */
    gfx_fill_rect_argb(rp, 14, 226, w->Width - 28, 2, 0xFF777777);
    gfx_draw_text_argb(rp, 16, 242, "Protocol, TLS & Cache Options", -1, 0xFF0A3069, 0, FALSE);

    /* Section 3 */
    gfx_fill_rect_argb(rp, 14, 304, w->Width - 28, 2, 0xFF777777);
    gfx_draw_text_argb(rp, 16, 320, "Internet Stack (Proxy, DNS & Timeouts)", -1, 0xFF0A3069, 0, FALSE);
    gfx_draw_text_argb(rp, 16, 344, "HTTP Proxy URL:", -1, 0xFF111111, 0, FALSE);
    gfx_draw_text_argb(rp, 16, 372, "Primary DNS:",    -1, 0xFF111111, 0, FALSE);
    gfx_draw_text_argb(rp, 308, 372, "Conn/Xfer (s):", -1, 0xFF111111, 0, FALSE);

    /* Status bar */
    gfx_fill_rect_argb(rp, 12, 392, w->Width - 24, 22, 0xFF20242A);
    gfx_draw_text_argb(rp, 18, 407, st->status, -1, 0xFFE6EDF3, 0, FALSE);
}

static void ip_close(struct Window *w) {
    ip_st_t *st = (ip_st_t *)w->UserData;
    if (st) { FreeGadgets(st->glist); wb_free(st); w->UserData = NULL; }
    CloseWindow(w);
}

static void ip_ev(struct Window *w, struct IntuiMessage *im) {
    ip_st_t *st = (ip_st_t *)w->UserData;
    if (!st || !im) return;
    if (im->Class == IDCMP_CLOSEWINDOW) { ip_close(w); return; }
    if (im->Class == IDCMP_GADGETUP && im->IAddress) {
        UWORD gid = ((struct Gadget *)im->IAddress)->GadgetID;
        if (gid == 1) {
            st->ua_idx = (st->ua_idx + 1U) % 4U;
            struct TagItem t[] = { { GTCY_Active, st->ua_idx }, { TAG_DONE, 0 } };
            GT_SetGadgetAttrsA(st->g_ua, w, NULL, t);
            wb_snprintf(st->status, sizeof(st->status), "User-Agent -> %s", g_ip_ua_labels[st->ua_idx]);
        } else if (gid == 2) {
            st->search_idx = (st->search_idx + 1U) % 4U;
            struct TagItem t[] = { { GTCY_Active, st->search_idx }, { TAG_DONE, 0 } };
            GT_SetGadgetAttrsA(st->g_search, w, NULL, t);
            wb_snprintf(st->status, sizeof(st->status), "Search engine -> %s", g_ip_search_labels[st->search_idx]);
        } else if (gid == 3) {
            st->js_idx = (st->js_idx + 1U) % 3U;
            struct TagItem t[] = { { GTCY_Active, st->js_idx }, { TAG_DONE, 0 } };
            GT_SetGadgetAttrsA(st->g_js, w, NULL, t);
            wb_snprintf(st->status, sizeof(st->status), "JS engine -> %s", g_ip_js_labels[st->js_idx]);
        } else if (gid == 10) { st->http2 ^= 1U; wb_snprintf(st->status, sizeof(st->status), "HTTP/2 %s.", st->http2 ? "enabled" : "disabled"); }
        else if (gid == 11)   { st->full_ca ^= 1U; wb_snprintf(st->status, sizeof(st->status), "Full CA bundle %s.", st->full_ca ? "enabled" : "fast bundle"); }
        else if (gid == 12)   { st->insecure_tls ^= 1U; wb_snprintf(st->status, sizeof(st->status), "Insecure TLS %s.", st->insecure_tls ? "ALLOWED" : "strict verify"); }
        else if (gid == 13)   { st->no_cache ^= 1U; wb_snprintf(st->status, sizeof(st->status), "HTTP cache %s.", st->no_cache ? "DISABLED" : "enabled"); }
        else if (gid == 14)   { st->low_mem ^= 1U; wb_snprintf(st->status, sizeof(st->status), "Low-memory profile %s.", st->low_mem ? "ON" : "OFF"); }
        else if (gid == 30)   { ip_ini_save(st); ip_close(w); return; }
        else if (gid == 31)   { ip_ini_save(st); wb_snprintf(st->status, sizeof(st->status), "Saved ENVARC:Sys/internet.ini."); }
        else if (gid == 32)   { ip_ini_save(st); wb_app_amigaweb(NULL); ip_close(w); return; }
        else if (gid == 33)   { ip_close(w); return; }
        intuition_redraw_window(w);
    }
}

void wb_app_prefs_internet(void) {
    ip_st_t *st = (ip_st_t *)wb_zalloc(sizeof(ip_st_t));
    if (!st) return;
    ip_defaults(st);
    ip_ini_load(st);
    wb_strcpy(st->status, "Saves ENVARC:Sys/internet.ini (AmigaWeb & stack settings).");

    struct Gadget *glist = NULL, *g = CreateContext(&glist);

    struct NewGadget nua = { 170, 99, 360, 22, NULL, NULL, 1, 0, NULL, NULL };
    struct TagItem tua[] = { { GTCY_Labels, (IPTR)g_ip_ua_labels }, { GTCY_Active, st->ua_idx }, { TAG_DONE, 0 } };
    st->g_ua = g = CreateGadgetA(CYCLE_KIND, g, &nua, tua);

    struct NewGadget nse = { 170, 127, 360, 22, NULL, NULL, 2, 0, NULL, NULL };
    struct TagItem tse[] = { { GTCY_Labels, (IPTR)g_ip_search_labels }, { GTCY_Active, st->search_idx }, { TAG_DONE, 0 } };
    st->g_search = g = CreateGadgetA(CYCLE_KIND, g, &nse, tse);

    struct NewGadget njs = { 170, 155, 360, 22, NULL, NULL, 3, 0, NULL, NULL };
    struct TagItem tjs[] = { { GTCY_Labels, (IPTR)g_ip_js_labels }, { GTCY_Active, st->js_idx }, { TAG_DONE, 0 } };
    st->g_js = g = CreateGadgetA(CYCLE_KIND, g, &njs, tjs);

    struct NewGadget nho = { 170, 183, 418, 22, NULL, NULL, 4, 0, NULL, NULL };
    struct TagItem tho[] = { { GTST_String, (IPTR)st->home_url }, { GTST_MaxChars, 159 }, { TAG_DONE, 0 } };
    st->g_home = g = CreateGadgetA(STRING_KIND, g, &nho, tho);

    /* Protocol, TLS & Cache checkboxes */
    struct NewGadget nc0 = { 16,  270, 18, 16, (STRPTR)"Prefer HTTP/2 (ALPN)", NULL, 10, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tc0[] = { { GTCB_Checked, st->http2 }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &nc0, tc0);

    struct NewGadget nc1 = { 216, 270, 18, 16, (STRPTR)"Use Full CA Bundle", NULL, 11, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tc1[] = { { GTCB_Checked, st->full_ca }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &nc1, tc1);

    struct NewGadget nc2 = { 406, 270, 18, 16, (STRPTR)"Allow Insecure TLS", NULL, 12, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tc2[] = { { GTCB_Checked, st->insecure_tls }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &nc2, tc2);

    struct NewGadget nc3 = { 16,  294, 18, 16, (STRPTR)"Disable HTTP Cache", NULL, 13, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tc3[] = { { GTCB_Checked, st->no_cache }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &nc3, tc3);

    struct NewGadget nc4 = { 216, 294, 18, 16, (STRPTR)"Low-Memory Profile", NULL, 14, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tc4[] = { { GTCB_Checked, st->low_mem }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &nc4, tc4);

    /* Stack settings */
    struct NewGadget npr = { 170, 349, 418, 22, NULL, NULL, 20, 0, NULL, NULL };
    struct TagItem tpr[] = { { GTST_String, (IPTR)st->proxy_url }, { GTST_MaxChars, 159 }, { TAG_DONE, 0 } };
    st->g_proxy = g = CreateGadgetA(STRING_KIND, g, &npr, tpr);

    struct NewGadget ndn = { 170, 377, 126, 22, NULL, NULL, 21, 0, NULL, NULL };
    struct TagItem tdn[] = { { GTST_String, (IPTR)st->dns_srv }, { GTST_MaxChars, 63 }, { TAG_DONE, 0 } };
    st->g_dns = g = CreateGadgetA(STRING_KIND, g, &ndn, tdn);

    struct NewGadget nct = { 434, 377, 68, 22, NULL, NULL, 22, 0, NULL, NULL };
    struct TagItem tct[] = { { GTST_String, (IPTR)st->conn_to }, { GTST_MaxChars, 8 }, { TAG_DONE, 0 } };
    st->g_cto = g = CreateGadgetA(STRING_KIND, g, &nct, tct);

    struct NewGadget nxt = { 514, 377, 68, 22, NULL, NULL, 23, 0, NULL, NULL };
    struct TagItem txt[] = { { GTST_String, (IPTR)st->xfer_to }, { GTST_MaxChars, 8 }, { TAG_DONE, 0 } };
    st->g_xto = g = CreateGadgetA(STRING_KIND, g, &nxt, txt);

    /* Buttons */
    struct NewGadget b_save = { 16,  438, 110, 24, (STRPTR)"Save", NULL, 30, PLACETEXT_IN, NULL, NULL };
    struct NewGadget b_use  = { 150, 438, 110, 24, (STRPTR)"Save & Keep", NULL, 31, PLACETEXT_IN, NULL, NULL };
    struct NewGadget b_open = { 284, 438, 160, 24, (STRPTR)"Open AmigaWeb", NULL, 32, PLACETEXT_IN, NULL, NULL };
    struct NewGadget b_can  = { 478, 438, 110, 24, (STRPTR)"Cancel", NULL, 33, PLACETEXT_IN, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &b_save, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &b_use, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &b_open, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &b_can, NULL);

    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 188 }, { WA_Top, 74 }, { WA_Width, 610 }, { WA_Height, 476 },
        { WA_Title, (IPTR)"Internet & AmigaWeb Prefs" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = ip_draw; w->OnEvent = ip_ev; w->OnClose = ip_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}
