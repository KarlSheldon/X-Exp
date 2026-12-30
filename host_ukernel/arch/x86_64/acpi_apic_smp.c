#include "ukernel.h"

uk_acpi_info_t g_acpi;

typedef struct __attribute__((packed)) {
    char     sig[8];
    uint8_t  checksum;
    char     oem[6];
    uint8_t  revision;
    uint32_t rsdt_addr;
    uint32_t length;
    uint64_t xsdt_addr;
    uint8_t  ext_checksum;
    uint8_t  reserved[3];
} acpi_rsdp_t;

typedef struct __attribute__((packed)) {
    char     sig[4];
    uint32_t length;
    uint8_t  revision;
    uint8_t  checksum;
    char     oem[6];
    char     oem_table[8];
    uint32_t oem_rev;
    uint32_t creator_id;
    uint32_t creator_rev;
} acpi_sdt_hdr_t;

typedef struct __attribute__((packed)) {
    acpi_sdt_hdr_t hdr;
    uint32_t lapic_addr;
    uint32_t flags;
} acpi_madt_t;

typedef struct __attribute__((packed)) {
    uint64_t base;
    uint16_t segment;
    uint8_t  bus_start;
    uint8_t  bus_end;
    uint32_t reserved;
} acpi_mcfg_entry_t;

static void parse_madt(const acpi_madt_t *madt) {
    g_acpi.lapic_phys = madt->lapic_addr;
    const uint8_t *p = (const uint8_t *)madt + sizeof(acpi_madt_t);
    const uint8_t *end = (const uint8_t *)madt + madt->hdr.length;
    while (p + 2 <= end) {
        uint8_t type = p[0];
        uint8_t len  = p[1];
        if (len < 2 || p + len > end) break;
        if (type == 0 && len >= 8) { /* Local APIC */
            uint8_t apic_id = p[3];
            uint32_t flags  = *(const uint32_t *)(p + 4);
            if ((flags & 1) && g_acpi.cpu_count < 64) {
                g_acpi.cpu_apic_ids[g_acpi.cpu_count++] = apic_id;
            }
        } else if (type == 1 && len >= 12) { /* IO APIC */
            g_acpi.ioapic_phys     = *(const uint32_t *)(p + 4);
            g_acpi.ioapic_gsi_base = *(const uint32_t *)(p + 8);
        }
        p += len;
    }
}

static void parse_mcfg(const acpi_sdt_hdr_t *hdr) {
    if (hdr->length < sizeof(acpi_sdt_hdr_t) + 8 + sizeof(acpi_mcfg_entry_t)) return;
    const acpi_mcfg_entry_t *e = (const acpi_mcfg_entry_t *)((const uint8_t *)hdr + sizeof(acpi_sdt_hdr_t) + 8);
    g_acpi.mcfg_ecam_phys = e->base;
    g_acpi.mcfg_bus_start = e->bus_start;
    g_acpi.mcfg_bus_end   = e->bus_end;
}

static void parse_fadt(const acpi_sdt_hdr_t *hdr) {
    const uint8_t *b = (const uint8_t *)hdr;
    if (hdr->length >= 68) g_acpi.pm1a_cnt_port = *(const uint32_t *)(b + 64);
    if (hdr->length >= 80) g_acpi.pm_timer_port = *(const uint32_t *)(b + 76);
}

static void dispatch_sdt(const acpi_sdt_hdr_t *hdr) {
    if (!hdr) return;
    if (kmemcmp(hdr->sig, "APIC", 4) == 0) parse_madt((const acpi_madt_t *)hdr);
    else if (kmemcmp(hdr->sig, "MCFG", 4) == 0) parse_mcfg(hdr);
    else if (kmemcmp(hdr->sig, "FACP", 4) == 0) parse_fadt(hdr);
}

