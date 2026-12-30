/* Linker script for AmigaOS68k Hunk executables converted via elf2hunk (-Wl,-q).
 * Keeps .text._start at offset 0 of Hunk 0 (HUNK_CODE) and merges .rodata* into .text
 * so PC-relative addressing never crosses hunk boundaries. */
OUTPUT_FORMAT("elf32-m68k")
OUTPUT_ARCH(m68k)
ENTRY(_start)

SECTIONS
{
    . = 0x00000000;
    .text : ALIGN(4)
    {
        KEEP(*(.text._start))
        *(.text .text.*)
        *(.rodata .rodata.*)
        . = ALIGN(4);
    }

    .data : ALIGN(4)
    {
        *(.data .data.*)
        *(.sdata .sdata.*)
        . = ALIGN(4);
    }

    .bss : ALIGN(4)
    {
        *(.bss .bss.*)
        *(.sbss .sbss.*)
        *(COMMON)
        . = ALIGN(4);
    }

    /DISCARD/ :
    {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }
}
