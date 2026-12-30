#include "ukernel.h"
#include "wifi_drivers.h"

/* Clean-room USB 3.x xHCI Host Controller + HID (Kbd/Mouse/Gamepad) + MSC BOT */
typedef struct __attribute__((packed)) {
    uint32_t d0, d1, d2, d3;
} xhci_trb_t;

#define TRB_NORMAL        1U
#define TRB_SETUP         2U
#define TRB_DATA          3U
#define TRB_STATUS        4U
#define TRB_LINK          6U
#define TRB_ENABLE_SLOT   9U
#define TRB_DISABLE_SLOT  10U
#define TRB_ADDRESS_DEV   11U
#define TRB_CONFIG_EP     12U
#define TRB_EVAL_CTX      13U
#define TRB_TRANSFER_EVT  32U
#define TRB_CMD_COMP_EVT  33U
#define TRB_PORT_CHG_EVT  34U

#define XHCI_RING_SIZE 64
#define XHCI_MAX_CTRLS 8

typedef struct {
    volatile uint8_t *cap;
    volatile uint8_t *op;
    volatile uint8_t *rt;
    volatile uint32_t *db;
    uint32_t max_slots, max_ports, ctx_size;
    uint64_t *dcbaa;      uint64_t dcbaa_phys;
    uint64_t *sp_arr;     uint64_t sp_arr_phys;
    xhci_trb_t *cmd_ring; uint64_t cmd_phys;
    uint32_t cmd_idx, cmd_cycle;
    xhci_trb_t *evt_ring; uint64_t evt_phys;
    uint32_t evt_idx, evt_cycle;
    void *erst;           uint64_t erst_phys;
    uint32_t port_connected;
} xhci_ctrl_t;

typedef struct {
    xhci_ctrl_t *ctrl;
    uint8_t slot_id;
    uint8_t port_num;
    uint8_t speed;
    uint8_t max_dci;
    void *out_ctx; uint64_t out_ctx_phys;
    void *in_ctx;  uint64_t in_ctx_phys;
    xhci_trb_t *ep_rings[32];
    uint64_t ep_ring_phys[32];
    uint32_t ep_idx[32];
    uint32_t ep_cycle[32];
    uint8_t  ep_armed[32];
    uint16_t ep_armed_len[32];
    uint8_t *intr_page; uint64_t intr_page_phys;
    uint8_t *dma_buf; uint64_t dma_phys;
    uint32_t dma_max_len;
} xhci_dev_t;

static xhci_ctrl_t g_xhcis[XHCI_MAX_CTRLS];
static int         g_xhci_count = 0;
static xhci_dev_t  g_xhci_devs[32];
static int g_xhci_dev_count = 0;

static inline uint32_t xr32(volatile uint8_t *b, uint32_t o) { return *(volatile uint32_t *)(b + o); }
static inline void xw32(volatile uint8_t *b, uint32_t o, uint32_t v) { *(volatile uint32_t *)(b + o) = v; }
static inline void xw64(volatile uint8_t *b, uint32_t o, uint64_t v) {
    xw32(b, o, (uint32_t)v);
    xw32(b, o + 4, (uint32_t)(v >> 32));
}

static void trb_enqueue(xhci_trb_t *ring, uint64_t ring_phys, uint32_t *idx, uint32_t *cycle,
                        uint32_t d0, uint32_t d1, uint32_t d2, uint32_t d3_no_cycle) {
    if (*idx >= XHCI_RING_SIZE - 1) {
        ring[*idx].d0 = (uint32_t)ring_phys;
        ring[*idx].d1 = (uint32_t)(ring_phys >> 32);
        ring[*idx].d2 = 0;
        ring[*idx].d3 = (TRB_LINK << 10) | (1U << 1) | *cycle; /* TC=1 */
        *idx = 0;
        *cycle ^= 1;
    }
    ring[*idx].d0 = d0;
    ring[*idx].d1 = d1;
    ring[*idx].d2 = d2;
    ring[*idx].d3 = d3_no_cycle | *cycle;
    (*idx)++;
}

static int xhci_wait_event_ms(xhci_ctrl_t *x, uint32_t want_type, xhci_trb_t *out,
                              uint32_t timeout_ms, uint32_t max_iters) {
    uint64_t t0 = timer_ms();
    for (uint32_t t = 0; t < max_iters; t++) {
        volatile xhci_trb_t *ev = &x->evt_ring[x->evt_idx];
        uint32_t d3 = ev->d3;
        if ((d3 & 1U) == x->evt_cycle) {
            uint32_t type = (d3 >> 10) & 0x3FU;
            if (out) { out->d0 = ev->d0; out->d1 = ev->d1; out->d2 = ev->d2; out->d3 = d3; }
            x->evt_idx++;
            if (x->evt_idx >= XHCI_RING_SIZE) {
                x->evt_idx = 0;
                x->evt_cycle ^= 1;
            }
            uint64_t erdp = x->evt_phys + (uint64_t)x->evt_idx * sizeof(xhci_trb_t);
            xw64(x->rt, 0x38, erdp | (1ULL << 3)); /* EHB=1 */
            if (type == want_type) return 0;
            if (want_type == 0) return (int)type;
            /* Ignore port status change events while waiting for command/transfer */
        }
        if (timeout_ms > 0 && (t & 0x3FFU) == 0 && (timer_ms() - t0) >= (uint64_t)timeout_ms) {
            return -1;
        }
        cpu_pause();
    }
    return -1;
}

static int xhci_wait_event(xhci_ctrl_t *x, uint32_t want_type, xhci_trb_t *out, int timeout_iters) {
    if (timeout_iters <= 16) {
        return xhci_wait_event_ms(x, want_type, out, 0U, (uint32_t)(timeout_iters > 0 ? timeout_iters : 1));
    }
    return xhci_wait_event_ms(x, want_type, out, 2000U, 20000000U);
}

static int xhci_send_cmd(xhci_ctrl_t *x, uint32_t d0, uint32_t d1, uint32_t d2, uint32_t d3_nc, xhci_trb_t *ev) {
    trb_enqueue(x->cmd_ring, x->cmd_phys, &x->cmd_idx, &x->cmd_cycle, d0, d1, d2, d3_nc);
    __sync_synchronize();
    x->db[0] = 0;
    if (xhci_wait_event_ms(x, TRB_CMD_COMP_EVT, ev, 1500U, 15000000U) != 0) return -1;
    uint32_t cc = (ev->d2 >> 24) & 0xFF;
    return (cc == 1) ? 0 : -(int)cc;
}

static void xhci_alloc_ep_ring(xhci_dev_t *dev, uint32_t dci) {
    if (dev->ep_rings[dci]) return;
    dev->ep_rings[dci] = (xhci_trb_t *)dma_alloc_coherent(4096, &dev->ep_ring_phys[dci]);
    dev->ep_idx[dci] = 0;
    dev->ep_cycle[dci] = 1;
}

/* xHCI Port Speed (PSIV): 1=Full(12M), 2=Low(1.5M), 3=High(480M), 4=SS(5G), 5+=SSP(10G+) */
static uint32_t speed_default_mps(uint8_t speed) {
    if (speed >= 4) return 512; /* SuperSpeed / SuperSpeedPlus */
    if (speed == 3) return 64;  /* High Speed */
    return 8;                   /* Full Speed (may upgrade via EVALUATE_CONTEXT) / Low Speed */
}

static void usb_hid_on_transfer(xhci_ctrl_t *ctrl, uint8_t slot_id, uint8_t ep_id, const xhci_trb_t *ev);

int xhci_control_xfer(uk_usb_iface_t *u, uint8_t req_type, uint8_t req,
                      uint16_t val, uint16_t idx, void *buf, uint16_t len) {
    xhci_dev_t *d = (xhci_dev_t *)u->ctrl_priv;
    xhci_ctrl_t *x = d->ctrl;
    uint32_t dci = 1; /* EP0 */
    uint32_t trt = (len == 0) ? 0 : ((req_type & 0x80) ? 3U : 2U);

    if (len > 0 && !(req_type & 0x80) && buf) kmemcpy(d->dma_buf, buf, len);
    uint32_t sd0 = (uint32_t)req_type | ((uint32_t)req << 8) | ((uint32_t)val << 16);
    uint32_t sd1 = (uint32_t)idx | ((uint32_t)len << 16);
    trb_enqueue(d->ep_rings[dci], d->ep_ring_phys[dci], &d->ep_idx[dci], &d->ep_cycle[dci],
                sd0, sd1, 8U, (TRB_SETUP << 10) | (1U << 6) | (trt << 16));
    if (len > 0) {
        uint32_t dir = (req_type & 0x80) ? (1U << 16) : 0;
        trb_enqueue(d->ep_rings[dci], d->ep_ring_phys[dci], &d->ep_idx[dci], &d->ep_cycle[dci],
                    (uint32_t)d->dma_phys, (uint32_t)(d->dma_phys >> 32), len,
                    (TRB_DATA << 10) | dir);
    }
    uint32_t st_dir = (len > 0 && (req_type & 0x80)) ? 0 : (1U << 16);
    trb_enqueue(d->ep_rings[dci], d->ep_ring_phys[dci], &d->ep_idx[dci], &d->ep_cycle[dci],
                0, 0, 0, (TRB_STATUS << 10) | (1U << 5) | st_dir); /* IOC=1 */
    __sync_synchronize();
    x->db[d->slot_id] = dci;

    xhci_trb_t ev;
    for (int tries = 0; tries < 64; tries++) {
        if (xhci_wait_event_ms(x, TRB_TRANSFER_EVT, &ev, 2000U, 20000000U) != 0) return -1;
        uint8_t ev_slot = (uint8_t)((ev.d3 >> 24) & 0xFFU);
        uint8_t ev_ep   = (uint8_t)((ev.d3 >> 16) & 0x1FU);
        if (ev_slot == d->slot_id && ev_ep == dci) {
            uint32_t cc = (ev.d2 >> 24) & 0xFF;
            if (cc != 1 && cc != 13) return -(int)cc; /* Success or Short Packet */
            if (len > 0 && (req_type & 0x80) && buf) kmemcpy(buf, d->dma_buf, len);
            return 0;
        }
        usb_hid_on_transfer(x, ev_slot, ev_ep, &ev);
    }
    return -1;
}

