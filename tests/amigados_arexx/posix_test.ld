ENTRY(_start)
SECTIONS {
    . = 0x02100000;
    .text : { *(.text.start) *(.text*) *(.rodata*) }
    .data : { *(.data*) }
    .bss  : { *(.bss*) }
}
