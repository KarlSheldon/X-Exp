#include "wb_port.h"
#include "datatypes/datatypes.h"
#include "libraries/iffparse.h"
#include "libraries/printer_pdf.h"
#include "libraries/printer_vendors.h"
#include "libraries/scanner_vendors.h"

#ifdef PFS3_FREESTANDING
#include "k68_kernel.h"
#include "k68_net.h"
#include "workbench_apps.h"
#endif

/* Clean-room Canon, HP & Epson USB & WiFi Scanner Drivers,
 * scanner.device v40.1 (8 LVOs -42..-84), IFF scanner.prefs,
 * direct Scan-to-PDF, direct Copy-to-Printer (with pre-print requester),
 * and AmigaDOS CLI commands (Scanner, ScannerPrefs, Scan).
 * 100% freestanding & MSVC C11 safe (zero floats, zero VLAs, zero POSIX deps). */

/* ==================== Static State & Metadata ==================== */
static scan_prefs_t g_scan_prefs;
static BOOL         g_scan_inited = FALSE;

static const char *const g_drv_names[SCAN_DRV_MAX + 1U] = {
    "Epson ESC/I (USB)",
    "Epson eSCL AirScan",
    "HP SCL (USB)",
    "HP eSCL AirScan",
    "Canon PIXMA/MFNP (USB)",
    "Canon eSCL AirScan"
};

static const char *const g_trans_names[SCAN_TRANS_MAX + 1U] = {
    "USB", "WiFi-eSCL", "WiFi-BJNP", "Virtual"
};

static const char *const g_mode_names[3] = {
    "Colour", "Gray8", "B&W 1-bit"
};

const char *scan_driver_name(uint8_t driver_id) {
    return (driver_id <= SCAN_DRV_MAX) ? g_drv_names[driver_id] : g_drv_names[0];
}

const char *scan_transport_name(uint8_t transport) {
    return (transport <= SCAN_TRANS_MAX) ? g_trans_names[transport] : g_trans_names[0];
}

const char *scan_mode_name(uint8_t mode) {
    return (mode <= 2U) ? g_mode_names[mode] : g_mode_names[0];
}

static void sc_copy_str(char *dst, size_t dsz, const char *src) {
    if (!dst || dsz == 0U) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t i = 0;
    while (src[i] && i + 1U < dsz) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static void sc_wbe16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)((v >> 8) & 0xFFU);
    p[1] = (uint8_t)(v & 0xFFU);
}

static void sc_wbe32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFU);
    p[1] = (uint8_t)((v >> 16) & 0xFFU);
    p[2] = (uint8_t)((v >> 8) & 0xFFU);
    p[3] = (uint8_t)(v & 0xFFU);
}

static uint16_t sc_rbe16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint32_t sc_rbe32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

#ifdef PFS3_FREESTANDING
static int sc_parse_u32(const char **pp, int def) {
    const char *p = *pp;
    while (*p == ' ' || *p == '\t') p++;
    if (*p < '0' || *p > '9') { *pp = p; return def; }
    int v = 0;
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
    *pp = p;
    return v;
}

static int sc_parse_host_port(const char *arg, char *host_out, size_t hsz, uint16_t *port_out, uint16_t def_port) {
    if (!arg || !arg[0] || !host_out || hsz == 0U) return -1;
    const char *col = wb_strchr(arg, ':');
    if (col) {
        size_t hl = (size_t)(col - arg);
        if (hl >= hsz) hl = hsz - 1U;
        wb_memcpy(host_out, arg, hl);
        host_out[hl] = '\0';
        const char *pp = col + 1;
        int pt = sc_parse_u32(&pp, (int)def_port);
        if (port_out) *port_out = (uint16_t)((pt > 0 && pt < 65536) ? pt : def_port);
    } else {
        sc_copy_str(host_out, hsz, arg);
        if (port_out && *port_out == 0U) *port_out = def_port;
    }
    return 0;
}
#endif

static void sc_default_prefs(scan_prefs_t *p) {
    wb_memset(p, 0, sizeof(*p));
    p->driver_id = SCAN_DRV_EPSON_ESCI;
    p->transport = SCAN_TRANS_USB;
    p->color_mode = SCAN_MODE_COLOR;
    p->out_format = DT_PIC_FMT_PNG;
    p->dpi = 150U;
    p->net_port = SCAN_PORT_ESCL;
    p->brightness = 0;
    p->contrast = 0;
    p->keep_aspect = 1U;
    p->preview_before_copy = 1U;
    p->copy_printer_drv = PRN_DRV_PDF;
    p->copy_printer_trans = PRN_TRANS_FILE;
    p->copy_printer_port = PRN_PORT_IPP;
    p->out_scale_w = 0U;
    p->out_scale_h = 0U;
    sc_copy_str(p->net_host, sizeof(p->net_host), "10.0.2.2");
    sc_copy_str(p->copy_printer_host, sizeof(p->copy_printer_host), "10.0.2.2");
    sc_copy_str(p->output_path, sizeof(p->output_path), "RAM:scan_out.png");
}

static void sc_ensure_init(void) {
    if (g_scan_inited) return;
    g_scan_inited = TRUE;
    sc_default_prefs(&g_scan_prefs);
    (void)scan_prefs_load();
}

void scan_prefs_get(scan_prefs_t *out) {
    sc_ensure_init();
    if (out) *out = g_scan_prefs;
}

void scan_prefs_set(const scan_prefs_t *in) {
    sc_ensure_init();
    if (!in) return;
    g_scan_prefs = *in;
    if (g_scan_prefs.driver_id > SCAN_DRV_MAX) g_scan_prefs.driver_id = 0U;
    if (g_scan_prefs.transport > SCAN_TRANS_MAX) g_scan_prefs.transport = 0U;
    if (g_scan_prefs.color_mode > 2U) g_scan_prefs.color_mode = 0U;
    if (g_scan_prefs.out_format >= DT_PIC_FMT_COUNT) g_scan_prefs.out_format = 0U;
    if (g_scan_prefs.dpi < 50U) g_scan_prefs.dpi = 150U;
    if (g_scan_prefs.copy_printer_drv > PRN_DRV_MAX) g_scan_prefs.copy_printer_drv = PRN_DRV_PDF;
    if (g_scan_prefs.copy_printer_trans > PRN_TRANS_MAX) g_scan_prefs.copy_printer_trans = PRN_TRANS_FILE;
}

int scan_prefs_load(void) {
#ifdef PFS3_FREESTANDING
    UBYTE *buf = NULL;
    ULONG len = 0U;
    if (wb_file_read_all("ENV:Sys/scanner.prefs", &buf, &len) != 0 || !buf) {
        if (wb_file_read_all("ENVARC:Sys/scanner.prefs", &buf, &len) != 0 || !buf) return -1;
    }
    if (len >= 20U + sizeof(scan_prefs_t) &&
        wb_memcmp(buf, "FORM", 4) == 0 && wb_memcmp(buf + 8, "PREF", 4) == 0 &&
        wb_memcmp(buf + 12, "SCAN", 4) == 0) {
        ULONG csz = sc_rbe32(buf + 16);
        if (csz >= sizeof(scan_prefs_t) && 20U + csz <= len) {
            scan_prefs_t tmp;
            wb_memcpy(&tmp, buf + 20U, sizeof(tmp));
            scan_prefs_set(&tmp);
            wb_free(buf);
            return 0;
        }
    }
    wb_free(buf);
#endif
    return -1;
}

int scan_prefs_save(BOOL save_envarc) {
    sc_ensure_init();
#ifdef PFS3_FREESTANDING
    uint8_t iff[20U + sizeof(scan_prefs_t)];
    wb_memcpy(iff, "FORM", 4);
    sc_wbe32(iff + 4, 12U + (uint32_t)sizeof(scan_prefs_t));
    wb_memcpy(iff + 8, "PREFSCAN", 8);
    sc_wbe32(iff + 16, (uint32_t)sizeof(scan_prefs_t));
    wb_memcpy(iff + 20, &g_scan_prefs, sizeof(scan_prefs_t));
    (void)wb_file_write_all("ENV:Sys/scanner.prefs", iff, (ULONG)sizeof(iff));
    if (save_envarc) {
        (void)wb_file_write_all("ENVARC:Sys/scanner.prefs", iff, (ULONG)sizeof(iff));
    }
    return 0;
#else
    (void)save_envarc;
    return 0;
#endif
}

/* ==================== Protocol Codecs (mDNS / eSCL XML / BJNP-Scan / USB) ==================== */
int scan_mdns_build_query(uint16_t tx_id, uint8_t *out_buf, uint32_t max_len) {
    /* _uscan._tcp.local PTR query */
    static const uint8_t qname[] = {
        6,'_','u','s','c','a','n', 4,'_','t','c','p', 5,'l','o','c','a','l', 0
    };
    if (!out_buf || max_len < 12U + sizeof(qname) + 4U) return -1;
    wb_memset(out_buf, 0, 12U);
    sc_wbe16(out_buf + 0, tx_id);
    sc_wbe16(out_buf + 4, 1U); /* QDCOUNT=1 */
    wb_memcpy(out_buf + 12, qname, sizeof(qname));
    uint32_t off = 12U + (uint32_t)sizeof(qname);
    sc_wbe16(out_buf + off, 12U);     /* PTR */
    sc_wbe16(out_buf + off + 2U, 1U); /* IN */
    return (int)(off + 4U);
}

