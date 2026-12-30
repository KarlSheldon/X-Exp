#include "ukernel.h"
#include "wifi_drivers.h"

/* Clean-room PCI Network Drivers: Intel PRO/1000 (e1000/e1000e) & VirtIO-Net (legacy I/O) */

static const uk_net_ops_t *g_net_ops = NULL;
static uk_net_ops_t g_net_instance;

void uk_net_register(const uk_net_ops_t *ops) {
    g_net_ops = ops;
}

const uk_net_ops_t *uk_net_get(void) {
    return g_net_ops;
}

/* ==================== Intel PRO/1000 (e1000 / e1000e) ==================== */
#define E1000_REG_CTRL   0x0000
#define E1000_REG_STATUS 0x0008
#define E1000_REG_EERD   0x0014
#define E1000_REG_ICR    0x00C0
#define E1000_REG_IMC    0x00D8
#define E1000_REG_RCTL   0x0100
#define E1000_REG_TCTL   0x0400
#define E1000_REG_TIPG   0x0410
#define E1000_REG_RDBAL  0x2800
#define E1000_REG_RDBAH  0x2804
#define E1000_REG_RDLEN  0x2808
#define E1000_REG_RDH    0x2810
#define E1000_REG_RDT    0x2818
#define E1000_REG_TDBAL  0x3800
#define E1000_REG_TDBAH  0x3804
#define E1000_REG_TDLEN  0x3808
#define E1000_REG_TDH    0x3810
#define E1000_REG_TDT    0x3818
#define E1000_REG_MTA    0x5200
#define E1000_REG_RAL0   0x5400
#define E1000_REG_RAH0   0x5404

#define E1000_CTRL_ASDE  (1U << 5)
#define E1000_CTRL_SLU   (1U << 6)
#define E1000_CTRL_RST   (1U << 26)
#define E1000_STAT_LU    (1U << 1)

#define E1000_RING_SZ    128
#define E1000_BUF_SZ     2048

typedef struct __attribute__((packed)) {
    uint64_t addr;
    uint16_t length;
    uint16_t checksum;
    uint8_t  status;
    uint8_t  errors;
    uint16_t special;
} e1000_rx_desc_t;

typedef struct __attribute__((packed)) {
    uint64_t addr;
    uint16_t length;
    uint8_t  cso;
    uint8_t  cmd;
    uint8_t  status;
    uint8_t  css;
    uint16_t special;
} e1000_tx_desc_t;

typedef struct {
    volatile uint8_t *mmio;
    bool              is_e1000e;
    e1000_rx_desc_t  *rx_ring;
    uint64_t          rx_ring_phys;
    uint8_t          *rx_bufs;
    uint64_t          rx_bufs_phys;
    e1000_tx_desc_t  *tx_ring;
    uint64_t          tx_ring_phys;
    uint8_t          *tx_bufs;
    uint64_t          tx_bufs_phys;
    uint32_t          rx_cur;
    uint32_t          tx_cur;
    uint8_t           mac[6];
} e1000_state_t;

static e1000_state_t g_e1000;

static inline uint32_t e1_r32(uint32_t reg) {
    return *(volatile uint32_t *)(g_e1000.mmio + reg);
}
static inline void e1_w32(uint32_t reg, uint32_t val) {
    *(volatile uint32_t *)(g_e1000.mmio + reg) = val;
}

static bool mac_valid(const uint8_t m[6]) {
    uint8_t or_v = 0, and_v = 0xFF;
    for (int i = 0; i < 6; i++) { or_v |= m[i]; and_v &= m[i]; }
    return (or_v != 0) && (and_v != 0xFF) && ((m[0] & 1U) == 0);
}

static int e1_eerd_read(uint8_t addr, uint16_t *out) {
    uint32_t req = g_e1000.is_e1000e ? (((uint32_t)addr << 2) | 1U)
                                     : (((uint32_t)addr << 8) | 1U);
    uint32_t done = g_e1000.is_e1000e ? (1U << 1) : (1U << 4);
    e1_w32(E1000_REG_EERD, req);
    for (int t = 0; t < 100000; t++) {
        uint32_t v = e1_r32(E1000_REG_EERD);
        if (v & done) {
            *out = (uint16_t)(v >> 16);
            return 0;
        }
        cpu_pause();
    }
    return -1;
}

static void e1_poll(void) {
    if (!g_e1000.mmio) return;
    g_net_instance.link_up = (e1_r32(E1000_REG_STATUS) & E1000_STAT_LU) != 0;
}

