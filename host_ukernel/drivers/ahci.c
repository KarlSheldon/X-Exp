#include "ukernel.h"

/* Clean-room SATA/AHCI HBA Block Driver */
#define HBA_GHC        0x04
#define HBA_PI         0x0C
#define HBA_CAP2       0x24
#define HBA_BOHC       0x28
#define HBA_PORT_BASE  0x100
#define HBA_PORT_SIZE  0x80

#define PX_CLB   0x00
#define PX_CLBU  0x04
#define PX_FB    0x08
#define PX_FBU   0x0C
#define PX_IS    0x10
#define PX_CMD   0x18
#define PX_TFD   0x20
#define PX_SIG   0x24
#define PX_SSTS  0x28
#define PX_SERR  0x30
#define PX_CI    0x38

typedef struct __attribute__((packed)) {
    uint16_t flags;
    uint16_t prdtl;
    uint32_t prdbc;
    uint32_t ctba;
    uint32_t ctbau;
    uint32_t rsvd[4];
} ahci_cmd_hdr_t;

typedef struct __attribute__((packed)) {
    uint32_t dba;
    uint32_t dbau;
    uint32_t rsvd;
    uint32_t dbc;
} ahci_prdt_t;

typedef struct __attribute__((packed)) {
    uint8_t cfis[64];
    uint8_t acmd[16];
    uint8_t rsvd[48];
    ahci_prdt_t prdt[1];
} ahci_cmd_tbl_t;

typedef struct {
    volatile uint8_t *port;
    ahci_cmd_hdr_t *clb; uint64_t clb_phys;
    uint8_t *fb;         uint64_t fb_phys;
    ahci_cmd_tbl_t *tbl; uint64_t tbl_phys;
    uint8_t *dma_buf;    uint64_t dma_phys;
    uint32_t dma_max_secs;
    bool     is_atapi;
    uint32_t atapi_blk_sz;
    uk_blk_dev_t blk;
} ahci_disk_t;

static ahci_disk_t g_ahci_disks[8];
static int g_ahci_count = 0;
static int g_sd_count = 0;
static int g_cd_count = 0;

static inline uint32_t pr32(volatile uint8_t *p, uint32_t off) { return *(volatile uint32_t *)(p + off); }
static inline void pw32(volatile uint8_t *p, uint32_t off, uint32_t v) { *(volatile uint32_t *)(p + off) = v; }

static int ahci_wait_ready(volatile uint8_t *port, uint64_t timeout_ms) {
    uint64_t t0 = timer_ms();
    for (uint32_t t = 0; t < 5000000U; t++) {
        if ((pr32(port, PX_TFD) & 0x88U) == 0) return 0;
        if ((t & 0x3FFU) == 0 && (timer_ms() - t0) >= timeout_ms) return -1;
        cpu_pause();
    }
    return -1;
}

static int ahci_issue_cmd(ahci_disk_t *dk, uint8_t ata_cmd, uint64_t lba, uint16_t sectors, bool write) {
    if (ahci_wait_ready(dk->port, 1000ULL) != 0) return -1;
    pw32(dk->port, PX_IS, 0xFFFFFFFFU);

    kmemset(dk->tbl, 0, sizeof(ahci_cmd_tbl_t));
    uint8_t *cfis = dk->tbl->cfis;
    cfis[0] = 0x27; /* Reg H2D */
    cfis[1] = 0x80; /* Command bit */
    cfis[2] = ata_cmd;
    cfis[4] = (uint8_t)(lba & 0xFF);
    cfis[5] = (uint8_t)((lba >> 8) & 0xFF);
    cfis[6] = (uint8_t)((lba >> 16) & 0xFF);
    cfis[7] = (ata_cmd == 0xEC || ata_cmd == 0xA1) ? 0 : 0x40; /* LBA mode */
    cfis[8] = (uint8_t)((lba >> 24) & 0xFF);
    cfis[9] = (uint8_t)((lba >> 32) & 0xFF);
    cfis[10]= (uint8_t)((lba >> 40) & 0xFF);
    cfis[12]= (uint8_t)(sectors & 0xFF);
    cfis[13]= (uint8_t)(sectors >> 8);

    kmemset(&dk->clb[0], 0, sizeof(ahci_cmd_hdr_t));
    dk->clb[0].flags = (uint16_t)(5 | (write ? (1U << 6) : 0)); /* CFL=5 dwords, W */
    if (sectors > 0) {
        uint32_t bytes = (uint32_t)sectors * 512U;
        dk->tbl->prdt[0].dba  = (uint32_t)dk->dma_phys;
        dk->tbl->prdt[0].dbau = (uint32_t)(dk->dma_phys >> 32);
        dk->tbl->prdt[0].dbc  = (bytes - 1U);
        dk->clb[0].prdtl = 1;
    } else {
        dk->clb[0].prdtl = 0; /* non-data command (e.g. FLUSH CACHE EXT 0xEA) */
    }
    dk->clb[0].ctba  = (uint32_t)dk->tbl_phys;
    dk->clb[0].ctbau = (uint32_t)(dk->tbl_phys >> 32);
    __sync_synchronize();

    pw32(dk->port, PX_CI, 1U);
    uint64_t t0 = timer_ms();
    uint64_t limit_ms = (ata_cmd == 0xEA) ? 5000ULL : 2000ULL;
    for (uint32_t t = 0; t < 20000000U; t++) {
        if ((pr32(dk->port, PX_CI) & 1U) == 0) {
            if (pr32(dk->port, PX_IS) & (1U << 30)) return -1;
            if (pr32(dk->port, PX_TFD) & 0x01U) return -1;
            return 0;
        }
        if (pr32(dk->port, PX_IS) & (1U << 30)) return -1;
        if ((t & 0x3FFU) == 0 && (timer_ms() - t0) >= limit_ms) return -1;
        cpu_pause();
    }
    return -1;
}