static int mdns_skip_name(const uint8_t *pkt, uint32_t len, uint32_t off, char *out, size_t osz) {
    uint32_t p = off, ret_off = 0U;
    size_t op = 0U;
    int jumped = 0, guard = 0;
    while (p < len && guard++ < 64) {
        uint8_t l = pkt[p];
        if (l == 0U) { if (!jumped) ret_off = p + 1U; break; }
        if ((l & 0xC0U) == 0xC0U) {
            if (p + 1U >= len) return -1;
            if (!jumped) ret_off = p + 2U;
            p = (((uint32_t)(l & 0x3FU)) << 8) | (uint32_t)pkt[p + 1U];
            jumped = 1;
            continue;
        }
        p++;
        if (p + l > len) return -1;
        if (out && osz > 0U) {
            if (op > 0U && op + 1U < osz) out[op++] = '.';
            for (uint8_t i = 0; i < l && op + 1U < osz; i++) out[op++] = (char)pkt[p + i];
        }
        p += l;
    }
    if (out && osz > 0U) out[op] = '\0';
    return jumped ? (int)ret_off : (int)ret_off;
}

int scan_mdns_parse_response(const uint8_t *pkt, uint32_t len,
                             scan_discovered_t *out_list, int max_out) {
    if (!pkt || len < 12U || !out_list || max_out <= 0) return 0;
    uint16_t qd = sc_rbe16(pkt + 4);
    uint16_t an = sc_rbe16(pkt + 6);
    uint16_t ar = sc_rbe16(pkt + 10);
    uint32_t p = 12U;
    for (uint16_t i = 0; i < qd; i++) {
        int np = mdns_skip_name(pkt, len, p, NULL, 0);
        if (np < 0 || (uint32_t)np + 4U > len) return 0;
        p = (uint32_t)np + 4U;
    }
    int cnt = 0;
    uint16_t tot = (uint16_t)(an + ar);
    for (uint16_t i = 0; i < tot; i++) {
        char rname[128];
        int np = mdns_skip_name(pkt, len, p, rname, sizeof(rname));
        if (np < 0 || (uint32_t)np + 10U > len) break;
        uint16_t rtype = sc_rbe16(pkt + np);
        uint16_t rdlen = sc_rbe16(pkt + np + 8);
        uint32_t rdata = (uint32_t)np + 10U;
        if (rdata + rdlen > len) break;
        if (rtype == 12U && wb_strstr(rname, "_uscan") != NULL && cnt < max_out) {
            char target[128];
            (void)mdns_skip_name(pkt, len, rdata, target, sizeof(target));
            scan_discovered_t *d = &out_list[cnt++];
            wb_memset(d, 0, sizeof(*d));
            d->transport = SCAN_TRANS_WIFI_ESCL;
            d->port = SCAN_PORT_ESCL_STD;
            d->online = 1U;
            sc_copy_str(d->proto, sizeof(d->proto), "eSCL/mDNS");
            sc_copy_str(d->model, sizeof(d->model), target);
            if (wb_strstr(target, "HP") || wb_strstr(target, "hp")) {
                d->vendor = SCAN_VENDOR_HP; d->rec_driver = SCAN_DRV_HP_ESCL;
                sc_copy_str(d->mfg, sizeof(d->mfg), "HP");
            } else if (wb_strstr(target, "Canon") || wb_strstr(target, "canon")) {
                d->vendor = SCAN_VENDOR_CANON; d->rec_driver = SCAN_DRV_CANON_ESCL;
                sc_copy_str(d->mfg, sizeof(d->mfg), "Canon");
            } else {
                d->vendor = SCAN_VENDOR_EPSON; d->rec_driver = SCAN_DRV_EPSON_ESCL;
                sc_copy_str(d->mfg, sizeof(d->mfg), "Epson");
            }
        } else if (rtype == 33U && rdlen >= 6U && cnt > 0) {
            out_list[cnt - 1].port = sc_rbe16(pkt + rdata + 4);
        } else if (rtype == 1U && rdlen == 4U && cnt > 0) {
            wb_snprintf(out_list[cnt - 1].host, sizeof(out_list[cnt - 1].host),
                        "%u.%u.%u.%u", pkt[rdata], pkt[rdata + 1], pkt[rdata + 2], pkt[rdata + 3]);
        }
        p = rdata + rdlen;
    }
    return cnt;
}

int scan_escl_build_job_xml(uint32_t dpi, uint8_t mode, uint32_t w, uint32_t h,
                            char *out_buf, uint32_t max_len) {
    if (!out_buf || max_len == 0U) return -1;
    if (dpi < 50U) dpi = 150U;
    if (w < 16U) w = 160U;
    if (h < 16U) h = 120U;
    const char *cm = (mode == SCAN_MODE_BW) ? "BlackAndWhite1" :
                     (mode == SCAN_MODE_GRAY ? "Grayscale8" : "RGB24");
    const char *fmt = (mode == SCAN_MODE_BW) ? "image/png" : "image/jpeg";
    int n = wb_snprintf(out_buf, max_len,
                        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
                        "<scan:ScanSettings xmlns:pwg=\"http://www.pwg.org/schemas/2010/12/sm\" "
                        "xmlns:scan=\"http://schemas.hp.com/imaging/escl/2011/05/03\">"
                        "<pwg:Version>2.6</pwg:Version>"
                        "<pwg:ScanRegions><pwg:ScanRegion>"
                        "<pwg:ContentRegionUnits>escl:ThreeHundredthsOfInches</pwg:ContentRegionUnits>"
                        "<pwg:XOffset>0</pwg:XOffset><pwg:YOffset>0</pwg:YOffset>"
                        "<pwg:Width>%u</pwg:Width><pwg:Height>%u</pwg:Height>"
                        "</pwg:ScanRegion></pwg:ScanRegions>"
                        "<pwg:DocumentFormat>%s</pwg:DocumentFormat>"
                        "<scan:ColorMode>%s</scan:ColorMode>"
                        "<scan:XResolution>%u</scan:XResolution>"
                        "<scan:YResolution>%u</scan:YResolution>"
                        "</scan:ScanSettings>",
                        (unsigned)(w * 300U / (dpi ? dpi : 150U)),
                        (unsigned)(h * 300U / (dpi ? dpi : 150U)),
                        fmt, cm, (unsigned)dpi, (unsigned)dpi);
    return (n > 0 && (uint32_t)n < max_len) ? n : -1;
}

static int xml_extract_tag(const char *xml, const char *open_t, const char *close_t, char *out, size_t osz) {
    const char *a = wb_strstr(xml, open_t);
    if (!a) return -1;
    a += wb_strlen(open_t);
    const char *b = wb_strstr(a, close_t);
    if (!b || b < a) return -1;
    size_t n = (size_t)(b - a);
    if (n >= osz) n = osz - 1U;
    wb_memcpy(out, a, n);
    out[n] = '\0';
    return 0;
}

int scan_escl_parse_caps(const char *xml, scan_discovered_t *out) {
    if (!xml || !out) return -1;
    if (!wb_strstr(xml, "ScannerCapabilities") && !wb_strstr(xml, "MakeAndModel")) return -1;
    wb_memset(out, 0, sizeof(*out));
    out->transport = SCAN_TRANS_WIFI_ESCL;
    out->online = 1U;
    sc_copy_str(out->proto, sizeof(out->proto), "eSCL/AirScan");
    if (xml_extract_tag(xml, "<pwg:MakeAndModel>", "</pwg:MakeAndModel>", out->model, sizeof(out->model)) != 0) {
        (void)xml_extract_tag(xml, "<MakeAndModel>", "</MakeAndModel>", out->model, sizeof(out->model));
    }
    if (!out->model[0]) sc_copy_str(out->model, sizeof(out->model), "Network eSCL Scanner");
    if (wb_strstr(out->model, "HP") || wb_strstr(out->model, "ScanJet") || wb_strstr(out->model, "DeskJet")) {
        out->vendor = SCAN_VENDOR_HP; out->rec_driver = SCAN_DRV_HP_ESCL;
        sc_copy_str(out->mfg, sizeof(out->mfg), "HP");
    } else if (wb_strstr(out->model, "Canon") || wb_strstr(out->model, "PIXMA") || wb_strstr(out->model, "LiDE")) {
        out->vendor = SCAN_VENDOR_CANON; out->rec_driver = SCAN_DRV_CANON_ESCL;
        sc_copy_str(out->mfg, sizeof(out->mfg), "Canon");
    } else {
        out->vendor = SCAN_VENDOR_EPSON; out->rec_driver = SCAN_DRV_EPSON_ESCL;
        sc_copy_str(out->mfg, sizeof(out->mfg), "Epson");
    }
    return 0;
}

int scan_bjnp_build_packet(uint8_t type, uint8_t cmd, uint32_t seq, uint16_t sess,
                           const uint8_t *payload, uint32_t plen,
                           uint8_t **out_buf, uint32_t *out_len) {
    if (!out_buf || !out_len) return -1;
    uint32_t tot = 16U + plen;
    uint8_t *b = (uint8_t *)wb_malloc(tot);
    if (!b) return -1;
    wb_memcpy(b, "BJNP", 4);
    b[4] = type; /* 0x02 scanner req, 0x82 scanner resp */
    b[5] = cmd;
    sc_wbe16(b + 6, 0U);
    sc_wbe16(b + 8, sess);
    sc_wbe16(b + 10, (uint16_t)(seq & 0xFFFFU));
    sc_wbe32(b + 12, plen);
    if (payload && plen) wb_memcpy(b + 16, payload, plen);
    *out_buf = b;
    *out_len = tot;
    return 0;
}