void acpi_init(uint64_t rsdp_phys) {
    kmemset(&g_acpi, 0, sizeof(g_acpi));
    g_acpi.lapic_phys  = 0xFEE00000ULL;
    g_acpi.ioapic_phys = 0xFEC00000ULL;

    if (!rsdp_phys) {
        g_acpi.cpu_count = 1;
        return;
    }
    vmm_map_mmio(rsdp_phys, 0x1000);
    const acpi_rsdp_t *rsdp = (const acpi_rsdp_t *)(uintptr_t)rsdp_phys;
    if (kmemcmp(rsdp->sig, "RSD PTR ", 8) != 0) {
        g_acpi.cpu_count = 1;
        return;
    }
    if (rsdp->revision >= 2 && rsdp->xsdt_addr) {
        vmm_map_mmio(rsdp->xsdt_addr, 0x1000);
        const acpi_sdt_hdr_t *xsdt = (const acpi_sdt_hdr_t *)(uintptr_t)rsdp->xsdt_addr;
        if (xsdt->length >= sizeof(acpi_sdt_hdr_t) && xsdt->length < 0x100000U) {
            vmm_map_mmio(rsdp->xsdt_addr, xsdt->length);
            uint32_t entries = (xsdt->length - (uint32_t)sizeof(acpi_sdt_hdr_t)) / 8U;
            const uint64_t *ptrs = (const uint64_t *)((const uint8_t *)xsdt + sizeof(acpi_sdt_hdr_t));
            for (uint32_t i = 0; i < entries; i++) {
                if (!ptrs[i]) continue;
                vmm_map_mmio(ptrs[i], 0x1000);
                const acpi_sdt_hdr_t *sh = (const acpi_sdt_hdr_t *)(uintptr_t)ptrs[i];
                if (sh->length >= sizeof(acpi_sdt_hdr_t) && sh->length < 0x100000U) {
                    vmm_map_mmio(ptrs[i], sh->length);
                    dispatch_sdt(sh);
                }
            }
        }
    } else if (rsdp->rsdt_addr) {
        vmm_map_mmio(rsdp->rsdt_addr, 0x1000);
        const acpi_sdt_hdr_t *rsdt = (const acpi_sdt_hdr_t *)(uintptr_t)rsdp->rsdt_addr;
        if (rsdt->length >= sizeof(acpi_sdt_hdr_t) && rsdt->length < 0x100000U) {
            vmm_map_mmio(rsdp->rsdt_addr, rsdt->length);
            uint32_t entries = (rsdt->length - (uint32_t)sizeof(acpi_sdt_hdr_t)) / 4U;
            const uint32_t *ptrs = (const uint32_t *)((const uint8_t *)rsdt + sizeof(acpi_sdt_hdr_t));
            for (uint32_t i = 0; i < entries; i++) {
                if (!ptrs[i]) continue;
                vmm_map_mmio(ptrs[i], 0x1000);
                const acpi_sdt_hdr_t *sh = (const acpi_sdt_hdr_t *)(uintptr_t)ptrs[i];
                if (sh->length >= sizeof(acpi_sdt_hdr_t) && sh->length < 0x100000U) {
                    vmm_map_mmio(ptrs[i], sh->length);
                    dispatch_sdt(sh);
                }
            }
        }
    }
    if (g_acpi.cpu_count == 0) g_acpi.cpu_count = 1;
    kprintf("[ACPI] CPUs=%u LAPIC=0x%lx IOAPIC=0x%lx MCFG=0x%lx (bus %u..%u)\n",
            g_acpi.cpu_count, g_acpi.lapic_phys, g_acpi.ioapic_phys,
            g_acpi.mcfg_ecam_phys, g_acpi.mcfg_bus_start, g_acpi.mcfg_bus_end);
}

void acpi_poweroff(void) {
    /* QEMU Q35/PIIX4 ACPI poweroff shortcuts + PM1a */
    outw(0x604, 0x2000);
    outw(0xB004, 0x2000);
    outw(0x4004, 0x3400);
    if (g_acpi.pm1a_cnt_port) outw((uint16_t)g_acpi.pm1a_cnt_port, 0x2000 | (5 << 10));
    /* QEMU isa-debug-exit fallback */
    outb(0xF4, 0x10);
    for (;;) { irq_disable(); cpu_halt(); }
}

void acpi_reboot(void) {
    /* 8042 keyboard controller reset pulse */
    outb(0x64, 0xFE);
    /* PCI reset control reg 0xCF9 */
    outb(0xCF9, 0x06);
    for (;;) { irq_disable(); cpu_halt(); }
}

/* LAPIC & IOAPIC */
#define LAPIC_ID    0x020
#define LAPIC_EOI   0x0B0
#define LAPIC_SVR   0x0F0
#define LAPIC_ICR_L 0x300
#define LAPIC_ICR_H 0x310
#define LAPIC_LVT_T 0x320
#define LAPIC_TINIT 0x380
#define LAPIC_TCUR  0x390
#define LAPIC_TDIV  0x3E0

