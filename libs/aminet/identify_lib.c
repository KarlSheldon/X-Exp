/* Clean-room identify.library v43.1 (on-disk Amiga Hunk shared library).
 * Queries live PV_CPUCTL ($FF00D000) & ExecBase for CPU/FPU/MMU/RAM/OS info.
 * LVOs:
 *   -30 IdExpansion          -36 IdHardware         -42 IdAlert
 *   -48 IdFunction           -54 IdHardwareNum      -60 IdHardwareUpdate
 *   -66 IdFormatString       -72 IdEstimateFormatSize
 */
#include "aminet_lib_common.h"

#define PV_CPUCTL_BASE     0xFF00D000U
#define PV_CPUCTL_MAGIC    0x00U
#define PV_CPUCTL_PROFILE  0x04U
#define PV_CPUCTL_FPU_MODE 0x0CU
#define PV_CPUCTL_TC       0x20U

#define IDHW_SYSTEM    0
#define IDHW_CPU       1
#define IDHW_FPU       2
#define IDHW_MMU       3
#define IDHW_OSVER     4
#define IDHW_EXECVER   5
#define IDHW_WBVER     6
#define IDHW_RAM       8
#define IDHW_FASTRAM   10
#define IDHW_GFXSYS    15
#define IDHW_AUDIOSYS  16
#define IDHW_TCPIP     17
#define IDHW_CPUCLOCK  31

static inline ULONG id_pv_r32(ULONG off) {
    return *(volatile ULONG *)(uintptr_t)(PV_CPUCTL_BASE + off);
}

struct Library *id_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 43;
    lib->lib_Revision = 1;
    return lib;
}

#define IDTAG_Base        (TAG_USER + 0xCD450000UL)
#define IDTAG_ConfigDev   (IDTAG_Base + 1UL)
#define IDTAG_ManufStr    (IDTAG_Base + 2UL)
#define IDTAG_ProdStr     (IDTAG_Base + 3UL)
#define IDTAG_StrLength   (IDTAG_Base + 4UL)
#define IDTAG_ManufID     (IDTAG_Base + 5UL)
#define IDTAG_ProdID      (IDTAG_Base + 6UL)
#define IDTAG_ClassStr    (IDTAG_Base + 8UL)
#define IDTAG_Expansion   (IDTAG_Base + 10UL)
#define IDTAG_DeadStr     (IDTAG_Base + 14UL)
#define IDTAG_SubsysStr   (IDTAG_Base + 15UL)
#define IDTAG_GeneralStr  (IDTAG_Base + 16UL)
#define IDTAG_SpecStr     (IDTAG_Base + 17UL)
#define IDTAG_FuncNameStr (IDTAG_Base + 18UL)

static ULONG g_id_chip = 0;
static ULONG g_id_fast = 0;
static ULONG g_id_total = 0;

static void id_copy_out(STRPTR dst, const char *src, ULONG len) {
    if (!dst || !len) return;
    if (!src) { dst[0] = '\0'; return; }
    am_strncpy(dst, src, len - 1);
    dst[len - 1] = '\0';
}

void c_IdHardwareUpdate(void) {
    if (!g_sysbase) return;
    am_regs_t r;
    memset(&r, 0, sizeof(r)); r.d[0] = 0x0002U; /* MEMF_CHIP */
    g_id_chip = __amiga_lvo_call(g_sysbase, -216 /* AvailMem */, &r);
    memset(&r, 0, sizeof(r)); r.d[0] = 0x0004U; /* MEMF_FAST */
    g_id_fast = __amiga_lvo_call(g_sysbase, -216 /* AvailMem */, &r);
    g_id_total = g_id_chip + g_id_fast;
}