int scan_bjnp_parse_packet(const uint8_t *buf, uint32_t len,
                           uint8_t *type_out, uint8_t *cmd_out,
                           uint32_t *seq_out, uint16_t *sess_out,
                           const uint8_t **payload_out, uint32_t *plen_out) {
    if (!buf || len < 16U || wb_memcmp(buf, "BJNP", 4) != 0) return -1;
    uint32_t plen = sc_rbe32(buf + 12);
    if (16U + plen > len) return -1;
    if (type_out) *type_out = buf[4];
    if (cmd_out) *cmd_out = buf[5];
    if (sess_out) *sess_out = sc_rbe16(buf + 8);
    if (seq_out) *seq_out = (uint32_t)sc_rbe16(buf + 10);
    if (payload_out) *payload_out = buf + 16;
    if (plen_out) *plen_out = plen;
    return 0;
}

int scan_build_usb_cmd(uint8_t driver_id, uint32_t w, uint32_t h,
                       uint8_t mode, uint32_t dpi, char *out_buf, uint32_t max_len) {
    if (!out_buf || max_len == 0U) return -1;
    const char *pfx = "SCAN";
    if (driver_id == SCAN_DRV_HP_SCL || driver_id == SCAN_DRV_HP_ESCL) pfx = "SCL";
    else if (driver_id == SCAN_DRV_CANON_PIXMA || driver_id == SCAN_DRV_CANON_ESCL) pfx = "PIXMA";
    int n = wb_snprintf(out_buf, max_len, "%s %u %u %u %u\n",
                        pfx, (unsigned)w, (unsigned)h, (unsigned)mode, (unsigned)dpi);
    return (n > 0 && (uint32_t)n < max_len) ? n : -1;
}

/* ==================== Internal Calibration Chart & Raw Unpack ==================== */
static int sc_gen_virtual_chart(uint32_t w, uint32_t h, uint8_t mode, scan_image_t *out) {
    ULONG *argb = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!argb) return -1;
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint32_t r = 246U, g = 246U, b = 244U;
            if (x < 3U || x >= w - 3U || y < 3U || y >= h - 3U) { r = 24U; g = 42U; b = 72U; }
            else if (y >= h / 10U && y < h / 4U && x >= w / 16U && x < (w * 15U) / 16U) {
                r = 32U; g = 74U; b = 135U;
            } else if (y >= h / 3U && y < (h * 5U) / 9U && x >= w / 12U && x < (w * 11U) / 12U) {
                uint32_t bw = (w * 10U) / 12U;
                uint32_t seg = ((x - w / 12U) * 6U) / (bw ? bw : 1U);
                if (seg == 0U) { r = 220U; g = 40U; b = 40U; }
                else if (seg == 1U) { r = 235U; g = 185U; b = 30U; }
                else if (seg == 2U) { r = 45U; g = 175U; b = 75U; }
                else if (seg == 3U) { r = 40U; g = 170U; b = 205U; }
                else if (seg == 4U) { r = 55U; g = 90U; b = 200U; }
                else { r = 175U; g = 65U; b = 170U; }
            } else if (y >= (h * 5U) / 9U && y < (h * 2U) / 3U && x >= w / 12U && x < (w * 11U) / 12U) {
                uint32_t rw = (w * 10U) / 12U;
                uint32_t gr = ((x - w / 12U) * 255U) / (rw ? rw : 1U);
                r = g = b = gr;
            } else if (y >= (h * 7U) / 10U && y < (h * 11U) / 12U && x >= w / 12U && x < (w * 11U) / 12U) {
                uint32_t gx = x - w / 12U, gy = y - (h * 7U) / 10U;
                if ((gx % 12U) == 0U || (gy % 10U) == 0U) { r = 80U; g = 90U; b = 105U; }
            }
            if (mode == SCAN_MODE_GRAY) {
                uint32_t l = (r * 77U + g * 150U + b * 29U) >> 8;
                r = g = b = l;
            } else if (mode == SCAN_MODE_BW) {
                uint32_t l = (r * 77U + g * 150U + b * 29U) >> 8;
                r = g = b = (l >= 128U) ? 255U : 0U;
            }
            argb[y * w + x] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
    }
    out->w = w; out->h = h; out->mode = mode; out->argb = argb;
    return 0;
}

#ifdef PFS3_FREESTANDING
static int sc_unpack_raw_response(const uint8_t *buf, uint32_t len, scan_image_t *out) {
    /* Header format: "<TAG> <w> <h> <mode> <dpi>\n" followed by raw pixels */
    uint32_t nl = 0U;
    while (nl < len && nl < 96U && buf[nl] != '\n') nl++;
    if (nl >= len || buf[nl] != '\n') return -1;
    char hdr[100];
    wb_memcpy(hdr, buf, nl);
    hdr[nl] = '\0';
    const char *p = hdr;
    while (*p && *p != ' ') p++;
    uint32_t w = (uint32_t)sc_parse_u32(&p, 0);
    uint32_t h = (uint32_t)sc_parse_u32(&p, 0);
    uint32_t mode = (uint32_t)sc_parse_u32(&p, 0);
    if (w < 8U || h < 8U || w > 1024U || h > 1024U || mode > 2U) return -1;
    uint32_t rb = (mode == 0U) ? (w * 3U) : (mode == 1U ? w : ((w + 7U) / 8U));
    const uint8_t *px = buf + nl + 1U;
    if (nl + 1U + rb * h > len) return -1;
    ULONG *argb = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!argb) return -1;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *row = px + y * rb;
        for (uint32_t x = 0; x < w; x++) {
            if (mode == 0U) {
                argb[y * w + x] = 0xFF000000U | ((ULONG)row[x * 3U] << 16) |
                                  ((ULONG)row[x * 3U + 1U] << 8) | (ULONG)row[x * 3U + 2U];
            } else if (mode == 1U) {
                ULONG v = row[x];
                argb[y * w + x] = 0xFF000000U | (v << 16) | (v << 8) | v;
            } else {
                ULONG v = (row[x >> 3] & (0x80U >> (x & 7U))) ? 255U : 0U;
                argb[y * w + x] = 0xFF000000U | (v << 16) | (v << 8) | v;
            }
        }
    }
    out->w = w; out->h = h; out->mode = (uint8_t)mode; out->argb = argb;
    return 0;
}

/* ==================== Live Freestanding Transports ==================== */
static void sc_fill_sockaddr(uint8_t sa[16], uint32_t ip_be, uint16_t port) {
    wb_memset(sa, 0, 16U);
    sa[0] = 0U;
    sa[1] = (uint8_t)K68_AF_INET;
    sa[2] = (uint8_t)((port >> 8) & 0xFFU);
    sa[3] = (uint8_t)(port & 0xFFU);
    wb_memcpy(sa + 4, &ip_be, 4U);
}

static uint32_t sc_resolve_host_be(const char *host) {
    if (!host || !host[0]) return 0U;
    uint32_t o[4] = {0,0,0,0};
    int idx = 0;
    const char *p = host;
    while (*p && idx < 4) {
        if (*p < '0' || *p > '9') return 0U;
        uint32_t v = 0;
        while (*p >= '0' && *p <= '9') { v = v * 10U + (uint32_t)(*p - '0'); p++; }
        if (v > 255U) return 0U;
        o[idx++] = v;
        if (*p == '.') p++;
        else if (*p != '\0') return 0U;
    }
    if (idx != 4) return 0U;
    return (o[0] << 24) | (o[1] << 16) | (o[2] << 8) | o[3];
}

static void sc_set_rcv_timeout(int s, uint32_t ms) {
    uint8_t tv[8];
    sc_wbe32(tv + 0, ms / 1000U);
    sc_wbe32(tv + 4, (ms % 1000U) * 1000U);
    (void)bsd_setsockopt(s, 1 /* SOL_SOCKET */, 20 /* SO_RCVTIMEO */, tv, sizeof(tv));
}

static int sc_http_req(const char *host, uint16_t port, const char *method,
                       const char *path, const char *ctype,
                       const uint8_t *body, uint32_t blen,
                       uint8_t *resp, uint32_t rcap, uint32_t *out_rlen) {
    uint32_t ip = sc_resolve_host_be(host);
    if (ip == 0U) return -1;
    int s = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
    if (s < 0) return -1;
    sc_set_rcv_timeout(s, 3000U);
    uint8_t sa[16];
    sc_fill_sockaddr(sa, ip, port);
    if (bsd_connect(s, sa, sizeof(sa)) != 0) {
        bsd_close_socket(s);
        return -1;
    }
    char hdr[384];
    int hl;
    if (body && blen > 0U && ctype) {
        hl = wb_snprintf(hdr, sizeof(hdr),
                         "%s %s HTTP/1.1\r\nHost: %s:%u\r\nContent-Type: %s\r\n"
                         "Content-Length: %u\r\nConnection: close\r\n\r\n",
                         method, path, host, (unsigned)port, ctype, (unsigned)blen);
    } else {
        hl = wb_snprintf(hdr, sizeof(hdr),
                         "%s %s HTTP/1.1\r\nHost: %s:%u\r\nConnection: close\r\n\r\n",
                         method, path, host, (unsigned)port);
    }
    if (hl <= 0 || bsd_sendto(s, hdr, (uint32_t)hl, 0, NULL, 0) < 0) {
        bsd_close_socket(s);
        return -1;
    }
    if (body && blen > 0U) {
        uint32_t sent = 0U;
        while (sent < blen) {
            int wr = bsd_sendto(s, body + sent, blen - sent, 0, NULL, 0);
            if (wr <= 0) { bsd_close_socket(s); return -1; }
            sent += (uint32_t)wr;
        }
    }
    uint32_t rlen = 0U;
    while (rlen < rcap) {
        int got = bsd_recvfrom(s, resp + rlen, rcap - rlen, 0, NULL, NULL);
        if (got <= 0) break;
        rlen += (uint32_t)got;
    }
    bsd_close_socket(s);
    if (out_rlen) *out_rlen = rlen;
    return (rlen > 0U) ? 0 : -1;
}