static int ahci_issue_atapi(ahci_disk_t *dk, const uint8_t cdb[12], uint32_t bytes) {
    if (ahci_wait_ready(dk->port, 500ULL) != 0) return -1;
    pw32(dk->port, PX_IS, 0xFFFFFFFFU);

    kmemset(dk->tbl, 0, sizeof(ahci_cmd_tbl_t));
    uint8_t *cfis = dk->tbl->cfis;
    cfis[0] = 0x27; /* Reg H2D */
    cfis[1] = 0x80; /* Command bit */
    cfis[2] = 0xA0; /* PACKET */
    cfis[3] = (bytes > 0) ? 0x01 : 0x00; /* DMA when transferring data */
    cfis[4] = 0x00;
    cfis[5] = 0x20; /* byte count hint */
    kmemcpy(dk->tbl->acmd, cdb, 12);

    kmemset(&dk->clb[0], 0, sizeof(ahci_cmd_hdr_t));
    dk->clb[0].flags = (uint16_t)(5U | (1U << 5)); /* CFL=5 dwords, ATAPI */
    dk->clb[0].ctba  = (uint32_t)dk->tbl_phys;
    dk->clb[0].ctbau = (uint32_t)(dk->tbl_phys >> 32);
    if (bytes > 0) {
        dk->tbl->prdt[0].dba  = (uint32_t)dk->dma_phys;
        dk->tbl->prdt[0].dbau = (uint32_t)(dk->dma_phys >> 32);
        dk->tbl->prdt[0].dbc  = (bytes - 1U);
        dk->clb[0].prdtl = 1;
    } else {
        dk->clb[0].prdtl = 0;
    }
    __sync_synchronize();

    pw32(dk->port, PX_CI, 1U);
    uint64_t t0 = timer_ms();
    for (uint32_t t = 0; t < 20000000U; t++) {
        if ((pr32(dk->port, PX_CI) & 1U) == 0) {
            if (pr32(dk->port, PX_IS) & (1U << 30)) return -1;
            if (pr32(dk->port, PX_TFD) & 0x01U) return -1;
            return 0;
        }
        if (pr32(dk->port, PX_IS) & (1U << 30)) return -1;
        if ((t & 0x3FFU) == 0 && (timer_ms() - t0) >= 500ULL) return -1;
        cpu_pause();
    }
    return -1;
}

