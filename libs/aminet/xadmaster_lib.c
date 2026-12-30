/* Clean-room xadmaster.library v13.1 (on-disk Amiga Hunk shared library).
 * Exact public xadmaster_lib.fd ABI (25 LVOs: -30..-174).
 * Built-in clean-room ZIP (Store/Deflate), TAR (ustar), GZIP, and LHA (-lh0-) clients.
 * 0 B ROM cost — staged into SYS:Libs/xadmaster.library.
 */
#include "zlib_core.h"

#define XAD_INSIZE        (TAG_USER + 1U)
#define XAD_INFILENAME    (TAG_USER + 2U)
#define XAD_INFILEHANDLE  (TAG_USER + 3U)
#define XAD_INMEMORY      (TAG_USER + 4U)
#define XAD_OUTSIZE       (TAG_USER + 10U)
#define XAD_OUTFILENAME   (TAG_USER + 11U)
#define XAD_OUTFILEHANDLE (TAG_USER + 12U)
#define XAD_OUTMEMORY     (TAG_USER + 13U)
#define XAD_OBJNAMESIZE   (TAG_USER + 20U)
#define XAD_ENTRYNUMBER   (TAG_USER + 52U)

#define XADOBJ_ARCHIVEINFO 1UL
#define XADOBJ_FILEINFO    2UL
#define XADOBJ_DISKINFO    3UL
#define XADOBJ_HOOKPARAM   4UL
#define XADOBJ_MEMBLOCK    0x0100UL

#define XADERR_OK           0L
#define XADERR_UNKNOWN      1L
#define XADERR_BADPARAMS    4L
#define XADERR_NOMEMORY     5L
#define XADERR_ILLEGALDATA  6L
#define XADERR_NOTSUPPORTED 7L
#define XADERR_FILETYPE     10L
#define XADERR_OPENFILE     11L

#define XAD_CLIENT_ZIP  1UL
#define XAD_CLIENT_TAR  2UL
#define XAD_CLIENT_GZIP 3UL
#define XAD_CLIENT_LHA  4UL

struct xadDate {
    ULONG xd_Micros;
    LONG  xd_Year;
    UBYTE xd_Month;
    UBYTE xd_WeekDay;
    UBYTE xd_Day;
    UBYTE xd_Hour;
    UBYTE xd_Minute;
    UBYTE xd_Second;
};

struct xadFileInfo {
    struct xadFileInfo *xfi_Next;
    ULONG  xfi_EntryNumber;
    STRPTR xfi_EntryInfo;
    APTR   xfi_PrivateInfo;
    ULONG  xfi_Flags;
    STRPTR xfi_FileName;
    STRPTR xfi_Comment;
    ULONG  xfi_Protection;
    ULONG  xfi_OwnerUID;
    ULONG  xfi_OwnerGID;
    STRPTR xfi_UserName;
    STRPTR xfi_GroupName;
    ULONG  xfi_Size;
    ULONG  xfi_GroupCrSize;
    ULONG  xfi_CrunchSize;
    STRPTR xfi_LinkName;
    struct xadDate xfi_Date;
    UWORD  xfi_Generation;
    ULONG  xfi_DataPos;
    APTR   xfi_MacFork;
    UWORD  xfi_UnixProtect;
    UBYTE  xfi_DosProtect;
    UBYTE  xfi_FileType;
    APTR   xfi_Special;
};

struct xadClient {
    struct xadClient *xc_Next;
    UWORD  xc_Version;
    UWORD  xc_MasterVersion;
    UWORD  xc_ClientVersion;
    UWORD  xc_ClientRevision;
    ULONG  xc_RecogSize;
    ULONG  xc_Flags;
    ULONG  xc_Identifier;
    STRPTR xc_ArchiverName;
    APTR   xc_RecogData;
    APTR   xc_GetInfo;
    APTR   xc_UnArchive;
    APTR   xc_Free;
};

struct xadArchiveInfo {
    struct xadClient *xai_Client;
    APTR   xai_PrivateClient;
    STRPTR xai_Password;
    ULONG  xai_Flags;
    ULONG  xai_LowCyl;
    ULONG  xai_HighCyl;
    ULONG  xai_InPos;
    ULONG  xai_InSize;
    ULONG  xai_OutPos;
    ULONG  xai_OutSize;
    struct xadFileInfo *xai_FileInfo;
    APTR   xai_DiskInfo;
    struct xadFileInfo *xai_CurFile;
    APTR   xai_CurDisk;
    LONG   xai_LastError;
    ULONG *xai_MultiVolume;
    APTR   xai_SkipInfo;
    APTR   xai_ImageInfo;
    STRPTR xai_InName;
};

typedef struct {
    const UBYTE *mem;
    ULONG len;
    int   owns;
} xad_priv_t;

static struct Library *g_dos = NULL;
static struct xadClient g_clients[4];

static ULONG rd16le(const UBYTE *p) { return (ULONG)p[0] | ((ULONG)p[1] << 8); }
static ULONG rd32le(const UBYTE *p) { return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24); }