static uint32_t sc_http_body_off(const uint8_t *resp, uint32_t rlen) {
    for (uint32_t i = 0; i + 4U <= rlen; i++) {
        if (resp[i] == '\r' && resp[i+1] == '\n' && resp[i+2] == '\r' && resp[i+3] == '\n') return i + 4U;
    }
    return 0U;
}

static int sc_usb_xfer_out(const uint8_t *buf, uint32_t len) {
    pv_w32(KPV_SCAN_BASE + 0x0C, k68_pv_buf_to_pa(buf));
    pv_w32(KPV_SCAN_BASE + 0x10, len);
    pv_w32(KPV_SCAN_BASE + 0x08, 0U);
    pv_w32(KPV_SCAN_BASE + 0x04, 3U); /* XFER_OUT */
    return (int)pv_r32(KPV_SCAN_BASE + 0x14);
}

static int sc_usb_xfer_in(uint8_t *buf, uint32_t max_len) {
    pv_w32(KPV_SCAN_BASE + 0x0C, k68_pv_buf_to_pa(buf));
    pv_w32(KPV_SCAN_BASE + 0x10, max_len);
    pv_w32(KPV_SCAN_BASE + 0x08, 0U);
    pv_w32(KPV_SCAN_BASE + 0x04, 4U); /* XFER_IN */
    uint32_t res = pv_r32(KPV_SCAN_BASE + 0x14);
    return (res == 0xFFFFFFFFU) ? -1 : (int)res;
}

static int sc_usb_query(scan_discovered_t *out) {
    if (!(pv_r32(KPV_SCAN_BASE + 0x00) & 1U)) return -1;
    char info[192];
    wb_memset(info, 0, sizeof(info));
    pv_w32(KPV_SCAN_BASE + 0x0C, k68_pv_buf_to_pa(info));
    pv_w32(KPV_SCAN_BASE + 0x10, sizeof(info) - 1U);
    pv_w32(KPV_SCAN_BASE + 0x04, 2U); /* GET_INFO */
    if (pv_r32(KPV_SCAN_BASE + 0x14) == 0U) return -1;
    wb_memset(out, 0, sizeof(*out));
    out->transport = SCAN_TRANS_USB;
    out->online = 1U;
    sc_copy_str(out->host, sizeof(out->host), "USB");
    sc_copy_str(out->proto, sizeof(out->proto), "USB-Bulk");
    const char *nm = wb_strstr(info, "name=");
    sc_copy_str(out->model, sizeof(out->model), nm ? nm + 5 : "USB Scanner");
    uint32_t vp = pv_r32(KPV_SCAN_BASE + 0x18);
    out->usb_vid = (uint16_t)(vp >> 16);
    out->usb_pid = (uint16_t)(vp & 0xFFFFU);
    if (out->usb_vid == 0x03F0U) { out->vendor = SCAN_VENDOR_HP; out->rec_driver = SCAN_DRV_HP_SCL; sc_copy_str(out->mfg, sizeof(out->mfg), "HP"); }
    else if (out->usb_vid == 0x04A9U) { out->vendor = SCAN_VENDOR_CANON; out->rec_driver = SCAN_DRV_CANON_PIXMA; sc_copy_str(out->mfg, sizeof(out->mfg), "Canon"); }
    else { out->vendor = SCAN_VENDOR_EPSON; out->rec_driver = SCAN_DRV_EPSON_ESCI; sc_copy_str(out->mfg, sizeof(out->mfg), "Epson"); }
    return 0;
}

static int sc_acquire_usb(const scan_prefs_t *p, uint32_t w, uint32_t h, scan_image_t *out, char *st, uint32_t st_sz) {
    char cmd[64];
    int cl = scan_build_usb_cmd(p->driver_id, w, h, p->color_mode, p->dpi, cmd, sizeof(cmd));
    if (cl <= 0 || sc_usb_xfer_out((const uint8_t *)cmd, (uint32_t)cl) <= 0) {
        if (st) wb_snprintf(st, st_sz, "USB scan command failed");
        return -1;
    }
    uint32_t cap = 64U + w * h * 3U;
    uint8_t *buf = (uint8_t *)wb_malloc(cap);
    if (!buf) return -1;
    uint32_t got = 0U;
    for (int iter = 0; iter < 64 && got < cap; iter++) {
        uint32_t ask = cap - got;
        if (ask > 16384U) ask = 16384U;
        int n = sc_usb_xfer_in(buf + got, ask);
        if (n <= 0) break;
        got += (uint32_t)n;
    }
    int rc = sc_unpack_raw_response(buf, got, out);
    wb_free(buf);
    if (rc == 0 && st) wb_snprintf(st, st_sz, "USB scan OK (%ux%u %s %uB)", (unsigned)out->w, (unsigned)out->h, scan_mode_name(out->mode), (unsigned)got);
    return rc;
}

static int sc_acquire_escl(const scan_prefs_t *p, uint32_t w, uint32_t h, scan_image_t *out, char *st, uint32_t st_sz) {
    uint16_t port = p->net_port ? p->net_port : SCAN_PORT_ESCL;
    char xml[768];
    int xl = scan_escl_build_job_xml(p->dpi, p->color_mode, w, h, xml, sizeof(xml));
    if (xl <= 0) return -1;

    uint8_t *resp = (uint8_t *)wb_malloc(4096U);
    if (!resp) return -1;
    uint32_t rlen = 0U;
    if (sc_http_req(p->net_host, port, "POST", "/eSCL/ScanJobs", "text/xml",
                    (const uint8_t *)xml, (uint32_t)xl, resp, 4095U, &rlen) != 0) {
        wb_free(resp);
        if (st) wb_snprintf(st, st_sz, "eSCL POST failed (%s:%u)", p->net_host, (unsigned)port);
        return -1;
    }
    resp[rlen] = '\0';
    char loc[128];
    sc_copy_str(loc, sizeof(loc), "/eSCL/ScanJobs/1");
    const char *lp = wb_strstr((const char *)resp, "Location:");
    if (!lp) lp = wb_strstr((const char *)resp, "location:");
    if (lp) {
        lp += 9;
        while (*lp == ' ' || *lp == '\t') lp++;
        size_t i = 0;
        while (*lp && *lp != '\r' && *lp != '\n' && i + 1U < sizeof(loc)) loc[i++] = *lp++;
        loc[i] = '\0';
        /* Strip http://host:port prefix if present */
        const char *sk = wb_strstr(loc, "://");
        if (sk) {
            const char *sl = wb_strchr(sk + 3, '/');
            if (sl) { char tmp[128]; sc_copy_str(tmp, sizeof(tmp), sl); sc_copy_str(loc, sizeof(loc), tmp); }
        }
    }
    wb_free(resp);

    char doc_path[160];
    wb_snprintf(doc_path, sizeof(doc_path), "%s/NextDocument", loc);
    uint32_t dcap = 262144U;
    uint8_t *dbuf = (uint8_t *)wb_malloc(dcap);
    if (!dbuf) return -1;
    rlen = 0U;
    if (sc_http_req(p->net_host, port, "GET", doc_path, NULL, NULL, 0U, dbuf, dcap, &rlen) != 0) {
        wb_free(dbuf);
        if (st) wb_snprintf(st, st_sz, "eSCL NextDocument failed");
        return -1;
    }
    uint32_t bo = sc_http_body_off(dbuf, rlen);
    int rc = -1;
    if (bo > 0U && bo < rlen) {
        dt_object_t *dto = dt_open_memory("escl_scan", dbuf + bo, rlen - bo);
        if (dto && dto->pic_argb && dto->pic_w > 0U && dto->pic_h > 0U) {
            out->w = dto->pic_w; out->h = dto->pic_h; out->mode = p->color_mode;
            out->argb = dto->pic_argb; dto->pic_argb = NULL;
            rc = 0;
        }
        if (dto) DisposeDTObject(dto);
    }
    wb_free(dbuf);
    /* Best-effort DELETE job cleanup */
    uint8_t tmp[256];
    (void)sc_http_req(p->net_host, port, "DELETE", loc, NULL, NULL, 0U, tmp, sizeof(tmp), &rlen);
    if (rc == 0 && st) wb_snprintf(st, st_sz, "WiFi eSCL OK (%ux%u %s via %s:%u)", (unsigned)out->w, (unsigned)out->h, scan_mode_name(out->mode), p->net_host, (unsigned)port);
    return rc;
}

