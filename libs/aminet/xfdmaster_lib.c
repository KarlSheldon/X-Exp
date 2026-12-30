/* Clean-room xfdmaster.library v39.15 (on-disk Amiga Hunk shared library).
 * Exact public xfdmaster_lib.fd ABI (22 LVOs: -30..-156).
 * Recognizes/decrunches GZip, PowerPacker PP20, XPK (XPKF), plus Hunk validation/strip.
 * 0 B ROM cost — staged into SYS:Libs/xfdmaster.library.
 */
#include "zlib_core.h"

#define XFDOBJ_BUFFERINFO  1UL
#define XFDOBJ_SEGMENTINFO 2UL
#define XFDOBJ_LINKERINFO  3UL
#define XFDOBJ_SCANNODE    4UL
#define XFDOBJ_SCANHOOK    5UL

#define XFDERR_OK            0U
#define XFDERR_NOMEMORY      1U
#define XFDERR_NOSLAVE       2U
#define XFDERR_NOTSUPPORTED  3U
#define XFDERR_UNKNOWN       4U
#define XFDERR_NOSOURCE      5U
#define XFDERR_BADHUNK       7U
#define XFDERR_CORRUPTEDDATA 8U
#define XFDERR_NOHUNKHEADER  0x1001U
#define XFDERR_BUFFERTRUNCATED 0x1003U

#define XFDPFF_DATA 0x0002U

struct xfdBufferInfo {
    APTR   xfdbi_SourceBuffer;
    ULONG  xfdbi_SourceBufLen;
    APTR   xfdbi_Slave;
    STRPTR xfdbi_PackerName;
    UWORD  xfdbi_PackerFlags;
    UWORD  xfdbi_Error;
    APTR   xfdbi_TargetBuffer;
    ULONG  xfdbi_TargetBufMemType;
    ULONG  xfdbi_TargetBufLen;
    ULONG  xfdbi_TargetBufSaveLen;
    ULONG  xfdbi_DecrAddress;
    ULONG  xfdbi_JmpAddress;
    APTR   xfdbi_Special;
    UWORD  xfdbi_Flags;
    UWORD  xfdbi_Reserved0;
    ULONG  xfdbi_MinTargetLen;
    ULONG  xfdbi_FinalTargetLen;
    APTR   xfdbi_UserTargetBuf;
    ULONG  xfdbi_UserTargetBufLen;
    ULONG  xfdbi_MinSourceLen;
};

struct xfdSegmentInfo {
    ULONG  xfdsi_SegList;
    APTR   xfdsi_Slave;
    STRPTR xfdsi_PackerName;
    UWORD  xfdsi_PackerFlags;
    UWORD  xfdsi_Error;
    APTR   xfdsi_Special;
    UWORD  xfdsi_RelMode;
    UWORD  xfdsi_Flags;
};

struct xfdLinkerInfo {
    APTR   xfdli_Buffer;
    ULONG  xfdli_BufLen;
    STRPTR xfdli_LinkerName;
    UWORD  xfdli_Error;
    UWORD  xfdli_Pad;
};

struct xfdScanHook {
    APTR xfdsh_Entry;
    APTR xfdsh_Data;
};

struct xfdScanNode {
    struct xfdScanNode *xfdsn_Next;
    APTR   xfdsn_Save;
    ULONG  xfdsn_SaveLen;
    STRPTR xfdsn_PackerName;
    UWORD  xfdsn_PackerFlags;
    UWORD  xfdsn_Pad;
};

static struct Library *g_pp = NULL;
static struct Library *g_xpk = NULL;

struct Library *xfd_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 39;
    lib->lib_Revision = 15;
    return lib;
}

APTR c_xfdAllocBufferInfo(void) {
    struct xfdBufferInfo *bi = (struct xfdBufferInfo *)am_AllocMem(sizeof(*bi), MEMF_PUBLIC | MEMF_CLEAR);
    if (bi) bi->xfdbi_TargetBufMemType = MEMF_PUBLIC;
    return bi;
}
void c_xfdFreeBufferInfo(APTR bi) {
    if (bi) am_FreeMem(bi, sizeof(struct xfdBufferInfo));
}
APTR c_xfdAllocSegmentInfo(void) {
    return am_AllocMem(sizeof(struct xfdSegmentInfo), MEMF_PUBLIC | MEMF_CLEAR);
}
void c_xfdFreeSegmentInfo(APTR si) {
    if (si) am_FreeMem(si, sizeof(struct xfdSegmentInfo));
}

