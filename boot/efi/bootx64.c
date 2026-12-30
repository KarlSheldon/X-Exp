#include "efi_types.h"
#include "../../host_ukernel/include/bootinfo.h"

/* Minimal freestanding helpers (no CRT) */
static void mem_zero(void *dst, EFI_UINTN n) {
    uint8_t *p = (uint8_t *)dst;
    while (n--) *p++ = 0;
}

static void mem_copy(void *dst, const void *src, EFI_UINTN n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--) *d++ = *s++;
}

static void mem_move(void *dst, const void *src, EFI_UINTN n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0) return;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else {
        d += n;
        s += n;
        while (n--) *--d = *--s;
    }
}

static int ranges_overlap(uint64_t a0, uint64_t a1, uint64_t b0, uint64_t b1) {
    return (a0 < b1) && (b0 < a1);
}

static int is_reclaimable_type(uint32_t t) {
    return (t == BI_MEM_CONVENTIONAL || t == BI_MEM_LOADER_CODE ||
            t == BI_MEM_LOADER_DATA || t == BI_MEM_BS_CODE || t == BI_MEM_BS_DATA);
}

static int check_bounce_safe(const BootInfo *bi, uint64_t dst, uint64_t sz,
                             uint64_t img_base, uint64_t img_sz,
                             uint64_t mmap_phys, uint64_t mmap_sz) {
    uint64_t end = dst + sz;
    if (end <= dst) return 0;
    if (img_sz && ranges_overlap(dst, end, img_base, img_base + img_sz)) return 0;
    if (ranges_overlap(dst, end, (uint64_t)(uintptr_t)bi, (uint64_t)(uintptr_t)bi + sizeof(BootInfo))) return 0;
    if (ranges_overlap(dst, end, mmap_phys, mmap_phys + mmap_sz)) return 0;
    if (bi->kickstart_rom.size && ranges_overlap(dst, end, bi->kickstart_rom.phys_addr, bi->kickstart_rom.phys_addr + bi->kickstart_rom.size)) return 0;
    if (bi->kickstart_ext.size && ranges_overlap(dst, end, bi->kickstart_ext.phys_addr, bi->kickstart_ext.phys_addr + bi->kickstart_ext.size)) return 0;
    if (bi->initrd.size && ranges_overlap(dst, end, bi->initrd.phys_addr, bi->initrd.phys_addr + bi->initrd.size)) return 0;
    for (uint32_t i = 0; i < bi->num_kmods; i++) {
        if (bi->kmods[i].size && ranges_overlap(dst, end, bi->kmods[i].phys_addr, bi->kmods[i].phys_addr + bi->kmods[i].size)) return 0;
    }
    /* Every byte of [dst, end) must lie within reclaimable memory types */
    uint64_t cur = dst;
    for (uint32_t guard = 0; guard < BOOTINFO_MAX_MMAP && cur < end; guard++) {
        uint64_t next_cur = cur;
        for (uint32_t i = 0; i < bi->mmap_count; i++) {
            const BootMemEntry *e = &bi->mmap[i];
            if (!is_reclaimable_type(e->type) || e->num_pages == 0) continue;
            uint64_t s = e->phys_start;
            uint64_t en = s + e->num_pages * 4096ULL;
            if (s <= cur && en > next_cur) next_cur = en;
        }
        if (next_cur == cur) return 0;
        cur = next_cur;
    }
    return cur >= end;
}

static int guid_eq(const EFI_GUID *a, const EFI_GUID *b) {
    if (a->Data1 != b->Data1 || a->Data2 != b->Data2 || a->Data3 != b->Data3) return 0;
    for (int i = 0; i < 8; i++) {
        if (a->Data4[i] != b->Data4[i]) return 0;
    }
    return 1;
}

static EFI_SYSTEM_TABLE *gST = NULL;
static EFI_BOOT_SERVICES *gBS = NULL;

static void con_puts(const CHAR16 *s) {
    if (gST && gST->ConOut) gST->ConOut->OutputString(gST->ConOut, (CHAR16 *)s);
}

