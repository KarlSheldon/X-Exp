#include "ukernel.h"

/* Clean-room xHCI USB Serial driver:
 *   - CDC-ACM (Class 0x02 / Data Class 0x0A)
 *   - FTDI (VID 0x0403)
 *   - Silicon Labs CP210x (VID 0x10C4)
 *   - WinChipHead CH340/CH341 (VID 0x1A86)
 *   - Prolific PL2303 (VID 0x067B)
 * Includes a virtual loopback/TX-capture fallback per unit so 68k drivers and
 * DOS handlers (usbserial.device, SER:, USBSER:) remain usable without a
 * physical USB-serial adapter plugged into the host.
 */

#define USBSER_MAX_UNITS 4U
#define USBSER_FIFO_CAP  4096U

#define USBSER_PROTO_VIRTUAL 0U
#define USBSER_PROTO_CDC_ACM 1U
#define USBSER_PROTO_FTDI    2U
#define USBSER_PROTO_CP210X  3U
#define USBSER_PROTO_CH34X   4U
#define USBSER_PROTO_PL2303  5U

typedef struct {
    bool           hw_bound;
    bool           has_ctrl;
    uk_usb_iface_t iface;
    uint8_t        ctrl_iface;
    uint8_t        proto;
    uint16_t       vid;
    uint16_t       pid;

    uint32_t       baud;
    uint8_t        data_bits;
    uint8_t        parity;    /* 0=N, 1=O, 2=E, 3=M, 4=S */
    uint8_t        stop_bits; /* 1=1, 2=1.5, 3=2 */
    uint8_t        modem_ctl; /* bit0=DTR, bit1=RTS */
    bool           loopback;

    uint8_t        rx_buf[USBSER_FIFO_CAP];
    uint32_t       rx_h;
    uint32_t       rx_t;

    uint8_t        tx_cap[USBSER_FIFO_CAP];
    uint32_t       tx_cap_h;
    uint32_t       tx_cap_t;

    uint32_t       tx_cnt;
    uint32_t       rx_cnt;
} usb_serial_port_t;

static spinlock_t        g_usbser_lock = {0};
static usb_serial_port_t g_usbser[USBSER_MAX_UNITS];
static int               g_usbser_hw_count = 0;

static const char *usbser_proto_name(uint8_t proto) {
    switch (proto) {
        case USBSER_PROTO_CDC_ACM: return "CDC-ACM";
        case USBSER_PROTO_FTDI:    return "FTDI";
        case USBSER_PROTO_CP210X:  return "CP210x";
        case USBSER_PROTO_CH34X:   return "CH34x";
        case USBSER_PROTO_PL2303:  return "PL2303";
        default:                   return "virtual-usb-serial";
    }
}

static uint32_t usbser_rx_avail_locked(const usb_serial_port_t *p) {
    return (p->rx_h - p->rx_t) & (USBSER_FIFO_CAP - 1U);
}

static void usbser_rx_push(usb_serial_port_t *p, const uint8_t *data, uint32_t len) {
    uint64_t fl = spin_lock_irqsave(&g_usbser_lock);
    for (uint32_t i = 0; i < len; i++) {
        uint32_t nxt = (p->rx_h + 1U) & (USBSER_FIFO_CAP - 1U);
        if (nxt == p->rx_t) break; /* drop on full */
        p->rx_buf[p->rx_h] = data[i];
        p->rx_h = nxt;
        p->rx_cnt++;
    }
    spin_unlock_irqrestore(&g_usbser_lock, fl);
}

static uint32_t usbser_rx_pop(usb_serial_port_t *p, uint8_t *out, uint32_t max_len) {
    uint32_t n = 0;
    uint64_t fl = spin_lock_irqsave(&g_usbser_lock);
    while (n < max_len && p->rx_t != p->rx_h) {
        out[n++] = p->rx_buf[p->rx_t];
        p->rx_t = (p->rx_t + 1U) & (USBSER_FIFO_CAP - 1U);
    }
    spin_unlock_irqrestore(&g_usbser_lock, fl);
    return n;
}

