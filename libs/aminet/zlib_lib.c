/* Clean-room zlib.library v3.2 (on-disk Amiga Hunk shared library).
 * Exact public zlib_lib.fd ABI (20 LVOs: -30..-144) backed by zlib_core.h.
 * 0 B ROM cost — staged into SYS:Libs/zlib.library.
 */
#include "zlib_core.h"

#define GZ_MODE_OLDFILE 1005L
#define GZ_MODE_NEWFILE 1006L

typedef struct gz_han {
    BPTR   fh;
    int    owns_fh;
    int    is_write;
    int    level;
    UBYTE *buf;
    ULONG  len;
    ULONG  cap;
    ULONG  pos;
} gz_han_t;

static struct Library *g_dos = NULL;

struct Library *zlb_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 3;
    lib->lib_Revision = 2;
    g_dos = am_OpenLibrary("dos.library", 36);
    return lib;
}

static UBYTE *gz_read_all(BPTR fh, ULONG *out_len, ULONG *out_cap) {
    ULONG cap = 4096U, len = 0;
    UBYTE *buf = (UBYTE *)am_AllocMem(cap, MEMF_PUBLIC);
    if (!buf) return NULL;
    for (;;) {
        if (len + 2048U > cap) {
            ULONG ncap = cap * 2U;
            if (ncap > 2U * 1024U * 1024U) break;
            UBYTE *nb = (UBYTE *)am_AllocMem(ncap, MEMF_PUBLIC);
            if (!nb) break;
            memcpy(nb, buf, len);
            am_FreeMem(buf, cap);
            buf = nb; cap = ncap;
        }
        LONG got = am_dos_Read(g_dos, fh, buf + len, (LONG)(cap - len));
        if (got <= 0) break;
        len += (ULONG)got;
    }
    *out_len = len;
    if (out_cap) *out_cap = cap;
    return buf;
}

APTR c_GZ_OpenFromFH(BPTR fh, ULONG openmode, ULONG strategy, ULONG level) {
    (void)strategy;
    if (!fh) return NULL;
    if (!g_dos) g_dos = am_OpenLibrary("dos.library", 36);
    if (!g_dos) return NULL;
    gz_han_t *h = (gz_han_t *)am_AllocMem(sizeof(*h), MEMF_PUBLIC | MEMF_CLEAR);
    if (!h) return NULL;
    h->fh = fh;
    h->level = (level > 9) ? 6 : (int)level;
    if (openmode == GZ_MODE_NEWFILE) {
        h->is_write = 1;
        h->cap = 4096U;
        h->buf = (UBYTE *)am_AllocMem(h->cap, MEMF_PUBLIC);
        if (!h->buf) { am_FreeMem(h, sizeof(*h)); return NULL; }
    } else {
        ULONG rlen = 0, rcap = 0;
        UBYTE *raw = gz_read_all(fh, &rlen, &rcap);
        if (!raw) { am_FreeMem(h, sizeof(*h)); return NULL; }
        if (rlen >= 18 && raw[0] == 0x1FU && raw[1] == 0x8BU && raw[2] == 0x08U) {
            ULONG cap = rlen * 4U + 1024U;
            if (cap < 4096U) cap = 4096U;
            int ok = 0;
            while (cap <= 2U * 1024U * 1024U) {
                UBYTE *dec = (UBYTE *)am_AllocMem(cap, MEMF_PUBLIC);
                if (!dec) break;
                ULONG dlen = cap;
                int rc = zc_gzip_uncompress(dec, &dlen, raw, rlen);
                if (rc == ZC_OK) {
                    h->buf = dec; h->cap = cap; h->len = dlen; ok = 1; break;
                }
                am_FreeMem(dec, cap);
                if (rc != ZC_ERR_BUF) break;
                cap *= 2U;
            }
            am_FreeMem(raw, rcap);
            if (!ok) { am_FreeMem(h, sizeof(*h)); return NULL; }
        } else {
            h->buf = raw;
            h->len = rlen;
            h->cap = rcap;
        }
    }
    return h;
}

