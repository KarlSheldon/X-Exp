/* Clean-room z.library v51.2 (on-disk Amiga Hunk shared library).
 * Exact public z_lib.fd ABI (41 LVOs: -30..-270) backed by zlib_core.h.
 * 0 B ROM cost — staged into SYS:Libs/z.library.
 */
#include "zlib_core.h"

#define Z_NO_FLUSH       0
#define Z_FINISH         4
#define Z_OK             0
#define Z_STREAM_END     1
#define Z_STREAM_ERROR  (-2)
#define Z_DATA_ERROR    (-3)
#define Z_MEM_ERROR     (-4)
#define Z_BUF_ERROR     (-5)

typedef APTR (*z_alloc_fn)(APTR opaque, ULONG items, ULONG size);
typedef void (*z_free_fn)(APTR opaque, APTR addr);

struct z_stream_s {
    UBYTE *next_in;
    ULONG  avail_in;
    ULONG  total_in;
    UBYTE *next_out;
    ULONG  avail_out;
    ULONG  total_out;
    char  *msg;
    APTR   state;
    z_alloc_fn zalloc;
    z_free_fn  zfree;
    APTR   opaque;
    LONG   data_type;
    ULONG  adler;
    ULONG  reserved;
};

#define ZST_INIT_CAP 4096U
#define ZST_MAX_CAP  (2U * 1024U * 1024U)

typedef struct {
    int    is_deflate;
    int    level;
    int    wbits;
    int    finished;
    UBYTE *in_buf;
    ULONG  in_len;
    ULONG  in_cap;
    UBYTE *out_buf;
    ULONG  out_len;
    ULONG  out_pos;
    ULONG  out_cap;
} z_state_t;

struct Library *zl_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 51;
    lib->lib_Revision = 2;
    return lib;
}

static int zst_append(UBYTE **buf, ULONG *len, ULONG *cap, const UBYTE *src, ULONG n) {
    if (!n) return Z_OK;
    if (*len + n > *cap) {
        ULONG ncap = *cap ? (*cap * 2U) : ZST_INIT_CAP;
        while (ncap < *len + n) ncap *= 2U;
        if (ncap > ZST_MAX_CAP) return Z_MEM_ERROR;
        UBYTE *nb = (UBYTE *)am_AllocMem(ncap, MEMF_PUBLIC);
        if (!nb) return Z_MEM_ERROR;
        if (*buf && *len) memcpy(nb, *buf, *len);
        if (*buf && *cap) am_FreeMem(*buf, *cap);
        *buf = nb;
        *cap = ncap;
    }
    memcpy(*buf + *len, src, n);
    *len += n;
    return Z_OK;
}

static z_state_t *zst_alloc(int is_deflate, int level, int wbits) {
    z_state_t *st = (z_state_t *)am_AllocMem(sizeof(*st), MEMF_PUBLIC | MEMF_CLEAR);
    if (!st) return NULL;
    st->is_deflate = is_deflate;
    st->level = (level < 0) ? 6 : (level > 9 ? 9 : level);
    st->wbits = wbits;
    return st;
}

static void zst_free(z_state_t *st) {
    if (!st) return;
    if (st->in_buf && st->in_cap) am_FreeMem(st->in_buf, st->in_cap);
    if (st->out_buf && st->out_cap) am_FreeMem(st->out_buf, st->out_cap);
    am_FreeMem(st, sizeof(*st));
}

CONST_STRPTR c_ZlibVersion(void) { return "1.2.13"; }

LONG c_DeflateInit2(struct z_stream_s *strm, LONG level, LONG method, LONG wbits, LONG memLevel, LONG strategy) {
    (void)method; (void)memLevel; (void)strategy;
    if (!strm) return Z_STREAM_ERROR;
    z_state_t *st = zst_alloc(1, (int)level, (int)wbits);
    if (!st) return Z_MEM_ERROR;
    strm->state = st;
    strm->total_in = 0; strm->total_out = 0; strm->msg = NULL; strm->adler = 1UL;
    return Z_OK;
}

LONG c_DeflateInit(struct z_stream_s *strm, LONG level) {
    return c_DeflateInit2(strm, level, 8, 15, 8, 0);
}