static int e1_send(const void *frame, uint32_t len) {
    if (!g_e1000.mmio || !frame || len == 0 || len > 1518U) return -1;
    uint32_t idx = g_e1000.tx_cur;
    e1000_tx_desc_t *td = &g_e1000.tx_ring[idx];
    for (int t = 0; t < 200000; t++) {
        if ((*(volatile uint8_t *)&td->status) & 1U) break; /* DD ready for reuse */
        cpu_pause();
    }
    uint8_t *buf = g_e1000.tx_bufs + (size_t)idx * E1000_BUF_SZ;
    uint32_t tx_len = (len < 60U) ? 60U : len;
    if (tx_len > len) kmemset(buf + len, 0, tx_len - len);
    kmemcpy(buf, frame, len);

    td->length = (uint16_t)tx_len;
    td->cso    = 0;
    td->cmd    = 0x0B; /* EOP | IFCS | RS */
    td->status = 0;
    td->css    = 0;
    td->special = 0;
    __sync_synchronize();

    g_e1000.tx_cur = (idx + 1U) & (E1000_RING_SZ - 1U);
    e1_w32(E1000_REG_TDT, g_e1000.tx_cur);
    return 0; /* pipelined */
}

static int e1_recv(void *buf, uint32_t max_len) {
    if (!g_e1000.mmio || !buf || max_len == 0) return 0;
    e1000_rx_desc_t *rd = &g_e1000.rx_ring[g_e1000.rx_cur];
    if (!(rd->status & 1U)) return 0; /* DD not set */

    uint32_t flen = rd->length;
    if (flen > 1518U) flen = 1518U;
    uint32_t cpy = (flen < max_len) ? flen : max_len;
    kmemcpy(buf, g_e1000.rx_bufs + (size_t)g_e1000.rx_cur * E1000_BUF_SZ, cpy);

    uint32_t recycle = g_e1000.rx_cur;
    rd->status = 0;
    rd->errors = 0;
    __sync_synchronize();
    g_e1000.rx_cur = (recycle + 1U) & (E1000_RING_SZ - 1U);
    e1_w32(E1000_REG_RDT, recycle);
    return (int)cpy;
}

static bool is_e1000_dev(uint16_t vid, uint16_t did, bool *out_is_e) {
    if (vid != 0x8086U) return false;
    switch (did) {
        case 0x100EU: case 0x100FU: case 0x1010U: case 0x1011U:
        case 0x1019U: case 0x101DU: case 0x101EU: case 0x1026U:
            *out_is_e = false; return true;
        case 0x10D3U: case 0x10EAU: case 0x10EBU: case 0x10EFU: case 0x10F0U:
        case 0x1502U: case 0x1503U:
        case 0x153AU: case 0x153BU: case 0x1559U: case 0x155AU:
        case 0x156FU: case 0x1570U:
        case 0x15B7U: case 0x15B8U: case 0x15B9U: case 0x15BBU: case 0x15BCU: case 0x15BDU: case 0x15BEU:
        case 0x15D6U: case 0x15D7U: case 0x15D8U: case 0x15E3U:
        case 0x15F4U: case 0x15F9U: case 0x15FAU: case 0x15FBU: case 0x15FCU:
        case 0x0D4CU: case 0x0D4DU: case 0x0D4EU: case 0x0D4FU: case 0x0D53U: case 0x0D55U:
        case 0x1A1CU: case 0x1A1DU: case 0x1A1EU: case 0x1A1FU:
        case 0x550AU: case 0x550BU: case 0x550CU: case 0x550DU:
            *out_is_e = true; return true;
        default:
            return false;
    }
}

