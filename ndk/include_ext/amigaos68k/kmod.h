#ifndef AMIGAOS68K_KMOD_H
#define AMIGAOS68K_KMOD_H

#include <stdint.h>

/* x86_64 Host Microkernel Loadable Driver Module (.kmod) ABI.
 * Modules are compiled with:
 *   clang --target=x86_64-unknown-elf -ffreestanding -mno-red-zone -mno-sse -mgeneral-regs-only
 * Stored in ESP: \boot\kmods\*.kmod and loaded by ukernel_main.c at boot. */
#define KMOD_API_VERSION 1U

typedef struct kmod_desc {
    uint32_t magic;       /* 0x4B4D4F44 'KMOD' */
    uint32_t api_version;
    const char *name;
    int (*init)(void);
    void (*shutdown)(void);
} kmod_desc_t;

#endif /* AMIGAOS68K_KMOD_H */