static void usbser_tx_cap_push(usb_serial_port_t *p, const uint8_t *data, uint32_t len) {
    uint64_t fl = spin_lock_irqsave(&g_usbser_lock);
    for (uint32_t i = 0; i < len; i++) {
        uint32_t nxt = (p->tx_cap_h + 1U) & (USBSER_FIFO_CAP - 1U);
        if (nxt == p->tx_cap_t) {
            p->tx_cap_t = (p->tx_cap_t + 1U) & (USBSER_FIFO_CAP - 1U);
        }
        p->tx_cap[p->tx_cap_h] = data[i];
        p->tx_cap_h = nxt;
        p->tx_cnt++;
    }
    spin_unlock_irqrestore(&g_usbser_lock, fl);
}

static uint32_t usbser_read_tx_capture(uint32_t unit, void *out_buf, uint32_t max_len) {
    if (unit >= USBSER_MAX_UNITS || !out_buf || max_len == 0) return 0;
    usb_serial_port_t *p = &g_usbser[unit];
    uint8_t *out = (uint8_t *)out_buf;
    uint32_t n = 0;
    uint64_t fl = spin_lock_irqsave(&g_usbser_lock);
    while (n < max_len && p->tx_cap_t != p->tx_cap_h) {
        out[n++] = p->tx_cap[p->tx_cap_t];
        p->tx_cap_t = (p->tx_cap_t + 1U) & (USBSER_FIFO_CAP - 1U);
    }
    spin_unlock_irqrestore(&g_usbser_lock, fl);
    return n;
}

static void usbser_hw_apply_line_coding(usb_serial_port_t *p) {
    if (!p->hw_bound) return;
    uint16_t ctrl_idx = p->has_ctrl ? (uint16_t)p->ctrl_iface : (uint16_t)p->iface.iface_num;
    uint8_t dtr = (uint8_t)(p->modem_ctl & 1U);
    uint8_t rts = (uint8_t)((p->modem_ctl >> 1) & 1U);
    uint32_t baud = p->baud ? p->baud : 115200U;
    uint8_t bits = (p->data_bits >= 5U && p->data_bits <= 8U) ? p->data_bits : 8U;
    uint8_t par = (p->parity <= 4U) ? p->parity : 0U;
    uint8_t stop_cdc = 0U;
    if (p->stop_bits == 2U) stop_cdc = 1U;
    else if (p->stop_bits == 3U) stop_cdc = 2U;

    if (p->proto == USBSER_PROTO_CDC_ACM || p->proto == USBSER_PROTO_PL2303) {
        uint8_t lc[7];
        lc[0] = (uint8_t)(baud & 0xFFU);
        lc[1] = (uint8_t)((baud >> 8) & 0xFFU);
        lc[2] = (uint8_t)((baud >> 16) & 0xFFU);
        lc[3] = (uint8_t)((baud >> 24) & 0xFFU);
        lc[4] = stop_cdc;
        lc[5] = par;
        lc[6] = bits;
        (void)xhci_control_xfer(&p->iface, 0x21, 0x20, 0, ctrl_idx, lc, 7);
        (void)xhci_control_xfer(&p->iface, 0x21, 0x22,
                                (uint16_t)(dtr | (rts << 1)), ctrl_idx, NULL, 0);
    } else if (p->proto == USBSER_PROTO_FTDI) {
        uint16_t div = (uint16_t)((3000000U + baud / 2U) / baud);
        if (div == 0U) div = 1U;
        uint16_t data_val = (uint16_t)bits | ((uint16_t)par << 8) | ((uint16_t)stop_cdc << 11);
        uint16_t modem_val = (uint16_t)(0x0300U | dtr | (rts << 1));
        (void)xhci_control_xfer(&p->iface, 0x40, 0x03, div, (uint16_t)(ctrl_idx + 1U), NULL, 0);
        (void)xhci_control_xfer(&p->iface, 0x40, 0x04, data_val, (uint16_t)(ctrl_idx + 1U), NULL, 0);
        (void)xhci_control_xfer(&p->iface, 0x40, 0x01, modem_val, (uint16_t)(ctrl_idx + 1U), NULL, 0);
    } else if (p->proto == USBSER_PROTO_CP210X) {
        uint8_t bbuf[4];
        bbuf[0] = (uint8_t)(baud & 0xFFU);
        bbuf[1] = (uint8_t)((baud >> 8) & 0xFFU);
        bbuf[2] = (uint8_t)((baud >> 16) & 0xFFU);
        bbuf[3] = (uint8_t)((baud >> 24) & 0xFFU);
        uint16_t lctl = (uint16_t)(((uint16_t)bits << 8) | ((uint16_t)par << 4) | stop_cdc);
        uint16_t mhs = (uint16_t)(0x0300U | dtr | (rts << 1));
        (void)xhci_control_xfer(&p->iface, 0x41, 0x00, 1, ctrl_idx, NULL, 0);
        (void)xhci_control_xfer(&p->iface, 0x41, 0x1E, 0, ctrl_idx, bbuf, 4);
        (void)xhci_control_xfer(&p->iface, 0x41, 0x03, lctl, ctrl_idx, NULL, 0);
        (void)xhci_control_xfer(&p->iface, 0x41, 0x07, mhs, ctrl_idx, NULL, 0);
    } else if (p->proto == USBSER_PROTO_CH34X) {
        uint32_t factor = 1532620800U / baud;
        uint8_t div = 3U;
        while (factor > 0xFFF0U && div > 0U) {
            factor >>= 3;
            div--;
        }
        uint16_t wval = 0x1312U;
        uint16_t widx = (uint16_t)((0x10000U - (factor & 0xFFFFU)) & 0xFF00U);
        widx |= div;
        (void)xhci_control_xfer(&p->iface, 0x40, 0x9A, wval, widx, NULL, 0);
        uint16_t mcr = (uint16_t)(~(((uint16_t)dtr << 5) | ((uint16_t)rts << 6)) & 0x00FFU);
        (void)xhci_control_xfer(&p->iface, 0x40, 0xA4, mcr, 0, NULL, 0);
    }
}