static uint32_t ep_to_dci(uint8_t ep_addr) {
    uint32_t num = ep_addr & 0x0F;
    uint32_t is_in = (ep_addr & 0x80) ? 1 : 0;
    return num * 2 + is_in;
}

int xhci_bulk_xfer(uk_usb_iface_t *u, bool dir_in, void *buf, uint32_t len, uint32_t *actual) {
    xhci_dev_t *d = (xhci_dev_t *)u->ctrl_priv;
    xhci_ctrl_t *x = d->ctrl;
    uint8_t ep = dir_in ? u->ep_in : u->ep_out;
    uint32_t dci = ep_to_dci(ep);
    uint32_t max_len = d->dma_max_len ? d->dma_max_len : 16384U;
    if (!d->ep_rings[dci] || len > max_len) return -1;
    if (!dir_in && len > 0) kmemcpy(d->dma_buf, buf, len);
    trb_enqueue(d->ep_rings[dci], d->ep_ring_phys[dci], &d->ep_idx[dci], &d->ep_cycle[dci],
                (uint32_t)d->dma_phys, (uint32_t)(d->dma_phys >> 32), len,
                (TRB_NORMAL << 10) | (1U << 5)); /* IOC=1 */
    __sync_synchronize();
    x->db[d->slot_id] = dci;
    xhci_trb_t ev;
    for (int tries = 0; tries < 64; tries++) {
        if (xhci_wait_event_ms(x, TRB_TRANSFER_EVT, &ev, 3000U, 30000000U) != 0) return -1;
        uint8_t ev_slot = (uint8_t)((ev.d3 >> 24) & 0xFFU);
        uint8_t ev_ep   = (uint8_t)((ev.d3 >> 16) & 0x1FU);
        if (ev_slot == d->slot_id && ev_ep == dci) {
            uint32_t cc = (ev.d2 >> 24) & 0xFF;
            uint32_t rem = ev.d2 & 0xFFFFFFU;
            if (cc != 1 && cc != 13) return -(int)cc;
            uint32_t xferred = (len >= rem) ? (len - rem) : len;
            if (dir_in && xferred > 0) kmemcpy(buf, d->dma_buf, xferred);
            if (actual) *actual = xferred;
            return 0;
        }
        usb_hid_on_transfer(x, ev_slot, ev_ep, &ev);
    }
    return -1;
}

int xhci_intr_poll(uk_usb_iface_t *u, void *buf, uint16_t len, uint32_t *actual) {
    /* Non-blocking single-shot poll: arm TRB once, drain event if ready */
    xhci_dev_t *d = (xhci_dev_t *)u->ctrl_priv;
    xhci_ctrl_t *x = d->ctrl;
    uint32_t dci = ep_to_dci(u->ep_in);
    if (!d->ep_rings[dci]) return -1;
    trb_enqueue(d->ep_rings[dci], d->ep_ring_phys[dci], &d->ep_idx[dci], &d->ep_cycle[dci],
                (uint32_t)d->dma_phys, (uint32_t)(d->dma_phys >> 32), len,
                (TRB_NORMAL << 10) | (1U << 5));
    __sync_synchronize();
    x->db[d->slot_id] = dci;
    xhci_trb_t ev;
    if (xhci_wait_event(x, TRB_TRANSFER_EVT, &ev, 1000) != 0) return -1;
    uint32_t cc = (ev.d2 >> 24) & 0xFF;
    if (cc != 1 && cc != 13) return -1;
    kmemcpy(buf, d->dma_buf, len);
    if (actual) *actual = len - (ev.d2 & 0xFFFFFFU);
    return 0;
}

static int xhci_evaluate_ep0_mps(xhci_dev_t *d, uint32_t mps) {
    uint8_t *in = (uint8_t *)d->in_ctx;
    kmemset(in, 0, 4096);
    uint32_t *icc = (uint32_t *)in;
    icc[1] = (1U << 1); /* Evaluate EP0 only */
    uint32_t *ep0 = (uint32_t *)(in + 2 * d->ctrl->ctx_size);
    ep0[1] = (3U << 1) | (4U << 3) | (mps << 16);
    xhci_trb_t ev;
    return xhci_send_cmd(d->ctrl, (uint32_t)d->in_ctx_phys, (uint32_t)(d->in_ctx_phys >> 32),
                         0, (TRB_EVAL_CTX << 10) | ((uint32_t)d->slot_id << 24), &ev);
}

static int xhci_configure_endpoint(xhci_dev_t *d, uint8_t ep_addr, uint8_t ep_type,
                                   uint16_t maxpkt, uint8_t interval, uint8_t max_burst) {
    uint32_t dci = ep_to_dci(ep_addr);
    if (dci < 2 || dci >= 32) return -1;
    xhci_alloc_ep_ring(d, dci);
    if (dci > d->max_dci) d->max_dci = (uint8_t)dci;
    uint8_t *in = (uint8_t *)d->in_ctx;
    kmemset(in, 0, 4096);
    uint32_t *icc = (uint32_t *)in;
    icc[1] = (1U << 0) | (1U << dci); /* add slot + endpoint */
    uint32_t *slot = (uint32_t *)(in + d->ctrl->ctx_size);
    slot[0] = ((uint32_t)d->speed << 20) | ((uint32_t)d->max_dci << 27);
    slot[1] = ((uint32_t)d->port_num << 16);
    uint32_t *ep = (uint32_t *)(in + (1 + dci) * d->ctrl->ctx_size);
    uint32_t xhci_eptype = ep_type & 3U; /* 2=Bulk, 3=Interrupt */
    if (ep_addr & 0x80) xhci_eptype |= 4U; /* IN */
    ep[0] = ((uint32_t)(interval ? interval : 4) << 16);
    ep[1] = (3U << 1) | (xhci_eptype << 3) | ((uint32_t)max_burst << 8) | ((uint32_t)maxpkt << 16);
    ep[2] = (uint32_t)d->ep_ring_phys[dci] | 1U;
    ep[3] = (uint32_t)(d->ep_ring_phys[dci] >> 32);
    ep[4] = (uint32_t)maxpkt;

    xhci_trb_t ev;
    return xhci_send_cmd(d->ctrl, (uint32_t)d->in_ctx_phys, (uint32_t)(d->in_ctx_phys >> 32),
                         0, (TRB_CONFIG_EP << 10) | ((uint32_t)d->slot_id << 24), &ev);
}

/* ==================== USB HID Driver (Keyboard, Boot/5-Btn Mouse, Abs Tablet, Gamepad, Consumer) ==================== */
typedef struct {
    uk_usb_iface_t u;
    bool     is_abs_tablet;
    bool     is_gamepad;
    bool     is_consumer;
    uint8_t  report_id;
    uint16_t btn_bit;
    uint16_t btn_cnt;
    uint16_t x_bit;
    uint16_t x_size;
    uint16_t y_bit;
    uint16_t y_size;
    int32_t  x_min, x_max;
    int32_t  y_min, y_max;
    uint8_t  prev_keys[6];
    uint16_t prev_btns;
} usb_hid_dev_t;

static usb_hid_dev_t g_hid_devs[16];
static int g_hid_count = 0;

static int32_t hid_sign_ext(uint32_t v, uint8_t bytes) {
    if (bytes == 1 && (v & 0x80U)) return (int32_t)(v | 0xFFFFFF00U);
    if (bytes == 2 && (v & 0x8000U)) return (int32_t)(v | 0xFFFF0000U);
    return (int32_t)v;
}

static uint32_t hid_read_bits(const uint8_t *buf, uint32_t len, uint16_t bit_off, uint16_t bit_sz) {
    if (bit_sz == 0 || bit_sz > 32) return 0;
    uint32_t val = 0;
    for (uint16_t i = 0; i < bit_sz; i++) {
        uint32_t bi = (uint32_t)(bit_off + i) >> 3;
        if (bi >= len) break;
        uint32_t bt = (uint32_t)(bit_off + i) & 7U;
        if (buf[bi] & (1U << bt)) val |= (1U << i);
    }
    return val;
}