LONG c_Deflate(struct z_stream_s *strm, LONG flush) {
    if (!strm || !strm->state) return Z_STREAM_ERROR;
    z_state_t *st = (z_state_t *)strm->state;
    if (!st->is_deflate) return Z_STREAM_ERROR;
    if (strm->avail_in && strm->next_in) {
        int rc = zst_append(&st->in_buf, &st->in_len, &st->in_cap, strm->next_in, strm->avail_in);
        if (rc != Z_OK) return rc;
        strm->adler = zc_adler32(strm->adler, strm->next_in, strm->avail_in);
        strm->total_in += strm->avail_in;
        strm->next_in += strm->avail_in;
        strm->avail_in = 0;
    }
    if (flush == Z_FINISH && !st->finished) {
        ULONG cap = st->in_len + (st->in_len >> 3) + 64U;
        if (st->out_buf && st->out_cap) am_FreeMem(st->out_buf, st->out_cap);
        st->out_buf = (UBYTE *)am_AllocMem(cap, MEMF_PUBLIC);
        if (!st->out_buf) return Z_MEM_ERROR;
        st->out_cap = cap;
        st->out_pos = 0;
        ULONG out_n = cap;
        int rc;
        if (st->wbits < 0) rc = zc_deflate_raw(st->in_buf, st->in_len, st->out_buf, cap, &out_n, st->level);
        else if (st->wbits >= 16) rc = zc_gzip_compress(st->out_buf, &out_n, st->in_buf, st->in_len, st->level);
        else rc = zc_zlib_compress(st->out_buf, &out_n, st->in_buf, st->in_len, st->level);
        if (rc != ZC_OK) return rc;
        st->out_len = out_n;
        st->finished = 1;
    }
    if (st->finished && st->out_pos < st->out_len && strm->avail_out && strm->next_out) {
        ULONG rem = st->out_len - st->out_pos;
        ULONG cp = rem < strm->avail_out ? rem : strm->avail_out;
        memcpy(strm->next_out, st->out_buf + st->out_pos, cp);
        st->out_pos += cp;
        strm->next_out += cp;
        strm->avail_out -= cp;
        strm->total_out += cp;
    }
    return (st->finished && st->out_pos >= st->out_len) ? Z_STREAM_END : Z_OK;
}

LONG c_DeflateEnd(struct z_stream_s *strm) {
    if (!strm || !strm->state) return Z_STREAM_ERROR;
    zst_free((z_state_t *)strm->state);
    strm->state = NULL;
    return Z_OK;
}

LONG c_InflateInit2(struct z_stream_s *strm, LONG wbits) {
    if (!strm) return Z_STREAM_ERROR;
    z_state_t *st = zst_alloc(0, 0, (int)wbits);
    if (!st) return Z_MEM_ERROR;
    strm->state = st;
    strm->total_in = 0; strm->total_out = 0; strm->msg = NULL; strm->adler = 1UL;
    return Z_OK;
}

LONG c_InflateInit(struct z_stream_s *strm) {
    return c_InflateInit2(strm, 15);
}