static inline uint32_t lapic_read(uint32_t reg) {
    return *(volatile uint32_t *)(uintptr_t)(g_acpi.lapic_phys + reg);
}
static inline void lapic_write(uint32_t reg, uint32_t val) {
    *(volatile uint32_t *)(uintptr_t)(g_acpi.lapic_phys + reg) = val;
}
static inline void ioapic_write(uint32_t reg, uint32_t val) {
    *(volatile uint32_t *)(uintptr_t)(g_acpi.ioapic_phys) = reg;
    *(volatile uint32_t *)(uintptr_t)(g_acpi.ioapic_phys + 0x10) = val;
}

static void pic_disable(void) {
    /* Remap and mask legacy 8259 PICs */
    outb(0x20, 0x11); outb(0xA0, 0x11);
    outb(0x21, 0x20); outb(0xA1, 0x28);
    outb(0x21, 0x04); outb(0xA1, 0x02);
    outb(0x21, 0x01); outb(0xA1, 0x01);
    outb(0x21, 0xFF); outb(0xA1, 0xFF);
}

static bool g_x2apic = false;

void apic_init(void) {
    pic_disable();
    /* Enable LAPIC via MSR 0x1B */
    uint64_t apic_base = rdmsr(0x1B);
    apic_base |= (1ULL << 11);
    if (apic_base & (1ULL << 10)) {
        g_x2apic = true;
        kprintf("[APIC] WARN: x2APIC enabled by firmware; MMIO LAPIC path may need x2APIC MSRs\n");
    } else {
        g_x2apic = false;
    }
    wrmsr(0x1B, apic_base);
    g_acpi.lapic_phys = apic_base & 0xFFFFF000ULL;
    vmm_map_mmio(g_acpi.lapic_phys, 0x1000);
    vmm_map_mmio(g_acpi.ioapic_phys, 0x1000);
    /* Spurious vector 255 + software enable */
    lapic_write(LAPIC_SVR, 0x1FF);
}

void apic_enable_ap(void) {
    uint64_t apic_base = rdmsr(0x1B);
    apic_base |= (1ULL << 11);
    wrmsr(0x1B, apic_base);
    lapic_write(LAPIC_SVR, 0x1FF);
    /* Mask local timer/LINT on worker APs so they only wake on IPI 48 */
    lapic_write(LAPIC_LVT_T, 0x10000);
}

static void lapic_wait_icr(void) {
    for (uint32_t i = 0; i < 100000U; i++) {
        if ((lapic_read(LAPIC_ICR_L) & (1U << 12)) == 0U) return;
        cpu_pause();
    }
}

void apic_send_ipi(uint8_t dest_apic, uint8_t vector) {
    if (g_x2apic) return;
    lapic_wait_icr();
    lapic_write(LAPIC_ICR_H, ((uint32_t)dest_apic) << 24);
    lapic_write(LAPIC_ICR_L, (uint32_t)vector | (1U << 14));
}

void apic_send_ipi_all_others(uint8_t vector) {
    if (g_x2apic) return;
    lapic_wait_icr();
    lapic_write(LAPIC_ICR_L, (uint32_t)vector | (1U << 14) | (3U << 18));
}

uint32_t apic_id(void) {
    return lapic_read(LAPIC_ID) >> 24;
}

void apic_eoi(void) {
    lapic_write(LAPIC_EOI, 0);
}

void apic_route_irq(uint8_t gsi, uint8_t vector, uint8_t dest_apic) {
    uint32_t reg_lo = 0x10 + (uint32_t)gsi * 2;
    uint32_t reg_hi = reg_lo + 1;
    ioapic_write(reg_hi, ((uint32_t)dest_apic) << 24);
    ioapic_write(reg_lo, (uint32_t)vector);
}

/* Timer (LAPIC periodic calibrated via PIT ch2) */
static volatile uint64_t g_ticks = 0;
static uint32_t g_timer_hz = 100;

static void pit_wait_10ms(void) {
    /* PIT channel 2 one-shot for ~10 ms (11932 ticks at 1.193182 MHz) */
    outb(0x61, (uint8_t)((inb(0x61) & ~0x02) | 0x01));
    outb(0x43, 0xB0);
    outb(0x42, (uint8_t)(11932 & 0xFF));
    outb(0x42, (uint8_t)(11932 >> 8));
    for (uint32_t t = 0; t < 20000000U && (inb(0x61) & 0x20) == 0; t++) cpu_pause();
}