static int ahci_rw(uk_blk_dev_t *dev, uint64_t lba, uint32_t count, void *buf, bool write) {
    ahci_disk_t *dk = (ahci_disk_t *)dev->priv;
    uint32_t done = 0;
    uint8_t *p = (uint8_t *)buf;
    uint32_t max_s = dk->dma_max_secs ? dk->dma_max_secs : 128U;
    while (done < count) {
        uint32_t chunk = count - done;
        if (chunk > max_s) chunk = max_s;
        if (write) kmemcpy(dk->dma_buf, p + done * 512U, chunk * 512U);
        int rc = ahci_issue_cmd(dk, write ? 0x35 : 0x25, lba + done, (uint16_t)chunk, write);
        if (rc != 0) return rc;
        if (!write) kmemcpy(p + done * 512U, dk->dma_buf, chunk * 512U);
        done += chunk;
    }
    return 0;
}
static int ahci_read(uk_blk_dev_t *d, uint64_t l, uint32_t c, void *b) { return ahci_rw(d, l, c, b, false); }
static int ahci_write(uk_blk_dev_t *d, uint64_t l, uint32_t c, const void *b) { return ahci_rw(d, l, c, (void *)b, true); }
static int ahci_flush(uk_blk_dev_t *d) {
    ahci_disk_t *dk = (ahci_disk_t *)d->priv;
    if (!dk || !dk->port || dk->is_atapi) return 0;
    return ahci_issue_cmd(dk, 0xEA, 0, 0, false);
}

static int ahci_atapi_read(uk_blk_dev_t *dev, uint64_t lba512, uint32_t count512, void *buf) {
    ahci_disk_t *dk = (ahci_disk_t *)dev->priv;
    uint64_t cur = lba512;
    uint64_t end = lba512 + count512;
    uint8_t *dst = (uint8_t *)buf;
    while (cur < end) {
        uint32_t cd_lba = (uint32_t)(cur >> 2);
        uint32_t sub = (uint32_t)(cur & 3U);
        uint32_t rem512 = (uint32_t)(end - cur);
        uint32_t need_cd = (sub + rem512 + 3U) >> 2;
        if (need_cd > 32U) need_cd = 32U; /* 32 * 2048 = 64 KiB DMA buffer */

        uint8_t cdb[12];
        kmemset(cdb, 0, sizeof(cdb));
        cdb[0] = 0x28; /* READ(10) */
        cdb[2] = (uint8_t)(cd_lba >> 24);
        cdb[3] = (uint8_t)(cd_lba >> 16);
        cdb[4] = (uint8_t)(cd_lba >> 8);
        cdb[5] = (uint8_t)(cd_lba & 0xFFU);
        cdb[7] = (uint8_t)(need_cd >> 8);
        cdb[8] = (uint8_t)(need_cd & 0xFFU);

        if (ahci_issue_atapi(dk, cdb, need_cd * 2048U) != 0) return -1;

        uint32_t off_bytes = sub * 512U;
        uint32_t avail_bytes = need_cd * 2048U - off_bytes;
        uint32_t take_bytes = rem512 * 512U;
        if (take_bytes > avail_bytes) take_bytes = avail_bytes;
        kmemcpy(dst, dk->dma_buf + off_bytes, take_bytes);
        dst += take_bytes;
        cur += take_bytes >> 9;
    }
    return 0;
}

static int ahci_atapi_write(uk_blk_dev_t *d, uint64_t l, uint32_t c, const void *b) {
    (void)d; (void)l; (void)c; (void)b;
    return -1; /* optical media is read-only */
}

static int ahci_atapi_eject(uk_blk_dev_t *dev) {
    ahci_disk_t *dk = (ahci_disk_t *)dev->priv;
    uint8_t cdb[12];
    kmemset(cdb, 0, sizeof(cdb));
    cdb[0] = 0x1E; /* PREVENT ALLOW MEDIUM REMOVAL (allow) */
    (void)ahci_issue_atapi(dk, cdb, 0);
    kmemset(cdb, 0, sizeof(cdb));
    cdb[0] = 0x1B; /* START STOP UNIT (LoEj=1, Start=0) */
    cdb[4] = 0x02;
    (void)ahci_issue_atapi(dk, cdb, 0);
    dev->present = false;
    uk_blk_notify_change();
    kprintf("[AHCI] Safely ejected optical drive %s\n", dev->name);
    return 0;
}

static void ahci_extract_model(const uint16_t *id, char model[40]) {
    for (int w = 0; w < 19; w++) {
        model[w * 2]     = (char)(id[27 + w] >> 8);
        model[w * 2 + 1] = (char)(id[27 + w] & 0xFF);
    }
    model[38] = '\0';
    for (int k = 37; k >= 0 && model[k] == ' '; k--) model[k] = '\0';
}