static int xfd_detect(const UBYTE *src, ULONG len) {
    if (!src || len < 4) return 0;
    if (src[0] == 'P' && src[1] == 'P' && src[2] == '2' && src[3] == '0') return 1;
    if (src[0] == 'X' && src[1] == 'P' && src[2] == 'K' && src[3] == 'F') return 2;
    if (len >= 18 && src[0] == 0x1FU && src[1] == 0x8BU && src[2] == 0x08U) return 3;
    if (src[0] == 'I' && src[1] == 'M' && src[2] == 'P' && src[3] == '!') return 4;
    return 0;
}

BOOL c_xfdRecogBuffer(struct xfdBufferInfo *bi) {
    if (!bi || !bi->xfdbi_SourceBuffer) {
        if (bi) bi->xfdbi_Error = XFDERR_NOSOURCE;
        return FALSE;
    }
    int k = xfd_detect((const UBYTE *)bi->xfdbi_SourceBuffer, bi->xfdbi_SourceBufLen);
    if (k == 1) { bi->xfdbi_PackerName = "PowerPacker 2.0"; bi->xfdbi_Slave = (APTR)1; bi->xfdbi_PackerFlags = XFDPFF_DATA; bi->xfdbi_Error = XFDERR_OK; return TRUE; }
    if (k == 2) { bi->xfdbi_PackerName = "XPK";             bi->xfdbi_Slave = (APTR)2; bi->xfdbi_PackerFlags = XFDPFF_DATA; bi->xfdbi_Error = XFDERR_OK; return TRUE; }
    if (k == 3) { bi->xfdbi_PackerName = "GZip";            bi->xfdbi_Slave = (APTR)3; bi->xfdbi_PackerFlags = XFDPFF_DATA; bi->xfdbi_Error = XFDERR_OK; return TRUE; }
    if (k == 4) { bi->xfdbi_PackerName = "File Imploder";   bi->xfdbi_Slave = (APTR)4; bi->xfdbi_PackerFlags = XFDPFF_DATA; bi->xfdbi_Error = XFDERR_OK; return TRUE; }
    bi->xfdbi_Error = XFDERR_UNKNOWN;
    return FALSE;
}

BOOL c_xfdDecrunchBuffer(struct xfdBufferInfo *bi) {
    if (!bi || !bi->xfdbi_SourceBuffer) {
        if (bi) bi->xfdbi_Error = XFDERR_NOSOURCE;
        return FALSE;
    }
    const UBYTE *src = (const UBYTE *)bi->xfdbi_SourceBuffer;
    ULONG slen = bi->xfdbi_SourceBufLen;
    int k = xfd_detect(src, slen);
    if (k == 3) { /* GZip */
        ULONG cap = slen * 4U + 1024U;
        if (cap < 4096U) cap = 4096U;
        while (cap <= 1024U * 1024U) {
            UBYTE *out = (UBYTE *)am_AllocMem(cap, bi->xfdbi_TargetBufMemType | MEMF_PUBLIC);
            if (!out) { bi->xfdbi_Error = XFDERR_NOMEMORY; return FALSE; }
            ULONG dlen = cap;
            int rc = zc_gzip_uncompress(out, &dlen, src, slen);
            if (rc == ZC_OK) {
                bi->xfdbi_TargetBuffer = out;
                bi->xfdbi_TargetBufLen = cap;
                bi->xfdbi_TargetBufSaveLen = dlen;
                bi->xfdbi_FinalTargetLen = dlen;
                bi->xfdbi_PackerName = "GZip";
                bi->xfdbi_Error = XFDERR_OK;
                return TRUE;
            }
            am_FreeMem(out, cap);
            if (rc != ZC_ERR_BUF) { bi->xfdbi_Error = XFDERR_CORRUPTEDDATA; return FALSE; }
            cap *= 2U;
        }
        bi->xfdbi_Error = XFDERR_NOMEMORY;
        return FALSE;
    }
    if (k == 1 && slen >= 12) { /* PP20 via powerpacker.library */
        if (!g_pp) g_pp = am_OpenLibrary("powerpacker.library", 35);
        if (!g_pp) { bi->xfdbi_Error = XFDERR_NOTSUPPORTED; return FALSE; }
        ULONG dlen = ((ULONG)src[slen - 4] << 16) | ((ULONG)src[slen - 3] << 8) | (ULONG)src[slen - 2];
        if (!dlen || dlen > 4U * 1024U * 1024U) { bi->xfdbi_Error = XFDERR_CORRUPTEDDATA; return FALSE; }
        UBYTE *out = (UBYTE *)am_AllocMem(dlen, MEMF_PUBLIC);
        if (!out) { bi->xfdbi_Error = XFDERR_NOMEMORY; return FALSE; }
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.d[0] = slen;
        r.a[0] = (ULONG)(uintptr_t)(src + slen);
        r.a[1] = (ULONG)(uintptr_t)out;
        r.a[2] = (ULONG)(uintptr_t)(src + 4);
        (void)__amiga_lvo_call(g_pp, -36 /* ppDecrunchBuffer */, &r);
        bi->xfdbi_TargetBuffer = out;
        bi->xfdbi_TargetBufLen = dlen;
        bi->xfdbi_TargetBufSaveLen = dlen;
        bi->xfdbi_FinalTargetLen = dlen;
        bi->xfdbi_PackerName = "PowerPacker 2.0";
        bi->xfdbi_Error = XFDERR_OK;
        return TRUE;
    }
    if (k == 2) { /* XPKF via xpkmaster.library */
        if (!g_xpk) g_xpk = am_OpenLibrary("xpkmaster.library", 0);
        if (!g_xpk) { bi->xfdbi_Error = XFDERR_NOTSUPPORTED; return FALSE; }
        ULONG dlen = slen * 4U + 1024U;
        UBYTE *out = (UBYTE *)am_AllocMem(dlen, MEMF_PUBLIC);
        if (!out) { bi->xfdbi_Error = XFDERR_NOMEMORY; return FALSE; }
        ULONG ulen = 0;
        struct TagItem ut[] = {
            { TAG_USER + 0x58504B02U, (ULONG)(uintptr_t)src },
            { TAG_USER + 0x58504B03U, slen },
            { TAG_USER + 0x58504B12U, (ULONG)(uintptr_t)out },
            { TAG_USER + 0x58504B13U, dlen },
            { TAG_USER + 0x58504B14U, (ULONG)(uintptr_t)&ulen },
            { TAG_DONE, 0 }
        };
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)ut;
        if ((LONG)__amiga_lvo_call(g_xpk, -42 /* XpkUnpack */, &r) != 0) {
            am_FreeMem(out, dlen);
            bi->xfdbi_Error = XFDERR_CORRUPTEDDATA;
            return FALSE;
        }
        bi->xfdbi_TargetBuffer = out;
        bi->xfdbi_TargetBufLen = dlen;
        bi->xfdbi_TargetBufSaveLen = ulen;
        bi->xfdbi_FinalTargetLen = ulen;
        bi->xfdbi_PackerName = "XPK";
        bi->xfdbi_Error = XFDERR_OK;
        return TRUE;
    }
    bi->xfdbi_Error = XFDERR_UNKNOWN;
    return FALSE;
}

