#include "ukernel.h"

/* PCIe ECAM + Legacy 0xCF8/0xCFC */
#define MAX_PCI_DEVS 128
static pci_dev_t g_pci_devs[MAX_PCI_DEVS];
static int g_pci_count = 0;

static volatile uint8_t *pci_ecam_ptr(uint8_t bus, uint8_t dev, uint8_t func, uint16_t off) {
    if (!g_acpi.mcfg_ecam_phys) return NULL;
    if (bus < g_acpi.mcfg_bus_start || bus > g_acpi.mcfg_bus_end) return NULL;
    uint64_t addr = g_acpi.mcfg_ecam_phys +
                    (((uint64_t)(bus - g_acpi.mcfg_bus_start)) << 20) +
                    (((uint64_t)dev) << 15) +
                    (((uint64_t)func) << 12) + off;
    return (volatile uint8_t *)(uintptr_t)addr;
}

uint32_t pci_cfg_read32(uint8_t bus, uint8_t dev, uint8_t func, uint16_t off) {
    volatile uint8_t *p = pci_ecam_ptr(bus, dev, func, (uint16_t)(off & ~3U));
    if (p) return *(volatile uint32_t *)p;
    uint32_t addr = 0x80000000U | ((uint32_t)bus << 16) | ((uint32_t)dev << 11) |
                    ((uint32_t)func << 8) | (off & 0xFCU);
    outl(0xCF8, addr);
    return inl(0xCFC);
}

void pci_cfg_write32(uint8_t bus, uint8_t dev, uint8_t func, uint16_t off, uint32_t val) {
    volatile uint8_t *p = pci_ecam_ptr(bus, dev, func, (uint16_t)(off & ~3U));
    if (p) { *(volatile uint32_t *)p = val; return; }
    uint32_t addr = 0x80000000U | ((uint32_t)bus << 16) | ((uint32_t)dev << 11) |
                    ((uint32_t)func << 8) | (off & 0xFCU);
    outl(0xCF8, addr);
    outl(0xCFC, val);
}

uint16_t pci_cfg_read16(uint8_t bus, uint8_t dev, uint8_t func, uint16_t off) {
    uint32_t v = pci_cfg_read32(bus, dev, func, (uint16_t)(off & ~3U));
    return (uint16_t)((v >> ((off & 2U) * 8U)) & 0xFFFFU);
}

void pci_cfg_write16(uint8_t bus, uint8_t dev, uint8_t func, uint16_t off, uint16_t val) {
    uint32_t v = pci_cfg_read32(bus, dev, func, (uint16_t)(off & ~3U));
    uint32_t shift = (off & 2U) * 8U;
    v = (v & ~(0xFFFFU << shift)) | ((uint32_t)val << shift);
    pci_cfg_write32(bus, dev, func, (uint16_t)(off & ~3U), v);
}

void pci_enable_busmaster(const pci_dev_t *d) {
    uint16_t cmd = pci_cfg_read16(d->bus, d->dev, d->func, 0x04);
    cmd |= (1U << 1) | (1U << 2); /* Memory Space + Bus Master */
    pci_cfg_write16(d->bus, d->dev, d->func, 0x04, cmd);
}