static int e1000_probe(const pci_dev_t *d, bool is_e) {
    if (d->bar_is_io[0] || !d->bar[0]) return -1;
    pci_enable_busmaster(d);
    vmm_map_mmio(d->bar[0], 0x20000);

    kmemset(&g_e1000, 0, sizeof(g_e1000));
    g_e1000.mmio = (volatile uint8_t *)(uintptr_t)d->bar[0];
    g_e1000.is_e1000e = is_e;

    /* Capture MAC from RAL0/RAH0 prior to reset */
    uint32_t ral = e1_r32(E1000_REG_RAL0);
    uint32_t rah = e1_r32(E1000_REG_RAH0);
    g_e1000.mac[0] = (uint8_t)(ral & 0xFFU);
    g_e1000.mac[1] = (uint8_t)((ral >> 8) & 0xFFU);
    g_e1000.mac[2] = (uint8_t)((ral >> 16) & 0xFFU);
    g_e1000.mac[3] = (uint8_t)((ral >> 24) & 0xFFU);
    g_e1000.mac[4] = (uint8_t)(rah & 0xFFU);
    g_e1000.mac[5] = (uint8_t)((rah >> 8) & 0xFFU);

    if (!mac_valid(g_e1000.mac)) {
        uint16_t w0 = 0, w1 = 0, w2 = 0;
        if (e1_eerd_read(0, &w0) == 0 && e1_eerd_read(1, &w1) == 0 && e1_eerd_read(2, &w2) == 0) {
            g_e1000.mac[0] = (uint8_t)(w0 & 0xFFU); g_e1000.mac[1] = (uint8_t)(w0 >> 8);
            g_e1000.mac[2] = (uint8_t)(w1 & 0xFFU); g_e1000.mac[3] = (uint8_t)(w1 >> 8);
            g_e1000.mac[4] = (uint8_t)(w2 & 0xFFU); g_e1000.mac[5] = (uint8_t)(w2 >> 8);
        }
    }
    if (!mac_valid(g_e1000.mac)) {
        /* Fallback deterministic local MAC */
        g_e1000.mac[0] = 0x52; g_e1000.mac[1] = 0x54; g_e1000.mac[2] = 0x00;
        g_e1000.mac[3] = 0x68; g_e1000.mac[4] = 0x06; g_e1000.mac[5] = 0x00;
    }

    /* Reset controller */
    e1_w32(E1000_REG_IMC, 0xFFFFFFFFU);
    e1_w32(E1000_REG_CTRL, e1_r32(E1000_REG_CTRL) | E1000_CTRL_RST);
    for (int t = 0; t < 200000 && (e1_r32(E1000_REG_CTRL) & E1000_CTRL_RST); t++) cpu_pause();
    timer_sleep_ms(5);
    e1_w32(E1000_REG_IMC, 0xFFFFFFFFU);
    (void)e1_r32(E1000_REG_ICR);
    e1_w32(E1000_REG_CTRL, e1_r32(E1000_REG_CTRL) | E1000_CTRL_SLU | E1000_CTRL_ASDE);

    /* Program MAC filter and clear multicast table */
    ral = (uint32_t)g_e1000.mac[0] | ((uint32_t)g_e1000.mac[1] << 8) |
          ((uint32_t)g_e1000.mac[2] << 16) | ((uint32_t)g_e1000.mac[3] << 24);
    rah = (uint32_t)g_e1000.mac[4] | ((uint32_t)g_e1000.mac[5] << 8) | (1U << 31); /* AV */
    e1_w32(E1000_REG_RAL0, ral);
    e1_w32(E1000_REG_RAH0, rah);
    for (int i = 0; i < 128; i++) e1_w32(E1000_REG_MTA + (uint32_t)i * 4U, 0);

    /* Allocate coherent RX/TX rings and buffers */
    g_e1000.rx_ring = (e1000_rx_desc_t *)dma_alloc_coherent(4096, &g_e1000.rx_ring_phys);
    g_e1000.rx_bufs = (uint8_t *)dma_alloc_coherent(E1000_RING_SZ * E1000_BUF_SZ, &g_e1000.rx_bufs_phys);
    g_e1000.tx_ring = (e1000_tx_desc_t *)dma_alloc_coherent(4096, &g_e1000.tx_ring_phys);
    g_e1000.tx_bufs = (uint8_t *)dma_alloc_coherent(E1000_RING_SZ * E1000_BUF_SZ, &g_e1000.tx_bufs_phys);
    if (!g_e1000.rx_ring || !g_e1000.rx_bufs || !g_e1000.tx_ring || !g_e1000.tx_bufs) return -1;

    for (int i = 0; i < E1000_RING_SZ; i++) {
        g_e1000.rx_ring[i].addr = g_e1000.rx_bufs_phys + (uint64_t)i * E1000_BUF_SZ;
        g_e1000.rx_ring[i].status = 0;
        g_e1000.tx_ring[i].addr = g_e1000.tx_bufs_phys + (uint64_t)i * E1000_BUF_SZ;
        g_e1000.tx_ring[i].status = 1; /* DD */
    }
    __sync_synchronize();

    /* Enable RX */
    e1_w32(E1000_REG_RDBAL, (uint32_t)g_e1000.rx_ring_phys);
    e1_w32(E1000_REG_RDBAH, (uint32_t)(g_e1000.rx_ring_phys >> 32));
    e1_w32(E1000_REG_RDLEN, E1000_RING_SZ * (uint32_t)sizeof(e1000_rx_desc_t));
    e1_w32(E1000_REG_RDH, 0);
    e1_w32(E1000_REG_RDT, E1000_RING_SZ - 1);
    e1_w32(E1000_REG_RCTL, 0x0400801AU); /* EN | UPE | MPE | BAM | SECRC | BSIZE_2048 */

    /* Enable TX */
    e1_w32(E1000_REG_TDBAL, (uint32_t)g_e1000.tx_ring_phys);
    e1_w32(E1000_REG_TDBAH, (uint32_t)(g_e1000.tx_ring_phys >> 32));
    e1_w32(E1000_REG_TDLEN, E1000_RING_SZ * (uint32_t)sizeof(e1000_tx_desc_t));
    e1_w32(E1000_REG_TDH, 0);
    e1_w32(E1000_REG_TDT, 0);
    e1_w32(E1000_REG_TIPG, 0x0060200AU);
    e1_w32(E1000_REG_TCTL, (1U << 1) | (1U << 3) | (0x10U << 4) | (0x40U << 12));

    timer_sleep_ms(10);
    g_net_instance.name = is_e ? "e1000e" : "e1000";
    kmemcpy(g_net_instance.mac, g_e1000.mac, 6);
    g_net_instance.link_up = (e1_r32(E1000_REG_STATUS) & E1000_STAT_LU) != 0;
    g_net_instance.send = e1_send;
    g_net_instance.recv = e1_recv;
    g_net_instance.poll = e1_poll;
    uk_net_register(&g_net_instance);

    kprintf("[NET] Online: %s (%02x:%02x.%u ven=%04x dev=%04x) MAC=%02x:%02x:%02x:%02x:%02x:%02x link=%s\n",
            g_net_instance.name, d->bus, d->dev, d->func, d->vendor_id, d->device_id,
            g_e1000.mac[0], g_e1000.mac[1], g_e1000.mac[2],
            g_e1000.mac[3], g_e1000.mac[4], g_e1000.mac[5],
            g_net_instance.link_up ? "UP" : "DOWN");
    return 0;
}