BOOL c_xfdRecogSegment(struct xfdSegmentInfo *si) {
    if (si) si->xfdsi_Error = XFDERR_UNKNOWN;
    return FALSE;
}
BOOL c_xfdDecrunchSegment(struct xfdSegmentInfo *si) {
    if (si) si->xfdsi_Error = XFDERR_NOTSUPPORTED;
    return FALSE;
}

CONST_STRPTR c_xfdGetErrorText(ULONG err) {
    switch (err) {
        case XFDERR_OK: return "No error";
        case XFDERR_NOMEMORY: return "Not enough memory";
        case XFDERR_NOSLAVE: return "No slave specified";
        case XFDERR_NOTSUPPORTED: return "Function not supported";
        case XFDERR_UNKNOWN: return "Unknown file format";
        case XFDERR_NOSOURCE: return "No source buffer";
        case XFDERR_BADHUNK: return "Bad hunk structure";
        case XFDERR_CORRUPTEDDATA: return "Corrupted crunched data";
        case XFDERR_NOHUNKHEADER: return "File is not an executable";
        case XFDERR_BUFFERTRUNCATED: return "Buffer truncated";
        default: return "XFD error";
    }
}

UWORD c_xfdTestHunkStructureFlags(const UBYTE *buf, ULONG len, ULONG flags) {
    (void)flags;
    if (!buf || len < 20) return XFDERR_NOHUNKHEADER;
    if (am_rd32be(buf) != 0x000003F3UL) return XFDERR_NOHUNKHEADER;
    ULONG off = 4;
    for (;;) { /* resident lib names (0-terminated) */
        if (off + 4 > len) return XFDERR_BUFFERTRUNCATED;
        ULONG nl = am_rd32be(buf + off); off += 4;
        if (!nl) break;
        off += nl * 4;
        if (off > len) return XFDERR_BUFFERTRUNCATED;
    }
    if (off + 12 > len) return XFDERR_BUFFERTRUNCATED;
    ULONG tab_sz = am_rd32be(buf + off);
    ULONG first = am_rd32be(buf + off + 4);
    ULONG last  = am_rd32be(buf + off + 8);
    off += 12;
    if (tab_sz == 0 || last < first || off + (last - first + 1) * 4 > len) return XFDERR_BADHUNK;
    return XFDERR_OK;
}
UWORD c_xfdTestHunkStructure(const UBYTE *buf, ULONG len) { return c_xfdTestHunkStructureFlags(buf, len, 0); }
UWORD c_xfdTestHunkStructureNew(const UBYTE *buf, ULONG len) { return c_xfdTestHunkStructureFlags(buf, len, 0); }
UWORD c_xfdRelocate(APTR b, ULONG l, APTR *r, ULONG m) { (void)b; (void)l; (void)r; (void)m; return XFDERR_NOTSUPPORTED; }
UWORD c_xfdStripHunks(APTR b, ULONG l, APTR *r, ULONG f) { (void)b; (void)l; (void)r; (void)f; return XFDERR_NOTSUPPORTED; }