static void pci_probe_func(uint8_t bus, uint8_t dev, uint8_t func) {
    uint32_t id = pci_cfg_read32(bus, dev, func, 0x00);
    if ((id & 0xFFFFU) == 0xFFFFU) return;
    if (g_pci_count >= MAX_PCI_DEVS) return;

    pci_dev_t *d = &g_pci_devs[g_pci_count++];
    kmemset(d, 0, sizeof(*d));
    d->bus = bus; d->dev = dev; d->func = func;
    d->vendor_id = (uint16_t)(id & 0xFFFFU);
    d->device_id = (uint16_t)(id >> 16);
    uint32_t cl = pci_cfg_read32(bus, dev, func, 0x08);
    d->rev_id     = (uint8_t)(cl & 0xFF);
    d->prog_if    = (uint8_t)((cl >> 8) & 0xFF);
    d->subclass   = (uint8_t)((cl >> 16) & 0xFF);
    d->class_code = (uint8_t)((cl >> 24) & 0xFF);
    uint32_t hdr  = pci_cfg_read32(bus, dev, func, 0x0C);
    d->header_type = (uint8_t)((hdr >> 16) & 0x7F);
    uint32_t intr = pci_cfg_read32(bus, dev, func, 0x3C);
    d->irq_line = (uint8_t)(intr & 0xFF);
    d->irq_pin  = (uint8_t)((intr >> 8) & 0xFF);

    if (d->header_type == 0) {
        uint32_t sub = pci_cfg_read32(bus, dev, func, 0x2C);
        d->subsys_vendor_id = (uint16_t)(sub & 0xFFFFU);
        d->subsys_id        = (uint16_t)(sub >> 16);
        for (int b = 0; b < 6; b++) {
            uint16_t off = (uint16_t)(0x10 + b * 4);
            uint32_t bar = pci_cfg_read32(bus, dev, func, off);
            if (bar & 1U) {
                d->bar_is_io[b] = true;
                d->bar[b] = bar & ~0x3ULL;
            } else {
                d->bar_is_io[b] = false;
                uint64_t addr = bar & ~0xFULL;
                uint32_t type = (bar >> 1) & 3U;
                if (type == 2 && b < 5) {
                    uint32_t hi = pci_cfg_read32(bus, dev, func, (uint16_t)(off + 4));
                    addr |= ((uint64_t)hi) << 32;
                    d->bar[b] = addr;
                    b++;
                } else {
                    d->bar[b] = addr;
                }
            }
        }
        /* Safely size memory BARs on display controllers (class 0x03) for VRAM/aperture detection.
         * Skip VMware/VirtualBox VMSVGA (15ad:0405) so we never toggle MEM decode off on an active GOP BAR. */
        if (d->class_code == 0x03U && !(d->vendor_id == 0x15ADU && d->device_id == 0x0405U)) {
            uint16_t cmd_orig = pci_cfg_read16(bus, dev, func, 0x04);
            pci_cfg_write16(bus, dev, func, 0x04, (uint16_t)(cmd_orig & ~0x0002U));
            for (int b = 0; b < 6; b++) {
                if (d->bar_is_io[b] || !d->bar[b]) continue;
                uint16_t off = (uint16_t)(0x10 + b * 4);
                uint32_t orig_lo = pci_cfg_read32(bus, dev, func, off);
                uint32_t type = (orig_lo >> 1) & 3U;
                pci_cfg_write32(bus, dev, func, off, 0xFFFFFFFFU);
                uint32_t sz_lo = pci_cfg_read32(bus, dev, func, off);
                if (type == 2 && b < 5) {
                    uint32_t orig_hi = pci_cfg_read32(bus, dev, func, (uint16_t)(off + 4));
                    pci_cfg_write32(bus, dev, func, (uint16_t)(off + 4), 0xFFFFFFFFU);
                    uint32_t sz_hi = pci_cfg_read32(bus, dev, func, (uint16_t)(off + 4));
                    pci_cfg_write32(bus, dev, func, off, orig_lo);
                    pci_cfg_write32(bus, dev, func, (uint16_t)(off + 4), orig_hi);
                    uint64_t mask = (((uint64_t)sz_hi) << 32) | (uint64_t)(sz_lo & ~0xFU);
                    if (mask && mask != ~0xFULL) d->bar_size[b] = (~mask) + 1ULL;
                    b++;
                } else {
                    pci_cfg_write32(bus, dev, func, off, orig_lo);
                    uint32_t mask = sz_lo & ~0xFU;
                    if (mask && mask != 0xFFFFFFF0U) d->bar_size[b] = (uint64_t)((~mask) + 1U);
                }
            }
            pci_cfg_write16(bus, dev, func, 0x04, cmd_orig);
        }
    }
}

void pci_init(void) {
    g_pci_count = 0;
    if (g_acpi.mcfg_ecam_phys) {
        uint64_t span = (uint64_t)(g_acpi.mcfg_bus_end - g_acpi.mcfg_bus_start + 1) << 20;
        vmm_map_mmio(g_acpi.mcfg_ecam_phys, span > 0x10000000ULL ? 0x10000000ULL : span);
    }
    for (int bus = 0; bus < 256; bus++) {
        for (int dev = 0; dev < 32; dev++) {
            uint32_t id = pci_cfg_read32((uint8_t)bus, (uint8_t)dev, 0, 0);
            if ((id & 0xFFFFU) == 0xFFFFU) continue;
            uint8_t htype = (uint8_t)((pci_cfg_read32((uint8_t)bus, (uint8_t)dev, 0, 0x0C) >> 16) & 0xFF);
            int maxf = (htype & 0x80) ? 8 : 1;
            for (int f = 0; f < maxf; f++) {
                pci_probe_func((uint8_t)bus, (uint8_t)dev, (uint8_t)f);
            }
        }
    }
    kprintf("[PCI] Enumerated %d PCI/PCIe device(s):\n", g_pci_count);
    for (int i = 0; i < g_pci_count; i++) {
        pci_dev_t *d = &g_pci_devs[i];
        kprintf("  %02x:%02x.%u ven=%04x dev=%04x class=%02x.%02x.%02x bar0=0x%lx\n",
                d->bus, d->dev, d->func, d->vendor_id, d->device_id,
                d->class_code, d->subclass, d->prog_if, d->bar[0]);
    }
}

int pci_dev_count(void) { return g_pci_count; }
const pci_dev_t *pci_get_dev(int idx) {
    return (idx >= 0 && idx < g_pci_count) ? &g_pci_devs[idx] : NULL;
}

/* Block device registry */
static uk_blk_dev_t *g_blks[UK_BLK_MAX_DEVS];
static int g_blk_count = 0;
static uint32_t g_blk_gen = 1U;

uint32_t uk_blk_generation(void) { return g_blk_gen; }
void uk_blk_notify_change(void) { g_blk_gen++; }