static int usbser_set_line_coding(uint32_t unit, uint32_t baud, uint8_t data_bits,
                                  uint8_t parity, uint8_t stop_bits, uint8_t modem_ctl) {
    if (unit >= USBSER_MAX_UNITS) return -1;
    if (baud == 0U) return -1;
    usb_serial_port_t *p = &g_usbser[unit];
    p->baud = baud;
    p->data_bits = (data_bits >= 5U && data_bits <= 8U) ? data_bits : 8U;
    p->parity = (parity <= 4U) ? parity : 0U;
    p->stop_bits = (stop_bits >= 1U && stop_bits <= 3U) ? stop_bits : 1U;
    p->modem_ctl = modem_ctl;
    usbser_hw_apply_line_coding(p);
    return 0;
}

static int usbser_send_break(uint32_t unit, uint32_t duration_ms) {
    if (unit >= USBSER_MAX_UNITS) return -1;
    usb_serial_port_t *p = &g_usbser[unit];
    if (p->hw_bound) {
        uint16_t ctrl_idx = p->has_ctrl ? (uint16_t)p->ctrl_iface : (uint16_t)p->iface.iface_num;
        uint16_t dur = (duration_ms > 65535U) ? 65535U : (uint16_t)duration_ms;
        if (p->proto == USBSER_PROTO_CDC_ACM || p->proto == USBSER_PROTO_PL2303) {
            (void)xhci_control_xfer(&p->iface, 0x21, 0x23, dur, ctrl_idx, NULL, 0);
        } else if (p->proto == USBSER_PROTO_CP210X) {
            (void)xhci_control_xfer(&p->iface, 0x41, 0x05, dur ? 1U : 0U, ctrl_idx, NULL, 0);
        }
    }
    return 0;
}

static int usbser_write_bytes(uint32_t unit, const void *data, uint32_t len) {
    if (unit >= USBSER_MAX_UNITS) return -1;
    if (!data || len == 0U) return 0;
    usb_serial_port_t *p = &g_usbser[unit];
    const uint8_t *src = (const uint8_t *)data;
    usbser_tx_cap_push(p, src, len);
    if (p->hw_bound && p->iface.ep_out) {
        uint32_t done = 0;
        while (done < len) {
            uint32_t chunk = len - done;
            if (chunk > 4096U) chunk = 4096U;
            uint32_t act = 0;
            int rc = xhci_bulk_xfer(&p->iface, false, (void *)(src + done), chunk, &act);
            if (rc != 0) return -1;
            done += (act > 0U) ? act : chunk;
        }
    }
    if (p->loopback) {
        usbser_rx_push(p, src, len);
    }
    return (int)len;
}