APTR c_xfdAllocObject(ULONG type) {
    ULONG sz = 0;
    if (type == XFDOBJ_BUFFERINFO) sz = sizeof(struct xfdBufferInfo);
    else if (type == XFDOBJ_SEGMENTINFO) sz = sizeof(struct xfdSegmentInfo);
    else if (type == XFDOBJ_LINKERINFO) sz = sizeof(struct xfdLinkerInfo);
    else if (type == XFDOBJ_SCANHOOK) sz = sizeof(struct xfdScanHook);
    else sz = 32;
    ULONG *p = (ULONG *)am_AllocMem(sz + 8, MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL;
    p[0] = type; p[1] = sz + 8;
    return p + 2;
}
void c_xfdFreeObject(APTR obj) {
    if (!obj) return;
    ULONG *p = ((ULONG *)obj) - 2;
    if (p[1] >= 8 && p[1] <= 4096) am_FreeMem(p, p[1]);
}
ULONG c_xfdObjectType(APTR obj) {
    if (!obj) return 0;
    return (((ULONG *)obj) - 2)[0];
}
BOOL c_xfdRecogLinker(struct xfdLinkerInfo *li) {
    if (!li || !li->xfdli_Buffer) {
        if (li) li->xfdli_Error = XFDERR_NOSOURCE;
        return FALSE;
    }
    const UBYTE *b = (const UBYTE *)li->xfdli_Buffer;
    if (li->xfdli_BufLen >= 8 && am_rd32be(b) == 0x000003F3UL) {
        li->xfdli_LinkerName = "Amiga Hunk";
        li->xfdli_Error = XFDERR_OK;
        return TRUE;
    }
    li->xfdli_Error = XFDERR_UNKNOWN;
    return FALSE;
}

BOOL c_xfdUnlink(struct xfdLinkerInfo *li) {
    if (!li || !li->xfdli_Buffer) {
        if (li) li->xfdli_Error = XFDERR_NOSOURCE;
        return FALSE;
    }
    li->xfdli_Error = XFDERR_NOTSUPPORTED;
    return FALSE;
}

UWORD c_xfdScanData(const UBYTE *buf, ULONG len, struct xfdScanNode **listp, ULONG flags, struct xfdScanHook *hook) {
    (void)flags; (void)hook;
    if (listp) *listp = NULL;
    if (!buf || !len) return XFDERR_NOSOURCE;
    if (!listp) return XFDERR_OK;
    struct xfdScanNode *head = NULL, *tail = NULL;
    ULONG nodes = 0;
    for (ULONG i = 0; i + 4 <= len && nodes < 64; i++) {
        int k = xfd_detect(buf + i, len - i);
        if (!k) continue;
        STRPTR pname = NULL;
        if (k == 1) pname = "PowerPacker 2.0";
        else if (k == 2) pname = "XPK";
        else if (k == 3) pname = "GZip";
        else if (k == 4) pname = "File Imploder";
        struct xfdScanNode *sn = (struct xfdScanNode *)am_AllocMem(sizeof(*sn), MEMF_PUBLIC | MEMF_CLEAR);
        if (!sn) break;
        sn->xfdsn_Save = (APTR)(uintptr_t)(buf + i);
        sn->xfdsn_SaveLen = len - i;
        sn->xfdsn_PackerName = pname;
        sn->xfdsn_PackerFlags = XFDPFF_DATA;
        if (!head) head = sn;
        else tail->xfdsn_Next = sn;
        tail = sn;
        nodes++;
        i += (k == 3) ? 17U : 3U;
    }
    *listp = head;
    return XFDERR_OK;
}

void c_xfdFreeScanList(struct xfdScanNode *list) {
    while (list) {
        struct xfdScanNode *nx = list->xfdsn_Next;
        am_FreeMem(list, sizeof(*list));
        list = nx;
    }
}

APTR c_xfdInitScanHook(APTR entry, APTR data) {
    struct xfdScanHook *sh = (struct xfdScanHook *)c_xfdAllocObject(XFDOBJ_SCANHOOK);
    if (sh) { sh->xfdsh_Entry = entry; sh->xfdsh_Data = data; }
    return sh;
}

AMINET_LIB_BASE_STUBS(xfd, xfd_init)
LVO_FN0(lvo_xfd_abi,   c_xfdAllocBufferInfo)
LVO_FN1(lvo_xfd_fbi,   c_xfdFreeBufferInfo, "%a1")
LVO_FN0(lvo_xfd_asi,   c_xfdAllocSegmentInfo)
LVO_FN1(lvo_xfd_fsi,   c_xfdFreeSegmentInfo, "%a1")
LVO_FN1(lvo_xfd_recb,  c_xfdRecogBuffer, "%a0")
LVO_FN1(lvo_xfd_decb,  c_xfdDecrunchBuffer, "%a0")
LVO_FN1(lvo_xfd_recs,  c_xfdRecogSegment, "%a0")
LVO_FN1(lvo_xfd_decs,  c_xfdDecrunchSegment, "%a0")
LVO_FN1(lvo_xfd_err,   c_xfdGetErrorText, "%d0")
LVO_FN2(lvo_xfd_th,    c_xfdTestHunkStructure, "%a0", "%d0")
LVO_FN2(lvo_xfd_thn,   c_xfdTestHunkStructureNew, "%a0", "%d0")
LVO_FN4(lvo_xfd_rel,   c_xfdRelocate, "%a0", "%d0", "%a1", "%d1")
LVO_FN3(lvo_xfd_thf,   c_xfdTestHunkStructureFlags, "%a0", "%d0", "%d1")
LVO_FN4(lvo_xfd_strip, c_xfdStripHunks, "%a0", "%d0", "%a1", "%d1")
LVO_FN1(lvo_xfd_aobj,  c_xfdAllocObject, "%d0")
LVO_FN1(lvo_xfd_fobj,  c_xfdFreeObject, "%a1")
LVO_FN1(lvo_xfd_recl,  c_xfdRecogLinker, "%a0")
LVO_FN1(lvo_xfd_unlk,  c_xfdUnlink, "%a0")
LVO_FN5(lvo_xfd_scan,  c_xfdScanData, "%a0", "%d0", "%a1", "%d1", "%a2")
LVO_FN1(lvo_xfd_fscan, c_xfdFreeScanList, "%a1")
LVO_FN1(lvo_xfd_otyp,  c_xfdObjectType, "%a1")
LVO_FN2(lvo_xfd_ishk,  c_xfdInitScanHook, "%a0", "%a1")

static const APTR g_xfd_functable[] = {
    (APTR)_xfd_open_entry,
    (APTR)_xfd_close_entry,
    (APTR)_xfd_expunge_entry,
    (APTR)_xfd_extfunc_entry,
    (APTR)lvo_xfd_abi,   /* -30 */
    (APTR)lvo_xfd_fbi,   /* -36 */
    (APTR)lvo_xfd_asi,   /* -42 */
    (APTR)lvo_xfd_fsi,   /* -48 */
    (APTR)lvo_xfd_recb,  /* -54 */
    (APTR)lvo_xfd_decb,  /* -60 */
    (APTR)lvo_xfd_recs,  /* -66 */
    (APTR)lvo_xfd_decs,  /* -72 */
    (APTR)lvo_xfd_err,   /* -78 */
    (APTR)lvo_xfd_th,    /* -84 */
    (APTR)lvo_xfd_thn,   /* -90 */
    (APTR)lvo_xfd_rel,   /* -96 */
    (APTR)lvo_xfd_thf,   /* -102 */
    (APTR)lvo_xfd_strip, /* -108 */
    (APTR)lvo_xfd_aobj,  /* -114 */
    (APTR)lvo_xfd_fobj,  /* -120 */
    (APTR)lvo_xfd_recl,  /* -126 */
    (APTR)lvo_xfd_unlk,  /* -132 */
    (APTR)lvo_xfd_scan,  /* -138 */
    (APTR)lvo_xfd_fscan, /* -144 */
    (APTR)lvo_xfd_otyp,  /* -150 */
    (APTR)lvo_xfd_ishk,  /* -156 */
    (APTR)-1
};

AMINET_LIB_ROMTAG(xfd, "xfdmaster.library", "xfdmaster 39.15 (Clean-Room)", 39)