LONG c_Inflate(struct z_stream_s *strm, LONG flush) {
    (void)flush;
    if (!strm || !strm->state) return Z_STREAM_ERROR;
    z_state_t *st = (z_state_t *)strm->state;
    if (st->is_deflate) return Z_STREAM_ERROR;
    if (strm->avail_in && strm->next_in) {
        int rc = zst_append(&st->in_buf, &st->in_len, &st->in_cap, strm->next_in, strm->avail_in);
        if (rc != Z_OK) return rc;
        strm->total_in += strm->avail_in;
        strm->next_in += strm->avail_in;
        strm->avail_in = 0;
    }
    if (!st->finished && st->in_len > 0) {
        ULONG cap = st->in_len * 4U + 1024U;
        if (cap < 4096U) cap = 4096U;
        int rc = ZC_ERR_BUF;
        while (cap <= ZST_MAX_CAP) {
            UBYTE *ob = (UBYTE *)am_AllocMem(cap, MEMF_PUBLIC);
            if (!ob) return Z_MEM_ERROR;
            ULONG out_n = cap, used = 0;
            if (st->wbits < 0) rc = zc_inflate_raw(st->in_buf, st->in_len, ob, cap, &out_n, &used);
            else if (st->wbits >= 16 || (st->wbits >= 32 && st->in_len >= 2 && st->in_buf[0] == 0x1FU && st->in_buf[1] == 0x8BU))
                rc = zc_gzip_uncompress(ob, &out_n, st->in_buf, st->in_len);
            else rc = zc_zlib_uncompress(ob, &out_n, st->in_buf, st->in_len, &used);
            if (rc == ZC_OK) {
                if (st->out_buf && st->out_cap) am_FreeMem(st->out_buf, st->out_cap);
                st->out_buf = ob; st->out_cap = cap; st->out_len = out_n; st->out_pos = 0;
                strm->adler = zc_adler32(1UL, ob, out_n);
                st->finished = 1;
                break;
            }
            am_FreeMem(ob, cap);
            if (rc != ZC_ERR_BUF) return (flush == Z_FINISH) ? rc : Z_OK;
            cap *= 2U;
        }
        if (!st->finished) return Z_MEM_ERROR;
    }
    if (st->finished && st->out_pos < st->out_len && strm->avail_out && strm->next_out) {
        ULONG rem = st->out_len - st->out_pos;
        ULONG cp = rem < strm->avail_out ? rem : strm->avail_out;
        memcpy(strm->next_out, st->out_buf + st->out_pos, cp);
        st->out_pos += cp;
        strm->next_out += cp;
        strm->avail_out -= cp;
        strm->total_out += cp;
    }
    return (st->finished && st->out_pos >= st->out_len) ? Z_STREAM_END : Z_OK;
}

LONG c_InflateEnd(struct z_stream_s *strm) {
    if (!strm || !strm->state) return Z_STREAM_ERROR;
    zst_free((z_state_t *)strm->state);
    strm->state = NULL;
    return Z_OK;
}

LONG c_DeflateReset(struct z_stream_s *strm) {
    if (!strm || !strm->state) return Z_STREAM_ERROR;
    z_state_t *st = (z_state_t *)strm->state;
    st->in_len = 0; st->out_len = 0; st->out_pos = 0; st->finished = 0;
    strm->total_in = 0; strm->total_out = 0; strm->adler = 1UL;
    return Z_OK;
}
LONG c_InflateReset(struct z_stream_s *strm) { return c_DeflateReset(strm); }
LONG c_InflateReset2(struct z_stream_s *strm, LONG wbits) {
    if (!strm || !strm->state) return Z_STREAM_ERROR;
    ((z_state_t *)strm->state)->wbits = (int)wbits;
    return c_InflateReset(strm);
}

LONG c_DeflateCopy(struct z_stream_s *dst, struct z_stream_s *src) {
    if (!dst || !src || !src->state) return Z_STREAM_ERROR;
    *dst = *src;
    z_state_t *s = (z_state_t *)src->state;
    z_state_t *d = zst_alloc(s->is_deflate, s->level, s->wbits);
    if (!d) return Z_MEM_ERROR;
    d->finished = s->finished;
    if (s->in_len) zst_append(&d->in_buf, &d->in_len, &d->in_cap, s->in_buf, s->in_len);
    if (s->out_len) { zst_append(&d->out_buf, &d->out_len, &d->out_cap, s->out_buf, s->out_len); d->out_pos = s->out_pos; }
    dst->state = d;
    return Z_OK;
}
LONG c_InflateCopy(struct z_stream_s *dst, struct z_stream_s *src) { return c_DeflateCopy(dst, src); }

LONG c_Compress2(UBYTE *dst, ULONG *dlen, const UBYTE *src, ULONG slen, LONG level) {
    int lv = (level < 0) ? 6 : (level > 9 ? 9 : (int)level);
    return zc_zlib_compress(dst, dlen, src, slen, lv);
}
LONG c_Compress(UBYTE *dst, ULONG *dlen, const UBYTE *src, ULONG slen) {
    return c_Compress2(dst, dlen, src, slen, 6);
}
ULONG c_CompressBound(ULONG slen) { return slen + (slen >> 12) + (slen >> 14) + (slen >> 25) + 32U; }
ULONG c_DeflateBound(struct z_stream_s *strm, ULONG slen) { (void)strm; return c_CompressBound(slen); }