/* ==================== VirtIO-Net (Legacy/Transitional I/O BAR0) ==================== */
#define VIO_HOST_FEATS   0x00
#define VIO_GUEST_FEATS  0x04
#define VIO_Q_ADDR       0x08
#define VIO_Q_SIZE       0x0C
#define VIO_Q_SEL        0x0E
#define VIO_Q_NOTIFY     0x10
#define VIO_DEV_STATUS   0x12
#define VIO_ISR_STATUS   0x13
#define VIO_NET_MAC      0x14
#define VIO_NET_F_MAC    (1U << 5)
#define VIO_DESC_F_WRITE 2U
#define VIO_MAX_Q        128

typedef struct __attribute__((packed)) {
    uint64_t addr;
    uint32_t len;
    uint16_t flags;
    uint16_t next;
} vio_desc_t;

typedef struct __attribute__((packed)) {
    uint16_t flags;
    uint16_t idx;
    uint16_t ring[];
} vio_avail_t;

typedef struct __attribute__((packed)) {
    uint32_t id;
    uint32_t len;
} vio_used_elem_t;

typedef struct __attribute__((packed)) {
    uint16_t flags;
    uint16_t idx;
    vio_used_elem_t ring[];
} vio_used_t;

typedef struct __attribute__((packed)) {
    uint8_t  flags;
    uint8_t  gso_type;
    uint16_t hdr_len;
    uint16_t gso_size;
    uint16_t csum_start;
    uint16_t csum_offset;
} vio_net_hdr_t;

typedef struct {
    vio_desc_t  *desc;
    vio_avail_t *avail;
    vio_used_t  *used;
    uint16_t     qsz;
    uint16_t     last_used;
    uint8_t     *bufs;
    uint64_t     bufs_phys;
    uint16_t     slot_cnt;
    uint16_t     tx_cur;
} vio_q_t;

typedef struct {
    uint16_t io;
    vio_q_t  rxq;
    vio_q_t  txq;
    uint8_t  mac[6];
} vio_state_t;

static vio_state_t g_vio;

static int vio_setup_q(uint16_t io, uint16_t qidx, vio_q_t *q, bool is_rx) {
    outw((uint16_t)(io + VIO_Q_SEL), qidx);
    uint16_t qsz = inw((uint16_t)(io + VIO_Q_SIZE));
    if (qsz == 0) return -1;

    size_t desc_bytes = (size_t)qsz * sizeof(vio_desc_t);
    size_t avail_bytes = 6U + (size_t)qsz * 2U;
    size_t used_off = (desc_bytes + avail_bytes + 4095U) & ~(size_t)4095U;
    size_t used_bytes = 6U + (size_t)qsz * sizeof(vio_used_elem_t);
    size_t total = (used_off + used_bytes + 4095U) & ~(size_t)4095U;

    uint64_t qphys = 0;
    uint8_t *qmem = (uint8_t *)dma_alloc_coherent(total, &qphys);
    if (!qmem) return -1;

    q->qsz = qsz;
    q->desc = (vio_desc_t *)qmem;
    q->avail = (vio_avail_t *)(qmem + desc_bytes);
    q->used = (vio_used_t *)(qmem + used_off);
    q->last_used = 0;
    q->tx_cur = 0;
    q->slot_cnt = (qsz < VIO_MAX_Q) ? qsz : VIO_MAX_Q;
    q->bufs = (uint8_t *)dma_alloc_coherent((size_t)q->slot_cnt * E1000_BUF_SZ, &q->bufs_phys);
    if (!q->bufs) return -1;

    outl((uint16_t)(io + VIO_Q_ADDR), (uint32_t)(qphys >> 12));

    if (is_rx) {
        for (uint16_t i = 0; i < q->slot_cnt; i++) {
            q->desc[i].addr  = q->bufs_phys + (uint64_t)i * E1000_BUF_SZ;
            q->desc[i].len   = E1000_BUF_SZ;
            q->desc[i].flags = VIO_DESC_F_WRITE;
            q->desc[i].next  = 0;
            q->avail->ring[i] = i;
        }
        __sync_synchronize();
        q->avail->idx = q->slot_cnt;
        __sync_synchronize();
    }
    return 0;
}