struct Library *xad_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 13;
    lib->lib_Revision = 1;
    g_dos = am_OpenLibrary("dos.library", 36);
    memset(g_clients, 0, sizeof(g_clients));
    g_clients[0].xc_Next = &g_clients[1]; g_clients[0].xc_Version = 1; g_clients[0].xc_MasterVersion = 1;
    g_clients[0].xc_RecogSize = 4; g_clients[0].xc_Identifier = XAD_CLIENT_ZIP; g_clients[0].xc_ArchiverName = "ZIP";
    g_clients[1].xc_Next = &g_clients[2]; g_clients[1].xc_Version = 1; g_clients[1].xc_MasterVersion = 1;
    g_clients[1].xc_RecogSize = 512; g_clients[1].xc_Identifier = XAD_CLIENT_TAR; g_clients[1].xc_ArchiverName = "TAR";
    g_clients[2].xc_Next = &g_clients[3]; g_clients[2].xc_Version = 1; g_clients[2].xc_MasterVersion = 1;
    g_clients[2].xc_RecogSize = 10; g_clients[2].xc_Identifier = XAD_CLIENT_GZIP; g_clients[2].xc_ArchiverName = "GZIP";
    g_clients[3].xc_Next = NULL; g_clients[3].xc_Version = 1; g_clients[3].xc_MasterVersion = 1;
    g_clients[3].xc_RecogSize = 8; g_clients[3].xc_Identifier = XAD_CLIENT_LHA; g_clients[3].xc_ArchiverName = "LHA";
    return lib;
}

APTR c_xadAllocObjectA(ULONG type, const struct TagItem *tags) {
    ULONG sz = 64;
    if (type == XADOBJ_ARCHIVEINFO) sz = sizeof(struct xadArchiveInfo);
    else if (type == XADOBJ_FILEINFO) sz = sizeof(struct xadFileInfo) + am_tag_get(tags, XAD_OBJNAMESIZE, 64);
    ULONG *p = (ULONG *)am_AllocMem(sz + 8, MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL;
    p[0] = type; p[1] = sz + 8;
    return p + 2;
}
void c_xadFreeObjectA(APTR obj, const struct TagItem *tags) {
    (void)tags;
    if (!obj) return;
    ULONG *p = ((ULONG *)obj) - 2;
    if (p[1] >= 8 && p[1] <= 65536) am_FreeMem(p, p[1]);
}

static int xad_is_tar(const UBYTE *m, ULONG len) {
    if (len < 512) return 0;
    if (am_memcmp(m + 257, "ustar", 5) == 0) return 1;
    return 0;
}

struct xadClient *c_xadRecogFileA(ULONG size, const UBYTE *mem, const struct TagItem *tags) {
    (void)tags;
    if (!mem || size < 4) return NULL;
    if (mem[0] == 'P' && mem[1] == 'K' && mem[2] == 3 && mem[3] == 4) return &g_clients[0];
    if (size >= 10 && mem[0] == 0x1FU && mem[1] == 0x8BU && mem[2] == 0x08U) return &g_clients[2];
    if (size >= 8 && mem[2] == '-' && mem[3] == 'l' && mem[4] == 'h' && mem[6] == '-') return &g_clients[3];
    if (xad_is_tar(mem, size)) return &g_clients[1];
    return NULL;
}

static LONG parse_octal(const UBYTE *p, int n) {
    LONG v = 0;
    for (int i = 0; i < n; i++) {
        if (p[i] >= '0' && p[i] <= '7') v = (v << 3) | (p[i] - '0');
        else if (v) break;
    }
    return v;
}

static struct xadFileInfo *xad_new_fi(ULONG num, const char *name, ULONG size, ULONG csize, ULONG dpos) {
    ULONG nlen = am_strlen(name) + 1;
    struct TagItem t[] = { { XAD_OBJNAMESIZE, nlen + 4 }, { TAG_DONE, 0 } };
    struct xadFileInfo *fi = (struct xadFileInfo *)c_xadAllocObjectA(XADOBJ_FILEINFO, t);
    if (!fi) return NULL;
    fi->xfi_EntryNumber = num;
    fi->xfi_Size = size;
    fi->xfi_CrunchSize = csize;
    fi->xfi_DataPos = dpos;
    char *ns = (char *)(fi + 1);
    am_strncpy(ns, name, nlen + 4);
    fi->xfi_FileName = ns;
    return fi;
}

LONG c_xadGetInfoA(struct xadArchiveInfo *ai, const struct TagItem *tags) {
    if (!ai) return XADERR_BADPARAMS;
    const UBYTE *mem = (const UBYTE *)(uintptr_t)am_tag_get(tags, XAD_INMEMORY, 0);
    ULONG sz = am_tag_get(tags, XAD_INSIZE, 0);
    int owns = 0;
    if (!mem) {
        CONST_STRPTR fn = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, XAD_INFILENAME, 0);
        if (!fn) return XADERR_BADPARAMS;
        if (!g_dos) g_dos = am_OpenLibrary("dos.library", 36);
        if (!g_dos) return XADERR_OPENFILE;
        BPTR fh = am_dos_Open(g_dos, fn, 1005);
        if (!fh) return XADERR_OPENFILE;
        am_dos_Seek(g_dos, fh, 0, 1 /* OFFSET_END */);
        LONG fsz = am_dos_Seek(g_dos, fh, 0, -1 /* OFFSET_BEGINNING */);
        if (fsz <= 0 || fsz > 2 * 1024 * 1024) { am_dos_Close(g_dos, fh); return XADERR_FILETYPE; }
        UBYTE *buf = (UBYTE *)am_AllocMem((ULONG)fsz, MEMF_PUBLIC);
        if (!buf) { am_dos_Close(g_dos, fh); return XADERR_NOMEMORY; }
        am_dos_Read(g_dos, fh, buf, fsz);
        am_dos_Close(g_dos, fh);
        mem = buf; sz = (ULONG)fsz; owns = 1;
    }
    struct xadClient *cl = c_xadRecogFileA(sz, mem, tags);
    if (!cl) { if (owns) am_FreeMem((APTR)mem, sz); return XADERR_FILETYPE; }
    xad_priv_t *pv = (xad_priv_t *)am_AllocMem(sizeof(*pv), MEMF_PUBLIC | MEMF_CLEAR);
    if (!pv) { if (owns) am_FreeMem((APTR)mem, sz); return XADERR_NOMEMORY; }
    pv->mem = mem; pv->len = sz; pv->owns = owns;
    ai->xai_Client = cl;
    ai->xai_PrivateClient = pv;
    ai->xai_InSize = sz;
    struct xadFileInfo **tail = &ai->xai_FileInfo;
    ULONG entry = 1;
    if (cl->xc_Identifier == XAD_CLIENT_ZIP) {
        ULONG pos = 0;
        while (pos + 30 <= sz && mem[pos] == 'P' && mem[pos + 1] == 'K' && mem[pos + 2] == 3 && mem[pos + 3] == 4) {
            ULONG method = rd16le(mem + pos + 8);
            ULONG csz = rd32le(mem + pos + 18);
            ULONG usz = rd32le(mem + pos + 22);
            ULONG nlen = rd16le(mem + pos + 26);
            ULONG elen = rd16le(mem + pos + 28);
            char nm[96];
            ULONG cp = nlen < sizeof(nm) - 1 ? nlen : sizeof(nm) - 1;
            memcpy(nm, mem + pos + 30, cp); nm[cp] = '\0';
            ULONG dpos = pos + 30 + nlen + elen;
            struct xadFileInfo *fi = xad_new_fi(entry++, nm, usz, csz, dpos);
            if (fi) { fi->xfi_FileType = (UBYTE)method; *tail = fi; tail = &fi->xfi_Next; }
            pos = dpos + csz;
        }
    } else if (cl->xc_Identifier == XAD_CLIENT_TAR) {
        ULONG pos = 0;
        while (pos + 512 <= sz && mem[pos] != 0) {
            char nm[104]; memcpy(nm, mem + pos, 100); nm[100] = '\0';
            ULONG fsz = (ULONG)parse_octal(mem + pos + 124, 12);
            struct xadFileInfo *fi = xad_new_fi(entry++, nm, fsz, fsz, pos + 512);
            if (fi) { *tail = fi; tail = &fi->xfi_Next; }
            pos += 512 + ((fsz + 511U) & ~511U);
        }
    } else if (cl->xc_Identifier == XAD_CLIENT_GZIP) {
        char nm[64]; ULONG hdr = 0;
        if (zc_gzip_parse_header(mem, sz, &hdr, nm, sizeof(nm)) == ZC_OK) {
            ULONG isz = (sz >= 4) ? rd32le(mem + sz - 4) : 0;
            struct xadFileInfo *fi = xad_new_fi(1, nm[0] ? nm : "output", isz, sz - hdr - 8, hdr);
            if (fi) { *tail = fi; }
        }
    } else if (cl->xc_Identifier == XAD_CLIENT_LHA && sz >= 22) {
        ULONG hsz = mem[0];
        ULONG csz = rd32le(mem + 7);
        ULONG usz = rd32le(mem + 11);
        ULONG nlen = mem[21];
        char nm[96]; ULONG cp = (nlen < sizeof(nm) - 1 && 22 + nlen <= sz) ? nlen : 0;
        if (cp) memcpy(nm, mem + 22, cp);
        nm[cp] = '\0';
        struct xadFileInfo *fi = xad_new_fi(1, nm[0] ? nm : "lha_entry", usz, csz, hsz + 2);
        if (fi) { *tail = fi; }
    }
    return ai->xai_FileInfo ? XADERR_OK : XADERR_ILLEGALDATA;
}