LONG c_IdExpansion(const struct TagItem *tags) {
    if (!tags) return 0;
    ULONG slen = am_tag_get(tags, IDTAG_StrLength, 50);
    ULONG manuf = am_tag_get(tags, IDTAG_ManufID, 0);
    ULONG prod  = am_tag_get(tags, IDTAG_ProdID, 0);
    UBYTE *cd = (UBYTE *)(uintptr_t)am_tag_get(tags, IDTAG_ConfigDev, 0);
    UBYTE **expp = (UBYTE **)(uintptr_t)am_tag_get(tags, IDTAG_Expansion, 0);
    if (expp) {
        struct Library *exp = am_OpenLibrary("expansion.library", 36);
        if (exp) {
            am_regs_t r; memset(&r, 0, sizeof(r));
            r.a[0] = (ULONG)(uintptr_t)*expp;
            r.d[0] = 0xFFFFFFFFUL;
            r.d[1] = 0xFFFFFFFFUL;
            cd = (UBYTE *)(uintptr_t)__amiga_lvo_call(exp, -72 /* FindConfigDev */, &r);
            am_CloseLibrary(exp);
            *expp = cd;
        }
    }
    if (cd) {
        manuf = ((ULONG)cd[18] << 8) | (ULONG)cd[19];
        prod  = (ULONG)cd[17];
    }
    const char *mname = "Unknown", *pname = "Unknown Board", *cname = "Expansion";
    if (manuf == 514) { mname = "Commodore"; pname = (prod == 84) ? "A2091 SCSI" : "Amiga Expansion"; }
    else if (manuf == 8512) { mname = "Phase5"; pname = (prod == 100) ? "CyberVision64/3D" : "CyberStorm/Blizzard"; cname = "Accelerator/RTG"; }
    else if (manuf == 2167) { mname = "Village Tronic"; pname = "Picasso II/IV"; cname = "Graphics"; }
    else if (manuf == 18260) { mname = "MacroSystem"; pname = "CyberVision64"; cname = "Graphics"; }
    else if (manuf == 2017) { mname = "GVP"; pname = "Combo/Series II"; cname = "SCSI/RAM"; }
    else if (manuf == 4626) { mname = "Individual Computers"; pname = "X-Surf/Indivision"; }
    else if (manuf == 2011 || manuf == 5001) { mname = "UAE/QEMU"; pname = "Zorro III RTG/Fast"; cname = "Virtual"; }
    id_copy_out((STRPTR)(uintptr_t)am_tag_get(tags, IDTAG_ManufStr, 0), mname, slen);
    id_copy_out((STRPTR)(uintptr_t)am_tag_get(tags, IDTAG_ProdStr, 0), pname, slen);
    id_copy_out((STRPTR)(uintptr_t)am_tag_get(tags, IDTAG_ClassStr, 0), cname, slen);
    return (cd || manuf) ? 0 : 1;
}

ULONG c_IdHardwareNum(ULONG type, const struct TagItem *tags) {
    (void)tags;
    ULONG has_ctl = (id_pv_r32(PV_CPUCTL_MAGIC) == 0x43505536U);
    ULONG prof = has_ctl ? id_pv_r32(PV_CPUCTL_PROFILE) : 6U;
    ULONG fpu  = has_ctl ? id_pv_r32(PV_CPUCTL_FPU_MODE) : 6U;
    ULONG mmu  = (has_ctl && (id_pv_r32(PV_CPUCTL_TC) & 0x8000U)) ? prof : 0U;
    switch (type) {
        case IDHW_SYSTEM:   return 10; /* AmigaOS68k */
        case IDHW_CPU:      return prof;
        case IDHW_FPU:      return fpu;
        case IDHW_MMU:      return mmu;
        case IDHW_OSVER:    return (47U << 16) | 10U;
        case IDHW_EXECVER:  return g_sysbase ? (((ULONG)g_sysbase->lib_Version << 16) | g_sysbase->lib_Revision) : ((47U << 16) | 10U);
        case IDHW_WBVER:    return (47U << 16) | 3U;
        case IDHW_RAM:      return g_id_total ? g_id_total : (256U * 1024U * 1024U);
        case IDHW_FASTRAM:  return g_id_fast ? g_id_fast : (240U * 1024U * 1024U);
        case IDHW_GFXSYS:   return 4; /* Picasso96 / RTG */
        case IDHW_AUDIOSYS: return 2; /* AHI */
        case IDHW_TCPIP:    return 3; /* bsdsocket.library */
        case IDHW_CPUCLOCK: return 100U;
        default:            return 0;
    }
}

CONST_STRPTR c_IdHardware(ULONG type, const struct TagItem *tags) {
    ULONG v = c_IdHardwareNum(type, tags);
    switch (type) {
        case IDHW_SYSTEM:   return "AmigaOS68k UEFI";
        case IDHW_CPU:
            switch (v) {
                case 0: return "68000";
                case 1: return "68010";
                case 2: return "68020";
                case 3: return "68030";
                case 4: return "68040";
                default: return "68060";
            }
        case IDHW_FPU:
            switch (v) {
                case 0: return "None";
                case 1: return "68881";
                case 2: return "68882";
                case 4: return "68040FPU";
                default: return "68060FPU";
            }
        case IDHW_MMU:
            if (!v) return "None";
            return (v == 3) ? "68030MMU" : ((v == 4) ? "68040MMU" : "68060MMU");
        case IDHW_OSVER:    return "3.2 (47.10)";
        case IDHW_EXECVER:  return "47.10";
        case IDHW_WBVER:    return "47.3";
        case IDHW_RAM:      return "256 MiB";
        case IDHW_FASTRAM:  return "240 MiB";
        case IDHW_GFXSYS:   return "Picasso96 RTG";
        case IDHW_AUDIOSYS: return "AHI";
        case IDHW_TCPIP:    return "bsdsocket.library";
        case IDHW_CPUCLOCK: return "100 MHz (JIT)";
        default:            return "Unknown";
    }
}

