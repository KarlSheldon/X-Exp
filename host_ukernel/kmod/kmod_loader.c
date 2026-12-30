#include "ukernel.h"
#include "gpu_hw.h"

/* Dynamic ELF64 relocatable object (.kmod) loader */
typedef struct __attribute__((packed)) {
    uint8_t  e_ident[16];
    uint16_t e_type, e_machine;
    uint32_t e_version;
    uint64_t e_entry, e_phoff, e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
} Elf64_Ehdr;

typedef struct __attribute__((packed)) {
    uint32_t sh_name, sh_type;
    uint64_t sh_flags, sh_addr, sh_offset, sh_size;
    uint32_t sh_link, sh_info;
    uint64_t sh_addralign, sh_entsize;
} Elf64_Shdr;

typedef struct __attribute__((packed)) {
    uint32_t st_name;
    uint8_t  st_info, st_other;
    uint16_t st_shndx;
    uint64_t st_value, st_size;
} Elf64_Sym;

typedef struct __attribute__((packed)) {
    uint64_t r_offset, r_info;
    int64_t  r_addend;
} Elf64_Rela;

#define SHT_SYMTAB 2U
#define SHT_RELA   4U
#define SHT_NOBITS 8U
#define SHF_ALLOC  2U
#define SHN_UNDEF  0U

#define R_X86_64_64    1U
#define R_X86_64_PC32  2U
#define R_X86_64_PLT32 4U
#define R_X86_64_32    10U
#define R_X86_64_32S   11U

static uk_kmod_info_t g_kmods[KMOD_MAX_LOADED];
static int g_kmod_count = 0;

