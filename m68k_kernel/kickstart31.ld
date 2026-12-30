ENTRY(_k68_cold_boot)

MEMORY
{
    ROM     (rx)  : ORIGIN = 0x00F80000, LENGTH = 512K
    EXT_ROM (rx)  : ORIGIN = 0x00E00000, LENGTH = 1536K
    KRAM    (rwx) : ORIGIN = 0x00100000, LENGTH = 2M
}

SECTIONS
{
    /* Vector table at $00F80000 (copied to $00000000 by x86_64 bridge) */
    .vectors 0x00F80000 : {
        LONG(0x002F0000)         /* Initial SSP */
        LONG(_k68_cold_boot)     /* Initial PC */
        KEEP(*(.vectors))
    } > ROM

    .extrom 0x00E00000 : {
        *ks_kickstart_*(EXCLUDE_FILE(*ks_kickstart_libs_dt_archive_codecs.c.o *ks_kickstart_libs_ext_compat_libs.c.o) .text* .rodata*)
        *ks_workbench_*(EXCLUDE_FILE(*ks_workbench_prefs_wb_prefs_devices.c.o) .text* .rodata*)
        *ks_amigados_*(.text* .rodata*)
        *ks_arexx_*(.text* .rodata*)
        *ks_m68k_kernel_posix_*(.text* .rodata*)
        *ks_filesystems_partition_disk_install.c.o(.text* .rodata*)
    } > EXT_ROM

    .text 0x00F80040 : {
        KEEP(*(.text.boot))
        *(.text*)
        *(.rodata*)
    } > ROM

    _data_lma = LOADADDR(.data);
    .data 0x00100000 : AT(ADDR(.text) + SIZEOF(.text)) {
        _data_start = .;
        *(.data*)
        _data_end = .;
    } > KRAM

    .bss (NOLOAD) : {
        _bss_start = .;
        *(.bss*)
        *(COMMON)
        _bss_end = .;
    } > KRAM

    /DISCARD/ : {
        *(.comment*)
        *(.eh_frame*)
        *(.note*)
    }
}