void c_xadFreeInfo(struct xadArchiveInfo *ai) {
    if (!ai) return;
    struct xadFileInfo *fi = ai->xai_FileInfo;
    while (fi) {
        struct xadFileInfo *nx = fi->xfi_Next;
        c_xadFreeObjectA(fi, NULL);
        fi = nx;
    }
    ai->xai_FileInfo = NULL;
    xad_priv_t *pv = (xad_priv_t *)ai->xai_PrivateClient;
    if (pv) {
        if (pv->owns && pv->mem && pv->len) am_FreeMem((APTR)pv->mem, pv->len);
        am_FreeMem(pv, sizeof(*pv));
        ai->xai_PrivateClient = NULL;
    }
}

LONG c_xadFileUnArcA(struct xadArchiveInfo *ai, const struct TagItem *tags) {
    if (!ai || !ai->xai_PrivateClient || !ai->xai_Client) return XADERR_BADPARAMS;
    xad_priv_t *pv = (xad_priv_t *)ai->xai_PrivateClient;
    ULONG wanted = am_tag_get(tags, XAD_ENTRYNUMBER, 1);
    struct xadFileInfo *fi = ai->xai_FileInfo;
    while (fi && fi->xfi_EntryNumber != wanted) fi = fi->xfi_Next;
    if (!fi) return XADERR_BADPARAMS;
    UBYTE *outmem = (UBYTE *)(uintptr_t)am_tag_get(tags, XAD_OUTMEMORY, 0);
    ULONG outcap = am_tag_get(tags, XAD_OUTSIZE, 0);
    CONST_STRPTR outfn = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, XAD_OUTFILENAME, 0);
    UBYTE *tmp = NULL;
    ULONG dcap = outmem ? outcap : (fi->xfi_Size ? fi->xfi_Size + 16 : 65536U);
    UBYTE *dst = outmem;
    if (!dst) { tmp = (UBYTE *)am_AllocMem(dcap, MEMF_PUBLIC); if (!tmp) return XADERR_NOMEMORY; dst = tmp; }
    ULONG dlen = dcap;
    LONG rc = XADERR_OK;
    ULONG cid = ai->xai_Client->xc_Identifier;
    if (cid == XAD_CLIENT_ZIP) {
        if (fi->xfi_DataPos + fi->xfi_CrunchSize > pv->len) rc = XADERR_ILLEGALDATA;
        else if (fi->xfi_FileType == 0) { /* Stored */
            if (fi->xfi_CrunchSize > dcap) rc = XADERR_BADPARAMS;
            else { memcpy(dst, pv->mem + fi->xfi_DataPos, fi->xfi_CrunchSize); dlen = fi->xfi_CrunchSize; }
        } else if (fi->xfi_FileType == 8) { /* Deflate */
            if (zc_inflate_raw(pv->mem + fi->xfi_DataPos, fi->xfi_CrunchSize, dst, dcap, &dlen, NULL) != ZC_OK)
                rc = XADERR_ILLEGALDATA;
        } else rc = XADERR_NOTSUPPORTED;
    } else if (cid == XAD_CLIENT_TAR || cid == XAD_CLIENT_LHA) {
        if (fi->xfi_DataPos + fi->xfi_Size > pv->len || fi->xfi_Size > dcap) rc = XADERR_ILLEGALDATA;
        else { memcpy(dst, pv->mem + fi->xfi_DataPos, fi->xfi_Size); dlen = fi->xfi_Size; }
    } else if (cid == XAD_CLIENT_GZIP) {
        if (zc_gzip_uncompress(dst, &dlen, pv->mem, pv->len) != ZC_OK) rc = XADERR_ILLEGALDATA;
    } else rc = XADERR_NOTSUPPORTED;
    if (rc == XADERR_OK) {
        ai->xai_OutSize = dlen;
        if (outfn) {
            if (!g_dos) g_dos = am_OpenLibrary("dos.library", 36);
            BPTR fh = g_dos ? am_dos_Open(g_dos, outfn, 1006) : 0;
            if (!fh) rc = XADERR_OPENFILE;
            else { am_dos_Write(g_dos, fh, dst, (LONG)dlen); am_dos_Close(g_dos, fh); }
        }
    }
    if (tmp) am_FreeMem(tmp, dcap);
    return rc;
}