static void timer_irq_handler(isr_frame_t *f) {
    (void)f;
    g_ticks++;
    sched_tick();
}

void timer_init(uint32_t hz) {
    g_timer_hz = hz ? hz : 100;
    idt_register_irq(32, timer_irq_handler);
    lapic_write(LAPIC_TDIV, 0x03); /* divide by 16 */
    lapic_write(LAPIC_LVT_T, 0x10000); /* masked during calibration */
    lapic_write(LAPIC_TINIT, 0xFFFFFFFFU);
    pit_wait_10ms();
    uint32_t elapsed = 0xFFFFFFFFU - lapic_read(LAPIC_TCUR);
    if (elapsed < 1000) elapsed = 625000; /* safe QEMU fallback */
    uint32_t ticks_per_sec = elapsed * 100U;
    uint32_t initial = ticks_per_sec / g_timer_hz;
    if (initial == 0) initial = 100000;
    lapic_write(LAPIC_LVT_T, 32 | 0x20000); /* periodic, vector 32 */
    lapic_write(LAPIC_TINIT, initial);
    kprintf("[TIMER] LAPIC periodic %u Hz (initial=%u)\n", g_timer_hz, initial);
}

uint64_t timer_ticks(void) { return g_ticks; }
uint64_t timer_ms(void) { return (g_ticks * 1000ULL) / (g_timer_hz ? g_timer_hz : 100); }
void timer_sleep_ms(uint64_t ms) {
    uint64_t start = timer_ms();
    if (read_rflags() & (1ULL << 9)) {
        while ((timer_ms() - start) < ms) __asm__ volatile("hlt");
    } else {
        /* Fallback busy wait when interrupts masked */
        for (uint64_t i = 0; i < ms * 50000ULL; i++) cpu_pause();
    }
}

/* ==================== Real SMP AP Bring-Up ==================== */
#include "smp_pool.h"

extern const uint8_t ap_trampoline_start[];
extern const uint8_t ap_trampoline_end[];

#define AP_TRAMPOLINE_PA 0x8000ULL
#define AP_MAILBOX_PA    0x8F00ULL

typedef struct __attribute__((packed)) {
    uint32_t cr3_pa;
    uint32_t pad0;
    uint64_t entry64;
    uint64_t stack_top;
    uint32_t cpu_slot;
    volatile uint32_t ap_ack;
} ap_mailbox_t;

static volatile uint32_t g_online_cpus = 1U;

static void smp_wake_irq_handler(isr_frame_t *f) {
    (void)f;
    /* No-op: isr_common_handler issues apic_eoi(), and sti;hlt returns straight to worker loop */
}

static void smp_udelay(uint32_t us) {
    if (g_acpi.pm_timer_port) {
        /* ACPI PM timer runs at 3.579545 MHz (~3.58 ticks per microsecond) */
        uint32_t target = (uint32_t)(((uint64_t)us * 358ULL) / 100ULL);
        if (target == 0U) target = 4U;
        uint32_t start = inl((uint16_t)g_acpi.pm_timer_port) & 0x00FFFFFFU;
        while (((inl((uint16_t)g_acpi.pm_timer_port) - start) & 0x00FFFFFFU) < target) {
            cpu_pause();
        }
        return;
    }
    /* Safe fallback using ~1 us I/O port 0x80 waits */
    for (uint32_t i = 0U; i < us; i++) io_wait();
}

void smp_ap_entry_c(uint32_t slot) {
    gdt_load_ap(slot);
    idt_load_ap();
    vmm_sync_pat_ap();
    apic_enable_ap();

    ap_mailbox_t *mb = (ap_mailbox_t *)(uintptr_t)AP_MAILBOX_PA;
    __sync_synchronize();
    mb->ap_ack = 1U;
    __sync_synchronize();

    smp_pool_ap_main(slot);
}