static void usb_serial_bulk_in_cb(uint8_t slot_id, uint8_t ep_id, const uint8_t *buf, uint32_t len) {
    for (uint32_t i = 0; i < USBSER_MAX_UNITS; i++) {
        usb_serial_port_t *p = &g_usbser[i];
        if (!p->hw_bound || !p->iface.ep_in) continue;
        uint8_t ep = p->iface.ep_in;
        uint8_t dci = (uint8_t)((ep & 0x0FU) * 2U + ((ep & 0x80U) ? 1U : 0U));
        if (p->iface.slot_id == slot_id && dci == ep_id) {
            if (buf && len > 0U) {
                if (p->proto == USBSER_PROTO_FTDI) {
                    /* FTDI prepends 2 modem/line status bytes to every 64-byte packet */
                    uint32_t off = 0;
                    while (off < len) {
                        uint32_t pkt = len - off;
                        if (pkt > 64U) pkt = 64U;
                        if (pkt > 2U) {
                            usbser_rx_push(p, buf + off + 2U, pkt - 2U);
                        }
                        off += pkt;
                    }
                } else {
                    usbser_rx_push(p, buf, len);
                }
            }
            xhci_bulk_in_arm(&p->iface);
            return;
        }
    }
}

static void usbser_poll(void) {
    if (g_usbser_hw_count > 0) {
        for (uint32_t i = 0; i < USBSER_MAX_UNITS; i++) {
            if (g_usbser[i].hw_bound && g_usbser[i].iface.ep_in) {
                xhci_bulk_in_arm(&g_usbser[i].iface);
            }
        }
        xhci_poll_events();
    }
}

static int usbser_read_bytes(uint32_t unit, void *buf, uint32_t max_len) {
    if (unit >= USBSER_MAX_UNITS || !buf || max_len == 0U) return 0;
    usb_serial_port_t *p = &g_usbser[unit];
    if (p->hw_bound) usbser_poll();
    return (int)usbser_rx_pop(p, (uint8_t *)buf, max_len);
}

static int usbser_reset(uint32_t unit) {
    if (unit >= USBSER_MAX_UNITS) return -1;
    usb_serial_port_t *p = &g_usbser[unit];
    uint64_t fl = spin_lock_irqsave(&g_usbser_lock);
    p->rx_h = p->rx_t = 0;
    p->tx_cap_h = p->tx_cap_t = 0;
    p->tx_cnt = p->rx_cnt = 0;
    spin_unlock_irqrestore(&g_usbser_lock, fl);
    if (p->hw_bound && p->proto == USBSER_PROTO_FTDI) {
        uint16_t ctrl_idx = p->has_ctrl ? (uint16_t)p->ctrl_iface : (uint16_t)p->iface.iface_num;
        (void)xhci_control_xfer(&p->iface, 0x40, 0x00, 0, (uint16_t)(ctrl_idx + 1U), NULL, 0);
    }
    return 0;
}

static int usbser_flush(uint32_t unit) {
    if (unit >= USBSER_MAX_UNITS) return -1;
    usbser_poll();
    return 0;
}

static uint32_t usbser_rx_avail(uint32_t unit) {
    if (unit >= USBSER_MAX_UNITS) return 0;
    uint64_t fl = spin_lock_irqsave(&g_usbser_lock);
    uint32_t n = usbser_rx_avail_locked(&g_usbser[unit]);
    spin_unlock_irqrestore(&g_usbser_lock, fl);
    return n;
}

static uint32_t usbser_tx_count(uint32_t unit) {
    return (unit < USBSER_MAX_UNITS) ? g_usbser[unit].tx_cnt : 0U;
}