CONST_STRPTR c_xadGetErrorText(LONG err) {
    switch (err) {
        case XADERR_OK: return "No error";
        case XADERR_BADPARAMS: return "Illegal parameters";
        case XADERR_NOMEMORY: return "Not enough memory";
        case XADERR_ILLEGALDATA: return "Corrupted archive data";
        case XADERR_NOTSUPPORTED: return "Not supported";
        case XADERR_FILETYPE: return "Unknown archive type";
        case XADERR_OPENFILE: return "Cannot open file";
        default: return "XAD error";
    }
}

struct xadClient *c_xadGetClientInfo(void) { return &g_clients[0]; }
UWORD c_xadCalcCRC16(ULONG id, ULONG init, ULONG size, const UBYTE *buf) {
    return zc_crc16(id ? (UWORD)id : 0xA001U, (UWORD)init, buf, size);
}
ULONG c_xadCalcCRC32(ULONG id, ULONG init, ULONG size, const UBYTE *buf) {
    (void)id; return zc_crc32(init, buf, size);
}
APTR c_xadAllocVec(ULONG sz, ULONG flags) { return am_AllocMem(sz, flags | MEMF_PUBLIC); }
void c_xadCopyMem(const void *src, void *dst, ULONG sz) { if (src && dst && sz) am_memmove(dst, src, sz); }
LONG c_xadGetFilenameA(ULONG bsz, STRPTR buf, CONST_STRPTR path, CONST_STRPTR name, const struct TagItem *tags) {
    (void)tags;
    if (!buf || !bsz) return XADERR_BADPARAMS;
    buf[0] = '\0';
    if (path && path[0]) { am_strncpy(buf, path, bsz); am_strcat(buf, "/"); }
    if (name && name[0]) {
        ULONG l = am_strlen(buf);
        if (l + 1 < bsz) am_strncpy(buf + l, name, bsz - l);
    }
    return XADERR_OK;
}
/* XAD hook commands */
#define XADAC_READ          1UL
#define XADAC_WRITE         2UL
#define XADAC_COPY          3UL
#define XADAC_INPUTSEEK     4UL
#define XADAC_OUTPUTSEEK    5UL
#define XADAC_GETSIZE       6UL
#define XADAC_CRC16         7UL
#define XADAC_CRC32         8UL