static int sc_acquire_bjnp(const scan_prefs_t *p, uint32_t w, uint32_t h, scan_image_t *out, char *st, uint32_t st_sz) {
    uint32_t ip = sc_resolve_host_be(p->net_host);
    if (ip == 0U) return -1;
    uint16_t port = p->net_port ? p->net_port : SCAN_PORT_BJNP_SCAN;
    int s = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
    if (s < 0) return -1;
    sc_set_rcv_timeout(s, 3000U);
    uint8_t sa[16];
    sc_fill_sockaddr(sa, ip, port);
    if (bsd_connect(s, sa, sizeof(sa)) != 0) {
        bsd_close_socket(s);
        if (st) wb_snprintf(st, st_sz, "BJNP-Scan connect failed (%s:%u)", p->net_host, (unsigned)port);
        return -1;
    }
    char cmd[64];
    int cl = scan_build_usb_cmd(SCAN_DRV_CANON_PIXMA, w, h, p->color_mode, p->dpi, cmd, sizeof(cmd));
    uint8_t *pkt = NULL;
    uint32_t plen = 0U;
    if (cl <= 0 || scan_bjnp_build_packet(0x02U, 0x10U, 1U, 1U, (const uint8_t *)cmd, (uint32_t)cl, &pkt, &plen) != 0) {
        bsd_close_socket(s);
        return -1;
    }
    (void)bsd_sendto(s, pkt, plen, 0, NULL, 0);
    wb_free(pkt);

    uint32_t rcap = 262144U;
    uint8_t *rx = (uint8_t *)wb_malloc(rcap);
    if (!rx) { bsd_close_socket(s); return -1; }
    uint32_t rlen = 0U;
    while (rlen < rcap) {
        int got = bsd_recvfrom(s, rx + rlen, rcap - rlen, 0, NULL, NULL);
        if (got <= 0) break;
        rlen += (uint32_t)got;
    }
    bsd_close_socket(s);

    const uint8_t *pl = NULL;
    uint32_t pl_len = 0U;
    int rc = -1;
    if (scan_bjnp_parse_packet(rx, rlen, NULL, NULL, NULL, NULL, &pl, &pl_len) == 0 && pl && pl_len > 0U) {
        rc = sc_unpack_raw_response(pl, pl_len, out);
        if (rc != 0) {
            dt_object_t *dto = dt_open_memory("bjnp_scan", pl, pl_len);
            if (dto && dto->pic_argb && dto->pic_w > 0U && dto->pic_h > 0U) {
                out->w = dto->pic_w; out->h = dto->pic_h; out->mode = p->color_mode;
                out->argb = dto->pic_argb; dto->pic_argb = NULL;
                rc = 0;
            }
            if (dto) DisposeDTObject(dto);
        }
    }
    wb_free(rx);
    if (rc == 0 && st) wb_snprintf(st, st_sz, "WiFi BJNP-Scan OK (%ux%u %s)", (unsigned)out->w, (unsigned)out->h, scan_mode_name(out->mode));
    return rc;
}
#endif

int scan_discover_all(const char *probe_host, uint16_t probe_port,
                      scan_discovered_t *out_list, int max_out) {
    if (!out_list || max_out <= 0) return 0;
    int cnt = 0;
#ifdef PFS3_FREESTANDING
    if (cnt < max_out && sc_usb_query(&out_list[cnt]) == 0) cnt++;
    if (probe_host && probe_host[0] && cnt < max_out) {
        char host[64];
        uint16_t port = probe_port;
        BOOL has_port = (probe_port != 0U || wb_strchr(probe_host, ':') != NULL);
        sc_parse_host_port(probe_host, host, sizeof(host), &port, SCAN_PORT_ESCL);
        /* 1. Try HTTP eSCL /eSCL/ScannerCapabilities */
        uint8_t *resp = (uint8_t *)wb_malloc(4096U);
        if (resp) {
            uint32_t rlen = 0U;
            if (sc_http_req(host, port ? port : SCAN_PORT_ESCL, "GET",
                            "/eSCL/ScannerCapabilities", NULL, NULL, 0U, resp, 4095U, &rlen) == 0) {
                resp[rlen] = '\0';
                uint32_t bo = sc_http_body_off(resp, rlen);
                if (scan_escl_parse_caps((const char *)(resp + bo), &out_list[cnt]) == 0) {
                    sc_copy_str(out_list[cnt].host, sizeof(out_list[cnt].host), host);
                    out_list[cnt].port = port ? port : SCAN_PORT_ESCL;
                    cnt++;
                }
            }
            wb_free(resp);
        }
        /* 2. Try Canon BJNP-Scan UDP discovery */
        if (cnt < max_out) {
            uint32_t ip = sc_resolve_host_be(host);
            uint16_t bp = has_port ? port : SCAN_PORT_BJNP_SCAN;
            if (ip != 0U) {
                int s = bsd_socket(K68_AF_INET, K68_SOCK_DGRAM, K68_IPPROTO_UDP);
                if (s >= 0) {
                    sc_set_rcv_timeout(s, 1000U);
                    uint8_t sa[16];
                    sc_fill_sockaddr(sa, ip, bp);
                    uint8_t *pkt = NULL; uint32_t plen = 0U;
                    if (scan_bjnp_build_packet(0x02U, 0x01U, 1U, 0U, NULL, 0U, &pkt, &plen) == 0) {
                        (void)bsd_sendto(s, pkt, plen, 0, sa, sizeof(sa));
                        wb_free(pkt);
                        uint8_t rx[256];
                        uint32_t flen = sizeof(sa);
                        int got = bsd_recvfrom(s, rx, sizeof(rx), 0, sa, &flen);
                        uint8_t tp = 0U, cm = 0U;
                        const uint8_t *pl = NULL; uint32_t pll = 0U;
                        if (got > 0 && scan_bjnp_parse_packet(rx, (uint32_t)got, &tp, &cm, NULL, NULL, &pl, &pll) == 0 && tp == 0x82U) {
                            scan_discovered_t *d = &out_list[cnt++];
                            wb_memset(d, 0, sizeof(*d));
                            d->transport = SCAN_TRANS_WIFI_BJNP;
                            d->vendor = SCAN_VENDOR_CANON;
                            d->rec_driver = SCAN_DRV_CANON_PIXMA;
                            d->online = 1U;
                            d->port = bp;
                            sc_copy_str(d->host, sizeof(d->host), host);
                            sc_copy_str(d->mfg, sizeof(d->mfg), "Canon");
                            sc_copy_str(d->proto, sizeof(d->proto), "BJNP-Scan");
                            sc_copy_str(d->model, sizeof(d->model), "Canon PIXMA BJNP Scanner");
                        }
                    }
                    bsd_close_socket(s);
                }
            }
        }
    }
#else
    (void)probe_host; (void)probe_port;
    scan_discovered_t *d = &out_list[cnt++];
    wb_memset(d, 0, sizeof(*d));
    d->transport = SCAN_TRANS_VIRTUAL;
    d->vendor = SCAN_VENDOR_EPSON;
    d->rec_driver = SCAN_DRV_EPSON_ESCI;
    d->online = 1U;
    sc_copy_str(d->host, sizeof(d->host), "VIRTUAL");
    sc_copy_str(d->mfg, sizeof(d->mfg), "Epson");
    sc_copy_str(d->model, sizeof(d->model), "Virtual-USB-Scanner");
    sc_copy_str(d->proto, sizeof(d->proto), "ESC/I");
#endif
    return cnt;
}

int scan_acquire_image(const scan_prefs_t *prefs, BOOL is_preview,
                       scan_image_t *out_img, char *status_out, uint32_t status_sz) {
    sc_ensure_init();
    if (!out_img) return -1;
    wb_memset(out_img, 0, sizeof(*out_img));
    const scan_prefs_t *p = prefs ? prefs : &g_scan_prefs;
    uint32_t w = is_preview ? 160U : (p->dpi >= 300U ? 200U : 160U);
    uint32_t h = is_preview ? 120U : (p->dpi >= 300U ? 150U : 120U);

#ifdef PFS3_FREESTANDING
    int rc = -1;
    if (p->transport == SCAN_TRANS_USB) {
        rc = sc_acquire_usb(p, w, h, out_img, status_out, status_sz);
    } else if (p->transport == SCAN_TRANS_WIFI_ESCL) {
        rc = sc_acquire_escl(p, w, h, out_img, status_out, status_sz);
    } else if (p->transport == SCAN_TRANS_WIFI_BJNP) {
        rc = sc_acquire_bjnp(p, w, h, out_img, status_out, status_sz);
    }
    if (rc == 0) return 0;
    if (p->transport == SCAN_TRANS_WIFI_ESCL || p->transport == SCAN_TRANS_WIFI_BJNP) {
        return rc;
    }
#endif
    if (sc_gen_virtual_chart(w, h, p->color_mode, out_img) == 0) {
        if (status_out) wb_snprintf(status_out, status_sz, "Virtual scan OK (%ux%u %s)", (unsigned)w, (unsigned)h, scan_mode_name(p->color_mode));
        return 0;
    }
    return -1;
}

int scan_save_format_file(const ULONG *argb, uint32_t w, uint32_t h,
                          uint8_t color_mode, uint8_t fmt, const char *path,
                          ULONG *out_bytes) {
    if (!argb || !path || !path[0]) return -1;
    UBYTE *buf = NULL;
    ULONG len = 0U;
    if (dt_encode_picture(fmt, argb, w, h, color_mode, &buf, &len) != 0 || !buf) return -1;
    int rc = wb_file_write_all(path, buf, len);
    wb_free(buf);
    if (out_bytes) *out_bytes = (rc == 0) ? len : 0U;
    return rc;
}

int scan_save_pdf_file(const ULONG *argb, uint32_t w, uint32_t h,
                       uint8_t color_mode, const char *path,
                       ULONG *out_bytes) {
    if (!argb || !path || !path[0]) return -1;
    prn_pdf_opts_t po;
    wb_memset(&po, 0, sizeof(po));
    po.paper_size = PRN_PDF_PAPER_A4;
    po.orientation = (w > h) ? PRN_PDF_ORIENT_LANDSCAPE : PRN_PDF_ORIENT_PORTRAIT;
    po.quality = 1U;
    po.color_mode = (color_mode == SCAN_MODE_BW) ? PRN_PDF_COLOR_MONO1 :
                    (color_mode == SCAN_MODE_GRAY ? PRN_PDF_COLOR_GRAY8 : PRN_PDF_COLOR_FORCE_RGB);
    po.margin_pt = 36U;
    po.copies = 1U;
    po.title = "AmigaOS68k Direct Scan";
    uint8_t *pdf = NULL;
    uint32_t plen = 0U;
    if (prn_pdf_build_image(argb, w, h, &po, &pdf, &plen, NULL) != 0 || !pdf) return -1;
    int rc = wb_file_write_all(path, pdf, plen);
    wb_free(pdf);
    if (out_bytes) *out_bytes = (rc == 0) ? plen : 0U;
    return rc;
}

