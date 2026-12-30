ENTRY(ukernel_entry)

SECTIONS
{
    /* Load at 2 MiB physical (identity-mapped by UEFI firmware on x86_64) */
    . = 0x00200000;
    _kernel_start = .;

    .text ALIGN(4096) : {
        *(.text.entry)
        *(.text*)
    }

    .rodata ALIGN(4096) : {
        *(.rodata*)
    }

    .data ALIGN(4096) : {
        *(.data*)
    }

    .bss ALIGN(4096) : {
        _bss_start = .;
        *(.bss*)
        *(COMMON)
        _bss_end = .;
    }

    _kernel_end = .;
    /DISCARD/ : {
        *(.eh_frame*)
        *(.comment*)
        *(.note*)
    }
}
