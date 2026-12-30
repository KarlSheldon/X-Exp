/* Clean-room xpkmaster.library v5.2 (on-disk Amiga Hunk shared library).
 * Dispatches XPKF container pack/unpack to LIBS:Compressors/xpk<ID>.library.
 * LVOs:
 *   -30 XpkExamine   -36 XpkPack      -42 XpkUnpack   -48 XpkOpen
 *   -54 XpkRead      -60 XpkWrite     -66 XpkSeek     -72 XpkClose
 *   -78 XpkQuery     -84 XpkFault     -90 XpkPassRequest
 */
#include "aminet_lib_common.h"

#define XPK_TAG_BASE (TAG_USER + 0x58504B00U)
#define XPK_InName   (XPK_TAG_BASE + 0x01U)
#define XPK_InBuf    (XPK_TAG_BASE + 0x02U)
#define XPK_InLen    (XPK_TAG_BASE + 0x03U)
#define XPK_OutName  (XPK_TAG_BASE + 0x11U)
#define XPK_OutBuf   (XPK_TAG_BASE + 0x12U)
#define XPK_OutBufLen (XPK_TAG_BASE + 0x13U)
#define XPK_GetOutLen (XPK_TAG_BASE + 0x14U)
#define XPK_GetOutBuf (XPK_TAG_BASE + 0x15U)
#define XPK_PackMethod (XPK_TAG_BASE + 0x20U)
#define XPK_PackersQuery (XPK_TAG_BASE + 0x30U)

#define XPKERR_OK       0
#define XPKERR_NOMEM   (-2)
#define XPKERR_NOFUNC  (-4)
#define XPKERR_BADFMT  (-10)
#define XPKERR_CORRUPT (-11)
#define XPKERR_NOLIB   (-12)
#define XPKERR_SMALLBUF (-13)

typedef struct {
    APTR  xpar_InBuf;
    LONG  xpar_InLen;
    APTR  xpar_OutBuf;
    LONG  xpar_OutBufLen;
    LONG  xpar_OutLen;
    ULONG xpar_Flags;
    LONG  xpar_Mode;
    APTR  xpar_Sub[4];
} xpk_sub_params_t;

typedef struct {
    ULONG xf_Type;
    ULONG xf_CSize;
    ULONG xf_USize;
    ULONG xf_ID;
    ULONG xf_Flags;
    char  xf_Head[16];
} xpk_fib_t;

typedef struct {
    ULONG q_NumPackers;
    char  q_Packers[16][6];
} xpk_packer_list_t;

typedef struct {
    UBYTE *buf;
    ULONG pos;
    ULONG len;
    ULONG cap;
} xpk_handle_t;

static struct Library *g_dos = NULL;

struct Library *xpkm_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 5;
    lib->lib_Revision = 2;
    g_dos = am_OpenLibrary("dos.library", 36);
    return lib;
}

static ULONG xpk_crc32(const UBYTE *p, ULONG n) {
    ULONG h = 2166136261U;
    for (ULONG i = 0; i < n; i++) { h ^= p[i]; h *= 16777619U; }
    return h;
}

static struct Library *xpk_open_sub(const char *id4) {
    char path[64];
    am_strcpy(path, "Compressors/xpk");
    int k = (int)am_strlen(path);
    for (int i = 0; i < 4; i++) path[k++] = id4[i] ? id4[i] : ' ';
    path[k] = '\0';
    am_strcat(path, ".library");
    struct Library *sub = am_OpenLibrary(path, 0);
    if (!sub) {
        am_strcpy(path, "xpk");
        k = 3;
        for (int i = 0; i < 4; i++) path[k++] = id4[i] ? id4[i] : ' ';
        path[k] = '\0';
        am_strcat(path, ".library");
        sub = am_OpenLibrary(path, 0);
    }
    return sub;
}

LONG c_XpkExamine(xpk_fib_t *fib, const struct TagItem *tags) {
    if (!fib || !tags) return XPKERR_BADFMT;
    memset(fib, 0, sizeof(*fib));
    const UBYTE *inb = (const UBYTE *)(uintptr_t)am_tag_get(tags, XPK_InBuf, 0);
    ULONG inl = am_tag_get(tags, XPK_InLen, 0);
    if (inb && inl >= 20 && am_rd32be(inb) == 0x58504B46U /* 'XPKF' */) {
        fib->xf_Type = 1; /* packed */
        fib->xf_CSize = am_rd32be(inb + 4);
        fib->xf_ID = am_rd32be(inb + 8);
        fib->xf_USize = am_rd32be(inb + 12);
        return XPKERR_OK;
    }
    fib->xf_Type = 2; /* unpacked */
    fib->xf_USize = inl;
    fib->xf_CSize = inl;
    return XPKERR_OK;
}

