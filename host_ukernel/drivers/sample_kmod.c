/* Example loadable ELF64 hardware expansion module (.kmod) */
extern void kprintf(const char *fmt, ...);

const char kmod_desc[] = "Sample Expansion Driver Module v1.0 (AmigaOS68k .kmod ABI)";

int kmod_init(void) {
    kprintf("[KMOD-EXP] Expansion driver module initialized cleanly via dynamic ELF64 loader!\n");
    return 0;
}

int kmod_exit(void) {
    kprintf("[KMOD-EXP] Expansion driver module unloaded.\n");
    return 0;
}
