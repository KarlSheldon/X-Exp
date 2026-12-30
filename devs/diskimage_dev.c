/* Parameterized clean-room Aminet virtual/recoverable block .device driver.
 * Compiled into on-disk 68k Hunk .device binaries in SYS:Devs/ (0 B ROM cost).
 *   diskimage.device, fmsdisk.device, adf.device (DI_IS_RAMDISK=0)
 *   statram.device, vdisk.device                 (DI_IS_RAMDISK=1)
 */
#include "amiga_dev_common.h"

#define DI_STR_(x) #x
#define DI_STR(x)  DI_STR_(x)

#ifndef DI_BASE_NAME
#define DI_BASE_NAME diskimage
#endif
#ifndef DI_IS_RAMDISK
#define DI_IS_RAMDISK 0
#endif

#define DI_DEV_NAME DI_STR(DI_BASE_NAME) ".device"
#if DI_IS_RAMDISK
#define DI_DEV_ID   DI_STR(DI_BASE_NAME) " 45.1 (AmI x64 Recoverable RAM Disk)"
#define DI_DEFAULT_SIZE (131072U) /* 256 sectors * 512 B */
#else
#define DI_DEV_ID   DI_STR(DI_BASE_NAME) " 45.1 (AmI x64 Virtual Disk Image)"
#define DI_DEFAULT_SIZE (65536U)  /* 128 sectors * 512 B */
#endif

#define DI_UNITS    4U
#define DI_MOUNT    0x8010U
#define DI_EJECT    0x8011U

typedef struct {
    struct Unit unit;
    ULONG unit_num;
    ULONG change_cnt;
    ULONG motor_on;
    UBYTE *ram_buf;
    ULONG ram_size;
    ULONG file_size;
    char  file_path[128];
} di_unit_t;

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    di_unit_t       units[DI_UNITS];
} di_base_t;

static const UWORD g_di_cmds[] __attribute__((section(".rodata"))) = {
    CMD_RESET, CMD_READ, CMD_WRITE, CMD_UPDATE, CMD_CLEAR, CMD_FLUSH,
    TD_MOTOR, TD_SEEK, TD_FORMAT, TD_REMOVE, TD_CHANGENUM, TD_CHANGESTATE,
    TD_PROTSTATUS, TD_GETDRIVETYPE, TD_GETNUMTRACKS, TD_GETGEOMETRY, TD_EJECT,
    TD_READ64, TD_WRITE64, TD_SEEK64, TD_FORMAT64,
    NSCMD_TD_READ64, NSCMD_TD_WRITE64, NSCMD_TD_SEEK64, NSCMD_TD_FORMAT64,
    DI_MOUNT, DI_EJECT, NSCMD_DEVICEQUERY, 0
};

static int di_is_64_cmd(UWORD cmd) {
    return (cmd == TD_READ64 || cmd == TD_WRITE64 || cmd == TD_SEEK64 || cmd == TD_FORMAT64 ||
            cmd == NSCMD_TD_READ64 || cmd == NSCMD_TD_WRITE64 ||
            cmd == NSCMD_TD_SEEK64 || cmd == NSCMD_TD_FORMAT64);
}

static int di_is_write_cmd(UWORD cmd) {
    return (cmd == CMD_WRITE || cmd == TD_FORMAT || cmd == TD_WRITE64 ||
            cmd == TD_FORMAT64 || cmd == NSCMD_TD_WRITE64 || cmd == NSCMD_TD_FORMAT64);
}

static int di_is_read_cmd(UWORD cmd) {
    return (cmd == CMD_READ || cmd == TD_READ64 || cmd == NSCMD_TD_READ64);
}

static int di_is_seek_cmd(UWORD cmd) {
    return (cmd == TD_SEEK || cmd == TD_SEEK64 || cmd == NSCMD_TD_SEEK64);
}

static di_unit_t *di_unit_from_ior(di_base_t *b, const struct IORequest *ior) {
    if (!ior || !ior->io_Unit) return NULL;
    for (ULONG i = 0; i < DI_UNITS; i++) {
        if ((APTR)ior->io_Unit == (APTR)&b->units[i]) return &b->units[i];
    }
    return NULL;
}

static LONG di_probe_file(di_base_t *b, di_unit_t *u, const char *path) {
    struct Library *dos = dev_exec_OpenLibrary(b->sysbase, "dos.library", 0);
    if (!dos) return IOERR_OPENFAIL;
    BPTR fh = dev_dos_Open(dos, path, DEV_MODE_OLDFILE);
    if (!fh) {
        dev_exec_CloseLibrary(b->sysbase, dos);
        return IOERR_OPENFAIL;
    }
    (void)dev_dos_Seek(dos, fh, 0, DEV_OFFSET_END);
    LONG end_pos = dev_dos_Seek(dos, fh, 0, DEV_OFFSET_BEGINNING);
    dev_dos_Close(dos, fh);
    dev_exec_CloseLibrary(b->sysbase, dos);
    if (end_pos <= 0) return IOERR_BADLENGTH;
    dev_strncpy(u->file_path, path, sizeof(u->file_path));
    u->file_size = (ULONG)end_pos;
    u->change_cnt++;
    return 0;
}