/* XAD date/protection/name tags */
#define XAD_DATECURRENTTIME (TAG_USER + 100U)
#define XAD_DATEAMIGA       (TAG_USER + 101U)
#define XAD_DATEUNIX        (TAG_USER + 102U)
#define XAD_DATEXADDATE     (TAG_USER + 103U)
#define XAD_GETDATEAMIGA    (TAG_USER + 110U)
#define XAD_GETDATEUNIX     (TAG_USER + 111U)
#define XAD_GETDATEXADDATE  (TAG_USER + 112U)

#define XAD_PROTAMIGA       (TAG_USER + 200U)
#define XAD_PROTUNIX        (TAG_USER + 201U)
#define XAD_PROTMSDOS       (TAG_USER + 202U)
#define XAD_GETPROTAMIGA    (TAG_USER + 210U)
#define XAD_GETPROTUNIX     (TAG_USER + 211U)
#define XAD_GETPROTMSDOS    (TAG_USER + 212U)

#define XAD_CHARACTERSET    (TAG_USER + 300U)
#define XAD_STRINGSIZE      (TAG_USER + 301U)
#define XAD_CSTRING         (TAG_USER + 302U)
#define XAD_PSTRING         (TAG_USER + 303U)
#define XAD_DEFAULTNAME     (TAG_USER + 310U)
#define XAD_INFILENAME_DEF  (TAG_USER + 2U)

struct xadSystemInfo {
    UWORD xsi_Version;
    UWORD xsi_Revision;
    ULONG xsi_RecogSize;
    ULONG xsi_ClientCount;
    ULONG xsi_CPUFlags;
    const char *xsi_Name;
};

struct xadDiskInfo {
    struct xadDiskInfo *xdi_Next;
    ULONG xdi_EntryNumber;
    ULONG xdi_LowCyl;
    ULONG xdi_HighCyl;
    ULONG xdi_SectorSize;
    ULONG xdi_TrackSectors;
    ULONG xdi_CylSectors;
    ULONG xdi_Heads;
    ULONG xdi_TotalSectors;
    ULONG xdi_DataPos;
    ULONG xdi_Size;
};

static struct xadSystemInfo g_xad_sysinfo = {
    13, 1, 512, 4, 0x000FUL /* 68020/30/40/60 */, "xadmaster.library 13.1 (Clean-Room)"
};

static struct xadDiskInfo g_xad_diskinfo;

LONG c_xadDiskUnArcA(struct xadArchiveInfo *ai, const struct TagItem *tags) {
    if (!ai) return XADERR_BADPARAMS;
    return c_xadFileUnArcA(ai, tags);
}

LONG c_xadHookAccess(ULONG cmd, LONG data, APTR buf, struct xadArchiveInfo *ai) {
    if (!ai || !ai->xai_PrivateClient) return XADERR_BADPARAMS;
    xad_priv_t *pv = (xad_priv_t *)ai->xai_PrivateClient;
    if (cmd == XADAC_READ) {
        if (!buf || data < 0) return XADERR_BADPARAMS;
        if (ai->xai_InPos >= pv->len) return XADERR_ILLEGALDATA;
        ULONG rem = pv->len - ai->xai_InPos;
        ULONG cp = (ULONG)data < rem ? (ULONG)data : rem;
        memcpy(buf, pv->mem + ai->xai_InPos, cp);
        ai->xai_InPos += cp;
        return (cp == (ULONG)data) ? XADERR_OK : XADERR_ILLEGALDATA;
    } else if (cmd == XADAC_INPUTSEEK) {
        LONG np = (LONG)ai->xai_InPos + data;
        if (np < 0 || (ULONG)np > pv->len) return XADERR_BADPARAMS;
        ai->xai_InPos = (ULONG)np;
        return XADERR_OK;
    } else if (cmd == XADAC_GETSIZE) {
        if (buf) *(ULONG *)buf = pv->len;
        return (LONG)pv->len;
    } else if (cmd == XADAC_CRC16) {
        if (buf) *(UWORD *)buf = zc_crc16(0xA001U, 0, pv->mem, pv->len);
        return XADERR_OK;
    } else if (cmd == XADAC_CRC32) {
        if (buf) *(ULONG *)buf = zc_crc32(0, pv->mem, pv->len);
        return XADERR_OK;
    } else if (cmd == XADAC_WRITE || cmd == XADAC_COPY) {
        if (data > 0) ai->xai_OutPos += (ULONG)data;
        return XADERR_OK;
    } else if (cmd == XADAC_OUTPUTSEEK) {
        LONG np = (LONG)ai->xai_OutPos + data;
        if (np < 0) np = 0;
        ai->xai_OutPos = (ULONG)np;
        return XADERR_OK;
    }
    return XADERR_OK;
}

LONG c_xadHookTagAccessA(ULONG cmd, LONG data, APTR buf, struct xadArchiveInfo *ai, const struct TagItem *tags) {
    (void)tags;
    return c_xadHookAccess(cmd, data, buf, ai);
}

static int xad_is_leap(LONG y) {
    return ((y % 4 == 0) && (y % 100 != 0)) || (y % 400 == 0);
}