static uint32_t usbser_rx_count(uint32_t unit) {
    return (unit < USBSER_MAX_UNITS) ? g_usbser[unit].rx_cnt : 0U;
}

static void usbser_set_loopback(uint32_t unit, bool on) {
    if (unit >= USBSER_MAX_UNITS) return;
    g_usbser[unit].loopback = on;
}

static int usbser_get_status(uint32_t unit) {
    if (unit >= USBSER_MAX_UNITS) return 0;
    usb_serial_port_t *p = &g_usbser[unit];
    uint32_t st = 1U; /* bit0 = present */
    if (p->hw_bound) st |= (1U << 1);
    if (usbser_rx_avail(unit) > 0U) st |= (1U << 2);
    st |= (1U << 3); /* TX ready */
    if (p->loopback) st |= (1U << 4);
    if (p->modem_ctl & 1U) st |= (1U << 5); /* DTR */
    if (p->modem_ctl & 2U) st |= (1U << 6); /* RTS */
    uint32_t nports = (g_usbser_hw_count > 0) ? (uint32_t)g_usbser_hw_count : 1U;
    st |= ((nports & 0xFFU) << 8);
    return (int)st;
}

static int usbser_get_device_info(uint32_t unit, char *out_buf, uint32_t max_len) {
    if (unit >= USBSER_MAX_UNITS || !out_buf || max_len == 0U) return -1;
    usb_serial_port_t *p = &g_usbser[unit];
    static const char par_ch[6] = "NOEMS";
    char pc = (p->parity < 5U) ? par_ch[p->parity] : 'N';
    unsigned sb = (p->stop_bits == 3U) ? 2U : 1U;
    if (p->hw_bound) {
        ksnprintf(out_buf, max_len,
                  "usb|proto=%s|vid=%04x|pid=%04x|baud=%u|line=%u%c%u|loop=%u",
                  usbser_proto_name(p->proto), (unsigned)p->vid, (unsigned)p->pid,
                  (unsigned)p->baud, (unsigned)p->data_bits, pc, sb,
                  p->loopback ? 1U : 0U);
    } else {
        ksnprintf(out_buf, max_len,
                  "virtual|proto=virtual-usb-serial|vid=0000|pid=0000|baud=%u|line=%u%c%u|loop=%u",
                  (unsigned)p->baud, (unsigned)p->data_bits, pc, sb,
                  p->loopback ? 1U : 0U);
    }
    return (int)kstrlen(out_buf);
}

static const uk_usb_serial_ops_t g_usbser_ops = {
    .name = "usb_serial",
    .write_bytes = usbser_write_bytes,
    .read_bytes = usbser_read_bytes,
    .set_line_coding = usbser_set_line_coding,
    .send_break = usbser_send_break,
    .reset = usbser_reset,
    .flush = usbser_flush,
    .get_status = usbser_get_status,
    .get_device_info = usbser_get_device_info,
    .set_loopback = usbser_set_loopback,
    .read_tx_capture = usbser_read_tx_capture,
    .poll = usbser_poll,
    .tx_count = usbser_tx_count,
    .rx_count = usbser_rx_count,
    .rx_avail = usbser_rx_avail,
};

static uint8_t usbser_detect_proto(const uk_usb_iface_t *u) {
    if (u->vendor_id == 0x0403U) return USBSER_PROTO_FTDI;
    if (u->vendor_id == 0x10C4U) return USBSER_PROTO_CP210X;
    if (u->vendor_id == 0x1A86U) return USBSER_PROTO_CH34X;
    if (u->vendor_id == 0x067BU) return USBSER_PROTO_PL2303;
    return USBSER_PROTO_CDC_ACM;
}

static void usbser_init_port_defaults(usb_serial_port_t *p) {
    p->baud = 115200U;
    p->data_bits = 8U;
    p->parity = 0U;
    p->stop_bits = 1U;
    p->modem_ctl = 0x03U; /* DTR | RTS */
}