static LONG di_ensure_backing(di_base_t *b, di_unit_t *u) {
    if (u->file_path[0]) return 0;
    if (u->ram_buf) return 0;
    u->ram_buf = (UBYTE *)dev_exec_AllocMem(b->sysbase, DI_DEFAULT_SIZE, MEMF_PUBLIC | MEMF_CLEAR);
    if (!u->ram_buf) return IOERR_OPENFAIL;
    u->ram_size = DI_DEFAULT_SIZE;
    return 0;
}

static void di_build_cfg_path(ULONG unit, char *out, ULONG out_sz) {
    char *p = out;
    char *end = out + out_sz;
    p = dev_append_str(p, end, "ENV:Sys/");
    p = dev_append_str(p, end, DI_STR(DI_BASE_NAME));
    p = dev_append_str(p, end, "_unit");
    p = dev_append_u32(p, end, unit);
    (void)dev_append_str(p, end, ".cfg");
}

struct Device *di_init(struct Device *dev, BPTR seglist, struct Library *sysbase) {
    (void)seglist;
    di_base_t *b = (di_base_t *)dev;
    b->sysbase = sysbase;
    for (ULONG i = 0; i < DI_UNITS; i++) {
        di_unit_t *u = &b->units[i];
        memset(u, 0, sizeof(*u));
        dev_init_unit(&u->unit, dev->dd_Library.lib_Node.ln_Name);
        u->unit_num = i;
        u->change_cnt = 1U;
    }
    dev->dd_Library.lib_Version = 45;
    dev->dd_Library.lib_Revision = 1;
    return dev;
}

LONG di_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    (void)flags;
    di_base_t *b = (di_base_t *)dev;
    if (!ior || unit >= DI_UNITS) {
        if (ior) ior->io_Error = (BYTE)IOERR_OPENFAIL;
        return IOERR_OPENFAIL;
    }
    di_unit_t *u = &b->units[unit];
    if (!u->file_path[0] && !u->ram_buf) {
        char cfg_path[80];
        char img_path[128];
        di_build_cfg_path(unit, cfg_path, sizeof(cfg_path));
        if (dev_read_env_str(b->sysbase, cfg_path, img_path, sizeof(img_path)) > 0) {
            (void)di_probe_file(b, u, img_path);
        }
    }
    if (di_ensure_backing(b, u) != 0) {
        ior->io_Error = (BYTE)IOERR_OPENFAIL;
        return IOERR_OPENFAIL;
    }
    u->unit.unit_OpenCnt++;
    dev->dd_Library.lib_OpenCnt++;
    ior->io_Device = dev;
    ior->io_Unit = &u->unit;
    ior->io_Error = 0;
    return 0;
}

LONG di_close(struct Device *dev, struct IORequest *ior) {
    di_base_t *b = (di_base_t *)dev;
    di_unit_t *u = di_unit_from_ior(b, ior);
    if (u && u->unit.unit_OpenCnt > 0U) u->unit.unit_OpenCnt--;
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    /* Retain RAM backing across close/reopen so statram/vdisk/virtual disks persist data. */
    return 0;
}

static void di_fill_geometry(struct IOStdReq *io, ULONG total_bytes) {
    if (!io->io_Data || io->io_Length < 32U) {
        io->io_Error = (BYTE)IOERR_BADLENGTH;
        return;
    }
    UBYTE *g = (UBYTE *)io->io_Data;
    ULONG tot_sec = total_bytes >> 9;
    ULONG spt = 11U;
    ULONG cyls = tot_sec / spt;
    if (cyls == 0U) cyls = 1U;
    memset(g, 0, 32);
    dev_wr32be(g + 0,  512U);         /* dg_SectorSize */
    dev_wr32be(g + 4,  tot_sec);      /* dg_TotalSectors */
    dev_wr32be(g + 8,  cyls);         /* dg_Cylinders */
    dev_wr32be(g + 12, spt);          /* dg_CylSectors */
    dev_wr32be(g + 16, 1U);           /* dg_Heads */
    dev_wr32be(g + 20, spt);          /* dg_TrackSectors */
    dev_wr32be(g + 24, MEMF_PUBLIC);  /* dg_BufMemType */
    g[28] = 0U;                       /* DG_DIRECT_ACCESS */
    g[29] = DI_IS_RAMDISK ? 0U : 1U;  /* DGF_REMOVABLE */
    io->io_Actual = 32U;
}