APTR c_GZ_Open(CONST_STRPTR fname, ULONG openmode, ULONG strategy, ULONG level) {
    if (!fname) return NULL;
    if (!g_dos) g_dos = am_OpenLibrary("dos.library", 36);
    if (!g_dos) return NULL;
    BPTR fh = am_dos_Open(g_dos, fname, (LONG)openmode);
    if (!fh) return NULL;
    gz_han_t *h = (gz_han_t *)c_GZ_OpenFromFH(fh, openmode, strategy, level);
    if (!h) { am_dos_Close(g_dos, fh); return NULL; }
    h->owns_fh = 1;
    return h;
}

LONG c_GZ_Close(APTR handle) {
    if (!handle) return -1;
    gz_han_t *h = (gz_han_t *)handle;
    LONG rc = 0;
    if (h->is_write && g_dos && h->fh) {
        ULONG cap = h->len + (h->len >> 3) + 64U;
        UBYTE *gz = (UBYTE *)am_AllocMem(cap, MEMF_PUBLIC);
        if (gz) {
            ULONG glen = cap;
            if (zc_gzip_compress(gz, &glen, h->buf, h->len, h->level) == ZC_OK) {
                am_dos_Write(g_dos, h->fh, gz, (LONG)glen);
            } else {
                rc = -1;
            }
            am_FreeMem(gz, cap);
        } else rc = -1;
    }
    if (h->owns_fh && g_dos && h->fh) am_dos_Close(g_dos, h->fh);
    if (h->buf && h->cap) am_FreeMem(h->buf, h->cap);
    am_FreeMem(h, sizeof(*h));
    return rc;
}

LONG c_GZ_Read(APTR handle, APTR buf, ULONG len) {
    if (!handle || !buf || !len) return 0;
    gz_han_t *h = (gz_han_t *)handle;
    if (h->is_write || h->pos >= h->len) return 0;
    ULONG rem = h->len - h->pos;
    ULONG cp = rem < len ? rem : len;
    memcpy(buf, h->buf + h->pos, cp);
    h->pos += cp;
    return (LONG)cp;
}

STRPTR c_GZ_FGetS(APTR handle, STRPTR buf, ULONG len) {
    if (!handle || !buf || len < 2) return NULL;
    gz_han_t *h = (gz_han_t *)handle;
    if (h->is_write || h->pos >= h->len) return NULL;
    ULONG o = 0;
    while (o + 1 < len && h->pos < h->len) {
        UBYTE c = h->buf[h->pos++];
        buf[o++] = (char)c;
        if (c == '\n') break;
    }
    buf[o] = '\0';
    return buf;
}

LONG c_GZ_FGetC(APTR handle) {
    if (!handle) return -1;
    gz_han_t *h = (gz_han_t *)handle;
    if (h->is_write || h->pos >= h->len) return -1;
    return (LONG)h->buf[h->pos++];
}

LONG c_GZ_Write(APTR handle, const APTR buf, ULONG len) {
    if (!handle || !buf || !len) return 0;
    gz_han_t *h = (gz_han_t *)handle;
    if (!h->is_write) return -1;
    if (h->len + len > h->cap) {
        ULONG ncap = h->cap ? h->cap * 2U : 4096U;
        while (ncap < h->len + len) ncap *= 2U;
        if (ncap > 2U * 1024U * 1024U) return -1;
        UBYTE *nb = (UBYTE *)am_AllocMem(ncap, MEMF_PUBLIC);
        if (!nb) return -1;
        if (h->buf && h->len) memcpy(nb, h->buf, h->len);
        if (h->buf && h->cap) am_FreeMem(h->buf, h->cap);
        h->buf = nb; h->cap = ncap;
    }
    memcpy(h->buf + h->len, buf, len);
    h->len += len;
    return (LONG)len;
}