static void hid_parse_report_desc(usb_hid_dev_t *h, const uint8_t *rdesc, uint16_t rlen) {
    uint16_t usage_page = 0;
    int32_t lmin = 0, lmax = 0;
    uint16_t rsize = 0, rcnt = 0;
    uint8_t cur_rid = 0;
    uint16_t bit_off = 0;
    uint16_t usages[16];
    int n_usages = 0;
    uint16_t umin = 0, umax = 0;
    bool found_btn = false, found_x = false, found_y = false;

    for (uint16_t i = 0; i < rlen; ) {
        uint8_t pfx = rdesc[i++];
        if (pfx == 0xFE) {
            if (i + 2 > rlen) break;
            uint8_t dlen = rdesc[i];
            i = (uint16_t)(i + 2 + dlen);
            continue;
        }
        uint8_t sc = pfx & 3U;
        uint8_t bsz = (sc == 3) ? 4 : sc;
        uint8_t btype = (pfx >> 2) & 3U;
        uint8_t btag  = (pfx >> 4) & 0x0FU;
        if (i + bsz > rlen) break;
        uint32_t uval = 0;
        for (uint8_t b = 0; b < bsz; b++) uval |= ((uint32_t)rdesc[i + b] << (b * 8));
        i = (uint16_t)(i + bsz);

        if (btype == 1) { /* Global */
            switch (btag) {
                case 0: usage_page = (uint16_t)uval; break;
                case 1: lmin = hid_sign_ext(uval, bsz); break;
                case 2: lmax = hid_sign_ext(uval, bsz); break;
                case 7: rsize = (uint16_t)uval; break;
                case 8: cur_rid = (uint8_t)uval; h->report_id = cur_rid; bit_off = 8; break;
                case 9: rcnt = (uint16_t)uval; break;
                default: break;
            }
        } else if (btype == 2) { /* Local */
            switch (btag) {
                case 0: if (n_usages < 16) usages[n_usages++] = (uint16_t)uval; break;
                case 1: umin = (uint16_t)uval; break;
                case 2: umax = (uint16_t)uval; (void)umax; break;
                default: break;
            }
        } else if (btype == 0) { /* Main */
            if (btag == 8) { /* Input */
                bool is_const = (uval & 0x01U) != 0;
                bool is_rel   = (uval & 0x04U) != 0;
                if (!is_const) {
                    if (usage_page == 0x09 && !found_btn && rcnt > 0) {
                        h->btn_bit = bit_off;
                        h->btn_cnt = rcnt;
                        found_btn = true;
                        bit_off = (uint16_t)(bit_off + rcnt * rsize);
                    } else {
                        for (uint16_t k = 0; k < rcnt; k++) {
                            uint16_t ug = (k < (uint16_t)n_usages) ? usages[k]
                                        : (n_usages > 0 ? usages[n_usages - 1] : (uint16_t)(umin + k));
                            if (usage_page == 0x01 && !is_rel) {
                                if (ug == 0x30 && !found_x) {
                                    h->x_bit = bit_off; h->x_size = rsize;
                                    h->x_min = lmin; h->x_max = lmax;
                                    found_x = true;
                                } else if (ug == 0x31 && !found_y) {
                                    h->y_bit = bit_off; h->y_size = rsize;
                                    h->y_min = lmin; h->y_max = lmax;
                                    found_y = true;
                                }
                            }
                            bit_off = (uint16_t)(bit_off + rsize);
                        }
                    }
                } else {
                    bit_off = (uint16_t)(bit_off + rcnt * rsize);
                }
            }
            if (btag == 0x0A && usage_page == 0x01) { /* Collection */
                for (int ku = 0; ku < n_usages; ku++) {
                    if (usages[ku] == 0x04 || usages[ku] == 0x05) h->is_gamepad = true;
                }
            } else if (btag == 0x0A && usage_page == 0x0C) {
                h->is_consumer = true;
            }
            n_usages = 0; umin = 0; umax = 0;
        }
    }
    if (!h->is_gamepad && found_x && found_y && h->x_size > 0 && h->y_size > 0 && h->x_max > h->x_min && h->y_max > h->y_min) {
        h->is_abs_tablet = true;
    }
}

/* USB HID Usage ID -> ASCII (unshifted, shifted) */
static const char g_hid_ascii_lo[128] = {
    0,0,0,0,'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o','p','q','r','s','t','u','v','w','x','y','z',
    '1','2','3','4','5','6','7','8','9','0','\n',0x1B,'\b','\t',' ','-','=','[',']','\\','#',';','\'','`',',','.','/'
};
static const char g_hid_ascii_hi[128] = {
    0,0,0,0,'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O','P','Q','R','S','T','U','V','W','X','Y','Z',
    '!','@','#','$','%','^','&','*','(',')','\n',0x1B,'\b','\t',' ','_','+','{','}','|','~',':','"','~','<','>','?'
};

/* USB HID Usage ID -> Amiga Rawkey translation table (clean-room) */
static const uint8_t g_hid_to_amiga_rawkey[128] = {
    /* 0x00..0x03 */ 0x00, 0x00, 0x00, 0x00,
    /* 0x04..0x09 a..f */ 0x20, 0x35, 0x33, 0x22, 0x12, 0x23,
    /* 0x0A..0x0F g..l */ 0x24, 0x25, 0x17, 0x26, 0x27, 0x28,
    /* 0x10..0x15 m..r */ 0x37, 0x36, 0x18, 0x19, 0x10, 0x13,
    /* 0x16..0x1B s..x */ 0x21, 0x14, 0x16, 0x34, 0x11, 0x32,
    /* 0x1C..0x1D y..z */ 0x15, 0x31,
    /* 0x1E..0x27 1..0 */ 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A,
    /* 0x28 Enter, 0x29 Esc, 0x2A BS, 0x2B Tab, 0x2C Space */ 0x44, 0x45, 0x41, 0x42, 0x40,
    /* 0x2D - 0x2E = 0x2F [ 0x30 ] 0x31 \ 0x32 # */ 0x0B, 0x0C, 0x1A, 0x1B, 0x0D, 0x2B,
    /* 0x33 ; 0x34 ' 0x35 ` 0x36 , 0x37 . 0x38 / 0x39 Caps */ 0x29, 0x2A, 0x00, 0x38, 0x39, 0x3A, 0x62,
    /* 0x3A..0x43 F1..F10 */ 0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59,
    /* 0x44 F11, 0x45 F12, 0x46 PrtSc, 0x47 ScrLk, 0x48 Pause */ 0x5A, 0x5B, 0x5D, 0x5E, 0x5F,
    /* 0x49 Ins(Help), 0x4A Home, 0x4B PgUp, 0x4C Del, 0x4D End, 0x4E PgDn */ 0x5F, 0x70, 0x48, 0x46, 0x71, 0x49,
    /* 0x4F Right, 0x50 Left, 0x51 Down, 0x52 Up */ 0x4E, 0x4F, 0x4D, 0x4C,
    /* 0x53 NumLk, 0x54..0x58 KP / * - + Enter */ 0x5A, 0x5C, 0x5D, 0x4A, 0x5E, 0x43,
    /* 0x59..0x62 KP 1..0, 0x63 KP . */ 0x1D, 0x1E, 0x1F, 0x2D, 0x2E, 0x2F, 0x3D, 0x3E, 0x3F, 0x0F, 0x3C,
    /* 0x64..0x7F */ 0x30, 0x5F
};

static uint8_t hid_to_amiga_rawkey(uint8_t usage) {
    return (usage < 128) ? g_hid_to_amiga_rawkey[usage] : 0;
}

static void usb_hid_arm(usb_hid_dev_t *h) {
    if (!h->u.ep_in) return;
    xhci_dev_t *d = (xhci_dev_t *)h->u.ctrl_priv;
    xhci_ctrl_t *x = d->ctrl;
    uint32_t dci = ep_to_dci(h->u.ep_in);
    if (!d->ep_rings[dci] || !d->intr_page || d->ep_armed[dci]) return;
    uint16_t mps = h->u.ep_in_maxpkt ? h->u.ep_in_maxpkt : 8;
    if (mps > 64) mps = 64;
    uint64_t buf_phys = d->intr_page_phys + (uint64_t)dci * 64ULL;
    trb_enqueue(d->ep_rings[dci], d->ep_ring_phys[dci], &d->ep_idx[dci], &d->ep_cycle[dci],
                (uint32_t)buf_phys, (uint32_t)(buf_phys >> 32), mps,
                (TRB_NORMAL << 10) | (1U << 5)); /* IOC=1 */
    d->ep_armed[dci] = 1;
    x->db[d->slot_id] = dci;
}

