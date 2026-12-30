#include "ukernel.h"

/* Clean-room USB-MIDI 1.0 (Class 0x01 / SubClass 0x03) + Virtual Thru/Loopback Backend */

#define MIDI_FIFO_CAP 256U

static spinlock_t g_midi_lock = {0};
static uint32_t g_midi_rx_q[MIDI_FIFO_CAP];
static uint32_t g_midi_rx_h = 0, g_midi_rx_t = 0;

static uint32_t g_midi_tx_cap[MIDI_FIFO_CAP];
static uint32_t g_midi_tx_cap_h = 0, g_midi_tx_cap_t = 0;

static bool     g_midi_thru = true;
static bool     g_midi_loopback = false;
static uint32_t g_midi_tx_cnt = 0;
static uint32_t g_midi_rx_cnt = 0;
static uint32_t g_midi_thru_cnt = 0;

typedef struct {
    bool           used;
    uk_usb_iface_t iface;
    uint16_t       vid;
    uint16_t       pid;
} usb_midi_dev_t;

static usb_midi_dev_t g_usb_midi[4];
static int g_usb_midi_count = 0;

static void midi_rx_push(uint32_t pkt) {
    uint64_t fl = spin_lock_irqsave(&g_midi_lock);
    uint32_t nxt = (g_midi_rx_h + 1U) & (MIDI_FIFO_CAP - 1U);
    if (nxt != g_midi_rx_t) {
        g_midi_rx_q[g_midi_rx_h] = pkt;
        g_midi_rx_h = nxt;
        g_midi_rx_cnt++;
    }
    spin_unlock_irqrestore(&g_midi_lock, fl);
}

static int midi_rx_pop(uint32_t *out_pkt) {
    if (!out_pkt) return -1;
    uint64_t fl = spin_lock_irqsave(&g_midi_lock);
    if (g_midi_rx_t == g_midi_rx_h) {
        spin_unlock_irqrestore(&g_midi_lock, fl);
        return 0; /* empty */
    }
    *out_pkt = g_midi_rx_q[g_midi_rx_t];
    g_midi_rx_t = (g_midi_rx_t + 1U) & (MIDI_FIFO_CAP - 1U);
    spin_unlock_irqrestore(&g_midi_lock, fl);
    return 1;
}

static void midi_tx_capture_push(uint32_t pkt) {
    uint64_t fl = spin_lock_irqsave(&g_midi_lock);
    uint32_t nxt = (g_midi_tx_cap_h + 1U) & (MIDI_FIFO_CAP - 1U);
    if (nxt == g_midi_tx_cap_t) {
        g_midi_tx_cap_t = (g_midi_tx_cap_t + 1U) & (MIDI_FIFO_CAP - 1U);
    }
    g_midi_tx_cap[g_midi_tx_cap_h] = pkt;
    g_midi_tx_cap_h = nxt;
    g_midi_tx_cnt++;
    spin_unlock_irqrestore(&g_midi_lock, fl);
}

static int midi_hw_send_raw(uint32_t pkt) {
    midi_tx_capture_push(pkt);
    if (g_usb_midi_count > 0 && g_usb_midi[0].iface.ep_out) {
        uint8_t b[4];
        b[0] = (uint8_t)((pkt >> 24) & 0xFFU);
        b[1] = (uint8_t)((pkt >> 16) & 0xFFU);
        b[2] = (uint8_t)((pkt >> 8) & 0xFFU);
        b[3] = (uint8_t)(pkt & 0xFFU);
        uint32_t act = 0;
        (void)xhci_bulk_xfer(&g_usb_midi[0].iface, false, b, 4U, &act);
    }
    return 0;
}

static int midi_send_packet(uint32_t pkt) {
    midi_hw_send_raw(pkt);
    if (g_midi_loopback) {
        midi_rx_push(pkt);
    }
    return 0;
}

static void midi_on_incoming_pkt(uint32_t pkt) {
    if ((pkt & 0x0F000000U) == 0U) return; /* CIN=0 reserved */
    midi_rx_push(pkt);
    if (g_midi_thru) {
        g_midi_thru_cnt++;
        midi_hw_send_raw(pkt);
    }
}

static int midi_inject_rx(uint32_t pkt) {
    midi_on_incoming_pkt(pkt);
    return 0;
}

static uint32_t midi_read_tx_capture(uint32_t *out, uint32_t max_pkts) {
    if (!out || max_pkts == 0) return 0;
    uint32_t n = 0;
    uint64_t fl = spin_lock_irqsave(&g_midi_lock);
    while (n < max_pkts && g_midi_tx_cap_t != g_midi_tx_cap_h) {
        out[n++] = g_midi_tx_cap[g_midi_tx_cap_t];
        g_midi_tx_cap_t = (g_midi_tx_cap_t + 1U) & (MIDI_FIFO_CAP - 1U);
    }
    spin_unlock_irqrestore(&g_midi_lock, fl);
    return n;
}

static void midi_set_thru(bool on) { g_midi_thru = on; }
static bool midi_get_thru(void) { return g_midi_thru; }
static void midi_set_loopback(bool on) { g_midi_loopback = on; }

