#include "ukernel.h"

/* Clean-room USB Scanner Host Driver (Class 0x06 Still Image +
 * Epson 0x04B8 / HP 0x03F0 / Canon 0x04A9 Class 0xFF Bulk) with built-in
 * virtual-usb-scanner fallback supporting ESC/I, SCL, and PIXMA/MFNP. */

#define SCAN_BUF_CAP 262144U /* up to 256x256 RGB24 + header */

typedef struct {
    bool           used;
    uk_usb_iface_t iface;
    uint16_t       vid;
    uint16_t       pid;
} usb_scan_dev_t;

static usb_scan_dev_t g_usb_scan[4];
static int            g_usb_scan_cnt = 0;

static uint8_t  g_vscan_buf[SCAN_BUF_CAP];
static uint32_t g_vscan_len = 0;
static uint32_t g_vscan_pos = 0;
static uint32_t g_vscan_seq = 0;

static int parse_u32(const char **pp, uint32_t def) {
    const char *p = *pp;
    while (*p == ' ' || *p == '\t') p++;
    if (*p < '0' || *p > '9') { *pp = p; return (int)def; }
    uint32_t v = 0;
    while (*p >= '0' && *p <= '9') { v = v * 10U + (uint32_t)(*p - '0'); p++; }
    *pp = p;
    return (int)v;
}

static bool starts_with(const uint8_t *buf, uint32_t len, const char *pfx) {
    uint32_t i = 0;
    while (pfx[i]) {
        if (i >= len || buf[i] != (uint8_t)pfx[i]) return false;
        i++;
    }
    return true;
}

static void vscan_gen_chart(const char *tag, uint32_t w, uint32_t h, uint32_t mode, uint32_t dpi) {
    if (w < 16U) w = 16U;
    if (w > 240U) w = 240U;
    if (h < 16U) h = 16U;
    if (h > 240U) h = 240U;
    if (mode > 2U) mode = 0U;
    uint32_t row_bytes = (mode == 0U) ? (w * 3U) : (mode == 1U ? w : ((w + 7U) / 8U));
    char hdr[64];
    ksnprintf(hdr, sizeof(hdr), "%s %u %u %u %u\n",
              tag, (unsigned)w, (unsigned)h, (unsigned)mode, (unsigned)dpi);
    uint32_t hl = 0U;
    while (hl < sizeof(hdr) && hdr[hl]) hl++;
    if (hl + row_bytes * h > SCAN_BUF_CAP) {
        h = (SCAN_BUF_CAP - hl) / (row_bytes ? row_bytes : 1U);
    }
    kmemcpy(g_vscan_buf, hdr, (size_t)hl);
    uint8_t *px = g_vscan_buf + hl;
    g_vscan_seq++;

    for (uint32_t y = 0; y < h; y++) {
        uint8_t *row = px + y * row_bytes;
        if (mode == 2U) kmemset(row, 0, row_bytes);
        for (uint32_t x = 0; x < w; x++) {
            /* Deterministic calibration document: border, registration marks, color bars, gray ramp, grid */
            uint8_t r = 248U, g = 248U, b = 246U;
            bool border = (x < 3U || x >= w - 3U || y < 3U || y >= h - 3U);
            bool corner = ((x >= 6U && x < 16U) || (x >= w - 16U && x < w - 6U)) &&
                          ((y >= 6U && y < 16U) || (y >= h - 16U && y < h - 6U));
            if (border) {
                r = 24U; g = 36U; b = 56U;
            } else if (corner) {
                r = 20U; g = 20U; b = 20U;
            } else if (y >= h / 12U && y < h / 4U && x >= w / 16U && x < (w * 15U) / 16U) {
                /* Header banner */
                r = 32U; g = 74U; b = 135U;
                if (y > h / 8U && y < h / 5U && ((x / 5U) & 1U) == 0U && x > w / 10U && x < (w * 3U) / 4U) {
                    r = 250U; g = 250U; b = 250U;
                }
            } else if (y >= h / 3U && y < (h * 5U) / 9U && x >= w / 12U && x < (w * 11U) / 12U) {
                /* 6-segment colour bars */
                uint32_t bw = (w * 10U) / 12U;
                uint32_t seg = ((x - w / 12U) * 6U) / (bw ? bw : 1U);
                if (seg == 0U) { r = 220U; g = 40U;  b = 40U;  }
                else if (seg == 1U) { r = 235U; g = 185U; b = 30U;  }
                else if (seg == 2U) { r = 45U;  g = 175U; b = 75U;  }
                else if (seg == 3U) { r = 40U;  g = 170U; b = 205U; }
                else if (seg == 4U) { r = 55U;  g = 90U;  b = 200U; }
                else                { r = 175U; g = 65U;  b = 170U; }
            } else if (y >= (h * 5U) / 9U && y < (h * 2U) / 3U && x >= w / 12U && x < (w * 11U) / 12U) {
                /* Grayscale step ramp */
                uint32_t rw = (w * 10U) / 12U;
                uint32_t gr = ((x - w / 12U) * 255U) / (rw ? rw : 1U);
                r = g = b = (uint8_t)gr;
            } else if (y >= (h * 7U) / 10U && y < (h * 11U) / 12U && x >= w / 12U && x < (w * 11U) / 12U) {
                /* Fine grid + diagonal fiducial */
                uint32_t gx = x - w / 12U, gy = y - (h * 7U) / 10U;
                if ((gx % 12U) == 0U || (gy % 10U) == 0U) { r = 80U; g = 90U; b = 105U; }
                int dx = (int)gx - (int)(gy * 3U);
                if (dx >= -2 && dx <= 2) { r = 210U; g = 45U; b = 45U; }
            }
            if (mode == 0U) {
                row[x * 3U + 0U] = r;
                row[x * 3U + 1U] = g;
                row[x * 3U + 2U] = b;
            } else {
                uint32_t lum = (r * 77U + g * 150U + b * 29U) >> 8;
                if (mode == 1U) {
                    row[x] = (uint8_t)lum;
                } else if (lum >= 128U) {
                    row[x >> 3] |= (uint8_t)(0x80U >> (x & 7U));
                }
            }
        }
    }
    g_vscan_len = hl + row_bytes * h;
    g_vscan_pos = 0U;
}