static void vio_poll(void) {
    if (!g_vio.io) return;
    (void)inb((uint16_t)(g_vio.io + VIO_ISR_STATUS));
    g_net_instance.link_up = true;
}

static int vio_send(const void *frame, uint32_t len) {
    if (!g_vio.io || !frame || len == 0 || len > 1518U) return -1;
    vio_q_t *q = &g_vio.txq;

    /* Reclaim completed TX descriptors; wait only when ring is full */
    __sync_synchronize();
    q->last_used = *(volatile uint16_t *)&q->used->idx;
    uint16_t in_flight = (uint16_t)(q->avail->idx - q->last_used);
    if (in_flight >= q->slot_cnt) {
        for (int t = 0; t < 200000; t++) {
            __sync_synchronize();
            uint16_t uidx = *(volatile uint16_t *)&q->used->idx;
            if (uidx != q->last_used) {
                q->last_used = uidx;
                break;
            }
            cpu_pause();
        }
    }

    uint16_t slot = q->tx_cur;
    q->tx_cur = (uint16_t)((slot + 1U) % q->slot_cnt);

    uint8_t *b = q->bufs + (size_t)slot * E1000_BUF_SZ;
    kmemset(b, 0, sizeof(vio_net_hdr_t));
    kmemcpy(b + sizeof(vio_net_hdr_t), frame, len);
    uint32_t tx_len = (len < 60U) ? 60U : len;
    if (tx_len > len) kmemset(b + sizeof(vio_net_hdr_t) + len, 0, tx_len - len);

    q->desc[slot].addr  = q->bufs_phys + (uint64_t)slot * E1000_BUF_SZ;
    q->desc[slot].len   = (uint32_t)sizeof(vio_net_hdr_t) + tx_len;
    q->desc[slot].flags = 0;
    q->desc[slot].next  = 0;

    uint16_t aidx = q->avail->idx;
    q->avail->ring[aidx % q->qsz] = slot;
    __sync_synchronize();
    q->avail->idx = (uint16_t)(aidx + 1U);
    __sync_synchronize();
    outw((uint16_t)(g_vio.io + VIO_Q_NOTIFY), 1U);
    return 0;
}

static int vio_recv(void *buf, uint32_t max_len) {
    if (!g_vio.io || !buf || max_len == 0) return 0;
    vio_q_t *q = &g_vio.rxq;
    __sync_synchronize();
    if (q->used->idx == q->last_used) return 0;

    vio_used_elem_t *ue = &q->used->ring[q->last_used % q->qsz];
    uint16_t id = (uint16_t)(ue->id & 0xFFFFU);
    uint32_t tot = ue->len;
    q->last_used = (uint16_t)(q->last_used + 1U);

    int ret = 0;
    if (id < q->slot_cnt && tot > sizeof(vio_net_hdr_t)) {
        uint32_t flen = tot - (uint32_t)sizeof(vio_net_hdr_t);
        if (flen > 1518U) flen = 1518U;
        uint32_t cpy = (flen < max_len) ? flen : max_len;
        kmemcpy(buf, q->bufs + (size_t)id * E1000_BUF_SZ + sizeof(vio_net_hdr_t), cpy);
        ret = (int)cpy;
    }

    if (id < q->slot_cnt) {
        q->desc[id].addr  = q->bufs_phys + (uint64_t)id * E1000_BUF_SZ;
        q->desc[id].len   = E1000_BUF_SZ;
        q->desc[id].flags = VIO_DESC_F_WRITE;
        q->desc[id].next  = 0;
        uint16_t aidx = q->avail->idx;
        q->avail->ring[aidx % q->qsz] = id;
        __sync_synchronize();
        q->avail->idx = (uint16_t)(aidx + 1U);
        __sync_synchronize();
        outw((uint16_t)(g_vio.io + VIO_Q_NOTIFY), 0U);
    }
    return ret;
}