LONG c_Uncompress(UBYTE *dst, ULONG *dlen, const UBYTE *src, ULONG slen) {
    return zc_zlib_uncompress(dst, dlen, src, slen, NULL);
}
LONG c_Uncompress2(UBYTE *dst, ULONG *dlen, const UBYTE *src, ULONG *slenp) {
    if (!slenp) return Z_STREAM_ERROR;
    ULONG used = 0;
    int rc = zc_zlib_uncompress(dst, dlen, src, *slenp, &used);
    if (rc == ZC_OK) *slenp = used;
    return rc;
}

ULONG c_Adler32(ULONG a, const UBYTE *b, ULONG l) { return zc_adler32(a, b, l); }
ULONG c_Adler32Combine(ULONG a1, ULONG a2, ULONG l2) { return zc_adler32_combine(a1, a2, l2); }
ULONG c_CRC32(ULONG c, const UBYTE *b, ULONG l) { return zc_crc32(c, b, l); }
ULONG c_CRC32Combine(ULONG c1, ULONG c2, ULONG l2) { return zc_crc32_combine(c1, c2, l2); }
ULONG c_CRC32CombineGen(ULONG l2) { return l2; }
ULONG c_CRC32CombineOp(ULONG c1, ULONG c2, ULONG op) { return zc_crc32_combine(c1, c2, op); }

CONST_STRPTR c_ZError(LONG err) {
    switch (err) {
        case Z_OK: return "no error";
        case Z_STREAM_END: return "stream end";
        case Z_STREAM_ERROR: return "stream error";
        case Z_DATA_ERROR: return "data error";
        case Z_MEM_ERROR: return "insufficient memory";
        case Z_BUF_ERROR: return "buffer error";
        default: return "unknown error";
    }
}

LONG c_zl_ok(void) { return Z_OK; }