void smp_init(void) {
    smp_pool_init();
    idt_register_irq(SMP_WAKE_VECTOR, smp_wake_irq_handler);
    g_online_cpus = 1U;

    uint32_t bsp_id = apic_id();
    kprintf("[SMP] BSP APIC ID=%u; ACPI reports %u logical CPU(s)\n", bsp_id, g_acpi.cpu_count);

    if (g_acpi.cpu_count <= 1U) return;
    if (g_x2apic) {
        kprintf("[SMP] x2APIC active; falling back safely to single-core mode\n");
        return;
    }
    uint64_t pml4_pa = vmm_pml4_phys();
    if (!pml4_pa || pml4_pa >= 0x100000000ULL) {
        kprintf("[SMP] PML4 above 4 GiB (0x%lx); falling back safely to single-core mode\n",
                (unsigned long)pml4_pa);
        return;
    }
    size_t tramp_sz = (size_t)(ap_trampoline_end - ap_trampoline_start);
    if (tramp_sz == 0U || tramp_sz > 0xE00U) {
        kprintf("[SMP] Invalid trampoline size (%lu bytes); staying single-core\n",
                (unsigned long)tramp_sz);
        return;
    }

    kmemcpy((void *)(uintptr_t)AP_TRAMPOLINE_PA, ap_trampoline_start, tramp_sz);
    ap_mailbox_t *mb = (ap_mailbox_t *)(uintptr_t)AP_MAILBOX_PA;

    uint32_t next_slot = 1U;
    uint32_t started = 0U;
    for (uint32_t i = 0U; i < g_acpi.cpu_count && next_slot < SMP_MAX_CPUS; i++) {
        uint8_t aid = g_acpi.cpu_apic_ids[i];
        if (aid == (uint8_t)bsp_id) continue;

        /* Skip duplicate APIC IDs if MADT lists any */
        bool dup = false;
        for (uint32_t j = 0U; j < i; j++) {
            if (g_acpi.cpu_apic_ids[j] == aid) { dup = true; break; }
        }
        if (dup) continue;

        uint64_t stk_pa = pmm_alloc_pages(16U); /* 64 KiB per-AP stack */
        if (!stk_pa) {
            kprintf("[SMP] WARN: OOM allocating stack for AP APIC ID=%u\n", aid);
            break;
        }
        uint64_t stk_top = (stk_pa + 16ULL * 4096ULL) & ~0xFULL;

        smp_pool_prepare_ap(next_slot, aid);

        kmemset((void *)mb, 0, sizeof(*mb));
        mb->cr3_pa    = (uint32_t)pml4_pa;
        mb->entry64   = (uint64_t)(uintptr_t)smp_ap_entry_c;
        mb->stack_top = stk_top;
        mb->cpu_slot  = next_slot;
        mb->ap_ack    = 0U;
        __asm__ volatile("mfence" : : : "memory");

        /* INIT assert (level-triggered, assert) */
        lapic_wait_icr();
        lapic_write(LAPIC_ICR_H, ((uint32_t)aid) << 24);
        lapic_write(LAPIC_ICR_L, 0x00004500U);
        smp_udelay(10000U);

        /* INIT deassert */
        lapic_wait_icr();
        lapic_write(LAPIC_ICR_H, ((uint32_t)aid) << 24);
        lapic_write(LAPIC_ICR_L, 0x00008500U);
        smp_udelay(200U);

        /* First SIPI (vector 0x08 -> physical 0x8000) */
        uint8_t sipi_vec = (uint8_t)(AP_TRAMPOLINE_PA >> 12);
        lapic_wait_icr();
        lapic_write(LAPIC_ICR_H, ((uint32_t)aid) << 24);
        lapic_write(LAPIC_ICR_L, 0x00004600U | (uint32_t)sipi_vec);

        for (uint32_t w = 0U; w < 200U && !mb->ap_ack; w++) smp_udelay(10U);
        if (!mb->ap_ack) {
            /* Second SIPI per Intel MP Spec */
            lapic_wait_icr();
            lapic_write(LAPIC_ICR_H, ((uint32_t)aid) << 24);
            lapic_write(LAPIC_ICR_L, 0x00004600U | (uint32_t)sipi_vec);
            for (uint32_t w = 0U; w < 5000U && !mb->ap_ack; w++) smp_udelay(10U);
        }

        if (mb->ap_ack) {
            smp_pool_activate_ap(next_slot);
            g_online_cpus++;
            next_slot++;
            started++;
        } else {
            kprintf("[SMP] WARN: AP APIC ID=%u failed to check in (timeout)\n", aid);
            pmm_free_pages(stk_pa, 16U);
        }
    }

    kprintf("[SMP] Online: %u/%u logical CPU(s) (%u AP worker(s) active)\n",
            g_online_cpus, g_acpi.cpu_count, started);
}

uint32_t smp_online_cpus(void) { return g_online_cpus; }
