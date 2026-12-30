#include "ukernel.h"

/* Clean-room PCIe NVMe 1.x Driver */
#define NVME_REG_CAP   0x00
#define NVME_REG_VS    0x08
#define NVME_REG_INTMS 0x0C
#define NVME_REG_CC    0x14
#define NVME_REG_CSTS  0x1C
#define NVME_REG_AQA   0x24
#define NVME_REG_ASQ   0x28
#define NVME_REG_ACQ   0x30

typedef struct __attribute__((packed)) {
    uint32_t cdw0;
    uint32_t nsid;
    uint64_t rsvd;
    uint64_t mptr;
    uint64_t prp1;
    uint64_t prp2;
    uint32_t cdw10, cdw11, cdw12, cdw13, cdw14, cdw15;
} nvme_sqe_t;

typedef struct __attribute__((packed)) {
    uint32_t dw0;
    uint32_t rsvd;
    uint16_t sq_head;
    uint16_t sq_id;
    uint16_t cid;
    uint16_t status;
} nvme_cqe_t;

typedef struct {
    volatile uint8_t *mmio;
    uint32_t dstrd;
    nvme_sqe_t *asq; uint64_t asq_phys;
    nvme_cqe_t *acq; uint64_t acq_phys;
    uint16_t asq_tail, acq_head, acq_phase, admin_cid;
    nvme_sqe_t *isq; uint64_t isq_phys;
    nvme_cqe_t *icq; uint64_t icq_phys;
    uint16_t isq_tail, icq_head, icq_phase, io_cid;
    uint8_t *dma_buf; uint64_t dma_phys;
    uint64_t *prp_list; uint64_t prp_list_phys;
    uint32_t nsid;
    uk_blk_dev_t blk;
} nvme_ctrl_t;

#define NVME_QDEPTH 16
static nvme_ctrl_t g_nvme_ctrls[4];
static int g_nvme_count = 0;

static inline uint32_t nvme_r32(nvme_ctrl_t *c, uint32_t off) {
    return *(volatile uint32_t *)(c->mmio + off);
}
static inline uint64_t nvme_r64(nvme_ctrl_t *c, uint32_t off) {
    uint32_t lo = nvme_r32(c, off);
    uint32_t hi = nvme_r32(c, off + 4);
    return ((uint64_t)hi << 32) | lo;
}
static inline void nvme_w32(nvme_ctrl_t *c, uint32_t off, uint32_t v) {
    *(volatile uint32_t *)(c->mmio + off) = v;
}
static inline void nvme_w64(nvme_ctrl_t *c, uint32_t off, uint64_t v) {
    nvme_w32(c, off, (uint32_t)v);
    nvme_w32(c, off + 4, (uint32_t)(v >> 32));
}

static int nvme_admin_submit(nvme_ctrl_t *c, nvme_sqe_t *cmd) {
    uint16_t cid = ++c->admin_cid;
    cmd->cdw0 = (cmd->cdw0 & 0xFFFFU) | ((uint32_t)cid << 16);
    c->asq[c->asq_tail] = *cmd;
    c->asq_tail = (uint16_t)((c->asq_tail + 1) % NVME_QDEPTH);
    __asm__ volatile("mfence" ::: "memory");
    nvme_w32(c, 0x1000, c->asq_tail); /* SQ0 tail doorbell */

    uint64_t t0 = timer_ms();
    for (uint32_t t = 0; t < 20000000U; t++) {
        volatile nvme_cqe_t *cqe = &c->acq[c->acq_head];
        uint16_t st = cqe->status;
        if ((st & 1U) == c->acq_phase) {
            uint16_t code = st >> 1;
            c->acq_head = (uint16_t)((c->acq_head + 1) % NVME_QDEPTH);
            if (c->acq_head == 0) c->acq_phase ^= 1;
            nvme_w32(c, 0x1000 + c->dstrd, c->acq_head);
            return (code == 0) ? 0 : -(int)code;
        }
        if ((t & 0x3FFFU) == 0 && (timer_ms() - t0) >= 3000ULL) break;
        cpu_pause();
    }
    return -1;
}

