/* Parameterized clean-room Aminet parallel/network-printer proxy .device driver.
 * Compiled into on-disk 68k Hunk .device binaries in SYS:Devs/ (0 B ROM cost).
 *   pciparallel.device, pit.device, fastpar.device -> parallel.device (NSDEVTYPE_PARALLEL)
 *   netprinter.device                              -> lpr.device      (NSDEVTYPE_PRINTER)
 */
#include "amiga_dev_common.h"

#define PR_STR_(x) #x
#define PR_STR(x)  PR_STR_(x)

#ifndef PAR_BASE_NAME
#define PAR_BASE_NAME pciparallel
#endif
#ifndef PAR_BACKEND
#define PAR_BACKEND parallel.device
#endif
#ifndef PAR_NSD_TYPE
#define PAR_NSD_TYPE NSDEVTYPE_PARALLEL
#endif

#define PAR_BACKEND_STR PR_STR(PAR_BACKEND)
#define PR_DEV_NAME PR_STR(PAR_BASE_NAME) ".device"
#define PR_DEV_ID   PR_STR(PAR_BASE_NAME) " 45.1 (AmI x64 " PAR_BACKEND_STR " Compat)"
#define PR_UNITS    4U

typedef struct {
    struct Unit unit;
    ULONG unit_num;
    ULONG backend_open;
    UBYTE backend_io[96];
} pr_unit_t;

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    pr_unit_t       units[PR_UNITS];
} pr_base_t;

static const UWORD g_pr_cmds[] __attribute__((section(".rodata"))) = {
    CMD_RESET, CMD_READ, CMD_WRITE, CMD_FLUSH, CMD_CLEAR,
    PDCMD_QUERY, PDCMD_SETPARAMS, NSCMD_DEVICEQUERY, 0
};

static pr_unit_t *pr_unit_from_ior(pr_base_t *b, const struct IORequest *ior) {
    if (!ior || !ior->io_Unit) return NULL;
    for (ULONG i = 0; i < PR_UNITS; i++) {
        if ((APTR)ior->io_Unit == (APTR)&b->units[i]) return &b->units[i];
    }
    return NULL;
}

struct Device *pr_init(struct Device *dev, BPTR seglist, struct Library *sysbase) {
    (void)seglist;
    pr_base_t *b = (pr_base_t *)dev;
    b->sysbase = sysbase;
    for (ULONG i = 0; i < PR_UNITS; i++) {
        memset(&b->units[i], 0, sizeof(pr_unit_t));
        dev_init_unit(&b->units[i].unit, dev->dd_Library.lib_Node.ln_Name);
        b->units[i].unit_num = i;
    }
    dev->dd_Library.lib_Version = 45;
    dev->dd_Library.lib_Revision = 1;
    return dev;
}

LONG pr_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    pr_base_t *b = (pr_base_t *)dev;
    if (!ior || unit >= PR_UNITS) {
        if (ior) ior->io_Error = (BYTE)IOERR_OPENFAIL;
        return IOERR_OPENFAIL;
    }
    pr_unit_t *u = &b->units[unit];
    if (!u->backend_open) {
        struct IORequest *bio = (struct IORequest *)u->backend_io;
        memset(bio, 0, sizeof(u->backend_io));
        bio->io_Message.mn_Length = sizeof(u->backend_io);
        LONG rc = dev_exec_OpenDevice(b->sysbase, PAR_BACKEND_STR, unit, bio, flags);
        if (rc != 0 && unit > 0U) {
            memset(bio, 0, sizeof(u->backend_io));
            bio->io_Message.mn_Length = sizeof(u->backend_io);
            rc = dev_exec_OpenDevice(b->sysbase, PAR_BACKEND_STR, 0U, bio, flags);
        }
        if (rc != 0) {
            ior->io_Error = (BYTE)rc;
            return rc;
        }
        u->backend_open = 1U;
    }
    u->unit.unit_OpenCnt++;
    dev->dd_Library.lib_OpenCnt++;
    ior->io_Device = dev;
    ior->io_Unit = &u->unit;
    ior->io_Error = 0;
    dev_init_par_defaults(ior, flags);
    return 0;
}

LONG pr_close(struct Device *dev, struct IORequest *ior) {
    pr_base_t *b = (pr_base_t *)dev;
    pr_unit_t *u = pr_unit_from_ior(b, ior);
    if (u) {
        if (u->unit.unit_OpenCnt > 0U) u->unit.unit_OpenCnt--;
        if (u->unit.unit_OpenCnt == 0U && u->backend_open) {
            dev_exec_CloseDevice(b->sysbase, (struct IORequest *)u->backend_io);
            u->backend_open = 0U;
        }
    }
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    return 0;
}

void pr_beginio(struct Device *dev, struct IORequest *ior) {
    pr_base_t *b = (pr_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    pr_unit_t *u = pr_unit_from_ior(b, ior);
    if (!u) u = &b->units[0];

    ior->io_Error = 0;
    if (ior->io_Command == NSCMD_DEVICEQUERY) {
        dev_fill_nsd_query(io, PAR_NSD_TYPE, g_pr_cmds);
    } else if (PAR_NSD_TYPE == NSDEVTYPE_PRINTER &&
               (ior->io_Command == PDCMD_QUERY || ior->io_Command == PDCMD_SETPARAMS)) {
        if (ior->io_Command == PDCMD_QUERY && io->io_Message.mn_Length >= 54U) {
            ((UBYTE *)io)[52] = 0U; /* online / selected, no error bits */
        }
        io->io_Actual = 0U;
        io->io_Error = 0;
    } else if (!u->backend_open) {
        ior->io_Error = (BYTE)IOERR_OPENFAIL;
    } else {
        UBYTE sub_raw[96];
        struct IOStdReq *sub = (struct IOStdReq *)sub_raw;
        struct IOStdReq *bio = (struct IOStdReq *)u->backend_io;
        ULONG copy_len = io->io_Message.mn_Length;
        if (copy_len < sizeof(struct IOStdReq)) copy_len = sizeof(struct IOStdReq);
        if (copy_len > sizeof(sub_raw)) copy_len = sizeof(sub_raw);
        memset(sub_raw, 0, sizeof(sub_raw));
        memcpy(sub_raw, io, copy_len);
        sub->io_Message.mn_Length = (UWORD)copy_len;
        sub->io_Device = bio->io_Device;
        sub->io_Unit   = bio->io_Unit;
        sub->io_Flags  = (UBYTE)(io->io_Flags | IOF_QUICK);
        LONG rc = dev_exec_DoIO(b->sysbase, (struct IORequest *)sub);
        io->io_Actual = sub->io_Actual;
        if (io->io_Command == PDCMD_QUERY && copy_len >= 54U) {
            ((UBYTE *)io)[52] = sub_raw[52];
            ((UBYTE *)io)[53] = sub_raw[53];
        }
        io->io_Error = sub->io_Error ? sub->io_Error : (BYTE)rc;
    }
    dev_reply_if_async(b->sysbase, ior);
}

LONG pr_abortio(struct Device *dev, struct IORequest *ior) {
    (void)dev;
    if (ior) ior->io_Error = (BYTE)IOERR_ABORTED;
    return 0;
}

AMIGA_DEV_BASE_STUBS(pr, pr_init, pr_open, pr_close, pr_beginio, pr_abortio)
AMIGA_DEV_ROMTAG(pr, PR_DEV_NAME, PR_DEV_ID, 45, sizeof(pr_base_t))