static void usb_hid_process_report(usb_hid_dev_t *h, const uint8_t *rep, uint32_t act) {
    if (h->u.iface_proto == 1 && act >= 3) { /* Boot Keyboard */
        uint8_t mod = rep[0];
        int shift = (mod & 0x22) != 0;
        for (int p = 0; p < 6; p++) {
            uint8_t prev = h->prev_keys[p];
            if (prev == 0) continue;
            int still = 0;
            for (int k = 0; k < 6; k++) if (rep[2 + k] == prev) still = 1;
            if (!still) {
                uk_hid_event_t ev;
                kmemset(&ev, 0, sizeof(ev));
                ev.type = UK_HID_KEY_UP;
                ev.amiga_rawkey = hid_to_amiga_rawkey(prev);
                ev.modifiers = mod;
                if (prev < 128) ev.ascii = (uint8_t)(shift ? g_hid_ascii_hi[prev] : g_hid_ascii_lo[prev]);
                hid_push_event(&ev);
            }
        }
        for (int k = 0; k < 6; k++) {
            uint8_t code = rep[2 + k];
            if (code == 0) continue;
            int seen = 0;
            for (int p = 0; p < 6; p++) if (h->prev_keys[p] == code) seen = 1;
            if (!seen) {
                uk_hid_event_t ev;
                kmemset(&ev, 0, sizeof(ev));
                ev.type = UK_HID_KEY_DOWN;
                ev.amiga_rawkey = hid_to_amiga_rawkey(code);
                ev.modifiers = mod;
                if (code < 128) ev.ascii = (uint8_t)(shift ? g_hid_ascii_hi[code] : g_hid_ascii_lo[code]);
                hid_push_event(&ev);
            }
        }
        kmemcpy(h->prev_keys, &rep[2], 6);
    } else if (h->is_abs_tablet && act >= 5) { /* Seamless USB Tablet (Absolute Pointer) */
        if (h->report_id != 0 && rep[0] != h->report_id) return;
        uint16_t btns = (uint16_t)hid_read_bits(rep, act, h->btn_bit, h->btn_cnt > 16 ? 16 : h->btn_cnt);
        int32_t ax = (int32_t)hid_read_bits(rep, act, h->x_bit, h->x_size);
        int32_t ay = (int32_t)hid_read_bits(rep, act, h->y_bit, h->y_size);
        int32_t xrange = h->x_max - h->x_min;
        int32_t yrange = h->y_max - h->y_min;
        if (xrange <= 0) xrange = 32767;
        if (yrange <= 0) yrange = 32767;
        if (ax < h->x_min) ax = h->x_min;
        if (ax > h->x_max) ax = h->x_max;
        if (ay < h->y_min) ay = h->y_min;
        if (ay > h->y_max) ay = h->y_max;
        uint32_t sx = (uint32_t)(((uint64_t)(ax - h->x_min) * 32767ULL) / (uint64_t)xrange);
        uint32_t sy = (uint32_t)(((uint64_t)(ay - h->y_min) * 32767ULL) / (uint64_t)yrange);
        uk_hid_event_t ev;
        kmemset(&ev, 0, sizeof(ev));
        ev.type = UK_HID_MOUSE_ABS;
        ev.buttons = btns;
        ev.dx = (int16_t)sx;
        ev.dy = (int16_t)sy;
        hid_push_event(&ev);
    } else if (h->is_gamepad && act >= 3) { /* USB HID Gamepad / Joystick */
        const uint8_t *p = (h->report_id != 0 && act > 4 && rep[0] == h->report_id) ? rep + 1 : rep;
        uint32_t plen = (uint32_t)(act - (uint32_t)(p - rep));
        if (plen >= 3) {
            uint16_t btns = h->btn_cnt ? (uint16_t)hid_read_bits(rep, act, h->btn_bit, h->btn_cnt > 16 ? 16 : h->btn_cnt)
                                       : (uint16_t)(p[0] | ((plen >= 4) ? ((uint16_t)p[1] << 8) : 0U));
            int16_t ax = (int16_t)((int32_t)p[plen >= 4 ? 2 : 1] - 128);
            int16_t ay = (int16_t)((int32_t)p[plen >= 4 ? 3 : 2] - 128);
            uk_hid_event_t ev;
            kmemset(&ev, 0, sizeof(ev));
            ev.type = UK_HID_GAMEPAD;
            ev.buttons = btns;
            ev.dx = ax;
            ev.dy = ay;
            hid_push_event(&ev);
            h->prev_btns = btns;
        }
    } else if (h->is_consumer && act >= 2) { /* Consumer Media Keys (vol/play/mute) */
        uint16_t usage = (uint16_t)rep[0] | ((uint16_t)rep[1] << 8);
        if (usage != 0U) kprintf("[HID] Consumer media key usage=0x%04x\n", usage);
    } else if (h->u.iface_proto == 2 && act >= 3) { /* Boot / 5-Button Mouse */
        const int8_t *srep = (const int8_t *)rep;
        uk_hid_event_t ev;
        kmemset(&ev, 0, sizeof(ev));
        ev.type = UK_HID_MOUSE_MOVE;
        ev.buttons = (uint16_t)(uint8_t)srep[0];
        ev.dx = srep[1];
        ev.dy = srep[2];
        hid_push_event(&ev);
    }
}

static void xhci_dispatch_bulk_in(xhci_ctrl_t *ctrl, uint8_t slot_id, uint8_t ep_id, const xhci_trb_t *ev);

static void usb_hid_on_transfer(xhci_ctrl_t *ctrl, uint8_t slot_id, uint8_t ep_id, const xhci_trb_t *ev) {
    for (int i = 0; i < g_hid_count; i++) {
        usb_hid_dev_t *h = &g_hid_devs[i];
        xhci_dev_t *d = (xhci_dev_t *)h->u.ctrl_priv;
        if (d && d->ctrl == ctrl && h->u.slot_id == slot_id && ep_to_dci(h->u.ep_in) == ep_id) {
            d->ep_armed[ep_id] = 0;
            uint32_t cc = (ev->d2 >> 24) & 0xFFU;
            uint16_t mps = h->u.ep_in_maxpkt ? h->u.ep_in_maxpkt : 8;
            if (mps > 64) mps = 64;
            uint32_t rem = ev->d2 & 0xFFFFFFU;
            uint32_t act = (mps >= rem) ? (mps - rem) : mps;
            if ((cc == 1 || cc == 13) && d->intr_page) {
                usb_hid_process_report(h, d->intr_page + (uint32_t)ep_id * 64U, act);
            }
            usb_hid_arm(h);
            return;
        }
    }
    xhci_dispatch_bulk_in(ctrl, slot_id, ep_id, ev);
}

static void (*g_bulk_in_cb)(uint8_t slot_id, uint8_t ep_id, const uint8_t *buf, uint32_t len) = NULL;

void xhci_register_bulk_in_cb(void (*cb)(uint8_t slot_id, uint8_t ep_id, const uint8_t *buf, uint32_t len)) {
    g_bulk_in_cb = cb;
}

void xhci_bulk_in_arm(uk_usb_iface_t *u) {
    if (!u || !u->ep_in || !u->ctrl_priv) return;
    xhci_dev_t *d = (xhci_dev_t *)u->ctrl_priv;
    uint32_t dci = ep_to_dci(u->ep_in);
    if (dci >= 32 || !d->ep_rings[dci] || d->ep_armed[dci] || !d->intr_page) return;
    uint16_t mps = u->ep_in_maxpkt ? u->ep_in_maxpkt : 64U;
    if (mps > 64U) mps = 64U;
    uint64_t buf_pa = d->intr_page_phys + (uint64_t)dci * 64ULL;
    trb_enqueue(d->ep_rings[dci], d->ep_ring_phys[dci], &d->ep_idx[dci], &d->ep_cycle[dci],
                (uint32_t)buf_pa, (uint32_t)(buf_pa >> 32), mps,
                (TRB_NORMAL << 10) | (1U << 5)); /* IOC=1 */
    d->ep_armed[dci] = 1;
    d->ep_armed_len[dci] = mps;
    __sync_synchronize();
    d->ctrl->db[d->slot_id] = dci;
}

static void xhci_dispatch_bulk_in(xhci_ctrl_t *ctrl, uint8_t slot_id, uint8_t ep_id, const xhci_trb_t *ev) {
    if (!g_bulk_in_cb) return;
    for (int i = 0; i < g_xhci_dev_count; i++) {
        xhci_dev_t *d = &g_xhci_devs[i];
        if (d->ctrl == ctrl && d->slot_id == slot_id && ep_id < 32) {
            d->ep_armed[ep_id] = 0;
            uint32_t cc = (ev->d2 >> 24) & 0xFFU;
            uint32_t rem = ev->d2 & 0xFFFFFFU;
            uint32_t maxp = d->ep_armed_len[ep_id] ? d->ep_armed_len[ep_id] : 64U;
            uint32_t act = (maxp >= rem) ? (maxp - rem) : 0U;
            if ((cc == 1 || cc == 13) && d->intr_page) {
                g_bulk_in_cb(slot_id, ep_id, d->intr_page + (uint32_t)ep_id * 64U, act);
            } else {
                g_bulk_in_cb(slot_id, ep_id, NULL, 0U);
            }
            return;
        }
    }
}

void xhci_poll_events(void) {
    for (int ci = 0; ci < g_xhci_count; ci++) {
        xhci_ctrl_t *x = &g_xhcis[ci];
        if (!x->evt_ring) continue;
        for (int n = 0; n < 16; n++) {
            xhci_trb_t ev;
            int et = xhci_wait_event(x, 0, &ev, 1);
            if (et < 0) break;
            if (et == (int)TRB_TRANSFER_EVT) {
                uint8_t slot_id = (uint8_t)((ev.d3 >> 24) & 0xFFU);
                uint8_t ep_id   = (uint8_t)((ev.d3 >> 16) & 0x1FU);
                usb_hid_on_transfer(x, slot_id, ep_id, &ev);
            }
        }
    }
}

static void usb_hid_poll_all(void) {
    for (int i = 0; i < g_hid_count; i++) usb_hid_arm(&g_hid_devs[i]);
    xhci_poll_events();
    xhci_poll_hotplug();
}

void usb_hid_bind(uk_usb_iface_t *u) {
    if (g_hid_count >= 16) return;
    usb_hid_dev_t *h = &g_hid_devs[g_hid_count++];
    kmemset(h, 0, sizeof(*h));
    h->u = *u;

    if (u->iface_subclass == 1 && (u->iface_proto == 1 || u->iface_proto == 2)) {
        /* Boot keyboard / boot mouse: SET_PROTOCOL(0), SET_IDLE(0) */
        xhci_control_xfer(u, 0x21, 0x0B, 0, u->iface_num, NULL, 0);
        xhci_control_xfer(u, 0x21, 0x0A, 0, u->iface_num, NULL, 0);
    } else {
        /* Report-protocol HID (e.g. QEMU usb-tablet 0627:0001 / VirtualBox 80EE:0021) */
        xhci_control_xfer(u, 0x21, 0x0A, 0, u->iface_num, NULL, 0);
        uint8_t rdesc[256];
        kmemset(rdesc, 0, sizeof(rdesc));
        if (xhci_control_xfer(u, 0x81, 0x06, 0x2200, u->iface_num, rdesc, sizeof(rdesc)) == 0) {
            hid_parse_report_desc(h, rdesc, sizeof(rdesc));
        }
        if (!h->is_abs_tablet &&
            ((u->vendor_id == 0x0627 && u->product_id == 0x0001) ||
             (u->vendor_id == 0x80EE && u->product_id == 0x0021))) {
            h->is_abs_tablet = true;
            h->btn_bit = 0; h->btn_cnt = 3;
            h->x_bit = 8;  h->x_size = 16; h->x_min = 0; h->x_max = 32767;
            h->y_bit = 24; h->y_size = 16; h->y_min = 0; h->y_max = 32767;
        }
    }
    kprintf("[USB-HID] Bound slot=%u iface=%u proto=%u vid=%04x pid=%04x (%s)\n",
            u->slot_id, u->iface_num, u->iface_proto, u->vendor_id, u->product_id,
            h->is_abs_tablet ? "Abs Tablet" :
            (u->iface_proto == 1 ? "Keyboard" : (u->iface_proto == 2 ? "Mouse" : "HID/Gamepad")));
    usb_hid_arm(h);
}