LONG c_IdAlert(ULONG code, const struct TagItem *tags) {
    ULONG slen = am_tag_get(tags, IDTAG_StrLength, 50);
    const char *dead = (code & 0x80000000UL) ? "Dead-end" : "Recoverable";
    ULONG sub = (code >> 24) & 0x7FU;
    ULONG gen = (code >> 16) & 0xFFU;
    const char *sub_s = "Unknown";
    switch (sub) {
        case 1: sub_s = "exec.library"; break;
        case 2: sub_s = "graphics.library"; break;
        case 3: sub_s = "layers.library"; break;
        case 4: sub_s = "intuition.library"; break;
        case 5: sub_s = "math.library"; break;
        case 7: sub_s = "dos.library"; break;
        case 8: sub_s = "ramlib"; break;
        case 9: sub_s = "icon.library"; break;
        case 10: sub_s = "expansion.library"; break;
        case 11: sub_s = "diskfont.library"; break;
        case 16: sub_s = "audio.device"; break;
        case 17: sub_s = "console.device"; break;
        case 18: sub_s = "gameport.device"; break;
        case 19: sub_s = "keyboard.device"; break;
        case 20: sub_s = "trackdisk.device"; break;
        case 21: sub_s = "timer.device"; break;
        case 32: sub_s = "cia.resource"; break;
        case 33: sub_s = "disk.resource"; break;
        case 34: sub_s = "misc.resource"; break;
        default: break;
    }
    const char *gen_s = "Unknown";
    switch (gen) {
        case 1: gen_s = "Not enough memory"; break;
        case 2: gen_s = "MakeLibrary failed"; break;
        case 3: gen_s = "OpenLibrary failed"; break;
        case 4: gen_s = "OpenDevice failed"; break;
        case 5: gen_s = "OpenResource failed"; break;
        case 6: gen_s = "I/O error"; break;
        case 7: gen_s = "No signal"; break;
        case 8: gen_s = "Bad parameter"; break;
        case 9: gen_s = "CloseLibrary failed"; break;
        case 10: gen_s = "CloseDevice failed"; break;
        case 11: gen_s = "Process create failed"; break;
        default: break;
    }
    const char *spec_s = ((code & 0xFFFFU) == 5U && sub == 1U) ? "Corrupt memory list" :
                         ((code & 0xFFFFU) == 0U ? "General fault" : "Specific alert");
    id_copy_out((STRPTR)(uintptr_t)am_tag_get(tags, IDTAG_DeadStr, 0), dead, slen);
    id_copy_out((STRPTR)(uintptr_t)am_tag_get(tags, IDTAG_SubsysStr, 0), sub_s, slen);
    id_copy_out((STRPTR)(uintptr_t)am_tag_get(tags, IDTAG_GeneralStr, 0), gen_s, slen);
    id_copy_out((STRPTR)(uintptr_t)am_tag_get(tags, IDTAG_SpecStr, 0), spec_s, slen);
    return 0;
}