static int midi_reset(void) {
    uint64_t fl = spin_lock_irqsave(&g_midi_lock);
    g_midi_rx_h = g_midi_rx_t = 0;
    g_midi_tx_cap_h = g_midi_tx_cap_t = 0;
    g_midi_tx_cnt = g_midi_rx_cnt = g_midi_thru_cnt = 0;
    spin_unlock_irqrestore(&g_midi_lock, fl);
    return 0;
}

static int midi_get_status(void) {
    uint32_t st = 1U; /* bit0 = present */
    if (g_usb_midi_count > 0) st |= (1U << 1); /* bit1 = real USB hardware */
    if (g_midi_rx_t != g_midi_rx_h) st |= (1U << 2); /* bit2 = RX ready */
    if (g_midi_thru) st |= (1U << 3); /* bit3 = THRU enabled */
    if (g_midi_loopback) st |= (1U << 4); /* bit4 = loopback enabled */
    return (int)st;
}

static int midi_get_device_info(char *out_buf, uint32_t max_len) {
    if (!out_buf || max_len == 0) return -1;
    if (g_usb_midi_count > 0) {
        usb_midi_dev_t *m = &g_usb_midi[0];
        ksnprintf(out_buf, max_len,
                  "usb|vid=%04x|pid=%04x|ep_in=%u|ep_out=%u|thru=%u|loop=%u",
                  (unsigned)m->vid, (unsigned)m->pid,
                  (unsigned)m->iface.ep_in, (unsigned)m->iface.ep_out,
                  g_midi_thru ? 1U : 0U, g_midi_loopback ? 1U : 0U);
    } else {
        ksnprintf(out_buf, max_len,
                  "virtual|vid=0000|pid=0000|name=Virtual-USB-MIDI|thru=%u|loop=%u",
                  g_midi_thru ? 1U : 0U, g_midi_loopback ? 1U : 0U);
    }
    return (int)kstrlen(out_buf);
}

static uint32_t midi_tx_count(void) { return g_midi_tx_cnt; }
static uint32_t midi_rx_count(void) { return g_midi_rx_cnt; }
static uint32_t midi_thru_count(void) { return g_midi_thru_cnt; }

static void usb_midi_bulk_in_cb(uint8_t slot_id, uint8_t ep_id, const uint8_t *buf, uint32_t len) {
    for (int i = 0; i < g_usb_midi_count; i++) {
        usb_midi_dev_t *m = &g_usb_midi[i];
        uint8_t ep = m->iface.ep_in;
        uint8_t dci = (uint8_t)((ep & 0x0FU) * 2U + ((ep & 0x80U) ? 1U : 0U));
        if (m->iface.slot_id == slot_id && dci == ep_id) {
            if (buf && len >= 4U) {
                for (uint32_t off = 0; off + 4U <= len; off += 4U) {
                    uint32_t pkt = ((uint32_t)buf[off] << 24) |
                                   ((uint32_t)buf[off + 1U] << 16) |
                                   ((uint32_t)buf[off + 2U] << 8) |
                                   (uint32_t)buf[off + 3U];
                    midi_on_incoming_pkt(pkt);
                }
            }
            xhci_bulk_in_arm(&m->iface);
            return;
        }
    }
}

static void midi_poll(void) {
    if (g_usb_midi_count > 0) {
        for (int i = 0; i < g_usb_midi_count; i++) {
            if (g_usb_midi[i].iface.ep_in) xhci_bulk_in_arm(&g_usb_midi[i].iface);
        }
        xhci_poll_events();
    }
}

static const uk_midi_ops_t g_midi_ops = {
    .name = "usb_midi",
    .send_packet = midi_send_packet,
    .recv_packet = midi_rx_pop,
    .set_thru = midi_set_thru,
    .get_thru = midi_get_thru,
    .set_loopback = midi_set_loopback,
    .inject_rx = midi_inject_rx,
    .read_tx_capture = midi_read_tx_capture,
    .reset = midi_reset,
    .get_status = midi_get_status,
    .get_device_info = midi_get_device_info,
    .poll = midi_poll,
    .tx_count = midi_tx_count,
    .rx_count = midi_rx_count,
    .thru_count = midi_thru_count,
};

int midi_driver_init(void) {
    xhci_register_bulk_in_cb(usb_midi_bulk_in_cb);
    uk_midi_register(&g_midi_ops);
    kprintf("[USB-MIDI] Subsystem online (thru=%u, backend=%s)\n",
            g_midi_thru ? 1U : 0U,
            g_usb_midi_count > 0 ? "USB-HW" : "virtual-usb-midi");
    return 0;
}

void usb_midi_bind(uk_usb_iface_t *u) {
    if (!u || g_usb_midi_count >= 4) return;
    usb_midi_dev_t *m = &g_usb_midi[g_usb_midi_count++];
    kmemset(m, 0, sizeof(*m));
    m->used = true;
    m->iface = *u; /* deep copy */
    m->vid = u->vendor_id;
    m->pid = u->product_id;
    xhci_register_bulk_in_cb(usb_midi_bulk_in_cb);
    if (m->iface.ep_in) xhci_bulk_in_arm(&m->iface);
    uk_midi_register(&g_midi_ops);
    kprintf("[USB-MIDI] Bound USB MIDI slot=%u iface=%u vid=%04x pid=%04x ep_in=%u ep_out=%u\n",
            u->slot_id, u->iface_num, (unsigned)m->vid, (unsigned)m->pid,
            (unsigned)u->ep_in, (unsigned)u->ep_out);
}