int usb_serial_driver_init(void) {
    for (uint32_t i = 0; i < USBSER_MAX_UNITS; i++) {
        if (g_usbser[i].baud == 0U) usbser_init_port_defaults(&g_usbser[i]);
    }
    xhci_register_bulk_in_cb(usb_serial_bulk_in_cb);
    uk_usb_serial_register(&g_usbser_ops);
    kprintf("[USB-SER] Subsystem online (units=%u, backend=%s)\n",
            (unsigned)USBSER_MAX_UNITS,
            g_usbser_hw_count > 0 ? "USB-HW" : "virtual-usb-serial");
    return 0;
}

void usb_serial_bind(uk_usb_iface_t *u) {
    if (!u) return;
    /* Merge CDC Control (0x02) + CDC Data (0x0A) interfaces on the same USB slot */
    if (u->iface_class == 0x0A || u->iface_class == 0x02) {
        for (uint32_t i = 0; i < USBSER_MAX_UNITS; i++) {
            usb_serial_port_t *p = &g_usbser[i];
            if (!p->hw_bound) continue;
            if (p->iface.slot_id == u->slot_id) {
                if (u->iface_class == 0x02 && !p->has_ctrl) {
                    p->has_ctrl = true;
                    p->ctrl_iface = u->iface_num;
                    usbser_hw_apply_line_coding(p);
                    kprintf("[USB-SER] Attached CDC-ACM ctrl iface=%u to unit %u (slot=%u)\n",
                            u->iface_num, (unsigned)i, u->slot_id);
                    return;
                }
                if (u->iface_class == 0x0A && (!p->iface.ep_in || !p->iface.ep_out) &&
                    (u->ep_in || u->ep_out)) {
                    uint8_t saved_ctrl = p->has_ctrl ? p->ctrl_iface : p->iface.iface_num;
                    bool saved_has_ctrl = p->has_ctrl || (p->iface.iface_class == 0x02);
                    p->iface = *u;
                    p->has_ctrl = saved_has_ctrl;
                    p->ctrl_iface = saved_ctrl;
                    if (p->iface.ep_in) xhci_bulk_in_arm(&p->iface);
                    usbser_hw_apply_line_coding(p);
                    kprintf("[USB-SER] Attached CDC-Data iface=%u to unit %u (slot=%u ep_in=%u ep_out=%u)\n",
                            u->iface_num, (unsigned)i, u->slot_id,
                            (unsigned)u->ep_in, (unsigned)u->ep_out);
                    return;
                }
            }
        }
    }

    int slot = -1;
    for (uint32_t i = 0; i < USBSER_MAX_UNITS; i++) {
        if (!g_usbser[i].hw_bound) { slot = (int)i; break; }
    }
    if (slot < 0) return;

    usb_serial_port_t *p = &g_usbser[slot];
    kmemset(p, 0, sizeof(*p));
    usbser_init_port_defaults(p);
    p->hw_bound = true;
    p->iface = *u; /* deep copy — caller's uk_usb_iface_t is stack-allocated */
    p->has_ctrl = (u->iface_class == 0x02);
    p->ctrl_iface = u->iface_num;
    p->vid = u->vendor_id;
    p->pid = u->product_id;
    p->proto = usbser_detect_proto(u);
    g_usbser_hw_count++;

    if (p->proto == USBSER_PROTO_FTDI) {
        (void)xhci_control_xfer(&p->iface, 0x40, 0x00, 0, (uint16_t)(p->ctrl_iface + 1U), NULL, 0);
    } else if (p->proto == USBSER_PROTO_CH34X) {
        (void)xhci_control_xfer(&p->iface, 0x40, 0xA1, 0, 0, NULL, 0);
    }
    if (p->iface.ep_in && p->iface.ep_out) {
        usbser_hw_apply_line_coding(p);
        xhci_bulk_in_arm(&p->iface);
    }
    xhci_register_bulk_in_cb(usb_serial_bulk_in_cb);
    uk_usb_serial_register(&g_usbser_ops);
    kprintf("[USB-SER] Bound unit %d %s slot=%u iface=%u vid=%04x pid=%04x ep_in=%u ep_out=%u\n",
            slot, usbser_proto_name(p->proto), u->slot_id, u->iface_num,
            (unsigned)p->vid, (unsigned)p->pid,
            (unsigned)u->ep_in, (unsigned)u->ep_out);
}