LONG c_IdFunction(CONST_STRPTR libname, LONG offset, const struct TagItem *tags) {
    if (!libname || !tags) return 1;
    ULONG slen = am_tag_get(tags, IDTAG_StrLength, 50);
    const char *fn = NULL;
    if (am_stricmp(libname, "exec.library") == 0) {
        switch (offset) {
            case -198: fn = "AllocMem"; break;     case -210: fn = "FreeMem"; break;
            case -216: fn = "AvailMem"; break;     case -294: fn = "FindTask"; break;
            case -318: fn = "Wait"; break;         case -324: fn = "Signal"; break;
            case -366: fn = "PutMsg"; break;       case -372: fn = "GetMsg"; break;
            case -378: fn = "ReplyMsg"; break;     case -414: fn = "CloseLibrary"; break;
            case -420: fn = "SetFunction"; break;  case -552: fn = "OpenLibrary"; break;
            case -666: fn = "CreateMsgPort"; break;case -672: fn = "DeleteMsgPort"; break;
            default: break;
        }
    } else if (am_stricmp(libname, "dos.library") == 0) {
        switch (offset) {
            case -30: fn = "Open"; break;          case -36: fn = "Close"; break;
            case -42: fn = "Read"; break;          case -48: fn = "Write"; break;
            case -72: fn = "DeleteFile"; break;    case -84: fn = "Lock"; break;
            case -90: fn = "UnLock"; break;        case -102: fn = "Examine"; break;
            case -108: fn = "ExNext"; break;       case -126: fn = "CurrentDir"; break;
            case -132: fn = "IoErr"; break;        case -222: fn = "Execute"; break;
            default: break;
        }
    } else if (am_stricmp(libname, "intuition.library") == 0) {
        switch (offset) {
            case -72: fn = "CloseWindow"; break;   case -510: fn = "LockPubScreen"; break;
            case -516: fn = "UnlockPubScreen"; break; case -588: fn = "EasyRequestArgs"; break;
            case -606: fn = "OpenWindowTagList"; break; case -636: fn = "NewObjectA"; break;
            case -642: fn = "DisposeObject"; break;case -678: fn = "MakeClass"; break;
            case -714: fn = "FreeClass"; break;    case -810: fn = "DoGadgetMethodA"; break;
            default: break;
        }
    } else if (am_stricmp(libname, "graphics.library") == 0) {
        switch (offset) {
            case -60: fn = "Text"; break;          case -198: fn = "InitRastPort"; break;
            case -240: fn = "Move"; break;         case -246: fn = "Draw"; break;
            case -306: fn = "RectFill"; break;     case -342: fn = "SetAPen"; break;
            case -918: fn = "AllocBitMap"; break;  case -924: fn = "FreeBitMap"; break;
            default: break;
        }
    }
    if (!fn) return 1;
    id_copy_out((STRPTR)(uintptr_t)am_tag_get(tags, IDTAG_FuncNameStr, 0), fn, slen);
    return 0;
}

ULONG c_IdFormatString(CONST_STRPTR fmt, STRPTR buf, ULONG len, const struct TagItem *tags) {
    (void)tags;
    if (!fmt || !buf || !len) return 0;
    ULONG di = 0;
    for (ULONG si = 0; fmt[si] && di + 1 < len; si++) {
        if (fmt[si] == '$' && fmt[si + 1] == 'C') {
            const char *s = c_IdHardware(IDHW_CPU, NULL);
            while (*s && di + 1 < len) buf[di++] = *s++;
            si++;
        } else if (fmt[si] == '$' && fmt[si + 1] == 'F') {
            const char *s = c_IdHardware(IDHW_FPU, NULL);
            while (*s && di + 1 < len) buf[di++] = *s++;
            si++;
        } else if (fmt[si] == '$' && fmt[si + 1] == 'M') {
            const char *s = c_IdHardware(IDHW_MMU, NULL);
            while (*s && di + 1 < len) buf[di++] = *s++;
            si++;
        } else {
            buf[di++] = fmt[si];
        }
    }
    buf[di] = '\0';
    return di;
}

ULONG c_IdEstimateFormatSize(CONST_STRPTR fmt, const struct TagItem *tags) {
    (void)tags;
    return am_strlen(fmt) + 128;
}

AMINET_LIB_BASE_STUBS(id, id_init)
LVO_FN1(_id_expansion, c_IdExpansion,          "%a0")
LVO_FN2(_id_hardware,  c_IdHardware,           "%d0", "%a0")
LVO_FN2(_id_alert,     c_IdAlert,              "%d0", "%a0")
LVO_FN3(_id_function,  c_IdFunction,           "%a0", "%d0", "%a1")
LVO_FN2(_id_hwnum,     c_IdHardwareNum,        "%d0", "%a0")
LVO_FN0(_id_hwupd,     c_IdHardwareUpdate)
LVO_FN4(_id_fmtstr,    c_IdFormatString,       "%a0", "%a1", "%d0", "%a2")
LVO_FN2(_id_estfmt,    c_IdEstimateFormatSize, "%a0", "%a1")

static const ULONG g_id_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_id_open_entry, (ULONG)_id_close_entry, (ULONG)_id_expunge_entry, (ULONG)_id_extfunc_entry,
    (ULONG)_id_expansion, /* -30 */
    (ULONG)_id_hardware,  /* -36 */
    (ULONG)_id_alert,     /* -42 */
    (ULONG)_id_function,  /* -48 */
    (ULONG)_id_hwnum,     /* -54 */
    (ULONG)_id_hwupd,     /* -60 */
    (ULONG)_id_fmtstr,    /* -66 */
    (ULONG)_id_estfmt,    /* -72 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(id, "identify.library", "identify 43.1 (Clean-Room)", 43)