/* Exported kernel symbol table for loadable .kmod drivers */
static const kmod_export_t g_exports[] = {
    { "kprintf",            (uint64_t)(uintptr_t)kprintf },
    { "kmalloc",            (uint64_t)(uintptr_t)kmalloc },
    { "kzalloc",            (uint64_t)(uintptr_t)kzalloc },
    { "kfree",              (uint64_t)(uintptr_t)kfree },
    { "kmemset",            (uint64_t)(uintptr_t)kmemset },
    { "kmemcpy",            (uint64_t)(uintptr_t)kmemcpy },
    { "kstrcmp",             (uint64_t)(uintptr_t)kstrcmp },
    { "kstrncpy",           (uint64_t)(uintptr_t)kstrncpy },
    { "dma_alloc_coherent", (uint64_t)(uintptr_t)dma_alloc_coherent },
    { "vmm_map_mmio",       (uint64_t)(uintptr_t)vmm_map_mmio },
    { "pci_dev_count",      (uint64_t)(uintptr_t)pci_dev_count },
    { "pci_get_dev",        (uint64_t)(uintptr_t)pci_get_dev },
    { "pci_enable_busmaster",(uint64_t)(uintptr_t)pci_enable_busmaster },
    { "uk_blk_register",    (uint64_t)(uintptr_t)uk_blk_register },
    { "hid_push_event",     (uint64_t)(uintptr_t)hid_push_event },
    { "hid_register_poller",(uint64_t)(uintptr_t)hid_register_poller },
    { "uk_audio_register",  (uint64_t)(uintptr_t)uk_audio_register },
    { "uk_printer_register",(uint64_t)(uintptr_t)uk_printer_register },
    { "fb_register_gpu_ops",(uint64_t)(uintptr_t)fb_register_gpu_ops },
    { "fb_width",           (uint64_t)(uintptr_t)fb_width },
    { "fb_height",          (uint64_t)(uintptr_t)fb_height },
    { "fb_pitch",           (uint64_t)(uintptr_t)fb_pitch },
    { "fb_ptr",             (uint64_t)(uintptr_t)fb_ptr },
    { "fb_shadow_ptr",      (uint64_t)(uintptr_t)fb_shadow_ptr },
    { "fb_format",          (uint64_t)(uintptr_t)fb_format },
    { "fb_phys",            (uint64_t)(uintptr_t)fb_phys },
    { "fb_size",            (uint64_t)(uintptr_t)fb_size },
    { "fb_wait_vblank",     (uint64_t)(uintptr_t)fb_wait_vblank },
    { "vmm_map_wc",         (uint64_t)(uintptr_t)vmm_map_wc },
    { "vmm_has_pat_wc",     (uint64_t)(uintptr_t)vmm_has_pat_wc },
    { "gpu_hw_set_info",    (uint64_t)(uintptr_t)gpu_hw_set_info },
    { "gpu_hw_get_info",    (uint64_t)(uintptr_t)gpu_hw_get_info },
    { "gpu_hw_record_op",   (uint64_t)(uintptr_t)gpu_hw_record_op },
    { "gpu_fast_fill_argb", (uint64_t)(uintptr_t)gpu_fast_fill_argb },
    { "gpu_fast_blit_argb", (uint64_t)(uintptr_t)gpu_fast_blit_argb },
    { "gpu_fast_blit_argb_be", (uint64_t)(uintptr_t)gpu_fast_blit_argb_be },
    { "gpu_fast_copy_rect", (uint64_t)(uintptr_t)gpu_fast_copy_rect },
    { "gpu_shadow_fill_argb", (uint64_t)(uintptr_t)gpu_shadow_fill_argb },
    { "gpu_shadow_blit_argb", (uint64_t)(uintptr_t)gpu_shadow_blit_argb },
    { "gpu_shadow_blit_argb_be", (uint64_t)(uintptr_t)gpu_shadow_blit_argb_be },
    { "gpu_shadow_copy_rect", (uint64_t)(uintptr_t)gpu_shadow_copy_rect },
    { "gpu_classify_intel", (uint64_t)(uintptr_t)gpu_classify_intel },
    { "gpu_classify_amd",   (uint64_t)(uintptr_t)gpu_classify_amd },
    { "gpu_classify_nvidia",(uint64_t)(uintptr_t)gpu_classify_nvidia },
    { "gpu_intel_emit_xy_color_blt",    (uint64_t)(uintptr_t)gpu_intel_emit_xy_color_blt },
    { "gpu_intel_emit_xy_src_copy_blt", (uint64_t)(uintptr_t)gpu_intel_emit_xy_src_copy_blt },
    { "gpu_intel_emit_mi_flush_dw",     (uint64_t)(uintptr_t)gpu_intel_emit_mi_flush_dw },
    { "gpu_amd_emit_sdma_const_fill",   (uint64_t)(uintptr_t)gpu_amd_emit_sdma_const_fill },
    { "gpu_amd_emit_sdma_copy",         (uint64_t)(uintptr_t)gpu_amd_emit_sdma_copy },
    { "gpu_nvidia_emit_nv2d_fill",      (uint64_t)(uintptr_t)gpu_nvidia_emit_nv2d_fill },
    { "gpu_nvidia_emit_nv2d_copy",      (uint64_t)(uintptr_t)gpu_nvidia_emit_nv2d_copy },
    { "uk_audio_get",       (uint64_t)(uintptr_t)uk_audio_get },
    { "uk_printer_get",     (uint64_t)(uintptr_t)uk_printer_get },
    { "pci_cfg_read16",     (uint64_t)(uintptr_t)pci_cfg_read16 },
    { "pci_cfg_write16",    (uint64_t)(uintptr_t)pci_cfg_write16 },
    { "pci_cfg_read32",     (uint64_t)(uintptr_t)pci_cfg_read32 },
    { "pci_cfg_write32",    (uint64_t)(uintptr_t)pci_cfg_write32 },
    { "ksnprintf",          (uint64_t)(uintptr_t)ksnprintf },
    { "uk_inb",             (uint64_t)(uintptr_t)uk_inb },
    { "uk_outb",            (uint64_t)(uintptr_t)uk_outb },
    { "uk_inw",             (uint64_t)(uintptr_t)uk_inw },
    { "uk_outw",            (uint64_t)(uintptr_t)uk_outw },
    { "uk_inl",             (uint64_t)(uintptr_t)uk_inl },
    { "uk_outl",            (uint64_t)(uintptr_t)uk_outl },
    { "timer_sleep_ms",     (uint64_t)(uintptr_t)timer_sleep_ms },
    { "timer_ms",           (uint64_t)(uintptr_t)timer_ms },
    { NULL, 0 }
};