int scan_copy_to_printer(const ULONG *argb, uint32_t w, uint32_t h,
                         const scan_prefs_t *prefs, char *status_out, uint32_t status_sz) {
    sc_ensure_init();
    if (!argb || w == 0U || h == 0U) return -1;
    const scan_prefs_t *p = prefs ? prefs : &g_scan_prefs;
    uint8_t pcm = (p->color_mode == SCAN_MODE_BW) ? PRN_PDF_COLOR_MONO1 :
                  (p->color_mode == SCAN_MODE_GRAY ? PRN_PDF_COLOR_GRAY8 : PRN_PDF_COLOR_FORCE_RGB);
#ifdef PFS3_FREESTANDING
    k68_prn_prefs_t pp;
    prn_reset_default_prefs(&pp);
    pp.driver_mode = p->copy_printer_drv;
    pp.transport = p->copy_printer_trans;
    pp.color_mode = pcm;
    pp.orientation = (w > h) ? PRN_PDF_ORIENT_LANDSCAPE : PRN_PDF_ORIENT_PORTRAIT;
    pp.net_port = p->copy_printer_port ? p->copy_printer_port : PRN_PORT_IPP;
    sc_copy_str(pp.net_host, sizeof(pp.net_host), p->copy_printer_host);
    if (p->preview_before_copy && wb_desktop_is_running()) {
        wb_app_print_requester("Scanner Copy", argb, w, h, "Scanner Copy", &pp, FALSE, FALSE);
        if (status_out) wb_snprintf(status_out, status_sz, "PrintRequester: awaiting confirm for %s", prn_vendor_driver_name(pp.driver_mode));
        return 0;
    }
    if (pp.driver_mode == PRN_DRV_PDF && pp.transport == PRN_TRANS_FILE) {
        ULONG pb = 0U;
        const char *cp_path = "/tmp/PrintSpool/scan_copy.pdf";
        fs_stat_t st_dir;
        if (vfs_stat("/tmp/PrintSpool", &st_dir) != 0 && vfs_mkdir("/tmp/PrintSpool") != 0) {
            cp_path = "RAM:scan_copy.pdf";
        }
        int rc = scan_save_pdf_file(argb, w, h, p->color_mode, cp_path, &pb);
        if (rc == 0 && status_out) wb_snprintf(status_out, status_sz, "Copied to PDF %s (%uB)", cp_path, (unsigned)pb);
        return rc;
    }
    prn_pdl_opts_t po;
    wb_memset(&po, 0, sizeof(po));
    po.driver_mode = pp.driver_mode;
    po.paper_size = pp.paper_size;
    po.orientation = pp.orientation;
    po.quality = 1U;
    po.color_mode = pcm;
    po.margin_pt = 36U;
    po.copies = 1U;
    po.title = "Scanner Copy";
    uint8_t *job = NULL;
    uint32_t jlen = 0U;
    if (prn_vendor_encode_image(argb, w, h, &po, &job, &jlen, NULL) != 0 || !job) return -1;
    int rc = -1;
    if (pp.transport == PRN_TRANS_WIFI_IPP) {
        prn_ipp_status_t ist;
        rc = prn_wifi_ipp_print(pp.net_host, pp.net_port, "/ipp/print",
                                prn_vendor_mime_type(pp.driver_mode), "Scanner Copy", job, jlen, &ist);
        if (rc == 0 && status_out) wb_snprintf(status_out, status_sz, "Copy->IPP OK st=0x%04x (%uB)", (unsigned)ist.status_code, (unsigned)jlen);
    } else if (pp.transport == PRN_TRANS_WIFI_RAW9100) {
        rc = prn_wifi_raw9100_send(pp.net_host, pp.net_port ? pp.net_port : PRN_PORT_RAW9100, job, jlen);
        if (rc == 0 && status_out) wb_snprintf(status_out, status_sz, "Copy->RAW9100 OK (%uB)", (unsigned)jlen);
    } else if (pp.transport == PRN_TRANS_WIFI_BJNP) {
        rc = prn_wifi_bjnp_print(pp.net_host, pp.net_port ? pp.net_port : PRN_PORT_BJNP, "Scanner Copy", job, jlen);
        if (rc == 0 && status_out) wb_snprintf(status_out, status_sz, "Copy->BJNP OK (%uB)", (unsigned)jlen);
    } else {
        pv_w32(KPV_PRN_BASE + 0x0C, k68_pv_buf_to_pa(job));
        pv_w32(KPV_PRN_BASE + 0x10, jlen);
        pv_w32(KPV_PRN_BASE + 0x00, 1U);
        rc = (pv_r32(KPV_PRN_BASE + 0x14) == 0U) ? 0 : -1;
        if (rc == 0 && status_out) wb_snprintf(status_out, status_sz, "Copy->USB/Spool OK (%uB)", (unsigned)jlen);
    }
    wb_free(job);
    return rc;
#else
    prn_pdl_opts_t po;
    wb_memset(&po, 0, sizeof(po));
    po.driver_mode = p->copy_printer_drv;
    po.color_mode = pcm;
    po.quality = 1U;
    po.margin_pt = 36U;
    po.copies = 1U;
    po.title = "Scanner Copy";
    uint8_t *job = NULL;
    uint32_t jlen = 0U;
    if (prn_vendor_encode_image(argb, w, h, &po, &job, &jlen, NULL) != 0 || !job) return -1;
    wb_free(job);
    if (status_out) wb_snprintf(status_out, status_sz, "Host copy encoded %uB", (unsigned)jlen);
    return 0;
#endif
}

/* ==================== scanner.device v40.1 Dispatch & 8 LVOs ==================== */
void Scan_GetPrefs(scan_prefs_t *out) { scan_prefs_get(out); }
void Scan_SetPrefs(const scan_prefs_t *in) { scan_prefs_set(in); }
LONG Scan_Discover(const char *probe_host, scan_discovered_t *out_list, LONG max_out) {
    return (LONG)scan_discover_all(probe_host, 0U, out_list, (int)max_out);
}
LONG Scan_Acquire(const scan_prefs_t *prefs, scan_image_t *out_img) {
    return (LONG)scan_acquire_image(prefs, FALSE, out_img, NULL, 0U);
}
LONG Scan_CropScale(const scan_image_t *src, const scan_crop_rect_t *crop,
                    const scan_prefs_t *prefs, scan_image_t *out_img) {
    if (!src || !src->argb || !out_img) return -1;
    scan_prefs_t def;
    if (!prefs) { scan_prefs_get(&def); prefs = &def; }
    wb_memset(out_img, 0, sizeof(*out_img));
    out_img->mode = prefs->color_mode;
    return (LONG)dt_pic_crop_scale(src->argb, src->w, src->h, crop,
                                   prefs->out_scale_w, prefs->out_scale_h,
                                   prefs->keep_aspect ? TRUE : FALSE,
                                   prefs->color_mode, prefs->brightness, prefs->contrast,
                                   &out_img->argb, &out_img->w, &out_img->h);
}
LONG Scan_SaveFormat(const scan_image_t *img, const char *path, ULONG fmt) {
    if (!img || !img->argb || !path) return -1;
    return (LONG)scan_save_format_file(img->argb, img->w, img->h, img->mode, (uint8_t)fmt, path, NULL);
}
LONG Scan_SavePDF(const scan_image_t *img, const char *path) {
    if (!img || !img->argb || !path) return -1;
    return (LONG)scan_save_pdf_file(img->argb, img->w, img->h, img->mode, path, NULL);
}
LONG Scan_CopyToPrinter(const scan_image_t *img, const scan_prefs_t *prefs) {
    if (!img || !img->argb) return -1;
    return (LONG)scan_copy_to_printer(img->argb, img->w, img->h, prefs, NULL, 0U);
}