static int virtio_net_probe(const pci_dev_t *d) {
    if (!d->bar_is_io[0] || !d->bar[0]) return -1;
    uint16_t cmd = pci_cfg_read16(d->bus, d->dev, d->func, 0x04);
    pci_cfg_write16(d->bus, d->dev, d->func, 0x04, (uint16_t)(cmd | 0x0007U)); /* IO | MEM | BM */

    kmemset(&g_vio, 0, sizeof(g_vio));
    g_vio.io = (uint16_t)d->bar[0];
    uint16_t io = g_vio.io;

    outb((uint16_t)(io + VIO_DEV_STATUS), 0);
    outb((uint16_t)(io + VIO_DEV_STATUS), 0x03); /* ACKNOWLEDGE | DRIVER */
    uint32_t host_feats = inl((uint16_t)(io + VIO_HOST_FEATS));
    uint32_t guest_feats = host_feats & VIO_NET_F_MAC;
    outl((uint16_t)(io + VIO_GUEST_FEATS), guest_feats);

    if (guest_feats & VIO_NET_F_MAC) {
        for (int i = 0; i < 6; i++) g_vio.mac[i] = inb((uint16_t)(io + VIO_NET_MAC + i));
    } else {
        g_vio.mac[0] = 0x52; g_vio.mac[1] = 0x54; g_vio.mac[2] = 0x00;
        g_vio.mac[3] = 0x68; g_vio.mac[4] = 0x06; g_vio.mac[5] = 0x01;
    }

    if (vio_setup_q(io, 0, &g_vio.rxq, true) != 0 ||
        vio_setup_q(io, 1, &g_vio.txq, false) != 0) {
        outb((uint16_t)(io + VIO_DEV_STATUS), 0x80); /* FAILED */
        g_vio.io = 0;
        return -1;
    }

    outb((uint16_t)(io + VIO_DEV_STATUS), 0x07); /* ACKNOWLEDGE | DRIVER | DRIVER_OK */
    outw((uint16_t)(io + VIO_Q_NOTIFY), 0U); /* kick pre-posted RX buffers */

    g_net_instance.name = "virtio-net";
    kmemcpy(g_net_instance.mac, g_vio.mac, 6);
    g_net_instance.link_up = true;
    g_net_instance.send = vio_send;
    g_net_instance.recv = vio_recv;
    g_net_instance.poll = vio_poll;
    uk_net_register(&g_net_instance);

    kprintf("[NET] Online: virtio-net (%02x:%02x.%u ven=%04x dev=%04x) MAC=%02x:%02x:%02x:%02x:%02x:%02x link=UP\n",
            d->bus, d->dev, d->func, d->vendor_id, d->device_id,
            g_vio.mac[0], g_vio.mac[1], g_vio.mac[2],
            g_vio.mac[3], g_vio.mac[4], g_vio.mac[5]);
    return 0;
}

/* ==================== Realtek RTL8168/8111/8169/8101E/8125 PCIe Ethernet ==================== */
#define RTL_RING_SZ    16U
#define RTL_BUF_SZ     2048U
#define RTL_DESC_OWN   (1U << 31)
#define RTL_DESC_EOR   (1U << 30)
#define RTL_DESC_FS    (1U << 29)
#define RTL_DESC_LS    (1U << 28)

typedef struct __attribute__((packed)) {
    uint32_t opts1;
    uint32_t opts2;
    uint64_t addr;
} rtl_desc_t;

typedef struct {
    volatile uint8_t *mmio;
    rtl_desc_t       *rx_ring;
    uint64_t          rx_ring_phys;
    uint8_t          *rx_bufs;
    uint64_t          rx_bufs_phys;
    rtl_desc_t       *tx_ring;
    uint64_t          tx_ring_phys;
    uint8_t          *tx_bufs;
    uint64_t          tx_bufs_phys;
    uint32_t          rx_cur;
    uint32_t          tx_cur;
    uint8_t           mac[6];
} rtl_state_t;

static rtl_state_t g_rtl;

static inline uint8_t  rtl_r8(uint32_t off)  { return *(volatile uint8_t  *)(g_rtl.mmio + off); }
static inline void     rtl_w8(uint32_t off, uint8_t v)   { *(volatile uint8_t  *)(g_rtl.mmio + off) = v; }
static inline void     rtl_w16(uint32_t off, uint16_t v) { *(volatile uint16_t *)(g_rtl.mmio + off) = v; }
static inline void     rtl_w32(uint32_t off, uint32_t v) { *(volatile uint32_t *)(g_rtl.mmio + off) = v; }

static void rtl_poll(void) {
    if (!g_rtl.mmio) return;
    g_net_instance.link_up = (rtl_r8(0x6CU) & 0x02U) != 0; /* PHYStatus.LinkSts */
}

