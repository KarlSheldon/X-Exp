/* Clean-room PCI bridge libraries (0 B ROM cost, on-disk Hunk .library):
 *   -DPCI_OPENPCI    -> openpci.library v2.1
 *   -DPCI_PROMETHEUS -> prometheus.library v2.5
 * Exposes live AmI x64/QEMU PCI device table with Type-0 256-byte config spaces.
 */
#include "aminet_lib_common.h"

typedef struct {
    UBYTE bus, dev, func;
    UBYTE pad;
    UWORD vendor, device;
    ULONG class_rev; /* class[24] | rev[8] */
    ULONG bar0;
    UBYTE cfg[256];
} pci_dev_t;

static pci_dev_t g_pci_devs[5];

static void pci_init_table(void) {
    static const struct { UBYTE dev; UWORD v, d; ULONG cr; ULONG bar0; } defs[5] = {
        { 1, 0x1234, 0x1111, 0x03000002UL, 0xE0000000UL }, /* QEMU/Bochs RTG VGA */
        { 2, 0x8086, 0x10D3, 0x02000000UL, 0xFEBC0000UL }, /* Intel e1000e NIC */
        { 3, 0x8086, 0x2668, 0x04030001UL, 0xFEBF0000UL }, /* Intel HDA Audio */
        { 4, 0x1B36, 0x000D, 0x0C033001UL, 0xFEBE0000UL }, /* QEMU xHCI USB3 */
        { 5, 0x8086, 0x2922, 0x01060102UL, 0xFEBD0000UL }, /* Intel AHCI SATA */
    };
    memset(g_pci_devs, 0, sizeof(g_pci_devs));
    for (int i = 0; i < 5; i++) {
        pci_dev_t *p = &g_pci_devs[i];
        p->bus = 0; p->dev = defs[i].dev; p->func = 0;
        p->vendor = defs[i].v; p->device = defs[i].d;
        p->class_rev = defs[i].cr; p->bar0 = defs[i].bar0;
        p->cfg[0] = (UBYTE)p->vendor; p->cfg[1] = (UBYTE)(p->vendor >> 8);
        p->cfg[2] = (UBYTE)p->device; p->cfg[3] = (UBYTE)(p->device >> 8);
        p->cfg[4] = 0x07; p->cfg[5] = 0x00; /* cmd: IO+MEM+BM */
        p->cfg[8] = (UBYTE)p->class_rev;
        p->cfg[9] = (UBYTE)(p->class_rev >> 8);
        p->cfg[10] = (UBYTE)(p->class_rev >> 16);
        p->cfg[11] = (UBYTE)(p->class_rev >> 24);
        p->cfg[16] = (UBYTE)p->bar0; p->cfg[17] = (UBYTE)(p->bar0 >> 8);
        p->cfg[18] = (UBYTE)(p->bar0 >> 16); p->cfg[19] = (UBYTE)(p->bar0 >> 24);
        p->cfg[0x3C] = (UBYTE)(10 + i); /* IRQ */
    }
}

#if defined(PCI_PROMETHEUS)
#define PRM_Vendor (TAG_USER + 1U)
#define PRM_Device (TAG_USER + 2U)
#define PRM_Class  (TAG_USER + 3U)
#define PRM_BAR0   (TAG_USER + 4U)