LONG scanner_dev_dispatch(struct IORequest *ior) {
    sc_ensure_init();
    if (!ior) return -1;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    io->io_Error = 0;
    io->io_Actual = 0;
    switch (ior->io_Command) {
        case CMD_RESET:
#ifdef PFS3_FREESTANDING
            pv_w32(KPV_SCAN_BASE + 0x04, 1U);
#endif
            return 0;
        case SCAN_CMD_GETPREFS:
            if (io->io_Data && io->io_Length >= sizeof(scan_prefs_t)) {
                scan_prefs_get((scan_prefs_t *)io->io_Data);
                io->io_Actual = sizeof(scan_prefs_t);
            }
            return 0;
        case SCAN_CMD_SETPREFS:
            if (io->io_Data && io->io_Length >= sizeof(scan_prefs_t)) {
                scan_prefs_set((const scan_prefs_t *)io->io_Data);
                io->io_Actual = sizeof(scan_prefs_t);
            }
            return 0;
        case SCAN_CMD_GETINFO:
            if (io->io_Data && io->io_Length > 0U) {
                char msg[96];
                wb_snprintf(msg, sizeof(msg), "scanner.device 40.1 (%s, %s)",
                            scan_driver_name(g_scan_prefs.driver_id),
                            scan_transport_name(g_scan_prefs.transport));
                size_t n = wb_strlen(msg);
                if (n + 1U > io->io_Length) n = io->io_Length - 1U;
                wb_memcpy(io->io_Data, msg, n);
                ((char *)io->io_Data)[n] = '\0';
                io->io_Actual = (ULONG)n;
            }
            return 0;
        case NSCMD_DEVICEQUERY:
            if (!io->io_Data || io->io_Length < 16U) {
                io->io_Error = (BYTE)IOERR_BADLENGTH;
                return IOERR_BADLENGTH;
            }
            {
                static const UWORD cmds[] = {
                    CMD_RESET, SCAN_CMD_GETPREFS, SCAN_CMD_SETPREFS, SCAN_CMD_GETINFO,
                    NSCMD_DEVICEQUERY, 0
                };
                UBYTE *q = (UBYTE *)io->io_Data;
                wb_memset(q, 0, 16);
#ifdef __m68k__
                q[4] = 0; q[5] = 0; q[6] = 0; q[7] = 16;
                q[8] = 0; q[9] = (UBYTE)NSDEVTYPE_UNKNOWN;
                ULONG cp = (ULONG)(uintptr_t)cmds;
                q[12] = (UBYTE)(cp >> 24); q[13] = (UBYTE)(cp >> 16);
                q[14] = (UBYTE)(cp >> 8);  q[15] = (UBYTE)cp;
#else
                ULONG sz = 16, cp = (ULONG)(uintptr_t)cmds;
                UWORD dt = (UWORD)NSDEVTYPE_UNKNOWN;
                wb_memcpy(q + 4, &sz, 4);
                wb_memcpy(q + 8, &dt, 2);
                wb_memcpy(q + 12, &cp, 4);
#endif
                io->io_Actual = 16U;
            }
            return 0;
        default:
            io->io_Error = (BYTE)IOERR_NOCMD;
            return IOERR_NOCMD;
    }
}

/* ==================== AmigaDOS CLI Commands ==================== */
#ifdef PFS3_FREESTANDING
static void sc_tok(const char **pp, char *out, size_t osz) {
    const char *p = *pp;
    while (*p == ' ' || *p == '\t') p++;
    size_t i = 0U;
    BOOL q = (*p == '"');
    if (q) p++;
    while (*p && (q ? (*p != '"') : (*p != ' ' && *p != '\t'))) {
        if (i + 1U < osz) out[i++] = *p;
        p++;
    }
    if (q && *p == '"') p++;
    out[i] = '\0';
    *pp = p;
}

static int sc_parse_drv(const char *s) {
    if (k68_stricmp(s, "EPSON_ESCI") == 0) return (int)SCAN_DRV_EPSON_ESCI;
    if (k68_stricmp(s, "EPSON_ESCL") == 0) return (int)SCAN_DRV_EPSON_ESCL;
    if (k68_stricmp(s, "HP_SCL") == 0) return (int)SCAN_DRV_HP_SCL;
    if (k68_stricmp(s, "HP_ESCL") == 0) return (int)SCAN_DRV_HP_ESCL;
    if (k68_stricmp(s, "CANON_PIXMA") == 0) return (int)SCAN_DRV_CANON_PIXMA;
    if (k68_stricmp(s, "CANON_ESCL") == 0) return (int)SCAN_DRV_CANON_ESCL;
    return -1;
}

static int sc_parse_prn_drv(const char *s) {
    if (k68_stricmp(s, "PDF") == 0) return (int)PRN_DRV_PDF;
    if (k68_stricmp(s, "EPSON_ESCP2") == 0) return (int)PRN_DRV_EPSON_ESCP2;
    if (k68_stricmp(s, "EPSON_ESCPR") == 0) return (int)PRN_DRV_EPSON_ESCPR;
    if (k68_stricmp(s, "HP_PCL3") == 0) return (int)PRN_DRV_HP_PCL3;
    if (k68_stricmp(s, "HP_PCL5") == 0) return (int)PRN_DRV_HP_PCL5;
    if (k68_stricmp(s, "CANON_BJC") == 0) return (int)PRN_DRV_CANON_BJC;
    if (k68_stricmp(s, "CANON_PWG") == 0) return (int)PRN_DRV_CANON_PWG;
    return -1;
}

static void sc_parse_quad(const char *s, int *a, int *b, int *c, int *d) {
    const char *p = s;
    *a = sc_parse_u32(&p, 0); if (*p == ',' || *p == 'x') p++;
    *b = sc_parse_u32(&p, 0); if (*p == ',' || *p == 'x') p++;
    *c = sc_parse_u32(&p, 0); if (*p == ',' || *p == 'x') p++;
    *d = sc_parse_u32(&p, 0);
}

int cmd_scanner(const char *args) {
    sc_ensure_init();
    int mode_ovr = -1, cx = 0, cy = 0, cw = 0, ch = 0, sw = 0, sh = 0;
    BOOL copy_req = FALSE;
    const char *p = args ? args : "";
    char tok[64];
    while (1) {
        sc_tok(&p, tok, sizeof(tok));
        if (!tok[0]) break;
        if (k68_stricmp(tok, "BW") == 0) mode_ovr = (int)SCAN_MODE_BW;
        else if (k68_stricmp(tok, "GRAY") == 0) mode_ovr = (int)SCAN_MODE_GRAY;
        else if (k68_stricmp(tok, "COLOR") == 0 || k68_stricmp(tok, "COLOUR") == 0) mode_ovr = (int)SCAN_MODE_COLOR;
        else if (k68_stricmp(tok, "COPYREQ") == 0) copy_req = TRUE;
        else if (k68_stricmp(tok, "CROP") == 0) {
            sc_tok(&p, tok, sizeof(tok));
            sc_parse_quad(tok, &cx, &cy, &cw, &ch);
        } else if (k68_stricmp(tok, "SCALE") == 0) {
            sc_tok(&p, tok, sizeof(tok));
            const char *q = tok;
            sw = sc_parse_u32(&q, 0); if (*q == ',' || *q == 'x') q++;
            sh = sc_parse_u32(&q, 0);
        }
    }
    if (wb_desktop_is_running()) {
        wb_app_scanner_ex(mode_ovr, cx, cy, cw, ch, sw, sh, copy_req);
        if (copy_req) kcon_puts("PrintRequester: Scanner copy requester opened.\n");
        else kcon_puts("Scanner: opened Workbench Scanner application.\n");
        return 0;
    }
    kcon_puts("Scanner: Workbench not running; use 'Scan ...' for CLI scans.\n");
    return 0;
}

int cmd_scannerprefs(const char *args) {
    sc_ensure_init();
    const char *p = args ? args : "";
    char tok[64];
    sc_tok(&p, tok, sizeof(tok));
    if (!tok[0]) {
        if (wb_desktop_is_running()) { wb_app_prefs_scanner(); return 0; }
        sc_copy_str(tok, sizeof(tok), "STATUS");
    }
    if (k68_stricmp(tok, "DRIVERS") == 0) {
        for (uint8_t i = 0; i <= SCAN_DRV_MAX; i++) kcon_printf("  [%u] %s\n", (unsigned)i, scan_driver_name(i));
        return 0;
    }
    if (k68_stricmp(tok, "DISCOVER") == 0) {
        char hp[80]; sc_tok(&p, hp, sizeof(hp));
        scan_discovered_t list[8];
        int n = scan_discover_all(hp[0] ? hp : NULL, 0U, list, 8);
        kcon_printf("ScannerPrefs: discovered %d scanner(s):\n", n);
        for (int i = 0; i < n; i++) {
            kcon_printf("  [%d] %s %s (%s %s:%u) rec=%s\n", i, list[i].mfg, list[i].model,
                        list[i].proto, list[i].host, (unsigned)list[i].port, scan_driver_name(list[i].rec_driver));
        }
        return 0;
    }
    if (k68_stricmp(tok, "STATUS") == 0) {
        kcon_printf("ScannerPrefs: drv=%s trans=%s host=%s:%u mode=%s dpi=%u fmt=%s copy=%s\n",
                    scan_driver_name(g_scan_prefs.driver_id), scan_transport_name(g_scan_prefs.transport),
                    g_scan_prefs.net_host, (unsigned)g_scan_prefs.net_port,
                    scan_mode_name(g_scan_prefs.color_mode), (unsigned)g_scan_prefs.dpi,
                    dt_pic_fmt_name(g_scan_prefs.out_format),
                    prn_vendor_driver_name(g_scan_prefs.copy_printer_drv));
        return 0;
    }
    /* Parse key/value updates */
    while (tok[0]) {
        char val[96];
        if (k68_stricmp(tok, "DRIVER") == 0) { sc_tok(&p, val, sizeof(val)); int d = sc_parse_drv(val); if (d >= 0) g_scan_prefs.driver_id = (uint8_t)d; }
        else if (k68_stricmp(tok, "TRANSPORT") == 0) {
            sc_tok(&p, val, sizeof(val));
            if (k68_stricmp(val, "USB") == 0) g_scan_prefs.transport = SCAN_TRANS_USB;
            else if (k68_stricmp(val, "ESCL") == 0) g_scan_prefs.transport = SCAN_TRANS_WIFI_ESCL;
            else if (k68_stricmp(val, "BJNP") == 0) g_scan_prefs.transport = SCAN_TRANS_WIFI_BJNP;
            else if (k68_stricmp(val, "VIRTUAL") == 0) g_scan_prefs.transport = SCAN_TRANS_VIRTUAL;
        } else if (k68_stricmp(tok, "HOST") == 0) { sc_tok(&p, val, sizeof(val)); sc_copy_str(g_scan_prefs.net_host, sizeof(g_scan_prefs.net_host), val); }
        else if (k68_stricmp(tok, "PORT") == 0) { sc_tok(&p, val, sizeof(val)); g_scan_prefs.net_port = (uint16_t)k68_atoi(val); }
        else if (k68_stricmp(tok, "MODE") == 0) {
            sc_tok(&p, val, sizeof(val));
            if (k68_stricmp(val, "BW") == 0) g_scan_prefs.color_mode = SCAN_MODE_BW;
            else if (k68_stricmp(val, "GRAY") == 0) g_scan_prefs.color_mode = SCAN_MODE_GRAY;
            else g_scan_prefs.color_mode = SCAN_MODE_COLOR;
        } else if (k68_stricmp(tok, "DPI") == 0) { sc_tok(&p, val, sizeof(val)); g_scan_prefs.dpi = (uint16_t)k68_atoi(val); }
        else if (k68_stricmp(tok, "FORMAT") == 0) { sc_tok(&p, val, sizeof(val)); int f = dt_pic_fmt_from_name(val); if (f >= 0) g_scan_prefs.out_format = (uint8_t)f; }
        else if (k68_stricmp(tok, "PRINTER") == 0) { sc_tok(&p, val, sizeof(val)); int pd = sc_parse_prn_drv(val); if (pd >= 0) g_scan_prefs.copy_printer_drv = (uint8_t)pd; }
        else if (k68_stricmp(tok, "SAVE") == 0) { (void)scan_prefs_save(TRUE); kcon_puts("ScannerPrefs: saved ENV:/ENVARC:Sys/scanner.prefs.\n"); }
        sc_tok(&p, tok, sizeof(tok));
    }
    return 0;
}