LONG c_GZ_CompressMem(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dlen,
                      ULONG strategy, ULONG level, ULONG *poutlen) {
    (void)strategy;
    ULONG out = dlen;
    int lv = (level > 9) ? 6 : (int)level;
    int rc = zc_zlib_compress(dst, &out, src, slen, lv);
    if (rc == ZC_OK && poutlen) *poutlen = out;
    return (LONG)rc;
}

LONG c_GZ_DecompressMem(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dlen) {
    ULONG out = dlen;
    int rc = zc_zlib_uncompress(dst, &out, src, slen, NULL);
    return (rc == ZC_OK) ? (LONG)out : (LONG)rc;
}

ULONG c_GZ_FileLength(APTR handle) {
    return handle ? ((gz_han_t *)handle)->len : 0;
}

AMINET_LIB_BASE_STUBS(zlb, zlb_init)
LVO_FN4(lvo_zlb_open,   c_GZ_Open,          "%a0", "%d0", "%d1", "%d2")
LVO_FN4(lvo_zlb_openfh, c_GZ_OpenFromFH,    "%a0", "%d0", "%d1", "%d2")
LVO_FN1(lvo_zlb_close,  c_GZ_Close,         "%a0")
LVO_FN3(lvo_zlb_read,   c_GZ_Read,          "%a0", "%a1", "%d0")
LVO_FN3(lvo_zlb_fgets,  c_GZ_FGetS,         "%a0", "%a1", "%d0")
LVO_FN1(lvo_zlb_fgetc,  c_GZ_FGetC,         "%a0")
LVO_FN3(lvo_zlb_write,  c_GZ_Write,         "%a0", "%a1", "%d0")
LVO_FN7(lvo_zlb_cmem,   c_GZ_CompressMem,   "%a0", "%d0", "%a1", "%d1", "%d2", "%d3", "%a2")
LVO_FN4(lvo_zlb_dmem,   c_GZ_DecompressMem, "%a0", "%d0", "%a1", "%d1")
LVO_FN1(lvo_zlb_flen,   c_GZ_FileLength,    "%a0")

static const APTR g_zlb_functable[] = {
    (APTR)_zlb_open_entry,
    (APTR)_zlb_close_entry,
    (APTR)_zlb_expunge_entry,
    (APTR)_zlb_extfunc_entry,
    (APTR)lvo_zlb_open,   /* -30 GZ_Open */
    (APTR)lvo_zlb_openfh, /* -36 GZ_OpenFromFH */
    (APTR)lvo_zlb_close,  /* -42 GZ_Close */
    (APTR)lvo_zlb_read,   /* -48 GZ_Read */
    (APTR)lvo_zlb_fgets,  /* -54 GZ_FGetS */
    (APTR)lvo_zlb_fgetc,  /* -60 GZ_FGetC */
    (APTR)lvo_zlb_write,  /* -66 GZ_Write */
    (APTR)lvo_zlb_open,   /* -72 PPCGZ_Open */
    (APTR)lvo_zlb_openfh, /* -78 PPCGZ_OpenFromFH */
    (APTR)lvo_zlb_close,  /* -84 PPCGZ_Close */
    (APTR)lvo_zlb_read,   /* -90 PPCGZ_Read */
    (APTR)lvo_zlb_fgets,  /* -96 PPCGZ_FGetS */
    (APTR)lvo_zlb_fgetc,  /* -102 PPCGZ_FGetC */
    (APTR)lvo_zlb_write,  /* -108 PPCGZ_Write */
    (APTR)lvo_zlb_cmem,   /* -114 GZ_CompressMem */
    (APTR)lvo_zlb_dmem,   /* -120 GZ_DecompressMem */
    (APTR)lvo_zlb_cmem,   /* -126 PPCGZ_CompressMem */
    (APTR)lvo_zlb_dmem,   /* -132 PPCGZ_DecompressMem */
    (APTR)lvo_zlb_flen,   /* -138 GZ_FileLength */
    (APTR)lvo_zlb_flen,   /* -144 PPCGZ_FileLength */
    (APTR)-1
};

AMINET_LIB_ROMTAG(zlb, "zlib.library", "zlib 3.2 (Clean-Room)", 3)