struct Library *prm_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 2; lib->lib_Revision = 5;
    pci_init_table();
    return lib;
}
APTR c_Prm_FindBoardTagList(APTR prev, const struct TagItem *tags) {
    int i = 0;
    if (prev) { for (; i < 5; i++) if (prev == &g_pci_devs[i]) { i++; break; } }
    ULONG wv = am_tag_get(tags, PRM_Vendor, 0xFFFFFFFFUL);
    ULONG wd = am_tag_get(tags, PRM_Device, 0xFFFFFFFFUL);
    for (; i < 5; i++) {
        if (wv != 0xFFFFFFFFUL && g_pci_devs[i].vendor != wv) continue;
        if (wd != 0xFFFFFFFFUL && g_pci_devs[i].device != wd) continue;
        return &g_pci_devs[i];
    }
    return NULL;
}
ULONG c_Prm_GetBoardAttrsTagList(pci_dev_t *b, const struct TagItem *tags) {
    if (!b || !tags) return 0;
    ULONG cnt = 0;
    for (const struct TagItem *t = tags; t->ti_Tag != TAG_DONE && cnt < 32; t++) {
        ULONG *out = (ULONG *)(uintptr_t)t->ti_Data;
        if (!out) continue;
        if (t->ti_Tag == PRM_Vendor) { *out = b->vendor; cnt++; }
        else if (t->ti_Tag == PRM_Device) { *out = b->device; cnt++; }
        else if (t->ti_Tag == PRM_Class) { *out = b->class_rev >> 8; cnt++; }
        else if (t->ti_Tag == PRM_BAR0) { *out = b->bar0; cnt++; }
    }
    return cnt;
}
ULONG c_Prm_ReadConfigByte(pci_dev_t *b, ULONG off) { return (b && off < 256) ? b->cfg[off] : 0; }
ULONG c_Prm_ReadConfigWord(pci_dev_t *b, ULONG off) {
    if (!b || off + 2 > 256) return 0;
    return (ULONG)b->cfg[off] | ((ULONG)b->cfg[off + 1] << 8);
}
ULONG c_Prm_ReadConfigLong(pci_dev_t *b, ULONG off) {
    if (!b || off + 4 > 256) return 0;
    return (ULONG)b->cfg[off] | ((ULONG)b->cfg[off + 1] << 8) |
           ((ULONG)b->cfg[off + 2] << 16) | ((ULONG)b->cfg[off + 3] << 24);
}
void c_Prm_WriteConfigByte(pci_dev_t *b, ULONG val, ULONG off) { if (b && off < 256) b->cfg[off] = (UBYTE)val; }
void c_Prm_WriteConfigWord(pci_dev_t *b, ULONG val, ULONG off) {
    if (b && off + 2 <= 256) { b->cfg[off] = (UBYTE)val; b->cfg[off + 1] = (UBYTE)(val >> 8); }
}
void c_Prm_WriteConfigLong(pci_dev_t *b, ULONG val, ULONG off) {
    if (b && off + 4 <= 256) {
        b->cfg[off]=(UBYTE)val; b->cfg[off+1]=(UBYTE)(val>>8);
        b->cfg[off+2]=(UBYTE)(val>>16); b->cfg[off+3]=(UBYTE)(val>>24);
    }
}
APTR c_Prm_AllocDMABuffer(ULONG sz) {
    ULONG *p = (ULONG *)am_AllocMem(sz + 4, MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL; p[0] = sz + 4; return p + 1;
}
void c_Prm_FreeDMABuffer(APTR buf) {
    if (!buf) return; ULONG *p = ((ULONG *)buf) - 1; if (p[0] >= 4) am_FreeMem(p, p[0]);
}

AMINET_LIB_BASE_STUBS(prm, prm_init)
LVO_FN2(_prm_find, c_Prm_FindBoardTagList,     "%a0", "%a1")
LVO_FN2(_prm_gatr, c_Prm_GetBoardAttrsTagList, "%a0", "%a1")
LVO_FN2(_prm_rcb,  c_Prm_ReadConfigByte,       "%a0", "%d0")
LVO_FN2(_prm_rcw,  c_Prm_ReadConfigWord,       "%a0", "%d0")
LVO_FN2(_prm_rcl,  c_Prm_ReadConfigLong,       "%a0", "%d0")
LVO_FN3(_prm_wcb,  c_Prm_WriteConfigByte,      "%a0", "%d0", "%d1")
LVO_FN3(_prm_wcw,  c_Prm_WriteConfigWord,      "%a0", "%d0", "%d1")
LVO_FN3(_prm_wcl,  c_Prm_WriteConfigLong,      "%a0", "%d0", "%d1")
LVO_FN1(_prm_adma, c_Prm_AllocDMABuffer,       "%d0")
LVO_FN1(_prm_fdma, c_Prm_FreeDMABuffer,        "%a0")
static const ULONG g_prm_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_prm_open_entry, (ULONG)_prm_close_entry, (ULONG)_prm_expunge_entry, (ULONG)_prm_extfunc_entry,
    (ULONG)_prm_find, /* -30 */ (ULONG)_prm_gatr, /* -36 */ (ULONG)_prm_rcb, /* -42 */
    (ULONG)_prm_rcw, /* -48 */ (ULONG)_prm_rcl, /* -54 */ (ULONG)_prm_wcb, /* -60 */
    (ULONG)_prm_wcw, /* -66 */ (ULONG)_prm_wcl, /* -72 */ (ULONG)_prm_adma, /* -78 */
    (ULONG)_prm_fdma, /* -84 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(prm, "prometheus.library", "prometheus 2.5 (Clean-Room)", 2)

#else
struct Library *opci_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 2; lib->lib_Revision = 1;
    pci_init_table();
    return lib;
}
ULONG c_pci_bus(void) { return 0x0001UL; /* PCI bus present (Prometheus/AmI x64) */ }
APTR c_pci_find_device(ULONG vendor, ULONG device, pci_dev_t *prev) {
    int i = 0;
    if (prev) { for (; i < 5; i++) if (prev == &g_pci_devs[i]) { i++; break; } }
    for (; i < 5; i++) {
        if (vendor != 0xFFFFUL && g_pci_devs[i].vendor != vendor) continue;
        if (device != 0xFFFFUL && g_pci_devs[i].device != device) continue;
        return &g_pci_devs[i];
    }
    return NULL;
}
APTR c_pci_find_class(ULONG cls, pci_dev_t *prev) {
    int i = 0;
    if (prev) { for (; i < 5; i++) if (prev == &g_pci_devs[i]) { i++; break; } }
    for (; i < 5; i++) {
        if ((g_pci_devs[i].class_rev >> 8) == cls) return &g_pci_devs[i];
    }
    return NULL;
}
APTR c_pci_find_slot(ULONG bus, ULONG devfn) {
    UBYTE dev = (UBYTE)(devfn >> 3);
    for (int i = 0; i < 5; i++) {
        if (g_pci_devs[i].bus == bus && g_pci_devs[i].dev == dev) return &g_pci_devs[i];
    }
    return NULL;
}
ULONG c_pci_rcb(ULONG off, pci_dev_t *p) { return (p && off < 256) ? p->cfg[off] : 0; }
ULONG c_pci_rcw(ULONG off, pci_dev_t *p) {
    if (!p || off + 2 > 256) return 0;
    return (ULONG)p->cfg[off] | ((ULONG)p->cfg[off + 1] << 8);
}
ULONG c_pci_rcl(ULONG off, pci_dev_t *p) {
    if (!p || off + 4 > 256) return 0;
    return (ULONG)p->cfg[off] | ((ULONG)p->cfg[off + 1] << 8) |
           ((ULONG)p->cfg[off + 2] << 16) | ((ULONG)p->cfg[off + 3] << 24);
}
void c_pci_wcb(ULONG off, ULONG val, pci_dev_t *p) { if (p && off < 256) p->cfg[off] = (UBYTE)val; }
void c_pci_wcw(ULONG off, ULONG val, pci_dev_t *p) {
    if (p && off + 2 <= 256) { p->cfg[off]=(UBYTE)val; p->cfg[off+1]=(UBYTE)(val>>8); }
}
void c_pci_wcl(ULONG off, ULONG val, pci_dev_t *p) {
    if (p && off + 4 <= 256) {
        p->cfg[off]=(UBYTE)val; p->cfg[off+1]=(UBYTE)(val>>8);
        p->cfg[off+2]=(UBYTE)(val>>16); p->cfg[off+3]=(UBYTE)(val>>24);
    }
}
APTR c_pci_allocdma_mem(ULONG sz, ULONG flags) {
    (void)flags;
    ULONG *p = (ULONG *)am_AllocMem(sz + 4, MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL; p[0] = sz + 4; return p + 1;
}
void c_pci_freedma_mem(APTR mem, ULONG sz) {
    (void)sz; if (!mem) return;
    ULONG *p = ((ULONG *)mem) - 1; if (p[0] >= 4) am_FreeMem(p, p[0]);
}

AMINET_LIB_BASE_STUBS(opci, opci_init)
LVO_FN0(_pci_bus,  c_pci_bus)
LVO_FN3(_pci_fdev, c_pci_find_device, "%d0", "%d1", "%a0")
LVO_FN2(_pci_fcls, c_pci_find_class,  "%d0", "%a0")
LVO_FN2(_pci_fslt, c_pci_find_slot,   "%d0", "%d1")
LVO_FN2(_pci_rcb,  c_pci_rcb,         "%d0", "%a0")
LVO_FN2(_pci_rcw,  c_pci_rcw,         "%d0", "%a0")
LVO_FN2(_pci_rcl,  c_pci_rcl,         "%d0", "%a0")
LVO_FN3(_pci_wcb,  c_pci_wcb,         "%d0", "%d1", "%a0")
LVO_FN3(_pci_wcw,  c_pci_wcw,         "%d0", "%d1", "%a0")
LVO_FN3(_pci_wcl,  c_pci_wcl,         "%d0", "%d1", "%a0")
LVO_FN2(_pci_adma, c_pci_allocdma_mem,"%d0", "%d1")
LVO_FN2(_pci_fdma, c_pci_freedma_mem, "%a0", "%d0")
static const ULONG g_opci_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_opci_open_entry, (ULONG)_opci_close_entry, (ULONG)_opci_expunge_entry, (ULONG)_opci_extfunc_entry,
    (ULONG)_pci_bus, /* -30 */ (ULONG)_pci_fdev, /* -36 */ (ULONG)_pci_fcls, /* -42 */
    (ULONG)_pci_fslt, /* -48 */ (ULONG)_pci_rcb, /* -54 */ (ULONG)_pci_rcw, /* -60 */
    (ULONG)_pci_rcl, /* -66 */ (ULONG)_pci_wcb, /* -72 */ (ULONG)_pci_wcw, /* -78 */
    (ULONG)_pci_wcl, /* -84 */ (ULONG)_pci_adma, /* -90 */ (ULONG)_pci_fdma, /* -96 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(opci, "openpci.library", "openpci 2.1 (Clean-Room)", 2)
#endif
