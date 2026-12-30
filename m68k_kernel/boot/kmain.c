#include "k68_kernel.h"

/* Clean-room MC68060 Unified POSIX + Amiga Kickstart 3.1 Kernel Entry */
void k68_main(void) {
    /* 1. Initialize kernel heap, 68060 3-level MMU (+ Shared Exec Pool $80000000), & Exec pool */
    k68_heap_init();
    mmu68_init();
    exec_mem_init();

    /* 2. Initialize GOP framebuffer + Serial + USB HID Console */
    kcon_init();
    kcon_puts("\n");
    kcon_puts("  ______________________________________________________________ \n");
    kcon_puts(" |  AmI x64 Rom v.07 (Kickstart 3.1/3.2 compat) | AmI x64 Shell     |\n");
    kcon_puts(" |  CPU: MC68060 + 68060FPU + 68060MMU | POSIX+Exec Dual Kernel |\n");
    kcon_puts(" |______________________________________________________________|\n\n");

    /* 3. Bring up Exec v40+ SysBase ($00000004) & register ALL 30+ Kickstart 3.1 Libs/Devs/Resources */
    exec_init();
    kickstart_register_all_modules();
    {
        extern bool k68_hmem_init(void);
        (void)k68_hmem_init();
    }
    kcon_printf("[KICKSTART] SysBase=0x%08x  AttnFlags=0x%04x  ExecPool=%u MiB  MMU=ON\n",
                (uint32_t)(uintptr_t)g_sysbase, g_sysbase->AttnFlags,
                exec_avail_mem(MEMF_TOTAL) / (1024U * 1024U));

    /* 4. Bring up PV_BLK disks, Unified VFS (PFS3/OFS/FFS/FAT/exFAT/ext2-4/NTFS/HFS+/APFS), POSIX, ARexx, Plugins */
    {
        extern int k68_hmem_fastram_attach(uint32_t mib);
        extern uint32_t exec_fast_total(void);
        if (exec_fast_total() == 0) (void)k68_hmem_fastram_attach(64U);
    }
    k68_blk_init();
    vfs_init();
    {
        extern void k68_hmem_boot_apply(void);
        k68_hmem_boot_apply();
    }
    kcon_printf("[VFS] Discovered %d disk(s), mounted %d volume(s) (PFS3 primary SYS:, ExecFree=%uK FastTotal=%uK)\n",
                k68_blk_count(), vfs_mount_count(),
                exec_avail_mem(MEMF_CHIP) / 1024U,
                (exec_avail_mem(MEMF_TOTAL) - exec_avail_mem(MEMF_TOTAL | MEMF_CHIP)) / 1024U);
    for (int i = 0; i < vfs_mount_count(); i++) {
        k68_mount_t *mt = vfs_get_mount(i);
        kcon_printf("  %s: -> %s  [%s] '%s' on %s\n",
                    mt->dev_name, mt->mount_path, mt->mnt->drv->name,
                    mt->mnt->label, mt->disk_name);
    }

    sched68_init();
    arexx_init();
    dos_init();
    plugins_init();
    kcon_printf("[AREXX] RexxMast port 'REXX' online | [PLUGINS] %d plugin(s) loaded\n\n",
                plugins_count());

    /* Enable Level 6 timer tick (20 ms / 50 Hz preemptive slices) */
    pv_w32(KPV_TMR_BASE + 0x00, 20);

    /* Bring up clean-room TCP/IP stack (PV_NET -> e1000/e1000e/virtio-net) */
    extern void net_init(void);
    net_init();

    /* 5. Execute S:Startup-Sequence (authentic AmigaDOS 3.1 boot flow!) */
    fs_stat_t st;
    if (vfs_stat("S:Startup-Sequence", &st) == 0) {
        dos_run_command_line("Execute S:Startup-Sequence");
    } else {
        kcon_puts("AmI x64 Shell (No S:Startup-Sequence found; entering emergency AmI x64 Shell)\n");
    }

    /* 6. Interactive AmigaDOS 3.1 Shell (USB HID keyboard + Serial console) */
    dos_shell_loop();

    /* Power off cleanly if user quits shell */
    pv_w32(KPV_SYS_BASE + 0x20, 1);
}
