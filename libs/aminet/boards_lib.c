/* Clean-room boards.library v3.1 (on-disk Amiga Hunk shared library).
 * Exact public boards_lib.fd ABI (6 LVOs: -30..-60, -54 is private).
 * 0 B ROM cost — staged into SYS:Libs/boards.library.
 */
#include "aminet_lib_common.h"

struct bd_ConfigDev {
    struct Node cd_Node;
    UBYTE cd_Flags;
    UBYTE cd_Pad;
    struct {
        UBYTE er_Type;
        UBYTE er_Product;
        UBYTE er_Flags;
        UBYTE er_Reserved03;
        UWORD er_Manufacturer;
        ULONG er_SerialNumber;
        UWORD er_InitDiagVec;
        UBYTE er_Reserved0c;
        UBYTE er_Reserved0d;
        UBYTE er_Reserved0e;
        UBYTE er_Reserved0f;
    } cd_Rom;
    APTR  cd_BoardAddr;
    ULONG cd_BoardSize;
};

struct bd_BoardInfo {
    APTR   ConfigDev;
    ULONG  bi_flags;
    STRPTR bi_ConfigDev;
    STRPTR bi_ExAddress;
    STRPTR bi_ExSize;
    STRPTR bi_ManuID;
    STRPTR bi_ProdID;
    STRPTR bi_ManuName;
    STRPTR bi_ProdName;
    STRPTR bi_cd_flags;
    STRPTR bi_er_type;
    STRPTR bi_er_serial;
    /* Backing storage allocated alongside struct */
    char   s_cfg[16];
    char   s_addr[16];
    char   s_size[16];
    char   s_mid[8];
    char   s_pid[8];
    char   s_mname[48];
    char   s_pname[48];
    char   s_cdfl[8];
    char   s_ert[8];
    char   s_ser[16];
};

static struct Library *g_exp = NULL;

struct Library *bd_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 3;
    lib->lib_Revision = 1;
    g_exp = am_OpenLibrary("expansion.library", 33);
    return lib;
}

static void bd_fmt_hex(ULONG v, char *buf, int width) {
    static const char hx[] = "0123456789ABCDEF";
    for (int i = width - 1; i >= 0; i--) {
        buf[i] = hx[v & 0xFU];
        v >>= 4;
    }
    buf[width] = '\0';
}

static ULONG bd_lookup(STRPTR manu, STRPTR prod, struct bd_ConfigDev *cd,
                       ULONG mid, ULONG pid, ULONG bus) {
    (void)bus;
    if (cd) {
        mid = cd->cd_Rom.er_Manufacturer;
        pid = cd->cd_Rom.er_Product;
    }
    const char *mn = "Unknown Manufacturer";
    const char *pn = "Unknown Expansion Board";
    switch (mid) {
        case 513:
        case 514:
            mn = "Commodore";
            if (pid == 10) pn = "A2091/A590 SCSI";
            else if (pid == 69) pn = "A2065 Ethernet";
            else if (pid == 84) pn = "A4091 SCSI";
            else pn = "Amiga Expansion";
            break;
        case 2017:
            mn = "GVP";
            pn = "GVP Accelerator / SCSI";
            break;
        case 2167:
            mn = "Village Tronic";
            if (pid == 11 || pid == 12) pn = "Picasso II / II+";
            else if (pid == 24) pn = "Picasso IV";
            else if (pid == 201) pn = "Ariadne Ethernet";
            else pn = "Village Tronic Board";
            break;
        case 4626:
            mn = "Individual Computers";
            pn = "iComp Expansion";
            break;
        case 8512:
            mn = "Phase5";
            if (pid == 11 || pid == 12) pn = "CyberStorm";
            else if (pid == 34) pn = "CyberVision 64";
            else if (pid == 67) pn = "CyberVision 64/3D";
            else pn = "Phase5 Accelerator";
            break;
        case 18260:
            mn = "MacroSystem";
            pn = "MacroSystem Board";
            break;
        case 0x07DB: /* 2011 */
            mn = "AmI x64";
            pn = "Virtual Zorro III / RTG";
            break;
        default:
            break;
    }
    if (manu) am_strncpy(manu, mn, 48);
    if (prod) am_strncpy(prod, pn, 48);
    return (mid != 0) ? 1UL : 0UL;
}

ULONG c_bd_GetBoardName(STRPTR manu, STRPTR prod, struct bd_ConfigDev *cd, ULONG mid, ULONG pid) {
    return bd_lookup(manu, prod, cd, mid, pid & 0xFFU, 0);
}