static int nvme_io_rw(nvme_ctrl_t *c, bool is_write, uint64_t lba, uint32_t count, void *buf) {
    uint32_t done = 0;
    uint8_t *p = (uint8_t *)buf;
    uint32_t sec_sz = c->blk.sector_size ? c->blk.sector_size : 512U;
    uint32_t max_chunk = 262144U / sec_sz; /* 256 KiB per NVMe command (64 PRP pages) */
    if (max_chunk == 0) max_chunk = 1U;
    while (done < count) {
        uint32_t chunk = count - done;
        if (chunk > max_chunk) chunk = max_chunk;
        uint32_t bytes = chunk * sec_sz;
        if (is_write) kmemcpy(c->dma_buf, p + (size_t)done * sec_sz, bytes);

        nvme_sqe_t cmd;
        kmemset(&cmd, 0, sizeof(cmd));
        cmd.cdw0  = is_write ? 0x01U : 0x02U; /* NVM Write / Read */
        cmd.nsid  = c->nsid;
        cmd.prp1  = c->dma_phys;
        if (bytes > 8192U) cmd.prp2 = c->prp_list_phys;
        else if (bytes > 4096U) cmd.prp2 = c->dma_phys + 4096ULL;
        else cmd.prp2 = 0;
        cmd.cdw10 = (uint32_t)(lba + done);
        cmd.cdw11 = (uint32_t)((lba + done) >> 32);
        cmd.cdw12 = chunk - 1;
        uint16_t cid = ++c->io_cid;
        cmd.cdw0 |= ((uint32_t)cid << 16);

        c->isq[c->isq_tail] = cmd;
        c->isq_tail = (uint16_t)((c->isq_tail + 1) % NVME_QDEPTH);
        __asm__ volatile("mfence" ::: "memory");
        nvme_w32(c, 0x1000 + 2 * c->dstrd, c->isq_tail); /* SQ1 tail doorbell */

        int ok = 0;
        uint64_t t0 = timer_ms();
        for (uint32_t t = 0; t < 20000000U; t++) {
            volatile nvme_cqe_t *cqe = &c->icq[c->icq_head];
            uint16_t st = cqe->status;
            if ((st & 1U) == c->icq_phase) {
                uint16_t code = st >> 1;
                c->icq_head = (uint16_t)((c->icq_head + 1) % NVME_QDEPTH);
                if (c->icq_head == 0) c->icq_phase ^= 1;
                nvme_w32(c, 0x1000 + 3 * c->dstrd, c->icq_head); /* CQ1 head doorbell */
                if (code != 0) return -(int)code;
                ok = 1;
                break;
            }
            if ((t & 0x3FFFU) == 0 && (timer_ms() - t0) >= 5000ULL) break;
            cpu_pause();
        }
        if (!ok) return -1;
        if (!is_write) kmemcpy(p + (size_t)done * sec_sz, c->dma_buf, bytes);
        done += chunk;
    }
    return 0;
}

static int nvme_blk_read(uk_blk_dev_t *dev, uint64_t lba, uint32_t count, void *buf) {
    return nvme_io_rw((nvme_ctrl_t *)dev->priv, false, lba, count, buf);
}
static int nvme_blk_write(uk_blk_dev_t *dev, uint64_t lba, uint32_t count, const void *buf) {
    return nvme_io_rw((nvme_ctrl_t *)dev->priv, true, lba, count, (void *)buf);
}
static int nvme_blk_flush(uk_blk_dev_t *dev) {
    nvme_ctrl_t *c = (nvme_ctrl_t *)dev->priv;
    if (!c || !c->isq || !c->icq) return 0;
    nvme_sqe_t cmd;
    kmemset(&cmd, 0, sizeof(cmd));
    cmd.cdw0 = 0x00U | ((uint32_t)(++c->io_cid) << 16); /* NVM Flush */
    cmd.nsid = c->nsid;
    c->isq[c->isq_tail] = cmd;
    c->isq_tail = (uint16_t)((c->isq_tail + 1) % NVME_QDEPTH);
    __asm__ volatile("mfence" ::: "memory");
    nvme_w32(c, 0x1000 + 2 * c->dstrd, c->isq_tail);
    uint64_t t0 = timer_ms();
    for (uint32_t t = 0; t < 20000000U; t++) {
        volatile nvme_cqe_t *cqe = &c->icq[c->icq_head];
        uint16_t st = cqe->status;
        if ((st & 1U) == c->icq_phase) {
            uint16_t code = st >> 1;
            c->icq_head = (uint16_t)((c->icq_head + 1) % NVME_QDEPTH);
            if (c->icq_head == 0) c->icq_phase ^= 1;
            nvme_w32(c, 0x1000 + 3 * c->dstrd, c->icq_head);
            return (code == 0) ? 0 : -(int)code;
        }
        if ((t & 0x3FFFU) == 0 && (timer_ms() - t0) >= 3000ULL) break;
        cpu_pause();
    }
    return -1;
}