static int scan_get_status(void) {
    int st = 1; /* present */
    if (g_usb_scan_cnt > 0) st |= 2; /* real USB xHCI */
    if (g_vscan_pos < g_vscan_len) st |= 4; /* RX data ready */
    return st;
}

static uint32_t scan_get_vid_pid(void) {
    if (g_usb_scan_cnt > 0) {
        return ((uint32_t)g_usb_scan[0].vid << 16) | (uint32_t)g_usb_scan[0].pid;
    }
    return 0U;
}

static int scan_get_info(char *out_buf, uint32_t max_len) {
    if (!out_buf || max_len == 0U) return 0;
    if (g_usb_scan_cnt > 0) {
        const char *vnd = "USB-Scan";
        if (g_usb_scan[0].vid == 0x04B8U) vnd = "Epson";
        else if (g_usb_scan[0].vid == 0x03F0U) vnd = "HP";
        else if (g_usb_scan[0].vid == 0x04A9U) vnd = "Canon";
        ksnprintf(out_buf, max_len, "usb|vid=%04x|pid=%04x|name=%s-USB-Scanner",
                  (unsigned)g_usb_scan[0].vid, (unsigned)g_usb_scan[0].pid, vnd);
    } else {
        ksnprintf(out_buf, max_len, "virtual|vid=0000|pid=0000|name=Virtual-USB-Scanner");
    }
    uint32_t n = 0U;
    while (n < max_len && out_buf[n]) n++;
    return (int)n;
}

static int scan_reset(void) {
    g_vscan_len = 0U;
    g_vscan_pos = 0U;
    return 0;
}