/* ==================== USB Mass Storage BOT Driver ==================== */
#define USB_MSC_MAX_DEVS 8
typedef struct {
    uk_usb_iface_t u;
    uk_blk_dev_t blk;
    uint32_t tag;
    uint32_t raw_sector_size;
    uint8_t  port_num;
    bool     active;
    bool     ejected;
    uint8_t  raw_buf[4096];
} usb_msc_dev_t;

static usb_msc_dev_t g_msc_devs[USB_MSC_MAX_DEVS];
static int g_msc_count = 0;

static int msc_bot_cmd(usb_msc_dev_t *m, const uint8_t *cdb, uint8_t cdb_len,
                       bool dir_in, void *data, uint32_t data_len) {
    uint8_t cbw[31];
    kmemset(cbw, 0, sizeof(cbw));
    cbw[0]='U'; cbw[1]='S'; cbw[2]='B'; cbw[3]='C';
    uint32_t tag = ++m->tag;
    kmemcpy(cbw + 4, &tag, 4);
    kmemcpy(cbw + 8, &data_len, 4);
    cbw[12] = (data_len > 0 && dir_in) ? 0x80 : 0x00;
    cbw[14] = cdb_len;
    kmemcpy(cbw + 15, cdb, cdb_len);
    uint32_t act = 0;
    if (xhci_bulk_xfer(&m->u, false, cbw, 31, &act) != 0) return -1;
    if (data_len > 0 && data) {
        if (xhci_bulk_xfer(&m->u, dir_in, data, data_len, &act) != 0) return -1;
    }
    uint8_t csw[13];
    if (xhci_bulk_xfer(&m->u, true, csw, 13, &act) != 0) return -1;
    if (csw[0]!='U' || csw[1]!='S' || csw[2]!='B' || csw[3]!='S') return -1;
    return csw[12] == 0 ? 0 : -1;
}

static bool msc_str_has_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    for (int i = 0; hay[i]; i++) {
        int j = 0;
        while (hay[i + j] && needle[j]) {
            char a = hay[i + j], b = needle[j];
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
            j++;
        }
        if (!needle[j]) return true;
    }
    return false;
}

static int msc_read(uk_blk_dev_t *dev, uint64_t lba, uint32_t count, void *buf) {
    usb_msc_dev_t *m = (usb_msc_dev_t *)dev->priv;
    if (!m || !m->active || !dev->present) return -1;
    xhci_dev_t *d = (xhci_dev_t *)m->u.ctrl_priv;
    uint32_t max_len = (d && d->dma_max_len) ? d->dma_max_len : 16384U;
    uint32_t raw_ssz = m->raw_sector_size ? m->raw_sector_size : 512U;

    /* Optical / 2048B-sector translation to 512B logical sectors */
    if (raw_ssz == 2048U && dev->sector_size == 512U) {
        uint64_t cur = lba;
        uint64_t end = lba + count;
        uint8_t *dst = (uint8_t *)buf;
        while (cur < end) {
            uint32_t cd_lba = (uint32_t)(cur >> 2);
            uint32_t sub = (uint32_t)(cur & 3U);
            uint32_t rem512 = (uint32_t)(end - cur);
            uint32_t need_cd = (sub + rem512 + 3U) >> 2;
            if (need_cd > 2U) need_cd = 2U; /* fits in m->raw_buf (4096 B) */
            uint8_t cdb[10] = {0x28, 0, (uint8_t)(cd_lba>>24), (uint8_t)(cd_lba>>16),
                               (uint8_t)(cd_lba>>8), (uint8_t)cd_lba,
                               0, (uint8_t)(need_cd>>8), (uint8_t)need_cd, 0};
            if (msc_bot_cmd(m, cdb, 10, true, m->raw_buf, need_cd * 2048U) != 0) return -1;
            uint32_t off_b = sub * 512U;
            uint32_t avail_b = need_cd * 2048U - off_b;
            uint32_t take_b = rem512 * 512U;
            if (take_b > avail_b) take_b = avail_b;
            kmemcpy(dst, m->raw_buf + off_b, take_b);
            dst += take_b;
            cur += take_b >> 9;
        }
        return 0;
    }

    uint32_t ssz = dev->sector_size ? dev->sector_size : 512U;
    uint32_t max_secs = max_len / ssz;
    if (max_secs == 0) max_secs = 1;
    if (max_secs > 128U) max_secs = 128U;
    uint32_t done = 0;
    uint8_t *p = (uint8_t *)buf;
    while (done < count) {
        uint32_t chunk = count - done;
        if (chunk > max_secs) chunk = max_secs;
        uint32_t l = (uint32_t)(lba + done);
        uint8_t cdb[10] = {0x28, 0, (uint8_t)(l>>24), (uint8_t)(l>>16), (uint8_t)(l>>8), (uint8_t)l,
                           0, (uint8_t)(chunk>>8), (uint8_t)chunk, 0};
        if (msc_bot_cmd(m, cdb, 10, true, p + done * ssz, chunk * ssz) != 0) return -1;
        done += chunk;
    }
    return 0;
}

static int msc_write(uk_blk_dev_t *dev, uint64_t lba, uint32_t count, const void *buf) {
    usb_msc_dev_t *m = (usb_msc_dev_t *)dev->priv;
    if (!m || !m->active || !dev->present || dev->read_only) return -1;
    xhci_dev_t *d = (xhci_dev_t *)m->u.ctrl_priv;
    uint32_t max_len = (d && d->dma_max_len) ? d->dma_max_len : 16384U;
    uint32_t ssz = dev->sector_size ? dev->sector_size : 512U;
    uint32_t max_secs = max_len / ssz;
    if (max_secs == 0) max_secs = 1;
    if (max_secs > 128U) max_secs = 128U;
    uint32_t done = 0;
    const uint8_t *p = (const uint8_t *)buf;
    while (done < count) {
        uint32_t chunk = count - done;
        if (chunk > max_secs) chunk = max_secs;
        uint32_t l = (uint32_t)(lba + done);
        uint8_t cdb[10] = {0x2A, 0, (uint8_t)(l>>24), (uint8_t)(l>>16), (uint8_t)(l>>8), (uint8_t)l,
                           0, (uint8_t)(chunk>>8), (uint8_t)chunk, 0};
        if (msc_bot_cmd(m, cdb, 10, false, (void *)(p + done * ssz), chunk * ssz) != 0) return -1;
        done += chunk;
    }
    return 0;
}

static int msc_flush(uk_blk_dev_t *dev) {
    usb_msc_dev_t *m = (usb_msc_dev_t *)dev->priv;
    if (!m || !m->active || !dev->present || dev->read_only) return 0;
    uint8_t sync_cdb[10] = {0x35, 0, 0, 0, 0, 0, 0, 0, 0, 0}; /* SYNCHRONIZE CACHE(10) */
    (void)msc_bot_cmd(m, sync_cdb, 10, false, NULL, 0);
    return 0;
}

static int msc_eject(uk_blk_dev_t *dev) {
    usb_msc_dev_t *m = (usb_msc_dev_t *)dev->priv;
    if (!m) return -1;
    if (m->active && dev->present) {
        if (!dev->read_only) (void)msc_flush(dev);
        uint8_t allow_cdb[6] = {0x1E, 0, 0, 0, 0, 0}; /* ALLOW MEDIUM REMOVAL */
        (void)msc_bot_cmd(m, allow_cdb, 6, false, NULL, 0);
        uint8_t stop_cdb[6] = {0x1B, 0, 0, 0, 0x02, 0}; /* START STOP UNIT: LoEj=1, Start=0 */
        (void)msc_bot_cmd(m, stop_cdb, 6, false, NULL, 0);
    }
    m->ejected = true;
    m->active = false;
    dev->present = false;
    uk_blk_notify_change();
    kprintf("[USB-MSC] Safely ejected %s (%s)\n", dev->name, dev->model);
    return 0;
}