static int rtl_send(const void *frame, uint32_t len) {
    if (!g_rtl.mmio || !frame || len == 0 || len > 1518U) return -1;
    uint32_t idx = g_rtl.tx_cur;
    rtl_desc_t *td = &g_rtl.tx_ring[idx];
    for (uint32_t t = 0; t < 50000U && (td->opts1 & RTL_DESC_OWN); t++) cpu_pause();
    if (td->opts1 & RTL_DESC_OWN) return -1;
    uint8_t *buf = g_rtl.tx_bufs + (size_t)idx * RTL_BUF_SZ;
    uint32_t send_len = (len < 60U) ? 60U : len;
    kmemset(buf, 0, send_len);
    kmemcpy(buf, frame, len);
    td->opts2 = 0U;
    td->addr  = g_rtl.tx_bufs_phys + (uint64_t)idx * RTL_BUF_SZ;
    uint32_t flags = RTL_DESC_OWN | RTL_DESC_FS | RTL_DESC_LS | (send_len & 0xFFFFU);
    if (idx == RTL_RING_SZ - 1U) flags |= RTL_DESC_EOR;
    __asm__ volatile("mfence" ::: "memory");
    td->opts1 = flags;
    rtl_w8(0x38U, 0x40U); /* TPPoll.NPQ */
    g_rtl.tx_cur = (idx + 1U) & (RTL_RING_SZ - 1U);
    return (int)len;
}

static int rtl_recv(void *buf, uint32_t max_len) {
    if (!g_rtl.mmio || !buf || max_len == 0) return 0;
    uint32_t idx = g_rtl.rx_cur;
    rtl_desc_t *rd = &g_rtl.rx_ring[idx];
    if (rd->opts1 & RTL_DESC_OWN) return 0;
    uint32_t rlen = rd->opts1 & 0x3FFFU;
    if (rlen > 4U) rlen -= 4U; /* strip CRC */
    uint32_t cpy = (rlen > max_len) ? max_len : rlen;
    if (cpy > 0) kmemcpy(buf, g_rtl.rx_bufs + (size_t)idx * RTL_BUF_SZ, cpy);
    uint32_t flags = RTL_DESC_OWN | (RTL_BUF_SZ & 0x3FFFU);
    if (idx == RTL_RING_SZ - 1U) flags |= RTL_DESC_EOR;
    rd->opts2 = 0U;
    __asm__ volatile("mfence" ::: "memory");
    rd->opts1 = flags;
    g_rtl.rx_cur = (idx + 1U) & (RTL_RING_SZ - 1U);
    return (int)cpy;
}

static bool is_rtl_net_dev(uint16_t vid, uint16_t did) {
    if (vid != 0x10ECU) return false;
    switch (did) {
        case 0x8125U: case 0x8126U: case 0x8136U: case 0x8161U: case 0x8162U:
        case 0x8167U: case 0x8168U: case 0x8169U: case 0x2600U: case 0x3000U:
            return true;
        default:
            return false;
    }
}