static int scan_xfer_out(const uint8_t *buf, uint32_t len, uint32_t arg0) {
    (void)arg0;
    if (!buf || len == 0U) return 0;
    if (g_usb_scan_cnt > 0 && g_usb_scan[0].iface.ep_out) {
        uint32_t act = 0;
        int rc = xhci_bulk_xfer(&g_usb_scan[0].iface, false, (void *)buf, len, &act);
        return (rc == 0) ? (int)act : rc;
    }
    /* Virtual USB scanner command parser (Epson ESC/I, HP SCL, Canon PIXMA/MFNP) */
    char cmd[96];
    uint32_t n = (len < sizeof(cmd) - 1U) ? len : (sizeof(cmd) - 1U);
    kmemcpy(cmd, buf, n);
    cmd[n] = '\0';

    if (len >= 2U && buf[0] == 0x1BU && buf[1] == 'i') {
        const char *id = "OK ESC/I EPSON Virtual-Perfection-V600";
        uint32_t il = (uint32_t)kstrlen(id);
        kmemcpy(g_vscan_buf, id, il);
        g_vscan_len = il; g_vscan_pos = 0U;
        return (int)len;
    }
    if (len >= 3U && buf[0] == 0x1BU && buf[1] == '*' && buf[2] == 's') {
        const char *id = "OK SCL HP Virtual-ScanJet-Pro";
        uint32_t il = (uint32_t)kstrlen(id);
        kmemcpy(g_vscan_buf, id, il);
        g_vscan_len = il; g_vscan_pos = 0U;
        return (int)len;
    }
    if (len >= 2U && buf[0] == 0xD4U && buf[1] == 0x60U) {
        const char *id = "OK PIXMA CANON Virtual-LiDE-400";
        uint32_t il = (uint32_t)kstrlen(id);
        kmemcpy(g_vscan_buf, id, il);
        g_vscan_len = il; g_vscan_pos = 0U;
        return (int)len;
    }
    const char *p = NULL;
    const char *tag = NULL;
    if (starts_with(buf, len, "SCAN ")) { p = cmd + 5; tag = "ESCI_IMG"; }
    else if (starts_with(buf, len, "SCL ")) { p = cmd + 4; tag = "SCL_IMG"; }
    else if (starts_with(buf, len, "PIXMA ")) { p = cmd + 6; tag = "PIXMA_IMG"; }
    if (p && tag) {
        uint32_t w = (uint32_t)parse_u32(&p, 160U);
        uint32_t h = (uint32_t)parse_u32(&p, 120U);
        uint32_t mode = (uint32_t)parse_u32(&p, 0U);
        uint32_t dpi = (uint32_t)parse_u32(&p, 150U);
        vscan_gen_chart(tag, w, h, mode, dpi);
        return (int)len;
    }
    return (int)len;
}

static int scan_xfer_in(uint8_t *buf, uint32_t max_len, uint32_t arg0) {
    (void)arg0;
    if (!buf || max_len == 0U) return 0;
    if (g_usb_scan_cnt > 0 && g_usb_scan[0].iface.ep_in) {
        uint32_t act = 0;
        int rc = xhci_bulk_xfer(&g_usb_scan[0].iface, true, buf, max_len, &act);
        return (rc == 0) ? (int)act : rc;
    }
    if (g_vscan_pos >= g_vscan_len) return 0;
    uint32_t avail = g_vscan_len - g_vscan_pos;
    uint32_t take = (avail < max_len) ? avail : max_len;
    kmemcpy(buf, g_vscan_buf + g_vscan_pos, take);
    g_vscan_pos += take;
    return (int)take;
}

static const uk_scanner_ops_t g_scanner_ops = {
    .name        = "usb-scanner",
    .get_status  = scan_get_status,
    .get_info    = scan_get_info,
    .reset       = scan_reset,
    .xfer_out    = scan_xfer_out,
    .xfer_in     = scan_xfer_in,
    .get_vid_pid = scan_get_vid_pid,
};

int scanner_driver_init(void) {
    scan_reset();
    uk_scanner_register(&g_scanner_ops);
    kprintf("[USB-SCAN] Subsystem online (backend=%s)\n",
            g_usb_scan_cnt > 0 ? "usb-xhci" : "virtual-usb-scanner");
    return 0;
}

void usb_scanner_bind(uk_usb_iface_t *u) {
    if (!u || !u->ep_in || !u->ep_out) return;
    if (g_usb_scan_cnt >= 4) return;
    usb_scan_dev_t *sd = &g_usb_scan[g_usb_scan_cnt++];
    sd->used = true;
    sd->iface = *u;
    sd->vid = u->vendor_id;
    sd->pid = u->product_id;
    uk_scanner_register(&g_scanner_ops);
    kprintf("[USB-SCAN] Bound USB scanner slot=%u vid=%04x pid=%04x cls=%02x ep_in=%02x ep_out=%02x\n",
            (unsigned)u->slot_id, (unsigned)u->vendor_id, (unsigned)u->product_id,
            (unsigned)u->iface_class, (unsigned)u->ep_in, (unsigned)u->ep_out);
}