static void con_put_hex(uint64_t val) {
    static const CHAR16 hex[] = u"0123456789ABCDEF";
    CHAR16 buf[19];
    buf[0] = u'0'; buf[1] = u'x';
    for (int i = 0; i < 16; i++) {
        buf[2 + i] = hex[(val >> ((15 - i) * 4)) & 0xF];
    }
    buf[18] = 0;
    con_puts(buf);
}

/* ELF64 structures */
typedef struct __attribute__((packed)) {
    uint8_t  e_ident[16];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} Elf64_Ehdr;

typedef struct __attribute__((packed)) {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
} Elf64_Phdr;

#define PT_LOAD 1U

static EFI_STATUS load_file_pages(EFI_FILE_PROTOCOL *root, CHAR16 *path,
                                  uint64_t *out_phys, uint64_t *out_size) {
    EFI_FILE_PROTOCOL *f = NULL;
    EFI_STATUS st = root->Open(root, &f, path, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(st) || !f) return st ? st : EFI_NOT_FOUND;

    uint8_t info_buf[sizeof(EFI_FILE_INFO) + 64];
    EFI_UINTN info_sz = sizeof(info_buf);
    EFI_GUID fi_guid = gEfiFileInfoGuid;
    st = f->GetInfo(f, &fi_guid, &info_sz, info_buf);
    if (EFI_ERROR(st)) {
        f->Close(f);
        return st;
    }
    EFI_FILE_INFO *fi = (EFI_FILE_INFO *)info_buf;
    uint64_t fsz = fi->FileSize;
    EFI_UINTN pages = (fsz + 4095ULL) / 4096ULL;
    if (pages == 0) pages = 1;

    EFI_PHYSICAL_ADDRESS addr = 0;
    st = gBS->AllocatePages(EFI_ALLOCATE_ANY_PAGES, EfiLoaderData, pages, &addr);
    if (EFI_ERROR(st)) {
        f->Close(f);
        return st;
    }
    mem_zero((void *)addr, pages * 4096ULL);

    EFI_UINTN to_read = fsz;
    st = f->Read(f, &to_read, (void *)addr);
    f->Close(f);
    if (EFI_ERROR(st)) return st;

    *out_phys = addr;
    *out_size = fsz;
    return EFI_SUCCESS;
}

static void copy_ascii_name(char *dst, const CHAR16 *src, int maxlen) {
    int i = 0;
    while (i < maxlen - 1 && src[i]) {
        dst[i] = (src[i] < 128) ? (char)src[i] : '_';
        i++;
    }
    dst[i] = '\0';
}

static int ends_with_kmod(const CHAR16 *s) {
    int len = 0;
    while (s[len]) len++;
    if (len < 6) return 0;
    CHAR16 ext[] = u".kmod";
    for (int i = 0; i < 5; i++) {
        CHAR16 c = s[len - 5 + i];
        if (c >= u'A' && c <= u'Z') c = (CHAR16)(c + 32);
        if (c != ext[i]) return 0;
    }
    return 1;
}

/* Kernel entry signature (System V AMD64 ABI) */
typedef void (__attribute__((sysv_abi)) *kernel_entry_t)(BootInfo *bi);

/* Minimal static page-table builder: maps 0..4GB identity (2MB pages) + higher-half physmap?
 * Better: ukernel links at physical 0x00200000 (identity-mapped in first 4GB), which avoids
 * any fragile UEFI CR3 rewrite race while still giving full 4-level paging control inside
 * ukernel's own vmm_init()! */

EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable) {
    gST = SystemTable;
    gBS = SystemTable->BootServices;

    if (gBS->SetWatchdogTimer) {
        gBS->SetWatchdogTimer(0, 0, 0, NULL);
    }

    con_puts(u"\r\n=== AmigaOS68k Clean-Room UEFI x86_64 Bootloader ===\r\n");

    /* Allocate BootInfo */
    EFI_PHYSICAL_ADDRESS bi_phys = 0;
    EFI_UINTN bi_pages = (sizeof(BootInfo) + 4095ULL) / 4096ULL;
    EFI_STATUS st = gBS->AllocatePages(EFI_ALLOCATE_ANY_PAGES, EfiLoaderData, bi_pages, &bi_phys);
    if (EFI_ERROR(st)) {
        con_puts(u"FATAL: AllocatePages BootInfo failed\r\n");
        for (;;) __asm__ volatile("hlt");
    }
    BootInfo *bi = (BootInfo *)bi_phys;
    mem_zero(bi, bi_pages * 4096ULL);
    bi->magic   = BOOTINFO_MAGIC;
    bi->version = BOOTINFO_VERSION;
    bi->size    = sizeof(BootInfo);

    /* Find ACPI RSDP */
    for (EFI_UINTN i = 0; i < SystemTable->NumberOfTableEntries; i++) {
        EFI_CONFIGURATION_TABLE *ct = &SystemTable->ConfigurationTable[i];
        if (guid_eq(&ct->VendorGuid, &gEfiAcpi20TableGuid)) {
            bi->rsdp_phys = (uint64_t)ct->VendorTable;
            break;
        }
        if (guid_eq(&ct->VendorGuid, &gEfiAcpi10TableGuid) && bi->rsdp_phys == 0) {
            bi->rsdp_phys = (uint64_t)ct->VendorTable;
        }
    }
    con_puts(u"[EFI] ACPI RSDP: "); con_put_hex(bi->rsdp_phys); con_puts(u"\r\n");

    /* Initialize GOP framebuffer (prefer ConsoleOutHandle on dual-GPU/Optimus laptops!) */
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop = NULL;
    EFI_GUID gop_guid = gEfiGraphicsOutputProtocolGuid;
    st = EFI_NOT_FOUND;
    if (gST->ConsoleOutHandle) {
        st = gBS->HandleProtocol(gST->ConsoleOutHandle, &gop_guid, (void **)&gop);
        if (EFI_ERROR(st) || !gop || !gop->Mode || !gop->Mode->Info ||
            gop->Mode->FrameBufferBase == 0 || gop->Mode->FrameBufferSize == 0) {
            gop = NULL;
            st = EFI_NOT_FOUND;
        }
    }
    if (EFI_ERROR(st) || !gop) {
        st = gBS->LocateProtocol(&gop_guid, NULL, (void **)&gop);
    }
    if (!EFI_ERROR(st) && gop && gop->Mode && gop->Mode->Info) {
        EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *cur_info = gop->Mode->Info;
        int cur_ok = (cur_info->PixelFormat == PixelBlueGreenRedReserved8BitPerColor ||
                      cur_info->PixelFormat == PixelRedGreenBlueReserved8BitPerColor) &&
                     cur_info->HorizontalResolution >= 640U &&
                     cur_info->VerticalResolution >= 480U &&
                     gop->Mode->FrameBufferBase != 0 &&
                     gop->Mode->FrameBufferSize > 0;
        if (!cur_ok) {
            /* Only call SetMode when current firmware mode is invalid/too small */
            uint32_t best = gop->Mode->Mode;
            uint32_t best_score = 0;
            for (uint32_t m = 0; m < gop->Mode->MaxMode; m++) {
                EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info = NULL;
                EFI_UINTN sz = 0;
                if (!EFI_ERROR(gop->QueryMode(gop, m, &sz, &info)) && info) {
                    if (info->PixelFormat == PixelBlueGreenRedReserved8BitPerColor ||
                        info->PixelFormat == PixelRedGreenBlueReserved8BitPerColor) {
                        uint32_t score = 0;
                        if (info->HorizontalResolution == 1024 && info->VerticalResolution == 768) score = 100;
                        else if (info->HorizontalResolution == 1280 && info->VerticalResolution == 720) score = 95;
                        else if (info->HorizontalResolution == 1280 && info->VerticalResolution == 800) score = 90;
                        else if (info->HorizontalResolution == 1280 && info->VerticalResolution == 1024) score = 80;
                        else if (info->HorizontalResolution == 1920 && info->VerticalResolution == 1080) score = 85;
                        else if (info->HorizontalResolution == 800 && info->VerticalResolution == 600) score = 70;
                        if (score > best_score) {
                            best_score = score;
                            best = m;
                        }
                    }
                }
            }
            if (best_score > 0 && best != gop->Mode->Mode) {
                EFI_STATUS gms = gop->SetMode(gop, best);
                if (EFI_ERROR(gms)) {
                    con_puts(u"[EFI] WARN: GOP SetMode failed: "); con_put_hex(gms); con_puts(u"\r\n");
                }
            }
        }
        if (gop->Mode->FrameBufferBase != 0 && gop->Mode->FrameBufferSize > 0) {
            bi->fb.fb_phys = gop->Mode->FrameBufferBase;
            bi->fb.fb_size = gop->Mode->FrameBufferSize;
            bi->fb.width   = gop->Mode->Info->HorizontalResolution;
            bi->fb.height  = gop->Mode->Info->VerticalResolution;
            bi->fb.pitch   = gop->Mode->Info->PixelsPerScanLine;
            bi->fb.format  = (gop->Mode->Info->PixelFormat == PixelRedGreenBlueReserved8BitPerColor)
                             ? BI_FB_FMT_RGBX8888 : BI_FB_FMT_BGRX8888;
            con_puts(u"[EFI] GOP FB: "); con_put_hex(bi->fb.fb_phys); con_puts(u"\r\n");
        } else {
            con_puts(u"[EFI] WARN: GOP reported empty framebuffer\r\n");
        }
    } else {
        con_puts(u"[EFI] WARN: GOP unavailable, continuing serial-only\r\n");
    }

    /* Open boot volume */
    EFI_LOADED_IMAGE_PROTOCOL *li = NULL;
    EFI_GUID li_guid = gEfiLoadedImageProtocolGuid;
    st = gBS->HandleProtocol(ImageHandle, &li_guid, (void **)&li);
    if (EFI_ERROR(st) || !li) {
        con_puts(u"FATAL: LoadedImage failed: "); con_put_hex(st); con_puts(u"\r\n");
        for (;;) __asm__ volatile("hlt");
    }
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *sfs = NULL;
    EFI_GUID sfs_guid = gEfiSimpleFileSystemProtocolGuid;
    st = gBS->HandleProtocol(li->DeviceHandle, &sfs_guid, (void **)&sfs);
    if (EFI_ERROR(st) || !sfs) {
        con_puts(u"FATAL: SimpleFS failed: "); con_put_hex(st); con_puts(u"\r\n");
        for (;;) __asm__ volatile("hlt");
    }
    EFI_FILE_PROTOCOL *root = NULL;
    st = sfs->OpenVolume(sfs, &root);
    if (EFI_ERROR(st) || !root) {
        con_puts(u"FATAL: OpenVolume failed: "); con_put_hex(st); con_puts(u"\r\n");
        for (;;) __asm__ volatile("hlt");
    }

    /* Load ukernel.elf */
    uint64_t elf_phys = 0, elf_size = 0;
    st = load_file_pages(root, u"\\boot\\ukernel.elf", &elf_phys, &elf_size);
    if (EFI_ERROR(st)) {
        con_puts(u"FATAL: missing \\boot\\ukernel.elf: "); con_put_hex(st); con_puts(u"\r\n");
        for (;;) __asm__ volatile("hlt");
    }
    Elf64_Ehdr *eh = (Elf64_Ehdr *)elf_phys;
    if (eh->e_ident[0] != 0x7F || eh->e_ident[1] != 'E' || eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F') {
        con_puts(u"FATAL: bad ukernel.elf magic\r\n");
        for (;;) __asm__ volatile("hlt");
    }

    /* Compute physical span of PT_LOAD segments */
    uint64_t min_p = ~0ULL, max_p = 0;
    Elf64_Phdr *ph = (Elf64_Phdr *)(elf_phys + eh->e_phoff);
    for (uint16_t i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type != PT_LOAD) continue;
        uint64_t pa = ph[i].p_paddr ? ph[i].p_paddr : ph[i].p_vaddr;
        if (pa < min_p) min_p = pa;
        if (pa + ph[i].p_memsz > max_p) max_p = pa + ph[i].p_memsz;
    }
    uint64_t load_base = min_p & ~0xFFFULL;
    uint64_t load_end  = (max_p + 0xFFFULL) & ~0xFFFULL;
    uint64_t load_sz   = load_end - load_base;
    EFI_UINTN kpages   = load_sz / 4096ULL;
    EFI_PHYSICAL_ADDRESS kaddr = load_base;
    EFI_PHYSICAL_ADDRESS stage_addr = load_base;
    int bounce_needed = 0;
    st = gBS->AllocatePages(EFI_ALLOCATE_ADDRESS, EfiLoaderData, kpages, &kaddr);
    if (EFI_ERROR(st)) {
        con_puts(u"[EFI] WARN: 0x200000 busy ("); con_put_hex(st);
        con_puts(u"), staging kernel for post-ExitBootServices copy\r\n");
        stage_addr = 0;
        st = gBS->AllocatePages(EFI_ALLOCATE_ANY_PAGES, EfiLoaderData, kpages, &stage_addr);
        if (EFI_ERROR(st)) {
            con_puts(u"FATAL: AllocatePages kernel staging failed: "); con_put_hex(st);
            con_puts(u" size "); con_put_hex(load_sz); con_puts(u"\r\n");
            for (;;) __asm__ volatile("hlt");
        }
        bounce_needed = 1;
    }
    mem_zero((void *)stage_addr, load_sz);
    for (uint16_t i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type != PT_LOAD) continue;
        uint64_t pa = ph[i].p_paddr ? ph[i].p_paddr : ph[i].p_vaddr;
        if (ph[i].p_filesz > 0) {
            mem_copy((void *)(stage_addr + (pa - load_base)),
                     (const void *)(elf_phys + ph[i].p_offset), ph[i].p_filesz);
        }
    }
    bi->kernel_phys_base = load_base;
    bi->kernel_size      = load_sz;
    bi->kernel_virt_base = eh->e_entry;
    con_puts(u"[EFI] ukernel loaded at "); con_put_hex(stage_addr);
    if (bounce_needed) { con_puts(u" -> bounce "); con_put_hex(load_base); }
    con_puts(u" entry "); con_put_hex(eh->e_entry); con_puts(u"\r\n");

    /* Load optional Kickstart 3.1 ROMs & initrd */
    uint64_t mp = 0, ms = 0;
    if (!EFI_ERROR(load_file_pages(root, u"\\boot\\kickstart31.rom", &mp, &ms))) {
        bi->kickstart_rom.phys_addr = mp;
        bi->kickstart_rom.size = ms;
        copy_ascii_name(bi->kickstart_rom.name, u"kickstart31.rom", 32);
        con_puts(u"[EFI] Loaded kickstart31.rom\r\n");
    }
    if (!EFI_ERROR(load_file_pages(root, u"\\boot\\kickstart31_ext.rom", &mp, &ms))) {
        bi->kickstart_ext.phys_addr = mp;
        bi->kickstart_ext.size = ms;
        copy_ascii_name(bi->kickstart_ext.name, u"kickstart31_ext.rom", 32);
        con_puts(u"[EFI] Loaded kickstart31_ext.rom\r\n");
    }
    if (!EFI_ERROR(load_file_pages(root, u"\\boot\\initrd.img", &mp, &ms))) {
        bi->initrd.phys_addr = mp;
        bi->initrd.size = ms;
        copy_ascii_name(bi->initrd.name, u"initrd.img", 32);
        con_puts(u"[EFI] Loaded initrd.img\r\n");
    }

    /* Enumerate and load \boot\kmods\*.kmod */
    EFI_FILE_PROTOCOL *kmod_dir = NULL;
    if (!EFI_ERROR(root->Open(root, &kmod_dir, u"\\boot\\kmods", EFI_FILE_MODE_READ, 0)) && kmod_dir) {
        uint8_t entry_buf[sizeof(EFI_FILE_INFO) + 128];
        for (;;) {
            EFI_UINTN esz = sizeof(entry_buf);
            st = kmod_dir->Read(kmod_dir, &esz, entry_buf);
            if (EFI_ERROR(st) || esz == 0) break;
            EFI_FILE_INFO *fi = (EFI_FILE_INFO *)entry_buf;
            if (fi->Attribute & EFI_FILE_DIRECTORY) continue;
            if (!ends_with_kmod(fi->FileName)) continue;
            if (bi->num_kmods >= BOOTINFO_MAX_KMODS) break;
            CHAR16 fullpath[280];
            CHAR16 prefix[] = u"\\boot\\kmods\\";
            int p = 0;
            while (prefix[p]) { fullpath[p] = prefix[p]; p++; }
            int q = 0;
            while (fi->FileName[q] && p < 278) { fullpath[p++] = fi->FileName[q++]; }
            fullpath[p] = 0;
            if (!EFI_ERROR(load_file_pages(root, fullpath, &mp, &ms))) {
                BootModule *bm = &bi->kmods[bi->num_kmods++];
                bm->phys_addr = mp;
                bm->size = ms;
                copy_ascii_name(bm->name, fi->FileName, 32);
                con_puts(u"[EFI] Loaded kmod: "); con_puts(fi->FileName); con_puts(u"\r\n");
            }
        }
        kmod_dir->Close(kmod_dir);
    }
    root->Close(root);

    con_puts(u"[EFI] Calling ExitBootServices & entering x86_64 microkernel...\r\n");

    /* Allocate memory map buffer BEFORE GetMemoryMap/ExitBootServices */
    EFI_UINTN mmap_buf_sz = 131072;
    EFI_PHYSICAL_ADDRESS mmap_phys = 0;
    st = gBS->AllocatePages(EFI_ALLOCATE_ANY_PAGES, EfiLoaderData, mmap_buf_sz / 4096ULL, &mmap_phys);
    if (EFI_ERROR(st)) {
        con_puts(u"FATAL: AllocatePages mmap failed: "); con_put_hex(st); con_puts(u"\r\n");
        for (;;) __asm__ volatile("hlt");
    }

    /* NO console output between GetMemoryMap and ExitBootServices! */
    EFI_UINTN map_key = 0, desc_sz = 0;
    uint32_t desc_ver = 0;
    int bounce_unsafe = 0;
    for (int attempt = 0; attempt < 16; attempt++) {
        EFI_UINTN sz = mmap_buf_sz;
        st = gBS->GetMemoryMap(&sz, (EFI_MEMORY_DESCRIPTOR *)mmap_phys, &map_key, &desc_sz, &desc_ver);
        if (EFI_ERROR(st) || desc_sz == 0) continue;

        /* Copy entries into BootInfo */
        uint32_t count = (uint32_t)(sz / desc_sz);
        uint32_t out = 0;
        uint64_t usable = 0;
        for (uint32_t i = 0; i < count; i++) {
            EFI_MEMORY_DESCRIPTOR *d = (EFI_MEMORY_DESCRIPTOR *)(mmap_phys + i * desc_sz);
            if (out < BOOTINFO_MAX_MMAP) {
                bi->mmap[out].type       = d->Type;
                bi->mmap[out].pad        = 0;
                bi->mmap[out].phys_start = d->PhysicalStart;
                bi->mmap[out].virt_start = d->VirtualStart;
                bi->mmap[out].num_pages  = d->NumberOfPages;
                bi->mmap[out].attribute  = d->Attribute;
                out++;
            }
            if (is_reclaimable_type(d->Type)) {
                usable += d->NumberOfPages * 4096ULL;
            }
        }
        bi->mmap_count = out;
        bi->total_usable_bytes = usable;

        if (bounce_needed) {
            if (!check_bounce_safe(bi, load_base, load_sz,
                                   (uint64_t)(uintptr_t)li->ImageBase, li->ImageSize,
                                   mmap_phys, mmap_buf_sz)) {
                bounce_unsafe = 1;
                break;
            }
        }

        st = gBS->ExitBootServices(ImageHandle, map_key);
        if (!EFI_ERROR(st)) break;
    }
    if (bounce_unsafe) {
        con_puts(u"FATAL: 0x200000 overlaps reserved/runtime/module memory; cannot bounce\r\n");
        for (;;) __asm__ volatile("hlt");
    }
    if (EFI_ERROR(st)) {
        con_puts(u"FATAL: ExitBootServices failed: "); con_put_hex(st); con_puts(u"\r\n");
        for (;;) __asm__ volatile("hlt");
    }

    __asm__ volatile("cli");
    if (bounce_needed) {
        mem_move((void *)load_base, (const void *)stage_addr, load_sz);
    }
    kernel_entry_t entry = (kernel_entry_t)(uintptr_t)eh->e_entry;
    entry(bi);

    for (;;) __asm__ volatile("hlt");
    return EFI_SUCCESS;
}