void usb_msc_bind(uk_usb_iface_t *u) {
    if (!u->ep_in || !u->ep_out) {
        kprintf("[USB-MSC] Skip slot=%u (ep_in=0x%x ep_out=0x%x)\n",
                u->slot_id, u->ep_in, u->ep_out);
        return;
    }
    xhci_dev_t *xd = (xhci_dev_t *)u->ctrl_priv;
    int slot_idx = -1;
    for (int i = 0; i < g_msc_count; i++) {
        if (!g_msc_devs[i].active) { slot_idx = i; break; }
    }
    if (slot_idx < 0) {
        if (g_msc_count >= USB_MSC_MAX_DEVS) {
            kprintf("[USB-MSC] Skip slot=%u (table full %d)\n", u->slot_id, g_msc_count);
            return;
        }
        slot_idx = g_msc_count++;
    }
    usb_msc_dev_t *m = &g_msc_devs[slot_idx];
    kmemset(m, 0, sizeof(*m));
    m->u = *u;
    m->port_num = xd ? xd->port_num : 0;

    uint8_t inq_cdb[6] = {0x12, 0, 0, 0, 36, 0};
    uint8_t inq[36];
    kmemset(inq, 0, sizeof(inq));
    (void)msc_bot_cmd(m, inq_cdb, 6, true, inq, 36);

    uint8_t pdt = inq[0] & 0x1FU;
    bool rmb = (inq[1] & 0x80U) != 0U;
    bool is_optical = (pdt == 0x05U) || (u->iface_subclass == 0x02U) || (u->iface_subclass == 0x05U);
    bool is_ro = is_optical;

    /* Real USB flash drives commonly return UNIT ATTENTION on initial TUR / READ CAPACITY */
    uint64_t total_secs = 0;
    uint32_t blk_sz = is_optical ? 2048U : 512U;
    int got_cap = 0;
    for (int tries = 0; tries < 10; tries++) {
        uint8_t tur[6] = {0};
        if (msc_bot_cmd(m, tur, 6, false, NULL, 0) != 0) {
            uint8_t rs[6] = {0x03, 0, 0, 0, 18, 0};
            uint8_t sense[18];
            kmemset(sense, 0, sizeof(sense));
            (void)msc_bot_cmd(m, rs, 6, true, sense, 18);
            timer_sleep_ms(20);
        }
        uint8_t rcap_cdb[10] = {0x25, 0,0,0,0,0,0,0,0,0};
        uint8_t rcap[8];
        kmemset(rcap, 0, sizeof(rcap));
        if (msc_bot_cmd(m, rcap_cdb, 10, true, rcap, 8) == 0) {
            uint32_t last_lba = ((uint32_t)rcap[0]<<24)|((uint32_t)rcap[1]<<16)|((uint32_t)rcap[2]<<8)|rcap[3];
            blk_sz = ((uint32_t)rcap[4]<<24)|((uint32_t)rcap[5]<<16)|((uint32_t)rcap[6]<<8)|rcap[7];
            if (last_lba == 0xFFFFFFFFU) {
                uint8_t rc16_cdb[16];
                kmemset(rc16_cdb, 0, sizeof(rc16_cdb));
                rc16_cdb[0] = 0x9E; rc16_cdb[1] = 0x10; rc16_cdb[13] = 32;
                uint8_t rc16[32];
                kmemset(rc16, 0, sizeof(rc16));
                if (msc_bot_cmd(m, rc16_cdb, 16, true, rc16, 32) == 0) {
                    uint64_t l64 = 0;
                    for (int b = 0; b < 8; b++) l64 = (l64 << 8) | rc16[b];
                    blk_sz = ((uint32_t)rc16[8]<<24)|((uint32_t)rc16[9]<<16)|((uint32_t)rc16[10]<<8)|rc16[11];
                    total_secs = l64 + 1ULL;
                    got_cap = 1;
                    break;
                }
            }
            if (blk_sz == 0) blk_sz = is_optical ? 2048U : 512U;
            total_secs = (uint64_t)last_lba + 1ULL;
            got_cap = 1;
            break;
        }
        uint8_t rs[6] = {0x03, 0, 0, 0, 18, 0};
        uint8_t sense[18];
        kmemset(sense, 0, sizeof(sense));
        (void)msc_bot_cmd(m, rs, 6, true, sense, 18);
        timer_sleep_ms(30);
    }
    if (!got_cap || total_secs == 0) {
        kprintf("[USB-MSC] READ CAPACITY failed on slot=%u (vid=%04x pid=%04x)\n",
                u->slot_id, u->vendor_id, u->product_id);
        return;
    }

    /* Check hardware write-protect flag on non-optical drives via MODE SENSE(6) */
    if (!is_optical) {
        uint8_t ms_cdb[6] = {0x1A, 0, 0x3F, 0, 192, 0};
        uint8_t ms_buf[192];
        kmemset(ms_buf, 0, sizeof(ms_buf));
        if (msc_bot_cmd(m, ms_cdb, 6, true, ms_buf, sizeof(ms_buf)) == 0) {
            if (ms_buf[2] & 0x80U) is_ro = true; /* WP bit */
        }
    }

    char model[40];
    kmemset(model, 0, sizeof(model));
    kmemcpy(model, inq + 8, 24);
    model[24] = '\0';

    uint8_t dtype = UK_BLK_TYPE_USB_STICK;
    if (is_optical) {
        dtype = UK_BLK_TYPE_OPTICAL;
    } else if (msc_str_has_ci(model, "SD") || msc_str_has_ci(model, "MMC") ||
               msc_str_has_ci(model, "CARD") || msc_str_has_ci(model, "READER")) {
        dtype = UK_BLK_TYPE_SD;
    } else if (rmb) {
        dtype = UK_BLK_TYPE_USB_STICK;
    } else {
        dtype = UK_BLK_TYPE_USB_HDD;
    }

    m->raw_sector_size = blk_sz;
    if (blk_sz == 2048U) {
        m->blk.sector_size   = 512U;
        m->blk.total_sectors = total_secs * 4ULL;
        is_ro = true;
    } else {
        m->blk.sector_size   = blk_sz ? blk_sz : 512U;
        m->blk.total_sectors = total_secs;
    }

    ksnprintf(m->blk.name, sizeof(m->blk.name), "usb%d", slot_idx);
    kstrncpy(m->blk.model, model[0] ? model : (is_optical ? "USB Optical Drive" : "USB Storage"), sizeof(m->blk.model));
    m->blk.read_only = is_ro;
    m->blk.removable = true;
    m->blk.present   = true;
    m->blk.dev_type  = dtype;
    m->blk.priv      = m;
    m->blk.read      = msc_read;
    m->blk.write     = msc_write;
    m->blk.flush     = msc_flush;
    m->blk.eject     = msc_eject;
    m->active        = true;
    m->ejected       = false;
    uk_blk_register(&m->blk);
    kprintf("[USB-MSC] Classified %s type=%u (%s) %s\n",
            m->blk.name, (unsigned)dtype,
            dtype == UK_BLK_TYPE_OPTICAL ? "Optical" :
            dtype == UK_BLK_TYPE_SD ? "SD Card" :
            dtype == UK_BLK_TYPE_USB_HDD ? "USB HDD" : "USB Stick",
            is_ro ? "RO" : "RW");
}

static void usb_bind_iface(uk_usb_iface_t *cur) {
    if (cur->iface_class == 0x03) usb_hid_bind(cur);
    else if (cur->iface_class == 0x08 && cur->iface_proto == 0x50) usb_msc_bind(cur);
    else if (cur->iface_class == 0x07) usb_printer_bind(cur);
    else if (cur->iface_class == 0x01 && cur->iface_subclass == 0x03) usb_midi_bind(cur);
    else if (cur->iface_class == 0x02 || cur->iface_class == 0x0A ||
             (cur->iface_class == 0xFF &&
              (cur->vendor_id == 0x0403U || cur->vendor_id == 0x10C4U ||
               cur->vendor_id == 0x1A86U || cur->vendor_id == 0x067BU))) {
        usb_serial_bind(cur);
    }
    else if (cur->iface_class == 0xE0 && cur->iface_subclass == 0x01 && cur->iface_proto == 0x01) {
        bluetooth_notify_usb_hci(cur->vendor_id, cur->product_id);
    }
    else if (cur->iface_class == 0x09) {
        kprintf("[XHCI] USB Hub detected (slot=%u vid=%04x pid=%04x) — plug boot drive into root port if missing\n",
                cur->slot_id, cur->vendor_id, cur->product_id);
    } else if (cur->ep_in && cur->ep_out &&
               (cur->iface_class == 0x06 ||
                (cur->iface_class == 0xFF &&
                 (cur->vendor_id == 0x04B8 || cur->vendor_id == 0x03F0 || cur->vendor_id == 0x04A9)))) {
        usb_scanner_bind(cur);
    } else if (cur->iface_class == 0xFF || cur->iface_class == 0xE0 || cur->iface_class == 0x00) {
        (void)wifi_notify_usb_dev(cur->vendor_id, cur->product_id,
                                  cur->iface_class, cur->iface_subclass, cur->iface_proto);
    }
}

