#include "ukernel.h"
#include "gpu_hw.h"
#include "wpa2.h"
#include "wifi_drivers.h"

static void run_boot_banner(const BootInfo *bi) {
    fb_console_set_colors(0xFFFFFFFFU, 0xFF0055AAU);
    fb_clear(0xFF0055AAU);
    fb_console_puts("================================================================\n");
    fb_console_puts("  AmI x64 v0.7 / AmI x64 Rom v.07 x86_64 Microkernel\n");
    fb_console_puts("================================================================\n");

    kprintf("\n================================================================\n");
    kprintf("  AmI x64 Rom v.07 x86_64 Microkernel (MC68060 Platform)\n");
    kprintf("  Total usable RAM: %lu MiB | Framebuffer: %ux%u\n",
            bi->total_usable_bytes / (1024ULL * 1024ULL), bi->fb.width, bi->fb.height);
    kprintf("================================================================\n");
}

void ukernel_main(BootInfo *bi) {
    serial_init();
    if (!bi || bi->magic != BOOTINFO_MAGIC) {
        kpanic("Invalid BootInfo magic from UEFI bootloader");
    }

    fb_init(&bi->fb);
    run_boot_banner(bi);

    gdt_init();
    idt_init();
    pmm_init(bi);
    vmm_init(bi);
    heap_init();
    hmem_init(bi);
    fb_shadow_init();
    kprintf("[MM] PMM total=%lu MiB free=%lu MiB\n",
            pmm_total_bytes() / (1024ULL * 1024ULL), pmm_free_bytes() / (1024ULL * 1024ULL));

    acpi_init(bi->rsdp_phys);
    apic_init();
    timer_init(100);
    sched_init();
    hid_init();
    kmod_init_subsystem();

    irq_enable();

    pci_init();

    /* Initialize core PC hardware driver modules */
    nvme_driver_init();
    ahci_driver_init();
    xhci_driver_init();
    ps2_hid_init();
    hda_driver_init();
    printer_driver_init();
    midi_driver_init();
    scanner_driver_init();
    usb_serial_driver_init();
    net_driver_init();
    wpa2_driver_init();
    wifi_driver_init();
    bluetooth_driver_init();
    x64_host_init();

    /* Dynamically load all ELF64 .kmod expansion modules staged in \boot\kmods\ */
    for (uint32_t i = 0; i < bi->num_kmods; i++) {
        kmod_load_memory(bi->kmods[i].name,
                         (const void *)(uintptr_t)bi->kmods[i].phys_addr,
                         (size_t)bi->kmods[i].size);
    }

    uk_rtc_time_t rt;
    rtc_read_time(&rt);
    kprintf("[RTC] %04u-%02u-%02u %02u:%02u:%02u UTC | BlkDevs=%d | KMods=%d\n",
            rt.year, rt.month, rt.day, rt.hour, rt.minute, rt.second,
            uk_blk_count(), kmod_count());

    for (int i = 0; i < pci_dev_count(); i++) {
        const pci_dev_t *pd = pci_get_dev(i);
        if (!pd || pd->class_code != 0x03U) continue;
        bool owns = false;
        for (int b = 0; b < 6; b++) {
            if (!pd->bar_is_io[b] && pd->bar[b] && pd->bar_size[b] &&
                bi->fb.fb_phys >= pd->bar[b] && bi->fb.fb_phys < pd->bar[b] + pd->bar_size[b]) {
                owns = true; break;
            }
        }
        kprintf("[GPU] PCI %02x:%02x.%u ven=%04x dev=%04x sub=0x%02x role=%s bar0=0x%lx bar2=0x%lx\n",
                pd->bus, pd->dev, pd->func, pd->vendor_id, pd->device_id, pd->subclass,
                owns ? "PRIMARY-GOP" : (pd->subclass == 0x00U ? "VGA" : "OPTIMUS/3D"),
                (unsigned long)pd->bar[0], (unsigned long)pd->bar[2]);
    }
    {
        const gpu_hw_info_t *gi = gpu_hw_get_info();
        if (gi && gi->active_driver[0]) {
            kprintf("[GPU] Active: %s (%s) VRAM=%uMiB caps=0x%x (PAT-WC=%s)\n",
                    gi->active_driver, gi->chip_name, gi->vram_mb, gi->caps,
                    (gi->caps & GPU_CAP_WC_VRAM) ? "ON" : "OFF");
        }
        smp_init();
        extern void mesa_bridge_init(void);
        mesa_bridge_init();
        extern void xexp_bridge_init(void);
        xexp_bridge_init();
        kprintf("[XEXP] Native x86_64 bridge online @ 0xFF012000 (Intuition + DataTypes + Web + SMP=%u)\n",
                smp_online_cpus());
    }

    char line[128];
    ksnprintf(line, sizeof(line), "[UKERNEL] RAM=%lu MiB  PCI=%d  Disks=%d  KMods=%d  FB=%ux%u\n",
              mm_total_ram_bytes() / (1024ULL * 1024ULL), pci_dev_count(),
              uk_blk_count(), kmod_count(), bi->fb.width, bi->fb.height);
    fb_console_puts(line);
    if (uk_blk_count() == 0) {
        fb_console_puts("[UKERNEL] WARN: No block disks registered! PCI storage/USB devices:\n");
        for (int i = 0; i < pci_dev_count(); i++) {
            const pci_dev_t *pd = pci_get_dev(i);
            if (!pd) continue;
            if (pd->class_code == 0x01 || (pd->class_code == 0x0C && pd->subclass == 0x03)) {
                ksnprintf(line, sizeof(line), "  %02x:%02x.%u %04x:%04x class=%02x.%02x.%02x bar0=0x%lx\n",
                          pd->bus, pd->dev, pd->func, pd->vendor_id, pd->device_id,
                          pd->class_code, pd->subclass, pd->prog_if, (unsigned long)pd->bar[0]);
                fb_console_puts(line);
            }
        }
    }

    /* Hand off low-level system control to the clean-room MC68060 CPU/FPU/MMU emulator */
    kprintf("[UKERNEL] Handing system control to clean-room MC68060 CPU/FPU/MMU...\n");
    fb_console_puts("[UKERNEL] Starting MC68060 CPU/FPU/MMU & AmI x64 Rom v.07...\n");
    m68060_boot_and_run(bi);

    if (m68060_was_explicit_poweroff()) {
        kprintf("[UKERNEL] 68060 requested clean shutdown.\n");
        acpi_poweroff();
    }
    kprintf("[UKERNEL] Unexpected 68060 halt! Keeping VM open for diagnostics.\n");
    fb_console_puts("\n[UKERNEL] HALTED UNEXPECTEDLY (VM kept open for diagnostics).\n");
    for (;;) { irq_disable(); cpu_halt(); }
}
