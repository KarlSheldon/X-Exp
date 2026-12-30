#ifndef AMIGAOS68K_HIGHMEM_H
#define AMIGAOS68K_HIGHMEM_H

/* Clean-room AmigaOS68k Extended PC Memory (>4 GiB) API for highmem.library v1.0.
 * Allows m68k tasks/applications to query the PC high-memory pool, allocate
 * multi-GiB extents, switch 2032 MiB banks, and manage extended RAD: RAM drives. */

#include <exec/types.h>

#define HIGHMEM_NAME      "highmem.library"
#define HIGHMEM_VERSION   1

#define HM_WIN_BASE_ADDR  0x80000000UL
#define HM_WIN_BYTES      0x7F000000UL
#define HM_CHUNK_BYTES    0x00200000UL
#define HM_APERTURE_SIZE  0x01000000UL

struct HighMemInfo {
    ULONG hm_Present;
    ULONG hm_TotalLo;
    ULONG hm_TotalHi;
    ULONG hm_FreeLo;
    ULONG hm_FreeHi;
    ULONG hm_WinBase;
    ULONG hm_WinSize;
    ULONG hm_BankCount;
    ULONG hm_BankSel;
    ULONG hm_Handles;
    ULONG hm_FastBytes;
    ULONG hm_FastFree;
    ULONG hm_RadCount;
};

#endif /* AMIGAOS68K_HIGHMEM_H */