static void xad_unix_to_date(ULONG secs, struct xadDate *xd) {
    static const UBYTE mdays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    ULONG days = secs / 86400UL;
    ULONG rem  = secs % 86400UL;
    xd->xd_Micros = 0;
    xd->xd_Hour   = (UBYTE)(rem / 3600UL); rem %= 3600UL;
    xd->xd_Minute = (UBYTE)(rem / 60UL);
    xd->xd_Second = (UBYTE)(rem % 60UL);
    xd->xd_WeekDay = (UBYTE)((days + 4UL) % 7UL);
    LONG y = 1970;
    for (;;) {
        ULONG dy = xad_is_leap(y) ? 366UL : 365UL;
        if (days < dy) break;
        days -= dy; y++;
    }
    xd->xd_Year = y;
    int m = 0;
    for (; m < 12; m++) {
        ULONG dm = mdays[m];
        if (m == 1 && xad_is_leap(y)) dm++;
        if (days < dm) break;
        days -= dm;
    }
    xd->xd_Month = (UBYTE)(m + 1);
    xd->xd_Day   = (UBYTE)(days + 1);
}

static ULONG xad_date_to_unix(const struct xadDate *xd) {
    static const UBYTE mdays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    ULONG days = 0;
    for (LONG y = 1970; y < xd->xd_Year; y++) days += xad_is_leap(y) ? 366UL : 365UL;
    for (int m = 1; m < (int)xd->xd_Month && m <= 12; m++) {
        days += mdays[m - 1];
        if (m == 2 && xad_is_leap(xd->xd_Year)) days++;
    }
    if (xd->xd_Day > 0) days += (ULONG)(xd->xd_Day - 1);
    return days * 86400UL + (ULONG)xd->xd_Hour * 3600UL + (ULONG)xd->xd_Minute * 60UL + (ULONG)xd->xd_Second;
}

LONG c_xadConvertDatesA(const struct TagItem *tags) {
    if (!tags) return XADERR_BADPARAMS;
    const ULONG AMIGA_EPOCH_DIFF = 252460800UL; /* 1970-01-01 to 1978-01-01 */
    ULONG unix_sec = 0;
    int have = 0;
    const ULONG *in_am = (const ULONG *)(uintptr_t)am_tag_get(tags, XAD_DATEAMIGA, 0);
    const ULONG *in_ux = (const ULONG *)(uintptr_t)am_tag_get(tags, XAD_DATEUNIX, 0);
    const struct xadDate *in_xd = (const struct xadDate *)(uintptr_t)am_tag_get(tags, XAD_DATEXADDATE, 0);
    if (in_ux) {
        unix_sec = *in_ux; have = 1;
    } else if (in_am) {
        unix_sec = AMIGA_EPOCH_DIFF + in_am[0] * 86400UL + in_am[1] * 60UL + in_am[2] / 50UL;
        have = 1;
    } else if (in_xd) {
        unix_sec = xad_date_to_unix(in_xd); have = 1;
    } else if (am_tag_get(tags, XAD_DATECURRENTTIME, 0)) {
        if (g_dos) {
            ULONG ds[3] = { 0, 0, 0 };
            am_dos_DateStamp(g_dos, ds);
            unix_sec = AMIGA_EPOCH_DIFF + ds[0] * 86400UL + ds[1] * 60UL + ds[2] / 50UL;
        }
        have = 1;
    }
    if (!have) return XADERR_BADPARAMS;
    ULONG *out_ux = (ULONG *)(uintptr_t)am_tag_get(tags, XAD_GETDATEUNIX, 0);
    ULONG *out_am = (ULONG *)(uintptr_t)am_tag_get(tags, XAD_GETDATEAMIGA, 0);
    struct xadDate *out_xd = (struct xadDate *)(uintptr_t)am_tag_get(tags, XAD_GETDATEXADDATE, 0);
    if (out_ux) *out_ux = unix_sec;
    if (out_am) {
        ULONG a = (unix_sec >= AMIGA_EPOCH_DIFF) ? (unix_sec - AMIGA_EPOCH_DIFF) : 0;
        out_am[0] = a / 86400UL; a %= 86400UL;
        out_am[1] = a / 60UL;    a %= 60UL;
        out_am[2] = a * 50UL;
    }
    if (out_xd) xad_unix_to_date(unix_sec, out_xd);
    return XADERR_OK;
}

LONG c_xadConvertProtectionA(const struct TagItem *tags) {
    if (!tags) return XADERR_BADPARAMS;
    ULONG amiga_p = 0;
    ULONG unix_p = 0;
    ULONG dos_p = 0;
    ULONG has_am = am_tag_get(tags, XAD_PROTAMIGA, 0xFFFFFFFFUL);
    ULONG has_ux = am_tag_get(tags, XAD_PROTUNIX, 0xFFFFFFFFUL);
    ULONG has_ms = am_tag_get(tags, XAD_PROTMSDOS, 0xFFFFFFFFUL);
    if (has_ux != 0xFFFFFFFFUL) {
        unix_p = has_ux;
        /* Amiga low 4 bits rwed are active-low! */
        amiga_p = 0;
        if (!(unix_p & 0400U)) amiga_p |= 0x08U; /* R */
        if (!(unix_p & 0200U)) amiga_p |= 0x04U | 0x01U; /* W & D */
        if (!(unix_p & 0100U)) amiga_p |= 0x02U; /* E */
        if (unix_p & 0040U) amiga_p |= (1UL << 10);
        if (unix_p & 0020U) amiga_p |= (1UL << 9);
        if (unix_p & 0010U) amiga_p |= (1UL << 8);
        if (!(unix_p & 0200U)) dos_p |= 0x01U; /* MS-DOS read-only */
    } else if (has_am != 0xFFFFFFFFUL) {
        amiga_p = has_am;
        if (!(amiga_p & 0x08U)) unix_p |= 0444U;
        if (!(amiga_p & 0x04U)) unix_p |= 0200U;
        if (!(amiga_p & 0x02U)) unix_p |= 0111U;
        if (amiga_p & 0x04U) dos_p |= 0x01U;
        if (amiga_p & 0x10U) dos_p |= 0x20U; /* Archive */
    } else if (has_ms != 0xFFFFFFFFUL) {
        dos_p = has_ms;
        amiga_p = (dos_p & 0x01U) ? 0x05U : 0x00U; /* R/E allowed, W/D cleared if RO */
        if (dos_p & 0x20U) amiga_p |= 0x10U;
        unix_p = (dos_p & 0x01U) ? 0444U : 0644U;
    } else {
        return XADERR_BADPARAMS;
    }
    ULONG *o_am = (ULONG *)(uintptr_t)am_tag_get(tags, XAD_GETPROTAMIGA, 0);
    ULONG *o_ux = (ULONG *)(uintptr_t)am_tag_get(tags, XAD_GETPROTUNIX, 0);
    ULONG *o_ms = (ULONG *)(uintptr_t)am_tag_get(tags, XAD_GETPROTMSDOS, 0);
    if (o_am) *o_am = amiga_p;
    if (o_ux) *o_ux = unix_p;
    if (o_ms) *o_ms = dos_p;
    return XADERR_OK;
}

