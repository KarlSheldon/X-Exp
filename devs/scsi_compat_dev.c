/* Parameterized clean-room Aminet SCSI/IDE/ATAPI/CF/Floppy proxy .device driver.
 * Compiled into on-disk 68k Hunk .device binaries in SYS:Devs/ (0 B ROM cost).
 * Forwards real commands to ROM-resident scsi.device / cd.device / ahci.device / trackdisk.device
 * using an internal sub_io so caller io_Device / io_Unit are never clobbered.
 */
#include "amiga_dev_common.h"

#define SC_STR_(x) #x
#define SC_STR(x)  SC_STR_(x)

#ifndef SCSI_BASE_NAME
#define SCSI_BASE_NAME ide
#endif
#ifndef SCSI_BACKEND
#define SCSI_BACKEND scsi.device
#endif
#ifndef SCSI_NSD_TYPE
#define SCSI_NSD_TYPE NSDEVTYPE_TRACKDISK
#endif

#define SCSI_BACKEND_STR SC_STR(SCSI_BACKEND)
#define SC_DEV_NAME SC_STR(SCSI_BASE_NAME) ".device"
#define SC_DEV_ID   SC_STR(SCSI_BASE_NAME) " 45.1 (AmI x64 " SCSI_BACKEND_STR " Compat)"
#define SC_UNITS    8U

typedef struct {
    struct Unit unit;
    ULONG unit_num;
    ULONG backend_open;
    UBYTE backend_io[96];
} sc_unit_t;

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    sc_unit_t       units[SC_UNITS];
} sc_base_t;

static const UWORD g_sc_cmds[] __attribute__((section(".rodata"))) = {
    CMD_RESET, CMD_READ, CMD_WRITE, CMD_UPDATE, CMD_CLEAR, CMD_FLUSH,
    TD_MOTOR, TD_SEEK, TD_FORMAT, TD_REMOVE, TD_CHANGENUM, TD_CHANGESTATE,
    TD_PROTSTATUS, TD_GETDRIVETYPE, TD_GETNUMTRACKS, TD_GETGEOMETRY, TD_EJECT,
    TD_READ64, TD_WRITE64, TD_SEEK64, TD_FORMAT64, HD_SCSICMD,
    NSCMD_TD_READ64, NSCMD_TD_WRITE64, NSCMD_TD_SEEK64, NSCMD_TD_FORMAT64,
    NSCMD_DEVICEQUERY, 0
};

static sc_unit_t *sc_unit_from_ior(sc_base_t *b, const struct IORequest *ior) {
    if (!ior || !ior->io_Unit) return NULL;
    for (ULONG i = 0; i < SC_UNITS; i++) {
        if ((APTR)ior->io_Unit == (APTR)&b->units[i]) return &b->units[i];
    }
    return NULL;
}

struct Device *sc_init(struct Device *dev, BPTR seglist, struct Library *sysbase) {
    (void)seglist;
    sc_base_t *b = (sc_base_t *)dev;
    b->sysbase = sysbase;
    for (ULONG i = 0; i < SC_UNITS; i++) {
        memset(&b->units[i], 0, sizeof(sc_unit_t));
        dev_init_unit(&b->units[i].unit, dev->dd_Library.lib_Node.ln_Name);
        b->units[i].unit_num = i;
    }
    dev->dd_Library.lib_Version = 45;
    dev->dd_Library.lib_Revision = 1;
    return dev;
}

LONG sc_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    sc_base_t *b = (sc_base_t *)dev;
    if (!ior || unit >= SC_UNITS) {
        if (ior) ior->io_Error = (BYTE)IOERR_OPENFAIL;
        return IOERR_OPENFAIL;
    }
    sc_unit_t *u = &b->units[unit];
    if (!u->backend_open) {
        struct IORequest *bio = (struct IORequest *)u->backend_io;
        memset(bio, 0, sizeof(u->backend_io));
        bio->io_Message.mn_Length = sizeof(u->backend_io);
        LONG rc = dev_exec_OpenDevice(b->sysbase, SCSI_BACKEND_STR, unit, bio, flags);
        if (rc != 0 && unit > 0U) {
            memset(bio, 0, sizeof(u->backend_io));
            bio->io_Message.mn_Length = sizeof(u->backend_io);
            rc = dev_exec_OpenDevice(b->sysbase, SCSI_BACKEND_STR, 0U, bio, flags);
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
    return 0;
}

LONG sc_close(struct Device *dev, struct IORequest *ior) {
    sc_base_t *b = (sc_base_t *)dev;
    sc_unit_t *u = sc_unit_from_ior(b, ior);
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

void sc_beginio(struct Device *dev, struct IORequest *ior) {
    sc_base_t *b = (sc_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    sc_unit_t *u = sc_unit_from_ior(b, ior);
    if (!u) u = &b->units[0];

    ior->io_Error = 0;
    if (ior->io_Command == NSCMD_DEVICEQUERY) {
        dev_fill_nsd_query(io, SCSI_NSD_TYPE, g_sc_cmds);
    } else if (!u->backend_open) {
        ior->io_Error = (BYTE)IOERR_OPENFAIL;
    } else {
        struct IOStdReq sub;
        struct IOStdReq *bio = (struct IOStdReq *)u->backend_io;
        memset(&sub, 0, sizeof(sub));
        sub.io_Message.mn_Length = sizeof(sub);
        sub.io_Device = bio->io_Device;
        sub.io_Unit   = bio->io_Unit;
        sub.io_Command = io->io_Command;
        sub.io_Flags   = (UBYTE)(io->io_Flags | IOF_QUICK);
        sub.io_Actual  = io->io_Actual; /* preserves TD64/NSD64 high 32-bit offset */
        sub.io_Length  = io->io_Length;
        sub.io_Data    = io->io_Data;
        sub.io_Offset  = io->io_Offset;
        LONG rc = dev_exec_DoIO(b->sysbase, (struct IORequest *)&sub);
        io->io_Actual = sub.io_Actual;
        io->io_Error  = sub.io_Error ? sub.io_Error : (BYTE)rc;
    }
    dev_reply_if_async(b->sysbase, ior);
}

LONG sc_abortio(struct Device *dev, struct IORequest *ior) {
    (void)dev;
    if (ior) ior->io_Error = (BYTE)IOERR_ABORTED;
    return 0;
}

AMIGA_DEV_BASE_STUBS(sc, sc_init, sc_open, sc_close, sc_beginio, sc_abortio)
AMIGA_DEV_ROMTAG(sc, SC_DEV_NAME, SC_DEV_ID, 45, sizeof(sc_base_t))
