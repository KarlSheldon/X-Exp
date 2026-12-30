#ifndef AMIGAOS68K_BOOTINFO_H
#define AMIGAOS68K_BOOTINFO_H

#include <stdint.h>

#define BOOTINFO_MAGIC       0x414D363830363031ULL /* "AM680601" */
#define BOOTINFO_VERSION     1U
#define BOOTINFO_MAX_KMODS   32U
#define BOOTINFO_MAX_MMAP    512U

/* UEFI Memory Types (subset mirrored for PMM) */
#define BI_MEM_RESERVED       0U
#define BI_MEM_LOADER_CODE    1U
#define BI_MEM_LOADER_DATA    2U
#define BI_MEM_BS_CODE        3U
#define BI_MEM_BS_DATA        4U
#define BI_MEM_RT_CODE        5U
#define BI_MEM_RT_DATA        6U
#define BI_MEM_CONVENTIONAL   7U
#define BI_MEM_UNUSABLE       8U
#define BI_MEM_ACPI_RECLAIM   9U
#define BI_MEM_ACPI_NVS      10U
#define BI_MEM_MMIO          11U
#define BI_MEM_MMIO_PORT     12U
#define BI_MEM_PAL_CODE      13U
#define BI_MEM_PERSISTENT    14U

#define BI_FB_FMT_BGRX8888    0U
#define BI_FB_FMT_RGBX8888    1U

#if defined(_MSC_VER) && !defined(__clang__)
#define PACKED_STRUCT_BEGIN __pragma(pack(push, 1))
#define PACKED_STRUCT_END   __pragma(pack(pop))
#define PACKED_ATTR
#else
#define PACKED_STRUCT_BEGIN
#define PACKED_STRUCT_END
#define PACKED_ATTR __attribute__((packed))
#endif

PACKED_STRUCT_BEGIN
typedef struct PACKED_ATTR {
    uint32_t type;
    uint32_t pad;
    uint64_t phys_start;
    uint64_t virt_start;
    uint64_t num_pages;
    uint64_t attribute;
} BootMemEntry;
PACKED_STRUCT_END

PACKED_STRUCT_BEGIN
typedef struct PACKED_ATTR {
    char     name[32];
    uint64_t phys_addr;
    uint64_t size;
} BootModule;
PACKED_STRUCT_END

PACKED_STRUCT_BEGIN
typedef struct PACKED_ATTR {
    uint64_t fb_phys;
    uint64_t fb_size;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;          /* pixels per scanline */
    uint32_t format;         /* BI_FB_FMT_* */
} BootFramebuffer;
PACKED_STRUCT_END

PACKED_STRUCT_BEGIN
typedef struct PACKED_ATTR {
    uint64_t magic;
    uint32_t version;
    uint32_t size;

    uint64_t rsdp_phys;
    uint64_t kernel_phys_base;
    uint64_t kernel_size;
    uint64_t kernel_virt_base;

    BootFramebuffer fb;

    BootModule kickstart_rom;
    BootModule kickstart_ext;
    BootModule initrd;

    uint32_t num_kmods;
    uint32_t pad0;
    BootModule kmods[BOOTINFO_MAX_KMODS];

    uint32_t mmap_count;
    uint32_t pad1;
    uint64_t total_usable_bytes;
    BootMemEntry mmap[BOOTINFO_MAX_MMAP];

    uint64_t boot_disk_sig;   /* optional GPT signature hint */
    uint32_t flags;
    uint32_t pad2;
} BootInfo;
PACKED_STRUCT_END

#endif /* AMIGAOS68K_BOOTINFO_H */