static int rtl_probe(const pci_dev_t *d) {
    uint64_t mmio_phys = 0;
    for (int b = 0; b < 6; b++) {
        if (!d->bar_is_io[b] && d->bar[b] && d->bar_size[b] >= 0x100U) {
            mmio_phys = d->bar[b];
            break;
        }
    }
    if (!mmio_phys) return -1;
    pci_enable_busmaster(d);
    vmm_map_mmio(mmio_phys, 0x10000ULL);
    kmemset(&g_rtl, 0, sizeof(g_rtl));
    g_rtl.mmio = (volatile uint8_t *)(uintptr_t)mmio_phys;

    /* Reset controller */
    rtl_w8(0x37U, 0x10U); /* Cmd.RST */
    uint64_t t0 = timer_ms();
    while ((rtl_r8(0x37U) & 0x10U) && (timer_ms() - t0) < 100ULL) cpu_pause();

    for (int i = 0; i < 6; i++) g_rtl.mac[i] = rtl_r8((uint32_t)i);

    g_rtl.rx_ring = (rtl_desc_t *)dma_alloc_coherent(4096U, &g_rtl.rx_ring_phys);
    g_rtl.tx_ring = (rtl_desc_t *)dma_alloc_coherent(4096U, &g_rtl.tx_ring_phys);
    g_rtl.rx_bufs = (uint8_t *)dma_alloc_coherent(RTL_RING_SZ * RTL_BUF_SZ, &g_rtl.rx_bufs_phys);
    g_rtl.tx_bufs = (uint8_t *)dma_alloc_coherent(RTL_RING_SZ * RTL_BUF_SZ, &g_rtl.tx_bufs_phys);
    if (!g_rtl.rx_ring || !g_rtl.tx_ring || !g_rtl.rx_bufs || !g_rtl.tx_bufs) {
        g_rtl.mmio = NULL;
        return -1;
    }

    for (uint32_t i = 0; i < RTL_RING_SZ; i++) {
        g_rtl.rx_ring[i].addr  = g_rtl.rx_bufs_phys + (uint64_t)i * RTL_BUF_SZ;
        g_rtl.rx_ring[i].opts2 = 0U;
        g_rtl.rx_ring[i].opts1 = RTL_DESC_OWN | (RTL_BUF_SZ & 0x3FFFU) | (i == RTL_RING_SZ - 1U ? RTL_DESC_EOR : 0U);
        g_rtl.tx_ring[i].addr  = g_rtl.tx_bufs_phys + (uint64_t)i * RTL_BUF_SZ;
        g_rtl.tx_ring[i].opts2 = 0U;
        g_rtl.tx_ring[i].opts1 = (i == RTL_RING_SZ - 1U ? RTL_DESC_EOR : 0U);
    }

    rtl_w8(0x50U, 0xC0U); /* 9346CR unlock config regs */
    rtl_w16(0xDAU, 0x1FFFU); /* RxMaxSize */
    rtl_w8(0xECU, 0x3BU); /* MaxTxPktSize */
    rtl_w32(0x40U, 0x03000700U); /* TCR: default IFG + DMA burst 1024 */
    rtl_w32(0x44U, 0x0000E70EU); /* RCR: accept broadcast/multicast/unicast/phys, burst 1024 */
    rtl_w32(0xE4U, (uint32_t)(g_rtl.rx_ring_phys & 0xFFFFFFFFULL));
    rtl_w32(0xE8U, (uint32_t)(g_rtl.rx_ring_phys >> 32));
    rtl_w32(0x20U, (uint32_t)(g_rtl.tx_ring_phys & 0xFFFFFFFFULL));
    rtl_w32(0x24U, (uint32_t)(g_rtl.tx_ring_phys >> 32));
    rtl_w8(0x37U, 0x0CU); /* Cmd: Enable RX + TX */
    rtl_w8(0x50U, 0x00U); /* 9346CR lock */

    g_net_instance.name = (d->device_id == 0x8126U) ? "rtl8126"
                        : (d->device_id == 0x8125U || d->device_id == 0x3000U) ? "rtl8125"
                        : "rtl8169";
    kmemcpy(g_net_instance.mac, g_rtl.mac, 6);
    g_net_instance.link_up = (rtl_r8(0x6CU) & 0x02U) != 0;
    g_net_instance.send = rtl_send;
    g_net_instance.recv = rtl_recv;
    g_net_instance.poll = rtl_poll;
    uk_net_register(&g_net_instance);

    kprintf("[NET] Online: %s (%02x:%02x.%u ven=%04x dev=%04x) MAC=%02x:%02x:%02x:%02x:%02x:%02x link=%s\n",
            g_net_instance.name, d->bus, d->dev, d->func, d->vendor_id, d->device_id,
            g_rtl.mac[0], g_rtl.mac[1], g_rtl.mac[2],
            g_rtl.mac[3], g_rtl.mac[4], g_rtl.mac[5],
            g_net_instance.link_up ? "UP" : "DOWN");
    return 0;
}

static const char *eth_other_name(uint16_t vid, uint16_t did) {
    if (vid == 0x8086U && (did == 0x15F2U || did == 0x15F3U || did == 0x125BU || did == 0x125CU || did == 0x125DU))
        return "Intel I225/I226 2.5GbE (IGC)";
    if (vid == 0x1D6AU) return "Marvell/Aquantia AQC 10GbE";
    if (vid == 0x1022U) return "AMD Motherboard Ethernet";
    return NULL;
}

int net_driver_init(void) {
    int n = pci_dev_count();
    bool eth_ok = false;
    for (int i = 0; i < n; i++) {
        const pci_dev_t *d = pci_get_dev(i);
        if (!d || d->class_code != 0x02U) continue;
        if (d->subclass == 0x80U) {
            (void)wifi_probe_pci(d);
            continue;
        }
        if (d->subclass != 0x00U || eth_ok) continue;
        bool is_e = false;
        if (is_e1000_dev(d->vendor_id, d->device_id, &is_e)) {
            if (e1000_probe(d, is_e) == 0) eth_ok = true;
        } else if (d->vendor_id == 0x1AF4U && (d->device_id == 0x1000U || d->device_id == 0x1041U)) {
            if (virtio_net_probe(d) == 0) eth_ok = true;
        } else if (is_rtl_net_dev(d->vendor_id, d->device_id)) {
            if (rtl_probe(d) == 0) eth_ok = true;
        } else {
            const char *on = eth_other_name(d->vendor_id, d->device_id);
            if (on) {
                kprintf("[NET] Detected %s (%02x:%02x.%u ven=%04x dev=%04x) — dedicated driver pending\n",
                        on, d->bus, d->dev, d->func, d->vendor_id, d->device_id);
            }
        }
    }
    return 0;
}