int uk_blk_register(uk_blk_dev_t *dev) {
    if (!dev) return -1;
    dev->present = true;
    for (int i = 0; i < g_blk_count; i++) {
        if (g_blks[i] == dev) {
            g_blk_gen++;
            uint64_t mb = (dev->total_sectors * dev->sector_size) / (1024ULL * 1024ULL);
            kprintf("[BLK] Re-attached %s (%s): %lu sectors x %uB (%lu MiB)%s\n",
                    dev->name, dev->model, dev->total_sectors, dev->sector_size, mb,
                    dev->read_only ? " [RO]" : "");
            return i;
        }
    }
    if (g_blk_count >= UK_BLK_MAX_DEVS) return -1;
    g_blks[g_blk_count++] = dev;
    g_blk_gen++;
    uint64_t mb = (dev->total_sectors * dev->sector_size) / (1024ULL * 1024ULL);
    kprintf("[BLK] Registered %s (%s): %lu sectors x %uB (%lu MiB)%s\n",
            dev->name, dev->model, dev->total_sectors, dev->sector_size, mb,
            dev->read_only ? " [RO]" : "");
    return g_blk_count - 1;
}

int uk_blk_count(void) { return g_blk_count; }
uk_blk_dev_t *uk_blk_get(int idx) {
    return (idx >= 0 && idx < g_blk_count) ? g_blks[idx] : NULL;
}
uk_blk_dev_t *uk_blk_find(const char *name) {
    for (int i = 0; i < g_blk_count; i++) {
        if (kstrcmp(g_blks[i]->name, name) == 0) return g_blks[i];
    }
    return NULL;
}

/* HID Event Queue + Pollers */
static uk_ring_t *g_hid_ring = NULL;
static void (*g_hid_pollers[8])(void);
static int g_hid_poller_count = 0;

void hid_init(void) {
    g_hid_ring = ipc_ring_create(sizeof(uk_hid_event_t), 256);
    g_hid_poller_count = 0;
}

void hid_push_event(const uk_hid_event_t *ev) {
    if (g_hid_ring) ipc_ring_push(g_hid_ring, ev);
}

int hid_pop_event(uk_hid_event_t *out) {
    return g_hid_ring ? ipc_ring_pop(g_hid_ring, out) : -1;
}

void hid_register_poller(void (*poll_fn)(void)) {
    if (poll_fn && g_hid_poller_count < 8) g_hid_pollers[g_hid_poller_count++] = poll_fn;
}

void hid_poll_drivers(void) {
    for (int i = 0; i < g_hid_poller_count; i++) g_hid_pollers[i]();
}

/* Audio & Printer registries */
static const uk_audio_ops_t *g_audio_ops = NULL;
static const uk_printer_ops_t *g_printer_ops = NULL;
void uk_audio_register(const uk_audio_ops_t *ops) { g_audio_ops = ops; }
const uk_audio_ops_t *uk_audio_get(void) { return g_audio_ops; }
void uk_audio_poll(void) {
    if (g_audio_ops && g_audio_ops->poll) g_audio_ops->poll();
}
void uk_printer_register(const uk_printer_ops_t *ops) { g_printer_ops = ops; }
const uk_printer_ops_t *uk_printer_get(void) { return g_printer_ops; }
static const uk_midi_ops_t *g_midi_ops = NULL;
void uk_midi_register(const uk_midi_ops_t *ops) { g_midi_ops = ops; }
const uk_midi_ops_t *uk_midi_get(void) { return g_midi_ops; }
void uk_midi_poll(void) {
    if (g_midi_ops && g_midi_ops->poll) g_midi_ops->poll();
}
static const uk_scanner_ops_t *g_scanner_ops = NULL;
void uk_scanner_register(const uk_scanner_ops_t *ops) { g_scanner_ops = ops; }
const uk_scanner_ops_t *uk_scanner_get(void) { return g_scanner_ops; }
static const uk_usb_serial_ops_t *g_usb_serial_ops = NULL;
void uk_usb_serial_register(const uk_usb_serial_ops_t *ops) { g_usb_serial_ops = ops; }
const uk_usb_serial_ops_t *uk_usb_serial_get(void) { return g_usb_serial_ops; }
void uk_usb_serial_poll(void) {
    if (g_usb_serial_ops && g_usb_serial_ops->poll) g_usb_serial_ops->poll();
}
static const uk_x64_ops_t *g_x64_ops = NULL;
void uk_x64_register(const uk_x64_ops_t *ops) { g_x64_ops = ops; }
const uk_x64_ops_t *uk_x64_get(void) { return g_x64_ops; }

/* Non-inline port I/O wrappers exported to loadable .kmod drivers */
uint8_t  uk_inb(uint16_t port) { return inb(port); }
void     uk_outb(uint16_t port, uint8_t val) { outb(port, val); }
uint16_t uk_inw(uint16_t port) { return inw(port); }
void     uk_outw(uint16_t port, uint16_t val) { outw(port, val); }
uint32_t uk_inl(uint16_t port) { return inl(port); }
void     uk_outl(uint16_t port, uint32_t val) { outl(port, val); }