/* ==================== Enumerate xHCI Root Hub Port ==================== */
static void xhci_enum_port(xhci_ctrl_t *x, uint8_t port_num) {
    volatile uint8_t *pr = x->op + 0x400 + (uint32_t)(port_num - 1) * 0x10;
    uint32_t portsc = xr32(pr, 0);
    if (!(portsc & 1U)) return; /* CCS=0: no device */
    uint8_t speed = (uint8_t)((portsc >> 10) & 0x0F);

    /* Port Reset if not already enabled (e.g. USB 2.0/1.x root ports) */
    if (!(portsc & (1U << 1))) {
        xw32(pr, 0, (portsc & 0x0E00C3E0U) | (1U << 4) | (1U << 9)); /* PR=1, PP=1 */
        timer_sleep_ms(60); /* USB 2.0 spec requires >=50ms reset */
        uint64_t rt0 = timer_ms();
        for (uint32_t t = 0; t < 2000000U; t++) {
            uint32_t ps = xr32(pr, 0);
            if ((ps & (1U << 21)) || (ps & (1U << 1))) break; /* PRC or PED */
            if ((t & 0x3FFU) == 0 && (timer_ms() - rt0) >= 300ULL) break;
            cpu_pause();
        }
        portsc = xr32(pr, 0);
        if (portsc & (1U << 21)) {
            xw32(pr, 0, (portsc & 0x0E00C3E0U) | (1U << 21)); /* clear RW1C PRC */
            portsc = xr32(pr, 0);
        }
        timer_sleep_ms(15); /* reset recovery */
        speed = (uint8_t)((portsc >> 10) & 0x0F);
        if (!(portsc & (1U << 1))) {
            kprintf("[XHCI] Port %u did not enable after reset (PORTSC=0x%x)\n", port_num, portsc);
            return;
        }
    }

    xhci_trb_t ev;
    int erc = xhci_send_cmd(x, 0, 0, 0, (TRB_ENABLE_SLOT << 10), &ev);
    if (erc != 0) {
        kprintf("[XHCI] EnableSlot failed on port %u (rc=%d)\n", port_num, erc);
        return;
    }
    uint8_t slot_id = (uint8_t)((ev.d3 >> 24) & 0xFF);
    if (!slot_id || g_xhci_dev_count >= 32) return;

    xhci_dev_t *d = &g_xhci_devs[g_xhci_dev_count++];
    kmemset(d, 0, sizeof(*d));
    d->ctrl = x;
    d->slot_id = slot_id;
    d->port_num = port_num;
    d->speed = speed;
    d->max_dci = 1;
    d->out_ctx = dma_alloc_coherent(4096, &d->out_ctx_phys);
    d->in_ctx  = dma_alloc_coherent(4096, &d->in_ctx_phys);
    uint64_t raw_phys = 0;
    uint8_t *raw = (uint8_t *)dma_alloc_coherent(131072U, &raw_phys);
    if (raw) {
        uint64_t aligned = (raw_phys + 0xFFFFULL) & ~0xFFFFULL;
        uint64_t delta = aligned - raw_phys;
        d->dma_buf = raw + delta;
        d->dma_phys = aligned;
        d->dma_max_len = 65536U;
    } else {
        raw = (uint8_t *)dma_alloc_coherent(32768U, &raw_phys);
        if ((raw_phys & 0xFFFFULL) > 0xC000ULL) { raw_phys += 16384ULL; raw += 16384; }
        d->dma_buf = raw;
        d->dma_phys = raw_phys;
        d->dma_max_len = 16384U;
    }
    d->intr_page = (uint8_t *)dma_alloc_coherent(4096, &d->intr_page_phys);
    xhci_alloc_ep_ring(d, 1); /* EP0 control ring */

    x->dcbaa[slot_id] = d->out_ctx_phys;
    uint32_t *icc = (uint32_t *)d->in_ctx;
    icc[1] = (1U << 0) | (1U << 1);
    uint32_t *slot = (uint32_t *)((uint8_t *)d->in_ctx + x->ctx_size);
    slot[0] = ((uint32_t)speed << 20) | (1U << 27);
    slot[1] = ((uint32_t)port_num << 16);
    uint32_t *ep0 = (uint32_t *)((uint8_t *)d->in_ctx + 2 * x->ctx_size);
    uint32_t ep0_mps = speed_default_mps(speed);
    ep0[1] = (3U << 1) | (4U << 3) | (ep0_mps << 16); /* Control Bidir */
    ep0[2] = (uint32_t)d->ep_ring_phys[1] | 1U;
    ep0[3] = (uint32_t)(d->ep_ring_phys[1] >> 32);
    ep0[4] = 8;

    int arc = xhci_send_cmd(x, (uint32_t)d->in_ctx_phys, (uint32_t)(d->in_ctx_phys >> 32),
                            0, (TRB_ADDRESS_DEV << 10) | ((uint32_t)slot_id << 24), &ev);
    if (arc != 0) {
        kprintf("[XHCI] AddressDevice failed on port %u slot %u speed=%u (rc=%d)\n",
                port_num, slot_id, speed, arc);
        (void)xhci_send_cmd(x, 0, 0, 0, (TRB_DISABLE_SLOT << 10) | ((uint32_t)slot_id << 24), &ev);
        return;
    }

    uk_usb_iface_t tmp;
    kmemset(&tmp, 0, sizeof(tmp));
    tmp.slot_id = slot_id;
    tmp.ctrl_priv = d;

    /* Read first 8 bytes of device descriptor to discover exact bMaxPacketSize0 (FS can be 8/16/32/64) */
    uint8_t dev_desc[18];
    kmemset(dev_desc, 0, sizeof(dev_desc));
    if (xhci_control_xfer(&tmp, 0x80, 0x06, 0x0100, 0, dev_desc, 8) == 0 &&
        speed == 1 && dev_desc[7] > ep0_mps && dev_desc[7] <= 64) {
        ep0_mps = dev_desc[7];
        (void)xhci_evaluate_ep0_mps(d, ep0_mps);
    }
    if (xhci_control_xfer(&tmp, 0x80, 0x06, 0x0100, 0, dev_desc, 18) != 0) {
        kprintf("[XHCI] GET_DESCRIPTOR(Device) failed on port %u slot %u speed=%u\n",
                port_num, slot_id, speed);
        return;
    }
    uint16_t dev_vid = (uint16_t)(dev_desc[8] | ((uint16_t)dev_desc[9] << 8));
    uint16_t dev_pid = (uint16_t)(dev_desc[10] | ((uint16_t)dev_desc[11] << 8));
    kprintf("[XHCI] Port %u slot=%u speed=%u dev=%04x:%04x class=%02x\n",
            port_num, slot_id, speed, dev_vid, dev_pid, dev_desc[4]);

    uint8_t cfg_hdr[9];
    if (xhci_control_xfer(&tmp, 0x80, 0x06, 0x0200, 0, cfg_hdr, 9) != 0) return;
    uint16_t tot_len = (uint16_t)(cfg_hdr[2] | (cfg_hdr[3] << 8));
    if (tot_len > 512) tot_len = 512;
    uint8_t cfg[512];
    kmemset(cfg, 0, sizeof(cfg));
    if (xhci_control_xfer(&tmp, 0x80, 0x06, 0x0200, 0, cfg, tot_len) != 0) return;
    uint8_t cfg_val = cfg[5];

    /* Set configuration */
    xhci_control_xfer(&tmp, 0x00, 0x09, cfg_val, 0, NULL, 0);

    /* Walk descriptors: only accept bAlternateSetting == 0 so UAS (alt 1) never overrides BOT (alt 0) */
    uk_usb_iface_t cur;
    kmemset(&cur, 0, sizeof(cur));
    int in_iface = 0;
    uint8_t last_ep_addr = 0, last_ep_attr = 0, last_ep_interval = 0;
    uint16_t last_ep_mps = 0;
    bool have_pending_ep = false;
    for (uint16_t off = 0; off + 2 <= tot_len; ) {
        uint8_t dlen = cfg[off];
        uint8_t dtype = cfg[off + 1];
        if (dlen < 2 || off + dlen > tot_len) break;
        if (dtype == 4 && dlen >= 9) { /* Interface descriptor */
            if (have_pending_ep) {
                xhci_configure_endpoint(d, last_ep_addr, last_ep_attr, last_ep_mps, last_ep_interval, 0);
                have_pending_ep = false;
            }
            if (in_iface) {
                usb_bind_iface(&cur);
            }
            if (cfg[off + 3] != 0) {
                /* Skip alternate settings (e.g., UAS alt 1 on dual-protocol USB 3.x drives) */
                in_iface = 0;
                off = (uint16_t)(off + dlen);
                continue;
            }
            kmemset(&cur, 0, sizeof(cur));
            cur.slot_id = slot_id;
            cur.ctrl_priv = d;
            cur.iface_num = cfg[off + 2];
            cur.iface_class = cfg[off + 5];
            cur.iface_subclass = cfg[off + 6];
            cur.iface_proto = cfg[off + 7];
            cur.vendor_id = dev_vid;
            cur.product_id = dev_pid;
            in_iface = 1;
        } else if (dtype == 5 && dlen >= 7 && in_iface) { /* Endpoint descriptor */
            if (have_pending_ep) {
                xhci_configure_endpoint(d, last_ep_addr, last_ep_attr, last_ep_mps, last_ep_interval, 0);
                have_pending_ep = false;
            }
            uint8_t addr = cfg[off + 2];
            uint8_t attr = cfg[off + 3] & 3;
            uint16_t mps = (uint16_t)(cfg[off + 4] | (cfg[off + 5] << 8));
            uint8_t interval = cfg[off + 6];
            if (attr == 2 || attr == 3) { /* Bulk or Interrupt */
                last_ep_addr = addr; last_ep_attr = attr;
                last_ep_mps = mps; last_ep_interval = interval;
                have_pending_ep = true;
                if (addr & 0x80) { cur.ep_in = addr; cur.ep_in_type = attr; cur.ep_in_maxpkt = mps; }
                else { cur.ep_out = addr; cur.ep_out_type = attr; cur.ep_out_maxpkt = mps; }
            }
        } else if (dtype == 0x30 && dlen >= 6 && have_pending_ep) { /* SuperSpeed EP Companion */
            uint8_t max_burst = cfg[off + 2];
            xhci_configure_endpoint(d, last_ep_addr, last_ep_attr, last_ep_mps, last_ep_interval, max_burst);
            have_pending_ep = false;
        }
        off = (uint16_t)(off + dlen);
    }
    if (have_pending_ep) {
        xhci_configure_endpoint(d, last_ep_addr, last_ep_attr, last_ep_mps, last_ep_interval, 0);
    }
    if (in_iface) {
        usb_bind_iface(&cur);
    }
}