static void di_file_rw(di_base_t *b, di_unit_t *u, struct IOStdReq *io,
                       int is_write, ULONG off, ULONG len) {
    struct Library *dos = dev_exec_OpenLibrary(b->sysbase, "dos.library", 0);
    if (!dos) { io->io_Error = (BYTE)IOERR_OPENFAIL; return; }
    BPTR fh = dev_dos_Open(dos, u->file_path, is_write ? DEV_MODE_READWRITE : DEV_MODE_OLDFILE);
    if (!fh) {
        dev_exec_CloseLibrary(b->sysbase, dos);
        io->io_Error = (BYTE)IOERR_OPENFAIL;
        return;
    }
    (void)dev_dos_Seek(dos, fh, (LONG)off, DEV_OFFSET_BEGINNING);
    LONG done = is_write ? dev_dos_Write(dos, fh, io->io_Data, (LONG)len)
                         : dev_dos_Read(dos, fh, io->io_Data, (LONG)len);
    dev_dos_Close(dos, fh);
    dev_exec_CloseLibrary(b->sysbase, dos);
    if (done < 0) {
        io->io_Error = (BYTE)IOERR_ABORTED;
        io->io_Actual = 0U;
    } else {
        io->io_Actual = (ULONG)done;
    }
}

void di_beginio(struct Device *dev, struct IORequest *ior) {
    di_base_t *b = (di_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    di_unit_t *u = di_unit_from_ior(b, ior);
    if (!u) u = &b->units[0];
    UWORD cmd = ior->io_Command;
    ULONG off_hi = di_is_64_cmd(cmd) ? io->io_Actual : 0U;
    ULONG off_lo = io->io_Offset;
    ULONG tot_sz = u->file_path[0] ? u->file_size : u->ram_size;

    ior->io_Error = 0;
    if (cmd == NSCMD_DEVICEQUERY) {
        dev_fill_nsd_query(io, NSDEVTYPE_TRACKDISK, g_di_cmds);
    } else if (cmd == CMD_RESET || cmd == CMD_UPDATE || cmd == CMD_CLEAR ||
               cmd == CMD_FLUSH || cmd == TD_REMOVE) {
        io->io_Actual = 0U;
    } else if (cmd == TD_MOTOR) {
        ULONG prev = u->motor_on;
        u->motor_on = io->io_Length ? 1U : 0U;
        io->io_Actual = prev;
    } else if (cmd == TD_CHANGENUM) {
        io->io_Actual = u->change_cnt;
    } else if (cmd == TD_CHANGESTATE) {
        io->io_Actual = (u->file_path[0] || u->ram_buf) ? 0U : 1U;
    } else if (cmd == TD_PROTSTATUS) {
        io->io_Actual = 0U;
    } else if (cmd == TD_GETDRIVETYPE) {
        io->io_Actual = 1U; /* DRIVE3_5 */
    } else if (cmd == TD_GETNUMTRACKS) {
        io->io_Actual = 80U;
    } else if (cmd == TD_GETGEOMETRY) {
        di_fill_geometry(io, tot_sz);
    } else if (cmd == DI_MOUNT) {
        if (!io->io_Data) {
            ior->io_Error = (BYTE)IOERR_BADADDRESS;
        } else {
            LONG rc = di_probe_file(b, u, (const char *)io->io_Data);
            ior->io_Error = (BYTE)rc;
            io->io_Actual = (rc == 0) ? u->file_size : 0U;
        }
    } else if (cmd == DI_EJECT || cmd == TD_EJECT) {
        u->file_path[0] = '\0';
        u->file_size = 0U;
        u->change_cnt++;
        io->io_Actual = 0U;
    } else if (di_is_seek_cmd(cmd)) {
        if (off_hi != 0U || off_lo > tot_sz) {
            ior->io_Error = (BYTE)IOERR_BADLENGTH;
        } else {
            io->io_Actual = 0U;
        }
    } else if (di_is_read_cmd(cmd) || di_is_write_cmd(cmd)) {
        int is_wr = di_is_write_cmd(cmd);
        if (!io->io_Data) {
            ior->io_Error = (BYTE)IOERR_BADADDRESS;
            io->io_Actual = 0U;
        } else if (off_hi != 0U || off_lo > tot_sz || io->io_Length > tot_sz - off_lo) {
            ior->io_Error = (BYTE)IOERR_BADLENGTH;
            io->io_Actual = 0U;
        } else if (io->io_Length == 0U) {
            io->io_Actual = 0U;
        } else if (u->file_path[0]) {
            di_file_rw(b, u, io, is_wr, off_lo, io->io_Length);
        } else {
            if (is_wr) memcpy(u->ram_buf + off_lo, io->io_Data, io->io_Length);
            else       memcpy(io->io_Data, u->ram_buf + off_lo, io->io_Length);
            io->io_Actual = io->io_Length;
        }
    } else {
        ior->io_Error = (BYTE)IOERR_NOCMD;
    }
    dev_reply_if_async(b->sysbase, ior);
}

LONG di_abortio(struct Device *dev, struct IORequest *ior) {
    (void)dev;
    if (ior) ior->io_Error = (BYTE)IOERR_ABORTED;
    return 0;
}

AMIGA_DEV_BASE_STUBS(di, di_init, di_open, di_close, di_beginio, di_abortio)
AMIGA_DEV_ROMTAG(di, DI_DEV_NAME, DI_DEV_ID, 45, sizeof(di_base_t))