ULONG c_bd_GetBoardNameNew(STRPTR manu, STRPTR prod, struct bd_ConfigDev *cd, ULONG mid, ULONG pid, ULONG bus) {
    return bd_lookup(manu, prod, cd, mid, pid, bus);
}

struct bd_BoardInfo *c_bd_AllocBoardInfo(ULONG flags) {
    struct bd_BoardInfo *bi = (struct bd_BoardInfo *)am_AllocMem(sizeof(*bi), MEMF_PUBLIC | MEMF_CLEAR);
    if (!bi) return NULL;
    bi->bi_flags = flags;
    bi->bi_ConfigDev = bi->s_cfg;
    bi->bi_ExAddress = bi->s_addr;
    bi->bi_ExSize    = bi->s_size;
    bi->bi_ManuID    = bi->s_mid;
    bi->bi_ProdID    = bi->s_pid;
    bi->bi_ManuName  = bi->s_mname;
    bi->bi_ProdName  = bi->s_pname;
    bi->bi_cd_flags  = bi->s_cdfl;
    bi->bi_er_type   = bi->s_ert;
    bi->bi_er_serial = bi->s_ser;
    return bi;
}

ULONG c_bd_NextBoardInfo(struct bd_BoardInfo *bi, struct bd_ConfigDev *prev) {
    if (!bi) return 0;
    if (!g_exp) g_exp = am_OpenLibrary("expansion.library", 33);
    if (!g_exp) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)prev;
    r.d[0] = (ULONG)-1;
    r.d[1] = (ULONG)-1;
    struct bd_ConfigDev *cd = (struct bd_ConfigDev *)(uintptr_t)__amiga_lvo_call(g_exp, -72 /* FindConfigDev */, &r);
    if (!cd) return 0;
    bi->ConfigDev = cd;
    bi->s_cfg[0] = '$'; bd_fmt_hex((ULONG)(uintptr_t)cd, bi->s_cfg + 1, 8);
    bi->s_addr[0] = '$'; bd_fmt_hex((ULONG)(uintptr_t)cd->cd_BoardAddr, bi->s_addr + 1, 8);
    bi->s_size[0] = '$'; bd_fmt_hex(cd->cd_BoardSize, bi->s_size + 1, 8);
    am_ultoa(cd->cd_Rom.er_Manufacturer, bi->s_mid, 10);
    am_ultoa(cd->cd_Rom.er_Product, bi->s_pid, 10);
    bd_fmt_hex(cd->cd_Flags, bi->s_cdfl, 2);
    bd_fmt_hex(cd->cd_Rom.er_Type, bi->s_ert, 2);
    bd_fmt_hex(cd->cd_Rom.er_SerialNumber, bi->s_ser, 8);
    bd_lookup(bi->s_mname, bi->s_pname, cd, cd->cd_Rom.er_Manufacturer, cd->cd_Rom.er_Product, 0);
    return (ULONG)(uintptr_t)cd;
}

void c_bd_FreeBoardInfo(struct bd_BoardInfo *bi) {
    if (bi) am_FreeMem(bi, sizeof(*bi));
}

ULONG c_bd_private1(void) { return 0; }

AMINET_LIB_BASE_STUBS(bd, bd_init)
LVO_FN5(lvo_bd_getname,    c_bd_GetBoardName,    "%a0", "%a1", "%a2", "%d0", "%d1")
LVO_FN1(lvo_bd_allocinfo,  c_bd_AllocBoardInfo,  "%d0")
LVO_FN2(lvo_bd_nextinfo,   c_bd_NextBoardInfo,   "%a0", "%a1")
LVO_FN1(lvo_bd_freeinfo,   c_bd_FreeBoardInfo,   "%a0")
LVO_FN0(lvo_bd_priv1,      c_bd_private1)
LVO_FN6(lvo_bd_getnamenew, c_bd_GetBoardNameNew, "%a0", "%a1", "%a2", "%d0", "%d1", "%d2")

static const APTR g_bd_functable[] = {
    (APTR)_bd_open_entry,
    (APTR)_bd_close_entry,
    (APTR)_bd_expunge_entry,
    (APTR)_bd_extfunc_entry,
    (APTR)lvo_bd_getname,    /* -30 */
    (APTR)lvo_bd_allocinfo,  /* -36 */
    (APTR)lvo_bd_nextinfo,   /* -42 */
    (APTR)lvo_bd_freeinfo,   /* -48 */
    (APTR)lvo_bd_priv1,      /* -54 private */
    (APTR)lvo_bd_getnamenew, /* -60 */
    (APTR)-1
};

AMINET_LIB_ROMTAG(bd, "boards.library", "boards 3.1 (Clean-Room)", 3)