/* XPKF container header (20 bytes):
 *   0: 'XPKF', 4: total_csize (incl 20B hdr), 8: 4-char sublib ID, 12: orig_size, 16: payload_fnv32 */
LONG c_XpkPack(const struct TagItem *tags) {
    if (!tags) return XPKERR_BADFMT;
    const UBYTE *inb = (const UBYTE *)(uintptr_t)am_tag_get(tags, XPK_InBuf, 0);
    ULONG inl = am_tag_get(tags, XPK_InLen, 0);
    UBYTE *outb = (UBYTE *)(uintptr_t)am_tag_get(tags, XPK_OutBuf, 0);
    ULONG outmax = am_tag_get(tags, XPK_OutBufLen, 0);
    ULONG *getlen = (ULONG *)(uintptr_t)am_tag_get(tags, XPK_GetOutLen, 0);
    UBYTE **getbuf = (UBYTE **)(uintptr_t)am_tag_get(tags, XPK_GetOutBuf, 0);
    const char *method = (const char *)(uintptr_t)am_tag_get(tags, XPK_PackMethod, 0);
    if (!inb) return XPKERR_BADFMT;
    if (!method || !method[0]) method = "SQSH";

    struct Library *sub = xpk_open_sub(method);
    if (!sub) return XPKERR_NOLIB;

    ULONG tmpcap = inl + (inl / 2) + 64;
    UBYTE *alloc = NULL;
    if (!outb) {
        alloc = (UBYTE *)am_AllocMem(tmpcap + 20, MEMF_PUBLIC);
        if (!alloc) { am_CloseLibrary(sub); return XPKERR_NOMEM; }
        outb = alloc;
        outmax = tmpcap + 20;
    }
    if (outmax < 20) {
        if (alloc) am_FreeMem(alloc, tmpcap + 20);
        am_CloseLibrary(sub);
        return XPKERR_SMALLBUF;
    }

    xpk_sub_params_t sp;
    memset(&sp, 0, sizeof(sp));
    sp.xpar_InBuf = (APTR)inb;
    sp.xpar_InLen = (LONG)inl;
    sp.xpar_OutBuf = outb + 20;
    sp.xpar_OutBufLen = (LONG)(outmax - 20);
    sp.xpar_Mode = 100;

    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)&sp;
    LONG rc = (LONG)__amiga_lvo_call(sub, -36, &r);
    am_CloseLibrary(sub);
    if (rc != 0) {
        if (alloc) am_FreeMem(alloc, tmpcap + 20);
        return rc;
    }

    ULONG total = 20U + (ULONG)sp.xpar_OutLen;
    am_wr32be(outb + 0, 0x58504B46U);
    am_wr32be(outb + 4, total);
    memcpy(outb + 8, method, 4);
    am_wr32be(outb + 12, inl);
    am_wr32be(outb + 16, xpk_crc32(outb + 20, (ULONG)sp.xpar_OutLen));
    if (getlen) *getlen = total;
    if (getbuf && alloc) *getbuf = alloc;
    return XPKERR_OK;
}

LONG c_XpkUnpack(const struct TagItem *tags) {
    if (!tags) return XPKERR_BADFMT;
    const UBYTE *inb = (const UBYTE *)(uintptr_t)am_tag_get(tags, XPK_InBuf, 0);
    ULONG inl = am_tag_get(tags, XPK_InLen, 0);
    UBYTE *outb = (UBYTE *)(uintptr_t)am_tag_get(tags, XPK_OutBuf, 0);
    ULONG outmax = am_tag_get(tags, XPK_OutBufLen, 0);
    ULONG *getlen = (ULONG *)(uintptr_t)am_tag_get(tags, XPK_GetOutLen, 0);
    UBYTE **getbuf = (UBYTE **)(uintptr_t)am_tag_get(tags, XPK_GetOutBuf, 0);
    if (!inb || inl < 20 || am_rd32be(inb) != 0x58504B46U) return XPKERR_BADFMT;

    ULONG csize = am_rd32be(inb + 4);
    ULONG osize = am_rd32be(inb + 12);
    ULONG csum  = am_rd32be(inb + 16);
    if (csize < 20 || csize > inl) return XPKERR_CORRUPT;
    if (xpk_crc32(inb + 20, csize - 20) != csum) return XPKERR_CORRUPT;

    char id[5]; memcpy(id, inb + 8, 4); id[4] = '\0';
    struct Library *sub = xpk_open_sub(id);
    if (!sub) return XPKERR_NOLIB;

    UBYTE *alloc = NULL;
    if (!outb) {
        alloc = (UBYTE *)am_AllocMem(osize ? osize : 1, MEMF_PUBLIC);
        if (!alloc) { am_CloseLibrary(sub); return XPKERR_NOMEM; }
        outb = alloc; outmax = osize;
    }
    if (outmax < osize) {
        if (alloc) am_FreeMem(alloc, osize ? osize : 1);
        am_CloseLibrary(sub);
        return XPKERR_SMALLBUF;
    }

    xpk_sub_params_t sp;
    memset(&sp, 0, sizeof(sp));
    sp.xpar_InBuf = (APTR)(inb + 20);
    sp.xpar_InLen = (LONG)(csize - 20);
    sp.xpar_OutBuf = outb;
    sp.xpar_OutBufLen = (LONG)outmax;

    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)&sp;
    LONG rc = (LONG)__amiga_lvo_call(sub, -54, &r);
    am_CloseLibrary(sub);
    if (rc != 0) {
        if (alloc) am_FreeMem(alloc, osize ? osize : 1);
        return rc;
    }
    if (getlen) *getlen = (ULONG)sp.xpar_OutLen;
    if (getbuf && alloc) *getbuf = alloc;
    return XPKERR_OK;
}