LONG c_xadGetDiskInfoA(struct xadArchiveInfo *ai, const struct TagItem *tags) {
    if (!ai) return XADERR_BADPARAMS;
    (void)tags;
    if (!ai->xai_PrivateClient) return XADERR_BADPARAMS;
    xad_priv_t *pv = (xad_priv_t *)ai->xai_PrivateClient;
    memset(&g_xad_diskinfo, 0, sizeof(g_xad_diskinfo));
    g_xad_diskinfo.xdi_EntryNumber = 1;
    g_xad_diskinfo.xdi_SectorSize = 512;
    if (pv->len == 901120UL) {
        /* Standard Amiga DD ADF */
        g_xad_diskinfo.xdi_LowCyl = 0;
        g_xad_diskinfo.xdi_HighCyl = 79;
        g_xad_diskinfo.xdi_Heads = 2;
        g_xad_diskinfo.xdi_TrackSectors = 11;
        g_xad_diskinfo.xdi_CylSectors = 22;
        g_xad_diskinfo.xdi_TotalSectors = 1760;
    } else {
        ULONG secs = (pv->len + 511UL) >> 9;
        g_xad_diskinfo.xdi_LowCyl = 0;
        g_xad_diskinfo.xdi_HighCyl = secs ? (secs - 1UL) : 0;
        g_xad_diskinfo.xdi_Heads = 1;
        g_xad_diskinfo.xdi_TrackSectors = 1;
        g_xad_diskinfo.xdi_CylSectors = 1;
        g_xad_diskinfo.xdi_TotalSectors = secs;
    }
    g_xad_diskinfo.xdi_Size = pv->len;
    ai->xai_DiskInfo = &g_xad_diskinfo;
    return XADERR_OK;
}

struct xadSystemInfo *c_xadGetSystemInfo(void) {
    return &g_xad_sysinfo;
}

STRPTR c_xadConvertNameA(ULONG charset, const struct TagItem *tags) {
    (void)charset;
    if (!tags) return NULL;
    CONST_STRPTR src = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, XAD_CSTRING, 0);
    if (!src) src = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, XAD_PSTRING, 0);
    if (!src) return NULL;
    ULONG slen = am_tag_get(tags, XAD_STRINGSIZE, am_strlen(src));
    if (slen > 512) slen = 512;
    char *out = (char *)am_AllocMem(slen + 1, MEMF_PUBLIC | MEMF_CLEAR);
    if (!out) return NULL;
    ULONG o = 0;
    for (ULONG i = 0; i < slen && src[i]; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '\\') c = '/';
        else if (c < 0x20 || c == 0x7F) continue;
        else if (c == ':' && o == 0) continue;
        out[o++] = (char)c;
    }
    out[o] = '\0';
    return out;
}

STRPTR c_xadGetDefaultNameA(const struct TagItem *tags) {
    CONST_STRPTR src = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, XAD_INFILENAME_DEF, 0);
    if (!src) src = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, XAD_DEFAULTNAME, 0);
    if (!src || !src[0]) src = "output";
    /* Find basename */
    const char *base = src;
    for (const char *p = src; *p; p++) {
        if (*p == '/' || *p == ':' || *p == '\\') base = p + 1;
    }
    ULONG blen = am_strlen(base);
    /* Strip trailing archive extension if present */
    ULONG cut = blen;
    for (ULONG i = blen; i > 0; i--) {
        if (base[i - 1] == '.') { cut = i - 1; break; }
    }
    if (cut == 0) cut = blen;
    char *out = (char *)am_AllocMem(cut + 1, MEMF_PUBLIC | MEMF_CLEAR);
    if (!out) return NULL;
    memcpy(out, base, cut);
    out[cut] = '\0';
    return out;
}

LONG c_xadGetFileInfoA(struct xadArchiveInfo *ai, const struct TagItem *tags) {
    return c_xadGetInfoA(ai, tags);
}