static void ahci_probe_ctrl(const pci_dev_t *d) {
    uint64_t abar = d->bar[5];
    if (!abar || d->bar_is_io[5]) return;
    pci_enable_busmaster(d);
    vmm_map_mmio(abar, 0x2000);
    volatile uint8_t *hba = (volatile uint8_t *)(uintptr_t)abar;
    /* BIOS/OS handoff when CAP2.BOH (bit 0) is supported */
    if (pr32(hba, HBA_CAP2) & 1U) {
        pw32(hba, HBA_BOHC, pr32(hba, HBA_BOHC) | (1U << 1)); /* OOS=1 */
        for (int t = 0; t < 2000 && (pr32(hba, HBA_BOHC) & (1U << 0)); t++) {
            timer_sleep_ms(1); /* wait for BOS=0 */
        }
        if (pr32(hba, HBA_BOHC) & (1U << 4)) {
            for (int t = 0; t < 2000 && (pr32(hba, HBA_BOHC) & (1U << 4)); t++) {
                timer_sleep_ms(1); /* wait for BB=0 */
            }
        }
    }
    pw32(hba, HBA_GHC, pr32(hba, HBA_GHC) | (1U << 31)); /* AE=1 */
    uint32_t pi = pr32(hba, HBA_PI);
    for (int i = 0; i < 32 && g_ahci_count < 8; i++) {
        if (!(pi & (1U << i))) continue;
        volatile uint8_t *port = hba + HBA_PORT_BASE + (uint32_t)i * HBA_PORT_SIZE;
        uint32_t ssts = pr32(port, PX_SSTS);
        if ((ssts & 0x0F) != 3) continue; /* device present + phy comm */
        uint32_t sig = pr32(port, PX_SIG);
        if (sig == 0xC33C0101U || sig == 0x96690101U) continue; /* skip SEMB/PM */
        bool is_atapi = (sig == 0xEB140101U);

        /* Stop port */
        pw32(port, PX_CMD, pr32(port, PX_CMD) & ~((1U << 0) | (1U << 4)));
        for (int t = 0; t < 500000 && (pr32(port, PX_CMD) & ((1U << 14) | (1U << 15))); t++) cpu_pause();

        ahci_disk_t *dk = &g_ahci_disks[g_ahci_count];
        kmemset(dk, 0, sizeof(*dk));
        dk->port = port;
        dk->is_atapi = is_atapi;
        dk->clb = (ahci_cmd_hdr_t *)dma_alloc_coherent(4096, &dk->clb_phys);
        dk->fb  = (uint8_t *)dma_alloc_coherent(4096, &dk->fb_phys);
        dk->tbl = (ahci_cmd_tbl_t *)dma_alloc_coherent(4096, &dk->tbl_phys);
        dk->dma_buf = (uint8_t *)dma_alloc_coherent(524288U, &dk->dma_phys);
        if (dk->dma_buf) {
            dk->dma_max_secs = 1024U;
        } else {
            dk->dma_buf = (uint8_t *)dma_alloc_coherent(65536U, &dk->dma_phys);
            dk->dma_max_secs = 128U;
        }

        pw32(port, PX_CLB,  (uint32_t)dk->clb_phys);
        pw32(port, PX_CLBU, (uint32_t)(dk->clb_phys >> 32));
        pw32(port, PX_FB,   (uint32_t)dk->fb_phys);
        pw32(port, PX_FBU,  (uint32_t)(dk->fb_phys >> 32));
        pw32(port, PX_SERR, 0xFFFFFFFFU);
        pw32(port, PX_IS,   0xFFFFFFFFU);
        for (int t = 0; t < 500000 && (pr32(port, PX_TFD) & 0x88); t++) cpu_pause();
        pw32(port, PX_CMD,  pr32(port, PX_CMD) | (1U << 4)); /* FRE */
        for (int t = 0; t < 500000 && !(pr32(port, PX_CMD) & (1U << 14)); t++) cpu_pause(); /* wait FR */
        pw32(port, PX_CMD,  pr32(port, PX_CMD) | (1U << 0)); /* ST */

        if (is_atapi) {
            char model[40];
            kmemset(model, 0, sizeof(model));
            if (ahci_issue_cmd(dk, 0xA1, 0, 1, false) == 0) {
                ahci_extract_model((const uint16_t *)dk->dma_buf, model);
            }
            /* Clear initial UNIT ATTENTION and read media capacity */
            uint64_t total_secs512 = 0;
            uint32_t blk_sz = 2048U;
            for (int tries = 0; tries < 2; tries++) {
                uint8_t tur[12]; kmemset(tur, 0, sizeof(tur));
                if (ahci_issue_atapi(dk, tur, 0) != 0) {
                    /* If PX_CI is still stuck (timed out), stop and skip empty optical drive */
                    if (pr32(dk->port, PX_CI) & 1U) break;
                    uint8_t rs[12]; kmemset(rs, 0, sizeof(rs));
                    rs[0] = 0x03; rs[4] = 18;
                    kmemset(dk->dma_buf, 0, 18);
                    if (ahci_issue_atapi(dk, rs, 18) == 0 && (dk->dma_buf[2] & 0x0FU) == 0x02U) {
                        break; /* NO MEDIA / NOT READY */
                    }
                    timer_sleep_ms(5);
                }
                uint8_t cap[12]; kmemset(cap, 0, sizeof(cap));
                cap[0] = 0x25; /* READ CAPACITY(10) */
                kmemset(dk->dma_buf, 0, 16);
                if (ahci_issue_atapi(dk, cap, 8) == 0) {
                    const uint8_t *b = dk->dma_buf;
                    uint32_t last_lba = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) |
                                        ((uint32_t)b[2] << 8)  |  (uint32_t)b[3];
                    uint32_t bsz = ((uint32_t)b[4] << 24) | ((uint32_t)b[5] << 16) |
                                   ((uint32_t)b[6] << 8)  |  (uint32_t)b[7];
                    if (bsz >= 512U) blk_sz = bsz;
                    total_secs512 = (uint64_t)(last_lba + 1U) * (uint64_t)(blk_sz / 512U);
                    break;
                }
                if (pr32(dk->port, PX_CI) & 1U) break;
                timer_sleep_ms(10);
            }
            if (total_secs512 == 0) {
                pw32(port, PX_CMD, pr32(port, PX_CMD) & ~((1U << 0) | (1U << 4)));
                continue; /* no disc inserted */
            }
            dk->atapi_blk_sz = blk_sz;
            ksnprintf(dk->blk.name, sizeof(dk->blk.name), "cd%d", g_cd_count++);
            kstrncpy(dk->blk.model, model[0] ? model : "SATA CD-ROM", sizeof(dk->blk.model));
            dk->blk.total_sectors = total_secs512;
            dk->blk.sector_size   = 512;
            dk->blk.read_only     = true;
            dk->blk.removable     = true;
            dk->blk.present       = true;
            dk->blk.dev_type      = UK_BLK_TYPE_OPTICAL;
            dk->blk.priv          = dk;
            dk->blk.read          = ahci_atapi_read;
            dk->blk.write         = ahci_atapi_write;
            dk->blk.flush         = ahci_flush;
            dk->blk.eject         = ahci_atapi_eject;
            g_ahci_count++;
            uk_blk_register(&dk->blk);
            continue;
        }

        if (ahci_issue_cmd(dk, 0xEC, 0, 1, false) != 0) continue;
        uint16_t *id = (uint16_t *)dk->dma_buf;
        uint64_t lba48 = (uint64_t)id[100] | ((uint64_t)id[101] << 16) |
                         ((uint64_t)id[102] << 32) | ((uint64_t)id[103] << 48);
        if (lba48 == 0) lba48 = (uint64_t)id[60] | ((uint64_t)id[61] << 16);
        char model[40];
        ahci_extract_model(id, model);

        ksnprintf(dk->blk.name, sizeof(dk->blk.name), "sd%c", (char)('a' + g_sd_count++));
        kstrncpy(dk->blk.model, model[0] ? model : "SATA Disk", sizeof(dk->blk.model));
        dk->blk.total_sectors = lba48;
        dk->blk.sector_size   = 512;
        dk->blk.present       = true;
        dk->blk.dev_type      = UK_BLK_TYPE_DISK;
        dk->blk.priv          = dk;
        dk->blk.read          = ahci_read;
        dk->blk.write         = ahci_write;
        dk->blk.flush         = ahci_flush;
        g_ahci_count++;
        uk_blk_register(&dk->blk);
    }
}

int ahci_driver_init(void) {
    int n = pci_dev_count();
    for (int i = 0; i < n; i++) {
        const pci_dev_t *d = pci_get_dev(i);
        if (d && d->class_code == 0x01 && d->subclass == 0x06 && d->prog_if == 0x01) {
            ahci_probe_ctrl(d);
        }
    }
    return 0;
}