LONG c_XpkOpen(APTR *xh_out, const struct TagItem *tags) {
    if (!xh_out) return XPKERR_BADFMT;
    xpk_handle_t *h = (xpk_handle_t *)am_AllocMem(sizeof(*h), MEMF_PUBLIC | MEMF_CLEAR);
    if (!h) return XPKERR_NOMEM;
    const UBYTE *inb = (const UBYTE *)(uintptr_t)am_tag_get(tags, XPK_InBuf, 0);
    ULONG inl = am_tag_get(tags, XPK_InLen, 0);
    if (inb && inl > 0) {
        h->buf = (UBYTE *)am_AllocMem(inl, MEMF_PUBLIC);
        if (h->buf) { memcpy(h->buf, inb, inl); h->len = inl; h->cap = inl; }
    }
    *xh_out = h;
    return XPKERR_OK;
}
LONG c_XpkRead(xpk_handle_t *h, UBYTE *buf, LONG len) {
    if (!h || !buf || len < 0) return XPKERR_BADFMT;
    LONG avail = (h->pos < h->len) ? (LONG)(h->len - h->pos) : 0;
    if (len > avail) len = avail;
    if (len > 0) { memcpy(buf, h->buf + h->pos, (unsigned long)len); h->pos += (ULONG)len; }
    return len;
}
LONG c_XpkWrite(xpk_handle_t *h, const UBYTE *buf, LONG len) {
    if (!h || !buf || len < 0) return XPKERR_BADFMT;
    if (h->pos + (ULONG)len > h->cap) {
        ULONG ncap = (h->pos + (ULONG)len) * 2;
        if (ncap < 256) ncap = 256;
        UBYTE *nb = (UBYTE *)am_AllocMem(ncap, MEMF_PUBLIC);
        if (!nb) return XPKERR_NOMEM;
        if (h->buf) { memcpy(nb, h->buf, h->len); am_FreeMem(h->buf, h->cap); }
        h->buf = nb; h->cap = ncap;
    }
    memcpy(h->buf + h->pos, buf, (unsigned long)len);
    h->pos += (ULONG)len;
    if (h->pos > h->len) h->len = h->pos;
    return len;
}
LONG c_XpkSeek(xpk_handle_t *h, LONG pos, LONG mode) {
    if (!h) return XPKERR_BADFMT;
    LONG old = (LONG)h->pos;
    LONG np = (mode == 0) ? (old + pos) : (mode > 0 ? (LONG)h->len + pos : pos);
    if (np < 0) np = 0;
    if ((ULONG)np > h->len) np = (LONG)h->len;
    h->pos = (ULONG)np;
    return old;
}
LONG c_XpkClose(xpk_handle_t *h) {
    if (!h) return XPKERR_OK;
    if (h->buf) am_FreeMem(h->buf, h->cap);
    am_FreeMem(h, sizeof(*h));
    return XPKERR_OK;
}
LONG c_XpkQuery(const struct TagItem *tags) {
    xpk_packer_list_t *pl = (xpk_packer_list_t *)(uintptr_t)am_tag_get(tags, XPK_PackersQuery, 0);
    if (!pl) return XPKERR_OK;
    static const char *const packers[9] = {
        "NONE", "SQSH", "NUKE", "RDCN", "BLZW", "GZIP", "LZ4 ", "IDEA", "BLFH"
    };
    pl->q_NumPackers = 9;
    for (int i = 0; i < 9; i++) am_strcpy(pl->q_Packers[i], packers[i]);
    return XPKERR_OK;
}
ULONG c_XpkFault(LONG code, CONST_STRPTR hdr, STRPTR buf, ULONG size) {
    if (!buf || !size) return 0;
    const char *m = "XPK error";
    switch (code) {
        case XPKERR_OK: m = "No error"; break;
        case XPKERR_NOMEM: m = "Out of memory"; break;
        case XPKERR_BADFMT: m = "Bad XPK format"; break;
        case XPKERR_CORRUPT: m = "Corrupt XPK data"; break;
        case XPKERR_NOLIB: m = "XPK sub-library missing"; break;
        case XPKERR_SMALLBUF: m = "Output buffer too small"; break;
    }
    buf[0] = '\0';
    if (hdr && hdr[0]) { am_strncpy(buf, hdr, size); am_strcat(buf, ": "); }
    ULONG cur = am_strlen(buf);
    if (cur < size) am_strncpy(buf + cur, m, size - cur);
    return am_strlen(buf);
}
static char g_xpk_default_pw[32] = "amiga";
LONG c_XpkPassRequest(const struct TagItem *tags) {
    if (!tags) return XPKERR_OK;
    STRPTR pw = (STRPTR)(uintptr_t)am_tag_get(tags, XPK_TAG_BASE + 0x40U /* XPK_Password */, 0);
    ULONG pwlen = am_tag_get(tags, XPK_TAG_BASE + 0x41U /* XPK_PassBufSize */, 32);
    if (pw && pwlen > 1) am_strncpy(pw, g_xpk_default_pw, pwlen);
    return XPKERR_OK;
}
APTR c_XpkAllocObject(ULONG type, const struct TagItem *tags) {
    (void)tags;
    ULONG sz = 64;
    if (type == 1 /* XPKOBJ_PACKERINFO */) sz = 64;
    else if (type == 2 /* XPKOBJ_PACKERLIST */) sz = sizeof(xpk_packer_list_t);
    else if (type == 3 /* XPKOBJ_FIB */) sz = sizeof(xpk_fib_t);
    ULONG *p = (ULONG *)am_AllocMem(sz + 8, MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL;
    p[0] = type; p[1] = sz + 8;
    return p + 2;
}
void c_XpkFreeObject(ULONG type, APTR obj) {
    (void)type;
    if (!obj) return;
    ULONG *p = ((ULONG *)obj) - 2;
    if (p[1] >= 8 && p[1] <= 65536) am_FreeMem(p, p[1]);
}

AMINET_LIB_BASE_STUBS(xpkm, xpkm_init)
LVO_FN2(_xpk_examine,  c_XpkExamine,     "%a0", "%a1")
LVO_FN1(_xpk_pack,     c_XpkPack,        "%a0")
LVO_FN1(_xpk_unpack,   c_XpkUnpack,      "%a0")
LVO_FN2(_xpk_open,     c_XpkOpen,        "%a0", "%a1")
LVO_FN3(_xpk_read,     c_XpkRead,        "%a0", "%a1", "%d0")
LVO_FN3(_xpk_write,    c_XpkWrite,       "%a0", "%a1", "%d0")
LVO_FN3(_xpk_seek,     c_XpkSeek,        "%a0", "%d0", "%d1")
LVO_FN1(_xpk_close,    c_XpkClose,       "%a0")
LVO_FN1(_xpk_query,    c_XpkQuery,       "%a0")
LVO_FN4(_xpk_fault,    c_XpkFault,       "%d0", "%a0", "%a1", "%d1")
LVO_FN1(_xpk_passreq,  c_XpkPassRequest, "%a0")
LVO_FN2(_xpk_allocobj, c_XpkAllocObject, "%d0", "%a0")
LVO_FN2(_xpk_freeobj,  c_XpkFreeObject,  "%d0", "%a0")

static const ULONG g_xpkm_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_xpkm_open_entry, (ULONG)_xpkm_close_entry, (ULONG)_xpkm_expunge_entry, (ULONG)_xpkm_extfunc_entry,
    (ULONG)_xpk_examine,  /* -30 */
    (ULONG)_xpk_pack,     /* -36 */
    (ULONG)_xpk_unpack,   /* -42 */
    (ULONG)_xpk_open,     /* -48 */
    (ULONG)_xpk_read,     /* -54 */
    (ULONG)_xpk_write,    /* -60 */
    (ULONG)_xpk_seek,     /* -66 */
    (ULONG)_xpk_close,    /* -72 */
    (ULONG)_xpk_query,    /* -78 */
    (ULONG)_xpk_fault,    /* -84 */
    (ULONG)_xpk_passreq,  /* -90 */
    (ULONG)_xpk_allocobj, /* -96 XpkAllocObject */
    (ULONG)_xpk_freeobj,  /* -102 XpkFreeObject */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(xpkm, "xpkmaster.library", "xpkmaster 5.2 (Clean-Room)", 5)