static uint64_t lookup_export(const char *name) {
    for (int i = 0; g_exports[i].name; i++) {
        if (kstrcmp(g_exports[i].name, name) == 0) return g_exports[i].addr;
    }
    return 0;
}

void kmod_init_subsystem(void) {
    kmemset(g_kmods, 0, sizeof(g_kmods));
    g_kmod_count = 0;
}

int kmod_load_memory(const char *name, const void *elf_data, size_t size) {
    if (!elf_data || size < sizeof(Elf64_Ehdr) || g_kmod_count >= KMOD_MAX_LOADED) return -1;
    const uint8_t *base = (const uint8_t *)elf_data;
    const Elf64_Ehdr *eh = (const Elf64_Ehdr *)base;
    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F') {
        kprintf("[KMOD] %s: invalid ELF magic\n", name);
        return -1;
    }
    if (eh->e_type != 1 || eh->e_machine != 62) { /* ET_REL, EM_X86_64 */
        kprintf("[KMOD] %s: expected ELF64 relocatable x86_64 (type=%u mach=%u)\n", name, eh->e_type, eh->e_machine);
        return -1;
    }
    const Elf64_Shdr *sh = (const Elf64_Shdr *)(base + eh->e_shoff);

    /* Calculate total allocation size for SHF_ALLOC sections */
    uint64_t total = 0;
    uint64_t sec_addr[64];
    kmemset(sec_addr, 0, sizeof(sec_addr));
    int nsec = eh->e_shnum < 64 ? eh->e_shnum : 64;
    for (int i = 0; i < nsec; i++) {
        if (sh[i].sh_flags & SHF_ALLOC) {
            uint64_t align = sh[i].sh_addralign ? sh[i].sh_addralign : 16;
            total = (total + align - 1) & ~(align - 1);
            total += sh[i].sh_size;
        }
    }
    size_t pages = (total + 4095ULL) / 4096ULL;
    if (pages == 0) pages = 1;
    uint64_t mem_phys = pmm_alloc_pages(pages);
    if (!mem_phys) return -1;
    uint8_t *mem = (uint8_t *)(uintptr_t)mem_phys;
    kmemset(mem, 0, pages * 4096ULL);

    uint64_t cur = 0;
    int symtab_idx = -1;
    for (int i = 0; i < nsec; i++) {
        if (sh[i].sh_flags & SHF_ALLOC) {
            uint64_t align = sh[i].sh_addralign ? sh[i].sh_addralign : 16;
            cur = (cur + align - 1) & ~(align - 1);
            sec_addr[i] = (uint64_t)(uintptr_t)(mem + cur);
            if (sh[i].sh_type != SHT_NOBITS && sh[i].sh_size > 0) {
                kmemcpy(mem + cur, base + sh[i].sh_offset, sh[i].sh_size);
            }
            cur += sh[i].sh_size;
        }
        if (sh[i].sh_type == SHT_SYMTAB) symtab_idx = i;
    }

    if (symtab_idx < 0) {
        pmm_free_pages(mem_phys, pages);
        kprintf("[KMOD] %s: missing SYMTAB\n", name);
        return -1;
    }
    const Elf64_Sym *syms = (const Elf64_Sym *)(base + sh[symtab_idx].sh_offset);
    int nsyms = (int)(sh[symtab_idx].sh_size / sizeof(Elf64_Sym));
    const char *strtab = (const char *)(base + sh[sh[symtab_idx].sh_link].sh_offset);

    /* Apply SHT_RELA relocations */
    for (int i = 0; i < nsec; i++) {
        if (sh[i].sh_type != SHT_RELA) continue;
        uint32_t target_sec = sh[i].sh_info;
        if (target_sec >= 64 || !sec_addr[target_sec]) continue;
        const Elf64_Rela *rels = (const Elf64_Rela *)(base + sh[i].sh_offset);
        int nrels = (int)(sh[i].sh_size / sizeof(Elf64_Rela));
        for (int r = 0; r < nrels; r++) {
            uint32_t sym_i = (uint32_t)(rels[r].r_info >> 32);
            uint32_t type  = (uint32_t)(rels[r].r_info & 0xFFFFFFFFU);
            if ((int)sym_i >= nsyms) continue;
            const Elf64_Sym *sym = &syms[sym_i];
            uint64_t S = 0;
            if (sym->st_shndx == SHN_UNDEF) {
                const char *sn = strtab + sym->st_name;
                S = lookup_export(sn);
                if (!S) {
                    kprintf("[KMOD] %s: unresolved symbol '%s'\n", name, sn);
                    pmm_free_pages(mem_phys, pages);
                    return -1;
                }
            } else if (sym->st_shndx < 64) {
                S = sec_addr[sym->st_shndx] + sym->st_value;
            }
            uint64_t P = sec_addr[target_sec] + rels[r].r_offset;
            int64_t  A = rels[r].r_addend;
            if (type == R_X86_64_64) {
                *(uint64_t *)(uintptr_t)P = S + (uint64_t)A;
            } else if (type == R_X86_64_PC32 || type == R_X86_64_PLT32) {
                *(int32_t *)(uintptr_t)P = (int32_t)((int64_t)S + A - (int64_t)P);
            } else if (type == R_X86_64_32) {
                *(uint32_t *)(uintptr_t)P = (uint32_t)(S + (uint64_t)A);
            } else if (type == R_X86_64_32S) {
                *(int32_t *)(uintptr_t)P = (int32_t)((int64_t)S + A);
            } else {
                kprintf("[KMOD] %s: unsupported reloc type %u\n", name, type);
                pmm_free_pages(mem_phys, pages);
                return -1;
            }
        }
    }

    /* Locate kmod_init, kmod_exit, kmod_desc */
    kmod_entry_t init_fn = NULL, exit_fn = NULL;
    const char *desc = "Loadable x86_64 hardware driver module";
    for (int s = 0; s < nsyms; s++) {
        if (syms[s].st_shndx == SHN_UNDEF || syms[s].st_shndx >= 64) continue;
        const char *sn = strtab + syms[s].st_name;
        uint64_t addr = sec_addr[syms[s].st_shndx] + syms[s].st_value;
        if (kstrcmp(sn, "kmod_init") == 0) init_fn = (kmod_entry_t)(uintptr_t)addr;
        else if (kstrcmp(sn, "kmod_exit") == 0) exit_fn = (kmod_entry_t)(uintptr_t)addr;
        else if (kstrcmp(sn, "kmod_desc") == 0) desc = (const char *)(uintptr_t)addr;
    }

    int rc = 0;
    if (init_fn) rc = init_fn();
    uk_kmod_info_t *ki = &g_kmods[g_kmod_count++];
    kstrncpy(ki->name, name, 32);
    kstrncpy(ki->desc, desc, 64);
    ki->version = 1;
    ki->active = (rc == 0);
    ki->base_addr = mem_phys;
    ki->mem_size = pages * 4096ULL;
    ki->exit_fn = exit_fn;
    kprintf("[KMOD] Loaded '%s' at 0x%lx (%lu bytes) init_rc=%d\n", name, mem_phys, ki->mem_size, rc);
    return rc;
}

int kmod_unload(const char *name) {
    for (int i = 0; i < g_kmod_count; i++) {
        if (g_kmods[i].active && kstrcmp(g_kmods[i].name, name) == 0) {
            if (g_kmods[i].exit_fn) g_kmods[i].exit_fn();
            g_kmods[i].active = false;
            kprintf("[KMOD] Unloaded '%s'\n", name);
            return 0;
        }
    }
    return -1;
}

int kmod_count(void) { return g_kmod_count; }
const uk_kmod_info_t *kmod_get(int idx) {
    return (idx >= 0 && idx < g_kmod_count) ? &g_kmods[idx] : NULL;
}