LONG c_xadGetDiskFileInfoA(struct xadArchiveInfo *ai, const struct TagItem *tags) {
    return c_xadGetDiskInfoA(ai, tags);
}

AMINET_LIB_BASE_STUBS(xad, xad_init)
LVO_FN2(lvo_xad_aobj,    c_xadAllocObjectA,       "%d0", "%a0")
LVO_FN2(lvo_xad_fobj,    c_xadFreeObjectA,        "%a0", "%a1")
LVO_FN3(lvo_xad_recog,   c_xadRecogFileA,         "%d0", "%a0", "%a1")
LVO_FN2(lvo_xad_info,    c_xadGetInfoA,           "%a0", "%a1")
LVO_FN1(lvo_xad_finfo,   c_xadFreeInfo,           "%a0")
LVO_FN2(lvo_xad_unarc,   c_xadFileUnArcA,         "%a0", "%a1")
LVO_FN2(lvo_xad_dunarc,  c_xadDiskUnArcA,         "%a0", "%a1")
LVO_FN1(lvo_xad_err,     c_xadGetErrorText,       "%d0")
LVO_FN0(lvo_xad_clinfo,  c_xadGetClientInfo)
LVO_FN4(lvo_xad_hook,    c_xadHookAccess,         "%d0", "%d1", "%a0", "%a1")
LVO_FN1(lvo_xad_cdates,  c_xadConvertDatesA,      "%a0")
LVO_FN4(lvo_xad_crc16,   c_xadCalcCRC16,          "%d0", "%d1", "%d2", "%a0")
LVO_FN4(lvo_xad_crc32,   c_xadCalcCRC32,          "%d0", "%d1", "%d2", "%a0")
LVO_FN2(lvo_xad_avec,    c_xadAllocVec,           "%d0", "%d1")
LVO_FN3(lvo_xad_cpy,     c_xadCopyMem,            "%a0", "%a1", "%d0")
LVO_FN5(lvo_xad_htag,    c_xadHookTagAccessA,     "%d0", "%d1", "%a0", "%a1", "%a2")
LVO_FN1(lvo_xad_cprot,   c_xadConvertProtectionA, "%a0")
LVO_FN2(lvo_xad_dinfo,   c_xadGetDiskInfoA,       "%a0", "%a1")
LVO_FN0(lvo_xad_sysinfo, c_xadGetSystemInfo)
LVO_FN2(lvo_xad_cname,   c_xadConvertNameA,       "%d0", "%a0")
LVO_FN1(lvo_xad_defname, c_xadGetDefaultNameA,    "%a0")
LVO_FN2(lvo_xad_gfinfo,  c_xadGetFileInfoA,       "%a0", "%a1")
LVO_FN2(lvo_xad_gdfinfo, c_xadGetDiskFileInfoA,   "%a0", "%a1")
LVO_FN5(lvo_xad_getfn,   c_xadGetFilenameA,       "%d0", "%a0", "%a1", "%a2", "%a3")

static const APTR g_xad_functable[] = {
    (APTR)_xad_open_entry,
    (APTR)_xad_close_entry,
    (APTR)_xad_expunge_entry,
    (APTR)_xad_extfunc_entry,
    (APTR)lvo_xad_aobj,    /* -30 xadAllocObjectA */
    (APTR)lvo_xad_fobj,    /* -36 xadFreeObjectA */
    (APTR)lvo_xad_recog,   /* -42 xadRecogFileA */
    (APTR)lvo_xad_info,    /* -48 xadGetInfoA */
    (APTR)lvo_xad_finfo,   /* -54 xadFreeInfo */
    (APTR)lvo_xad_unarc,   /* -60 xadFileUnArcA */
    (APTR)lvo_xad_dunarc,  /* -66 xadDiskUnArcA */
    (APTR)lvo_xad_err,     /* -72 xadGetErrorText */
    (APTR)lvo_xad_clinfo,  /* -78 xadGetClientInfo */
    (APTR)lvo_xad_hook,    /* -84 xadHookAccess */
    (APTR)lvo_xad_cdates,  /* -90 xadConvertDatesA */
    (APTR)lvo_xad_crc16,   /* -96 xadCalcCRC16 */
    (APTR)lvo_xad_crc32,   /* -102 xadCalcCRC32 */
    (APTR)lvo_xad_avec,    /* -108 xadAllocVec */
    (APTR)lvo_xad_cpy,     /* -114 xadCopyMem */
    (APTR)lvo_xad_htag,    /* -120 xadHookTagAccessA */
    (APTR)lvo_xad_cprot,   /* -126 xadConvertProtectionA */
    (APTR)lvo_xad_dinfo,   /* -132 xadGetDiskInfoA */
    (APTR)lvo_xad_sysinfo, /* -138 xadGetSystemInfo */
    (APTR)lvo_xad_cname,   /* -144 xadConvertNameA */
    (APTR)lvo_xad_defname, /* -150 xadGetDefaultNameA */
    (APTR)lvo_xad_gfinfo,  /* -156 xadGetFileInfoA */
    (APTR)lvo_xad_gdfinfo, /* -162 xadGetDiskFileInfoA */
    (APTR)lvo_xad_getfn,   /* -168 xadGetFilenameA */
    (APTR)lvo_xad_cname,   /* -174 xadConvertName */
    (APTR)-1
};

AMINET_LIB_ROMTAG(xad, "xadmaster.library", "xadmaster 13.1 (Clean-Room)", 13)