AMINET_LIB_BASE_STUBS(zl, zl_init)
LVO_FN0(lvo_zl_ver,      c_ZlibVersion)
LVO_FN2(lvo_zl_definit,  c_DeflateInit,     "%a0", "%d0")
LVO_FN2(lvo_zl_def,      c_Deflate,         "%a0", "%d0")
LVO_FN1(lvo_zl_defend,   c_DeflateEnd,      "%a0")
LVO_FN1(lvo_zl_infinit,  c_InflateInit,     "%a0")
LVO_FN2(lvo_zl_inf,      c_Inflate,         "%a0", "%d0")
LVO_FN1(lvo_zl_infend,   c_InflateEnd,      "%a0")
LVO_FN6(lvo_zl_definit2, c_DeflateInit2,    "%a0", "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN0(lvo_zl_defdict,  c_zl_ok)
LVO_FN2(lvo_zl_defcopy,  c_DeflateCopy,     "%a0", "%a1")
LVO_FN1(lvo_zl_defreset, c_DeflateReset,    "%a0")
LVO_FN0(lvo_zl_defparm,  c_zl_ok)
LVO_FN2(lvo_zl_infinit2, c_InflateInit2,    "%a0", "%d0")
LVO_FN0(lvo_zl_infdict,  c_zl_ok)
LVO_FN1(lvo_zl_infreset, c_InflateReset,    "%a0")
LVO_FN4(lvo_zl_comp,     c_Compress,        "%a0", "%a1", "%a2", "%d0")
LVO_FN4(lvo_zl_uncomp,   c_Uncompress,      "%a0", "%a1", "%a2", "%d0")
LVO_FN3(lvo_zl_adler,    c_Adler32,         "%d0", "%a0", "%d1")
LVO_FN3(lvo_zl_crc,      c_CRC32,           "%d0", "%a0", "%d1")
LVO_FN0(lvo_zl_infsync,  c_zl_ok)
LVO_FN0(lvo_zl_deftune,  c_zl_ok)
LVO_FN2(lvo_zl_defbnd,   c_DeflateBound,    "%a0", "%d0")
LVO_FN0(lvo_zl_defprm,   c_zl_ok)
LVO_FN0(lvo_zl_defshdr,  c_zl_ok)
LVO_FN2(lvo_zl_infcopy,  c_InflateCopy,     "%a0", "%a1")
LVO_FN0(lvo_zl_infprm,   c_zl_ok)
LVO_FN0(lvo_zl_infghdr,  c_zl_ok)
LVO_FN0(lvo_zl_ibinit,   c_zl_ok)
LVO_FN0(lvo_zl_iback,    c_zl_ok)
LVO_FN0(lvo_zl_ibend,    c_zl_ok)
LVO_FN3(lvo_zl_adlerc,   c_Adler32Combine,  "%d0", "%d1", "%d2")
LVO_FN3(lvo_zl_crcc,     c_CRC32Combine,    "%d0", "%d1", "%d2")
LVO_FN5(lvo_zl_comp2,    c_Compress2,       "%a0", "%a1", "%a2", "%d0", "%d1")
LVO_FN1(lvo_zl_compbnd,  c_CompressBound,   "%d0")
LVO_FN0(lvo_zl_infgd,    c_zl_ok)
LVO_FN1(lvo_zl_zerr,     c_ZError,          "%d0")
LVO_FN4(lvo_zl_uncomp2,  c_Uncompress2,     "%a0", "%a1", "%a2", "%a3")
LVO_FN2(lvo_zl_infrst2,  c_InflateReset2,   "%a0", "%d0")
LVO_FN0(lvo_zl_infval,   c_zl_ok)
LVO_FN1(lvo_zl_crccg,    c_CRC32CombineGen, "%d0")
LVO_FN3(lvo_zl_crcco,    c_CRC32CombineOp,  "%d0", "%d1", "%d2")

static const APTR g_zl_functable[] = {
    (APTR)_zl_open_entry,
    (APTR)_zl_close_entry,
    (APTR)_zl_expunge_entry,
    (APTR)_zl_extfunc_entry,
    (APTR)lvo_zl_ver,      /* -30 */
    (APTR)lvo_zl_definit,  /* -36 */
    (APTR)lvo_zl_def,      /* -42 */
    (APTR)lvo_zl_defend,   /* -48 */
    (APTR)lvo_zl_infinit,  /* -54 */
    (APTR)lvo_zl_inf,      /* -60 */
    (APTR)lvo_zl_infend,   /* -66 */
    (APTR)lvo_zl_definit2, /* -72 */
    (APTR)lvo_zl_defdict,  /* -78 */
    (APTR)lvo_zl_defcopy,  /* -84 */
    (APTR)lvo_zl_defreset, /* -90 */
    (APTR)lvo_zl_defparm,  /* -96 */
    (APTR)lvo_zl_infinit2, /* -102 */
    (APTR)lvo_zl_infdict,  /* -108 */
    (APTR)lvo_zl_infreset, /* -114 */
    (APTR)lvo_zl_comp,     /* -120 */
    (APTR)lvo_zl_uncomp,   /* -126 */
    (APTR)lvo_zl_adler,    /* -132 */
    (APTR)lvo_zl_crc,      /* -138 */
    (APTR)lvo_zl_infsync,  /* -144 */
    (APTR)lvo_zl_deftune,  /* -150 */
    (APTR)lvo_zl_defbnd,   /* -156 */
    (APTR)lvo_zl_defprm,   /* -162 */
    (APTR)lvo_zl_defshdr,  /* -168 */
    (APTR)lvo_zl_infcopy,  /* -174 */
    (APTR)lvo_zl_infprm,   /* -180 */
    (APTR)lvo_zl_infghdr,  /* -186 */
    (APTR)lvo_zl_ibinit,   /* -192 */
    (APTR)lvo_zl_iback,    /* -198 */
    (APTR)lvo_zl_ibend,    /* -204 */
    (APTR)lvo_zl_adlerc,   /* -210 */
    (APTR)lvo_zl_crcc,     /* -216 */
    (APTR)lvo_zl_comp2,    /* -222 */
    (APTR)lvo_zl_compbnd,  /* -228 */
    (APTR)lvo_zl_infgd,    /* -234 */
    (APTR)lvo_zl_zerr,     /* -240 */
    (APTR)lvo_zl_uncomp2,  /* -246 */
    (APTR)lvo_zl_infrst2,  /* -252 */
    (APTR)lvo_zl_infval,   /* -258 */
    (APTR)lvo_zl_crccg,    /* -264 */
    (APTR)lvo_zl_crcco,    /* -270 */
    (APTR)-1
};

AMINET_LIB_ROMTAG(zl, "z.library", "z 51.2 (Clean-Room zlib 1.2.13)", 51)
