#include "ukernel.h"

/* Loadable ELF64 Printer Spooler Expansion Module (.kmod)
 * 64 KiB ring spooler with ESC/P2 & PostScript header detection, job counters,
 * and automatic chaining if a USB Printer Class (0x07) device is already bound. */

const char kmod_desc[] = "Printer Spooler Expansion Driver v1.2 (PDF+Epson+HP+Canon+PWG, .kmod)";

#define SPOOL_CAP 65536U

static uint8_t *g_ring = NULL;
static uint32_t g_wpos = 0;
static uint32_t g_rpos = 0;
static uint32_t g_total_bytes = 0;
static uint32_t g_job_count = 0;
static uint32_t g_job_bytes = 0;
static const char *g_last_fmt = "raw";
static const uk_printer_ops_t *g_prev_prn = NULL;
static bool g_chain_usb = false;

static uint32_t prnk_strlen(const char *s) {
    uint32_t n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static bool prnk_has_sub(const uint8_t *p, uint32_t len, const char *s) {
    uint32_t sl = prnk_strlen(s);
    if (sl == 0 || len < sl) return false;
    uint32_t lim = (len > 128U) ? 128U : len;
    if (lim < sl) return false;
    for (uint32_t i = 0; i + sl <= lim; i++) {
        uint32_t k = 0;
        while (k < sl && p[i + k] == (uint8_t)s[k]) k++;
        if (k == sl) return true;
    }
    return false;
}

static const char *prnk_detect_fmt(const uint8_t *p, uint32_t len) {
    if (len >= 5 && p[0] == '%' && p[1] == 'P' && p[2] == 'D' && p[3] == 'F' && p[4] == '-') return "PDF";
    if (len >= 9 && p[0] == 0x1B && p[1] == '%' && p[2] == '-' && p[3] == '1' &&
        p[4] == '2' && p[5] == '3' && p[6] == '4' && p[7] == '5' && p[8] == 'X') return "HP-PCL";
    if (len >= 2 && p[0] == 0x1B && p[1] == 'E') return "HP-PCL";
    if (len >= 9 && p[0] == 0x00 && p[1] == 0x00 && p[2] == 0x00 &&
        p[3] == 0x1B && p[4] == 0x01 && p[5] == '@' && p[6] == 'E' && p[7] == 'J' && p[8] == 'L') return "Epson-ESCP";
    if (len >= 2 && p[0] == 0x1B && p[1] == '@') {
        if (len >= 4 && p[2] == 0x1B && p[3] == '(') return "Epson-ESCP";
        return "ESC/P2";
    }
    if ((len >= 3 && p[0] == 0x1B && p[1] == '[' && p[2] == 'K') || prnk_has_sub(p, len, "BJLSTART")) return "Canon-BJ";
    if (len >= 4 && p[0] == 'R' && p[1] == 'a' && p[2] == 'S' && p[3] == '2') return "PWG-Raster";
    if (len >= 4 && p[0] == '%' && p[1] == '!' && p[2] == 'P' && p[3] == 'S') return "PostScript";
    if (len >= 2 && p[0] == 'P' && p[1] == '6') return "PPM-P6";
    return "RawText";
}

static int prnk_write(const void *data, uint32_t len) {
    if (!data || len == 0) return 0;
    const uint8_t *p = (const uint8_t *)data;
    if (g_job_bytes == 0) {
        g_last_fmt = prnk_detect_fmt(p, len);
    }
    if (g_ring) {
        for (uint32_t i = 0; i < len; i++) {
            g_ring[g_wpos] = p[i];
            g_wpos = (g_wpos + 1U) & (SPOOL_CAP - 1U);
            if (g_wpos == g_rpos) g_rpos = (g_rpos + 1U) & (SPOOL_CAP - 1U);
        }
    }
    g_total_bytes += len;
    g_job_bytes += len;
    if (g_chain_usb && g_prev_prn && g_prev_prn->write_bytes) {
        return g_prev_prn->write_bytes(data, len);
    }
    return (int)len;
}

static int prnk_status(void) {
    if (g_chain_usb && g_prev_prn && g_prev_prn->get_status) return g_prev_prn->get_status();
    return 0; /* online & ready */
}

static int prnk_reset(void) {
    g_wpos = 0;
    g_rpos = 0;
    g_job_bytes = 0;
    g_last_fmt = "ESC/P2";
    if (g_chain_usb && g_prev_prn && g_prev_prn->reset) {
        int rc = g_prev_prn->reset();
        kprintf("[PRN-KMOD] USB printer soft-reset rc=%d — jobs=%u total=%u B\n",
                rc, g_job_count, g_total_bytes);
        return rc;
    }
    kprintf("[PRN-KMOD] Printer spooler reset — online, jobs=%u total=%u B\n",
            g_job_count, g_total_bytes);
    return 0;
}

static int prnk_flush_job(void) {
    g_job_count++;
    if (g_chain_usb && g_prev_prn && g_prev_prn->flush_job) {
        (void)g_prev_prn->flush_job();
    }
    kprintf("[PRN-KMOD] Job #%u flushed (%s, %u B, cumulative=%u B)\n",
            g_job_count, g_last_fmt, g_job_bytes, g_total_bytes);
    g_job_bytes = 0;
    return 0;
}

static uint32_t prnk_total_bytes(void) { return g_total_bytes; }
static uint32_t prnk_job_count(void)   { return g_job_count; }

static int prnk_read_bytes(void *buf, uint32_t max_len) {
    if (g_chain_usb && g_prev_prn && g_prev_prn->read_bytes) {
        return g_prev_prn->read_bytes(buf, max_len);
    }
    if (!g_ring || !buf || max_len == 0U) return 0;
    uint8_t *out = (uint8_t *)buf;
    uint32_t n = 0U;
    while (n < max_len && g_rpos != g_wpos) {
        out[n++] = g_ring[g_rpos];
        g_rpos = (g_rpos + 1U) & (SPOOL_CAP - 1U);
    }
    return (int)n;
}

static int prnk_get_device_info(char *out_buf, uint32_t max_len) {
    if (!out_buf || max_len == 0) return -1;
    if (g_chain_usb && g_prev_prn && g_prev_prn->get_device_info) {
        return g_prev_prn->get_device_info(out_buf, max_len);
    }
    ksnprintf(out_buf, max_len,
              "kmod|vid=0000|pid=0000|vendor=Spooler|status=0x18|id=MFG:AmigaOS68k;MDL:Spooler-KMod;CMD:PDF,ESCP2,ESCPR,PCL3,PCL5,BJC,PWG;");
    return (int)prnk_strlen(out_buf);
}

static const uk_printer_ops_t g_prnk_ops = {
    .name = "printer_spool_kmod",
    .write_bytes = prnk_write,
    .get_status = prnk_status,
    .reset = prnk_reset,
    .flush_job = prnk_flush_job,
    .total_bytes = prnk_total_bytes,
    .job_count = prnk_job_count,
    .read_bytes = prnk_read_bytes,
    .get_device_info = prnk_get_device_info,
};

int kmod_init(void) {
    g_ring = (uint8_t *)kzalloc(SPOOL_CAP);
    if (!g_ring) {
        kprintf("[PRN-KMOD] Failed to allocate 64 KiB spool ring!\n");
        return -1;
    }
    g_prev_prn = uk_printer_get();
    g_chain_usb = (g_prev_prn && g_prev_prn->name && kstrcmp(g_prev_prn->name, "usb_printer") == 0);
    uk_printer_register(&g_prnk_ops);
    kprintf("[PRN-KMOD] 64 KiB spooler online (v1.2, chain_usb=%d)\n", g_chain_usb ? 1 : 0);
    return 0;
}

int kmod_exit(void) {
    if (g_prev_prn) uk_printer_register(g_prev_prn);
    if (g_ring) { kfree(g_ring); g_ring = NULL; }
    kprintf("[PRN-KMOD] Printer spooler unloaded.\n");
    return 0;
}