static void nvme_probe_one(const pci_dev_t *d) {
    if (g_nvme_count >= 4 || !d->bar[0] || d->bar_is_io[0]) return;
    pci_enable_busmaster(d);
    vmm_map_mmio(d->bar[0], 0x4000);

    nvme_ctrl_t *c = &g_nvme_ctrls[g_nvme_count];
    kmemset(c, 0, sizeof(*c));
    c->mmio = (volatile uint8_t *)(uintptr_t)d->bar[0];
    uint64_t cap = nvme_r64(c, NVME_REG_CAP);
    c->dstrd = 4U << ((cap >> 32) & 0x0FU);

    /* Disable controller */
    nvme_w32(c, NVME_REG_INTMS, 0xFFFFFFFFU);
    nvme_w32(c, NVME_REG_CC, 0);
    uint64_t dis_t0 = timer_ms();
    for (uint32_t t = 0; t < 2000000U && (nvme_r32(c, NVME_REG_CSTS) & 1U); t++) {
        if ((timer_ms() - dis_t0) >= 2000ULL) break;
        cpu_pause();
    }

    /* Allocate Admin & IO queues + 64 KiB DMA bounce buffer + PRP list */
    c->asq = (nvme_sqe_t *)dma_alloc_coherent(4096, &c->asq_phys);
    c->acq = (nvme_cqe_t *)dma_alloc_coherent(4096, &c->acq_phys);
    c->isq = (nvme_sqe_t *)dma_alloc_coherent(4096, &c->isq_phys);
    c->icq = (nvme_cqe_t *)dma_alloc_coherent(4096, &c->icq_phys);
    c->dma_buf = (uint8_t *)dma_alloc_coherent(262144U, &c->dma_phys);
    c->prp_list = (uint64_t *)dma_alloc_coherent(4096, &c->prp_list_phys);
    if (!c->asq || !c->acq || !c->isq || !c->icq || !c->dma_buf || !c->prp_list) return;
    for (int i = 0; i < 63; i++) c->prp_list[i] = c->dma_phys + (uint64_t)(i + 1) * 4096ULL;
    c->acq_phase = 1;
    c->icq_phase = 1;

    nvme_w32(c, NVME_REG_AQA, ((NVME_QDEPTH - 1) << 16) | (NVME_QDEPTH - 1));
    nvme_w64(c, NVME_REG_ASQ, c->asq_phys);
    nvme_w64(c, NVME_REG_ACQ, c->acq_phys);

    /* Enable controller: CSS=NVM(0), MPS=4KB(0), IOSQES=6 (64B), IOCQES=4 (16B), EN=1 */
    nvme_w32(c, NVME_REG_CC, (6U << 16) | (4U << 20) | 1U);
    int ready = 0;
    uint64_t rdy_t0 = timer_ms();
    for (uint32_t t = 0; t < 20000000U; t++) {
        if (nvme_r32(c, NVME_REG_CSTS) & 1U) { ready = 1; break; }
        if ((t & 0x3FFFU) == 0 && (timer_ms() - rdy_t0) >= 3000ULL) break;
        cpu_pause();
    }
    if (!ready) {
        kprintf("[NVME] Controller %02x:%02x.%u failed to become ready (CSTS=0x%x)\n",
                d->bus, d->dev, d->func, nvme_r32(c, NVME_REG_CSTS));
        return;
    }

    /* Identify Controller (CNS=1) */
    nvme_sqe_t cmd;
    kmemset(&cmd, 0, sizeof(cmd));
    cmd.cdw0 = 0x06U;
    cmd.prp1 = c->dma_phys;
    cmd.cdw10 = 1U;
    if (nvme_admin_submit(c, &cmd) != 0) {
        kprintf("[NVME] Identify Controller failed\n");
        return;
    }
    char model[40];
    kmemcpy(model, c->dma_buf + 24, 39);
    model[39] = '\0';
    for (int i = 38; i >= 0 && model[i] == ' '; i--) model[i] = '\0';

    /* Spec-required Set Features: Number of Queues (FID=0x07) -> 1 SQ + 1 CQ (0-based = 0) */
    kmemset(&cmd, 0, sizeof(cmd));
    cmd.cdw0 = 0x09U;
    cmd.cdw10 = 0x07U;
    cmd.cdw11 = 0x00000000U;
    (void)nvme_admin_submit(c, &cmd);

    /* Find first active Namespace ID (default 1; check Active NSID list CNS=2 if needed) */
    uint32_t nsid = 1U;
    kmemset(c->dma_buf, 0, 4096);
    kmemset(&cmd, 0, sizeof(cmd));
    cmd.cdw0 = 0x06U;
    cmd.nsid = nsid;
    cmd.prp1 = c->dma_phys;
    cmd.cdw10 = 0U;
    if (nvme_admin_submit(c, &cmd) != 0) {
        kmemset(c->dma_buf, 0, 4096);
        kmemset(&cmd, 0, sizeof(cmd));
        cmd.cdw0 = 0x06U;
        cmd.prp1 = c->dma_phys;
        cmd.cdw10 = 2U; /* Active Namespace ID list */
        if (nvme_admin_submit(c, &cmd) == 0) {
            uint32_t first_ns = *(uint32_t *)(c->dma_buf + 0);
            if (first_ns > 0) nsid = first_ns;
        }
        kmemset(c->dma_buf, 0, 4096);
        kmemset(&cmd, 0, sizeof(cmd));
        cmd.cdw0 = 0x06U;
        cmd.nsid = nsid;
        cmd.prp1 = c->dma_phys;
        cmd.cdw10 = 0U;
        if (nvme_admin_submit(c, &cmd) != 0) {
            kprintf("[NVME] Identify Namespace %u failed\n", nsid);
            return;
        }
    }
    uint64_t nsze = *(uint64_t *)(c->dma_buf + 0);
    uint8_t flbas = c->dma_buf[26] & 0x0F;
    uint8_t lbads = c->dma_buf[128 + flbas * 4 + 2];
    uint32_t sec_sz = (lbads >= 9 && lbads <= 12) ? (1U << lbads) : 512U;

    /* Create I/O Completion Queue 1 (opcode 0x05) */
    kmemset(&cmd, 0, sizeof(cmd));
    cmd.cdw0 = 0x05U;
    cmd.prp1 = c->icq_phys;
    cmd.cdw10 = ((NVME_QDEPTH - 1) << 16) | 1U;
    cmd.cdw11 = 1U; /* PC=1 (physically contiguous) */
    if (nvme_admin_submit(c, &cmd) != 0) {
        kprintf("[NVME] Create IO CQ failed\n");
        return;
    }
    /* Create I/O Submission Queue 1 (opcode 0x01) */
    kmemset(&cmd, 0, sizeof(cmd));
    cmd.cdw0 = 0x01U;
    cmd.prp1 = c->isq_phys;
    cmd.cdw10 = ((NVME_QDEPTH - 1) << 16) | 1U;
    cmd.cdw11 = (1U << 16) | 1U; /* CQID=1, PC=1 */
    if (nvme_admin_submit(c, &cmd) != 0) {
        kprintf("[NVME] Create IO SQ failed\n");
        return;
    }

    c->nsid = nsid;
    ksnprintf(c->blk.name, sizeof(c->blk.name), "nvme%dn%u", g_nvme_count, nsid);
    kstrncpy(c->blk.model, model[0] ? model : "NVMe M.2 SSD", sizeof(c->blk.model));
    c->blk.total_sectors = nsze;
    c->blk.sector_size   = sec_sz;
    c->blk.present       = true;
    c->blk.dev_type      = UK_BLK_TYPE_DISK;
    c->blk.priv          = c;
    c->blk.read          = nvme_blk_read;
    c->blk.write         = nvme_blk_write;
    c->blk.flush         = nvme_blk_flush;
    g_nvme_count++;
    uk_blk_register(&c->blk);
}

int nvme_driver_init(void) {
    int n = pci_dev_count();
    for (int i = 0; i < n; i++) {
        const pci_dev_t *d = pci_get_dev(i);
        if (d && d->class_code == 0x01 && d->subclass == 0x08 && d->prog_if == 0x02) {
            nvme_probe_one(d);
        }
    }
    return 0;
}