static void xhci_probe_one(const pci_dev_t *d) {
    if (g_xhci_count >= XHCI_MAX_CTRLS || !d->bar[0] || d->bar_is_io[0]) return;
    pci_enable_busmaster(d);
    uint32_t mapped_len = 0x10000U;
    vmm_map_mmio(d->bar[0], mapped_len);

    xhci_ctrl_t *x = &g_xhcis[g_xhci_count];
    kmemset(x, 0, sizeof(*x));
    x->cap = (volatile uint8_t *)(uintptr_t)d->bar[0];
    uint8_t caplen = *(volatile uint8_t *)(x->cap + 0);
    uint32_t db_off = xr32(x->cap, 0x14) & ~3U;
    uint32_t rt_off = xr32(x->cap, 0x18) & ~0x1FU;
    uint32_t hcs1 = xr32(x->cap, 0x04);
    uint32_t hcs2 = xr32(x->cap, 0x08);
    uint32_t hcc1 = xr32(x->cap, 0x10);
    x->max_slots = hcs1 & 0xFF;
    x->max_ports = (hcs1 >> 24) & 0xFF;
    x->ctx_size  = (hcc1 & (1U << 2)) ? 64 : 32;

    uint32_t need = (uint32_t)caplen + 0x400U + x->max_ports * 0x10U;
    if (rt_off + 0x40U > need) need = rt_off + 0x40U;
    if (db_off + (x->max_slots + 1U) * 4U > need) need = db_off + (x->max_slots + 1U) * 4U;
    if (need > mapped_len) {
        need = (need + 0xFFFU) & ~0xFFFU;
        vmm_map_mmio(d->bar[0] + mapped_len, need - mapped_len);
        mapped_len = need;
    }

    x->op = x->cap + caplen;
    x->rt = x->cap + rt_off;
    x->db = (volatile uint32_t *)(x->cap + db_off);

    /* BIOS-to-OS ownership handoff via xHCI Extended Capabilities (USBLEGSUP, ID=1) */
    uint32_t xecp = ((hcc1 >> 16) & 0xFFFFU) << 2;
    for (int hops = 0; hops < 32 && xecp != 0 && xecp < 0x100000U; hops++) {
        if (xecp + 8U > mapped_len) {
            vmm_map_mmio(d->bar[0] + (xecp & ~0xFFFULL), 0x2000);
            if (xecp + 0x2000U > mapped_len) mapped_len = xecp + 0x2000U;
        }
        uint32_t cap_val = xr32(x->cap, xecp);
        if ((cap_val & 0xFFU) == 1U) {
            bool bios_owned = (cap_val & (1U << 16)) != 0;
            xw32(x->cap, xecp, cap_val | (1U << 24)); /* HC OS Owned Semaphore */
            if (bios_owned) {
                for (int t = 0; t < 1000 && (xr32(x->cap, xecp) & (1U << 16)); t++) {
                    timer_sleep_ms(1);
                }
            }
            uint32_t ctl = xr32(x->cap, xecp + 4U); /* USBLEGCTLSTS */
            ctl &= ~0x0000E011U; /* Disable legacy SMI enables */
            ctl |= 0xE0000000U;  /* Clear RW1C SMI status bits */
            xw32(x->cap, xecp + 4U, ctl);
            break;
        }
        uint32_t next = ((cap_val >> 8) & 0xFFU) << 2;
        if (next == 0) break;
        xecp += next;
    }

    /* Halt & Reset xHCI */
    xw32(x->op, 0x00, xr32(x->op, 0x00) & ~1U);
    uint64_t ht0 = timer_ms();
    for (uint32_t t = 0; t < 500000U && !(xr32(x->op, 0x04) & 1U); t++) {
        if ((t & 0x3FFU) == 0 && (timer_ms() - ht0) >= 500ULL) break;
        cpu_pause();
    }
    xw32(x->op, 0x00, (1U << 1)); /* HCRST */
    uint64_t rt0 = timer_ms();
    for (uint32_t t = 0; t < 2000000U && (xr32(x->op, 0x00) & (1U << 1)); t++) {
        if ((t & 0x3FFU) == 0 && (timer_ms() - rt0) >= 1000ULL) break;
        cpu_pause();
    }
    for (uint32_t t = 0; t < 2000000U && (xr32(x->op, 0x04) & (1U << 11)); t++) {
        if ((t & 0x3FFU) == 0 && (timer_ms() - rt0) >= 1500ULL) break;
        cpu_pause(); /* CNR */
    }
    if (xr32(x->op, 0x04) & (1U << 11)) {
        kprintf("[XHCI] %02x:%02x.%u controller stayed CNR after reset\n", d->bus, d->dev, d->func);
        return;
    }

    xw32(x->op, 0x38, x->max_slots); /* CONFIG */
    x->dcbaa    = (uint64_t *)dma_alloc_coherent(4096, &x->dcbaa_phys);
    x->cmd_ring = (xhci_trb_t *)dma_alloc_coherent(4096, &x->cmd_phys);
    x->evt_ring = (xhci_trb_t *)dma_alloc_coherent(4096, &x->evt_phys);
    x->erst     = dma_alloc_coherent(4096, &x->erst_phys);
    x->cmd_cycle = 1; x->evt_cycle = 1;

    /* Allocate Scratchpad Buffers (required by real Intel/AMD xHCI controllers!) */
    uint32_t max_sp_hi = (hcs2 >> 21) & 0x1FU;
    uint32_t max_sp_lo = (hcs2 >> 27) & 0x1FU;
    uint32_t max_sp = (max_sp_hi << 5) | max_sp_lo;
    if (max_sp > 0) {
        uint32_t ps_reg = xr32(x->op, 0x08);
        uint32_t sp_page_sz = 4096U;
        for (int b = 0; b < 16; b++) {
            if (ps_reg & (1U << b)) { sp_page_sz = 4096U << b; break; }
        }
        size_t arr_sz = ((size_t)max_sp * 8U + 4095U) & ~(size_t)4095U;
        x->sp_arr = (uint64_t *)dma_alloc_coherent(arr_sz, &x->sp_arr_phys);
        if (x->sp_arr) {
            for (uint32_t i = 0; i < max_sp; i++) {
                uint64_t sp_phys = 0;
                (void)dma_alloc_coherent(sp_page_sz, &sp_phys);
                x->sp_arr[i] = sp_phys;
            }
            x->dcbaa[0] = x->sp_arr_phys;
        }
    }

    uint64_t *erst_e = (uint64_t *)x->erst;
    erst_e[0] = x->evt_phys;
    erst_e[1] = XHCI_RING_SIZE;

    xw64(x->op, 0x30, x->dcbaa_phys);
    xw64(x->op, 0x18, x->cmd_phys | 1ULL); /* CRCR RCS=1 */
    xw32(x->rt, 0x28, 1);                  /* ERSTSZ */
    xw64(x->rt, 0x30, x->erst_phys);       /* ERSTBA */
    xw64(x->rt, 0x38, x->evt_phys);        /* ERDP */
    xw32(x->rt, 0x20, 2);                  /* IMAN enable */
    __sync_synchronize();
    xw32(x->op, 0x00, 1U | (1U << 2));     /* RS=1, INTE=1 */

    g_xhci_count++;
    kprintf("[XHCI] #%d %02x:%02x.%u (%04x:%04x) online: %u slots, %u ports, ctx=%uB, scratch=%u\n",
            g_xhci_count - 1, d->bus, d->dev, d->func, d->vendor_id, d->device_id,
            x->max_slots, x->max_ports, x->ctx_size, max_sp);

    /* Ensure all root hub ports are powered and wait for link training / CCS settle */
    for (uint8_t p = 1; p <= x->max_ports && p <= 32; p++) {
        volatile uint8_t *pr = x->op + 0x400 + (uint32_t)(p - 1) * 0x10;
        uint32_t ps = xr32(pr, 0);
        if (!(ps & (1U << 9))) {
            xw32(pr, 0, (ps & 0x0E00C3E0U) | (1U << 9));
        }
    }
    timer_sleep_ms(100);
    for (uint8_t p = 1; p <= x->max_ports && p <= 32; p++) {
        volatile uint8_t *pr = x->op + 0x400 + (uint32_t)(p - 1) * 0x10;
        if (xr32(pr, 0) & 1U) {
            x->port_connected |= (1U << (p - 1));
            xhci_enum_port(x, p);
        }
    }
}

void xhci_poll_hotplug(void) {
    static uint64_t s_last_ms = 0;
    uint64_t now = timer_ms();
    if (s_last_ms != 0 && (now - s_last_ms) < 250ULL) return;
    s_last_ms = now;

    for (int ci = 0; ci < g_xhci_count; ci++) {
        xhci_ctrl_t *x = &g_xhcis[ci];
        if (!x->op) continue;
        for (uint8_t p = 1; p <= x->max_ports && p <= 32; p++) {
            volatile uint8_t *pr = x->op + 0x400 + (uint32_t)(p - 1) * 0x10;
            uint32_t ps = xr32(pr, 0);
            bool ccs = (ps & 1U) != 0U;
            bool was = (x->port_connected & (1U << (p - 1))) != 0U;
            if (ps & (1U << 17)) { /* Clear RW1C CSC */
                xw32(pr, 0, (ps & 0x0E00C3E0U) | (1U << 17));
            }
            if (ccs && !was) {
                x->port_connected |= (1U << (p - 1));
                timer_sleep_ms(100); /* Debounce attach */
                kprintf("[XHCI] Hotplug attach on ctrl #%d port %u\n", ci, p);
                xhci_enum_port(x, p);
            } else if (!ccs && was) {
                x->port_connected &= ~(1U << (p - 1));
                kprintf("[XHCI] Hotplug detach on ctrl #%d port %u\n", ci, p);
                for (int i = 0; i < g_msc_count; i++) {
                    usb_msc_dev_t *m = &g_msc_devs[i];
                    if (m->active && m->port_num == p) {
                        xhci_dev_t *xd = (xhci_dev_t *)m->u.ctrl_priv;
                        if (xd && xd->ctrl == x) {
                            m->active = false;
                            m->ejected = true;
                            m->blk.present = false;
                            uk_blk_notify_change();
                        }
                    }
                }
            }
        }
    }
}

int xhci_driver_init(void) {
    g_xhci_count = 0;
    for (int i = 0; i < pci_dev_count(); i++) {
        const pci_dev_t *p = pci_get_dev(i);
        if (p && p->class_code == 0x0C && p->subclass == 0x03 && p->prog_if == 0x30) {
            xhci_probe_one(p);
        }
    }
    if (g_xhci_count == 0) {
        kprintf("[XHCI] No USB 3.x xHCI controller found\n");
        return 0;
    }
    hid_register_poller(usb_hid_poll_all);
    return 0;
}