int cmd_scan(const char *args) {
    sc_ensure_init();
    scan_prefs_t sp = g_scan_prefs;
    scan_crop_rect_t crop = { 0U, 0U, 0U, 0U };
    BOOL do_pdf = FALSE, do_copy = FALSE, do_prev = FALSE;
    char out_path[128]; out_path[0] = '\0';
    sp.preview_before_copy = 0U; /* CLI copy sends directly unless REQUEST given */

    const char *p = args ? args : "";
    char tok[96], val[96];
    while (1) {
        sc_tok(&p, tok, sizeof(tok));
        if (!tok[0]) break;
        if (k68_stricmp(tok, "PREVIEW") == 0) do_prev = TRUE;
        else if (k68_stricmp(tok, "COPY") == 0) do_copy = TRUE;
        else if (k68_stricmp(tok, "REQUEST") == 0) { do_copy = TRUE; sp.preview_before_copy = 1U; }
        else if (k68_stricmp(tok, "FILE") == 0) { sc_tok(&p, out_path, sizeof(out_path)); }
        else if (k68_stricmp(tok, "PDF") == 0) { do_pdf = TRUE; sc_tok(&p, out_path, sizeof(out_path)); }
        else if (k68_stricmp(tok, "DRIVER") == 0) { sc_tok(&p, val, sizeof(val)); int d = sc_parse_drv(val); if (d >= 0) sp.driver_id = (uint8_t)d; }
        else if (k68_stricmp(tok, "TRANSPORT") == 0) {
            sc_tok(&p, val, sizeof(val));
            if (k68_stricmp(val, "USB") == 0) sp.transport = SCAN_TRANS_USB;
            else if (k68_stricmp(val, "ESCL") == 0) sp.transport = SCAN_TRANS_WIFI_ESCL;
            else if (k68_stricmp(val, "BJNP") == 0) sp.transport = SCAN_TRANS_WIFI_BJNP;
            else if (k68_stricmp(val, "VIRTUAL") == 0) sp.transport = SCAN_TRANS_VIRTUAL;
        } else if (k68_stricmp(tok, "HOST") == 0) { sc_tok(&p, val, sizeof(val)); sc_copy_str(sp.net_host, sizeof(sp.net_host), val); }
        else if (k68_stricmp(tok, "PORT") == 0) { sc_tok(&p, val, sizeof(val)); sp.net_port = (uint16_t)k68_atoi(val); }
        else if (k68_stricmp(tok, "MODE") == 0) {
            sc_tok(&p, val, sizeof(val));
            if (k68_stricmp(val, "BW") == 0) sp.color_mode = SCAN_MODE_BW;
            else if (k68_stricmp(val, "GRAY") == 0) sp.color_mode = SCAN_MODE_GRAY;
            else sp.color_mode = SCAN_MODE_COLOR;
        } else if (k68_stricmp(tok, "DPI") == 0) { sc_tok(&p, val, sizeof(val)); sp.dpi = (uint16_t)k68_atoi(val); }
        else if (k68_stricmp(tok, "FORMAT") == 0) { sc_tok(&p, val, sizeof(val)); int f = dt_pic_fmt_from_name(val); if (f >= 0) sp.out_format = (uint8_t)f; }
        else if (k68_stricmp(tok, "ASPECT") == 0) { sc_tok(&p, val, sizeof(val)); sp.keep_aspect = (k68_stricmp(val, "OFF") != 0 && k68_stricmp(val, "0") != 0) ? 1U : 0U; }
        else if (k68_stricmp(tok, "CROP") == 0) {
            sc_tok(&p, val, sizeof(val));
            int a, b, c, d; sc_parse_quad(val, &a, &b, &c, &d);
            crop.x = (uint32_t)a; crop.y = (uint32_t)b; crop.w = (uint32_t)c; crop.h = (uint32_t)d;
        } else if (k68_stricmp(tok, "SCALE") == 0) {
            sc_tok(&p, val, sizeof(val));
            const char *q = val;
            sp.out_scale_w = (uint16_t)sc_parse_u32(&q, 0); if (*q == ',' || *q == 'x') q++;
            sp.out_scale_h = (uint16_t)sc_parse_u32(&q, 0);
        } else if (k68_stricmp(tok, "PRINTER") == 0) { sc_tok(&p, val, sizeof(val)); int pd = sc_parse_prn_drv(val); if (pd >= 0) sp.copy_printer_drv = (uint8_t)pd; }
        else if (k68_stricmp(tok, "PRNTRANS") == 0) {
            sc_tok(&p, val, sizeof(val));
            if (k68_stricmp(val, "IPP") == 0) sp.copy_printer_trans = PRN_TRANS_WIFI_IPP;
            else if (k68_stricmp(val, "RAW9100") == 0) sp.copy_printer_trans = PRN_TRANS_WIFI_RAW9100;
            else if (k68_stricmp(val, "BJNP") == 0) sp.copy_printer_trans = PRN_TRANS_WIFI_BJNP;
            else if (k68_stricmp(val, "USB") == 0) sp.copy_printer_trans = PRN_TRANS_USB;
            else sp.copy_printer_trans = PRN_TRANS_FILE;
        } else if (k68_stricmp(tok, "PRNHOST") == 0) { sc_tok(&p, val, sizeof(val)); sc_copy_str(sp.copy_printer_host, sizeof(sp.copy_printer_host), val); }
        else if (k68_stricmp(tok, "PRNPORT") == 0) { sc_tok(&p, val, sizeof(val)); sp.copy_printer_port = (uint16_t)k68_atoi(val); }
    }

    scan_image_t raw_img;
    char st[128]; st[0] = '\0';
    if (scan_acquire_image(&sp, do_prev, &raw_img, st, sizeof(st)) != 0 || !raw_img.argb) {
        kcon_printf("Scan: acquire failed (%s)\n", st[0] ? st : "error");
        return 10;
    }

    ULONG *final_px = raw_img.argb;
    uint32_t fw = raw_img.w, fh = raw_img.h;
    if (crop.w > 0U || sp.out_scale_w > 0U || sp.out_scale_h > 0U) {
        ULONG *proc = NULL;
        if (dt_pic_crop_scale(raw_img.argb, raw_img.w, raw_img.h,
                              (crop.w > 0U && crop.h > 0U) ? &crop : NULL,
                              sp.out_scale_w, sp.out_scale_h, sp.keep_aspect ? TRUE : FALSE,
                              sp.color_mode, sp.brightness, sp.contrast, &proc, &fw, &fh) == 0 && proc) {
            wb_free(raw_img.argb);
            final_px = proc;
        }
    }
    kcon_printf("Scan: %s -> %ux%u %s\n", st, (unsigned)fw, (unsigned)fh, scan_mode_name(sp.color_mode));

    int rc = 0;
    if (do_pdf) {
        const char *tp = out_path[0] ? out_path : "RAM:scan.pdf";
        ULONG pb = 0U;
        rc = scan_save_pdf_file(final_px, fw, fh, sp.color_mode, tp, &pb);
        if (rc == 0) kcon_printf("Scan: saved PDF '%s' (%u B)\n", tp, (unsigned)pb);
        else kcon_printf("Scan: failed saving PDF '%s'\n", tp);
    } else if (out_path[0]) {
        ULONG fb = 0U;
        rc = scan_save_format_file(final_px, fw, fh, sp.color_mode, sp.out_format, out_path, &fb);
        if (rc == 0) kcon_printf("Scan: saved %s '%s' (%u B)\n", dt_pic_fmt_name(sp.out_format), out_path, (unsigned)fb);
        else kcon_printf("Scan: failed saving '%s'\n", out_path);
    }
    if (do_copy && rc == 0) {
        char cst[128]; cst[0] = '\0';
        rc = scan_copy_to_printer(final_px, fw, fh, &sp, cst, sizeof(cst));
        kcon_printf("Scan: %s\n", cst[0] ? cst : (rc == 0 ? "copy OK" : "copy failed"));
    }
    wb_free(final_px);
    return (rc == 0) ? 0 : 10;
}
#endif /* PFS3_FREESTANDING */
