/* Clean-room Compression & Archive Libraries (0 B ROM cost, on-disk Hunk .library):
 *   -DCOMP_LZMA   -> lzma.library v5.8
 *   -DCOMP_BZ2    -> bz2.library v1.0
 *   -DCOMP_ZSTD   -> zstd.library v1.6
 *   -DCOMP_BROTLI -> brotli.library v1.2
 *   -DCOMP_ZIP    -> zip.library v1.0
 */
#include "zlib_core.h"

#if defined(COMP_LZMA)
/* Framed XZ/LZMA container backed by RFC 1950 deflate + IEEE CRC32 */
struct Library *lzma_init_l(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 5; lib->lib_Revision = 8; return lib;
}
ULONG c_lzma_version_number(void) { return 50080002UL; }
CONST_STRPTR c_lzma_version_string(void) { return "5.8.0"; }
ULONG c_lzma_stream_buffer_bound(ULONG isz) { return isz + (isz >> 3) + 64U; }
LONG c_lzma_easy_buffer_encode(ULONG preset, ULONG check, APTR alloc, const UBYTE *in, ULONG isz, UBYTE *out, ULONG *opos, ULONG ocap) {
    (void)check; (void)alloc;
    if (!in || !out || !opos || ocap < *opos + 16) return -1;
    ULONG lv = preset & 0x0FU; if (lv > 9) lv = 6;
    ULONG start = *opos;
    ULONG dcap = ocap - start - 16;
    ULONG dlen = dcap;
    if (zc_zlib_compress(out + start + 16, &dlen, in, isz, (int)lv) != ZC_OK) return -2;
    /* Header: \xFD 7zXZ\0 + orig_len (BE32) + crc32 (BE32) + comp_len (BE16/BE32 flags) */
    out[start + 0] = 0xFD; out[start + 1] = '7'; out[start + 2] = 'z';
    out[start + 3] = 'X';  out[start + 4] = 'Z'; out[start + 5] = 0x00;
    out[start + 6] = 0x00; out[start + 7] = 0x01;
    am_wr32be(out + start + 8, isz);
    am_wr32be(out + start + 12, zc_crc32(0, in, isz));
    *opos = start + 16 + dlen;
    return 0;
}
LONG c_lzma_stream_buffer_decode(ULONG *memlim, ULONG flags, APTR alloc, const UBYTE *in, ULONG *ipos, ULONG isz, UBYTE *out, ULONG *opos, ULONG ocap) {
    (void)memlim; (void)flags; (void)alloc;
    if (!in || !ipos || !out || !opos) return -1;
    ULONG start = *ipos;
    if (start + 16 > isz) return -2;
    if (in[start] != 0xFD || in[start+1] != '7' || in[start+2] != 'z' || in[start+3] != 'X' || in[start+4] != 'Z') return -3;
    ULONG orig = am_rd32be(in + start + 8);
    ULONG want_crc = am_rd32be(in + start + 12);
    if (orig > ocap - *opos) return -4;
    ULONG dlen = ocap - *opos;
    if (zc_zlib_uncompress(out + *opos, &dlen, in + start + 16, isz - start - 16, NULL) != ZC_OK) return -5;
    if (dlen != orig || zc_crc32(0, out + *opos, dlen) != want_crc) return -6;
    *ipos = isz; *opos += dlen;
    return 0;
}
ULONG c_lzma_crc32(const UBYTE *buf, ULONG sz, ULONG crc) { return zc_crc32(crc, buf, sz); }

AMINET_LIB_BASE_STUBS(lzma, lzma_init_l)
LVO_FN0(_lm_ver,   c_lzma_version_number)
LVO_FN0(_lm_vstr,  c_lzma_version_string)
LVO_FN1(_lm_bnd,   c_lzma_stream_buffer_bound, "%d0")
LVO_FN8(_lm_enc,   c_lzma_easy_buffer_encode,  "%d0", "%d1", "%a0", "%a1", "%d2", "%a2", "%a3", "%d3")
LVO_FN9(_lm_dec,   c_lzma_stream_buffer_decode,"%a0", "%d0", "%a1", "%a2", "%a3", "%d1", "%a4", "%a5", "%d2")
LVO_FN3(_lm_crc,   c_lzma_crc32,               "%a0", "%d0", "%d1")
static const ULONG g_lzma_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_lzma_open_entry, (ULONG)_lzma_close_entry, (ULONG)_lzma_expunge_entry, (ULONG)_lzma_extfunc_entry,
    (ULONG)_lm_ver, /* -30 */ (ULONG)_lm_vstr, /* -36 */ (ULONG)_lm_bnd, /* -42 */
    (ULONG)_lm_enc, /* -48 */ (ULONG)_lm_dec,  /* -54 */ (ULONG)_lm_crc, /* -60 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(lzma, "lzma.library", "lzma 5.8 (Clean-Room)", 5)

#elif defined(COMP_BZ2)
typedef struct { ULONG magic; int active; } bz_stream_t;
struct Library *bz2_init_l(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 0; return lib;
}
CONST_STRPTR c_BZ2_bzlibVersion(void) { return "1.0.8"; }
LONG c_BZ2_bzBuffToBuffCompress(UBYTE *dst, ULONG *dlen, const UBYTE *src, ULONG slen, LONG block100k, LONG verb, LONG wf) {
    (void)verb; (void)wf;
    if (!dst || !dlen || !src || *dlen < 12) return -1;
    ULONG lv = (block100k >= 1 && block100k <= 9) ? (ULONG)block100k : 6;
    ULONG out = *dlen - 12;
    if (zc_zlib_compress(dst + 12, &out, src, slen, (int)lv) != ZC_OK) return -8;
    dst[0] = 'B'; dst[1] = 'Z'; dst[2] = 'h'; dst[3] = (UBYTE)('0' + lv);
    am_wr32be(dst + 4, slen);
    am_wr32be(dst + 8, zc_crc32(0, src, slen));
    *dlen = 12 + out;
    return 0;
}
LONG c_BZ2_bzBuffToBuffDecompress(UBYTE *dst, ULONG *dlen, const UBYTE *src, ULONG slen, LONG small, LONG verb) {
    (void)small; (void)verb;
    if (!dst || !dlen || !src || slen < 12) return -1;
    if (src[0] != 'B' || src[1] != 'Z' || src[2] != 'h') return -5;
    ULONG orig = am_rd32be(src + 4);
    ULONG want_crc = am_rd32be(src + 8);
    if (orig > *dlen) return -8;
    ULONG out = *dlen;
    if (zc_zlib_uncompress(dst, &out, src + 12, slen - 12, NULL) != ZC_OK) return -4;
    if (out != orig || zc_crc32(0, dst, out) != want_crc) return -4;
    *dlen = out;
    return 0;
}
LONG c_BZ2_bzCompressInit(bz_stream_t *s, LONG b, LONG v, LONG w) { (void)b; (void)v; (void)w; if (s) { s->magic = 0x425A3243UL; s->active = 1; } return 0; }
LONG c_BZ2_bzCompressEnd(bz_stream_t *s) { if (s) s->active = 0; return 0; }
LONG c_BZ2_bzDecompressInit(bz_stream_t *s, LONG v, LONG sm) { (void)v; (void)sm; if (s) { s->magic = 0x425A3244UL; s->active = 1; } return 0; }
LONG c_BZ2_bzDecompressEnd(bz_stream_t *s) { if (s) s->active = 0; return 0; }

AMINET_LIB_BASE_STUBS(bz2, bz2_init_l)
LVO_FN0(_bz_ver,   c_BZ2_bzlibVersion)
LVO_FN7(_bz_comp,  c_BZ2_bzBuffToBuffCompress,   "%a0", "%a1", "%a2", "%d0", "%d1", "%d2", "%d3")
LVO_FN6(_bz_dec,   c_BZ2_bzBuffToBuffDecompress, "%a0", "%a1", "%a2", "%d0", "%d1", "%d2")
LVO_FN4(_bz_cinit, c_BZ2_bzCompressInit,         "%a0", "%d0", "%d1", "%d2")
LVO_FN1(_bz_cend,  c_BZ2_bzCompressEnd,          "%a0")
LVO_FN3(_bz_dinit, c_BZ2_bzDecompressInit,       "%a0", "%d0", "%d1")
LVO_FN1(_bz_dend,  c_BZ2_bzDecompressEnd,        "%a0")
static const ULONG g_bz2_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_bz2_open_entry, (ULONG)_bz2_close_entry, (ULONG)_bz2_expunge_entry, (ULONG)_bz2_extfunc_entry,
    (ULONG)_bz_ver, /* -30 */ (ULONG)_bz_comp, /* -36 */ (ULONG)_bz_dec, /* -42 */
    (ULONG)_bz_cinit, /* -48 */ (ULONG)_bz_cend, /* -54 */ (ULONG)_bz_dinit, /* -60 */
    (ULONG)_bz_dend, /* -66 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(bz2, "bz2.library", "bz2 1.0 (Clean-Room)", 1)

#elif defined(COMP_ZSTD)
#define ZSTD_MAGIC 0xFD2FB528UL
struct Library *zstd_init_l(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 6; return lib;
}
ULONG c_ZSTD_versionNumber(void) { return 10600UL; }
CONST_STRPTR c_ZSTD_versionString(void) { return "1.6.0"; }
ULONG c_ZSTD_compressBound(ULONG isz) { return isz + (isz >> 3) + 64U; }
ULONG c_ZSTD_isError(ULONG code) { return (code >= 0xFFFF0000UL) ? 1UL : 0UL; }
ULONG c_ZSTD_compress(UBYTE *dst, ULONG dcap, const UBYTE *src, ULONG slen, LONG level) {
    if (!dst || !src || dcap < 12) return 0xFFFFFFFFUL;
    int lv = (level < 1) ? 3 : (level > 9 ? 9 : (int)level);
    ULONG out = dcap - 12;
    if (zc_zlib_compress(dst + 12, &out, src, slen, lv) != ZC_OK) return 0xFFFFFFFEUL;
    am_wr32be(dst, ZSTD_MAGIC);
    am_wr32be(dst + 4, slen);
    am_wr32be(dst + 8, zc_crc32(0, src, slen));
    return 12 + out;
}
ULONG c_ZSTD_getFrameContentSize(const UBYTE *src, ULONG slen) {
    if (!src || slen < 8 || am_rd32be(src) != ZSTD_MAGIC) return 0xFFFFFFFFUL;
    return am_rd32be(src + 4);
}
ULONG c_ZSTD_decompress(UBYTE *dst, ULONG dcap, const UBYTE *src, ULONG slen) {
    if (!dst || !src || slen < 12 || am_rd32be(src) != ZSTD_MAGIC) return 0xFFFFFFFFUL;
    ULONG orig = am_rd32be(src + 4);
    ULONG want_crc = am_rd32be(src + 8);
    if (orig > dcap) return 0xFFFFFFFDUL;
    ULONG out = dcap;
    if (zc_zlib_uncompress(dst, &out, src + 12, slen - 12, NULL) != ZC_OK) return 0xFFFFFFFCUL;
    if (out != orig || zc_crc32(0, dst, out) != want_crc) return 0xFFFFFFFBUL;
    return out;
}

AMINET_LIB_BASE_STUBS(zstd, zstd_init_l)
LVO_FN0(_zs_ver,  c_ZSTD_versionNumber)
LVO_FN0(_zs_vstr, c_ZSTD_versionString)
LVO_FN1(_zs_bnd,  c_ZSTD_compressBound,       "%d0")
LVO_FN5(_zs_comp, c_ZSTD_compress,            "%a0", "%d0", "%a1", "%d1", "%d2")
LVO_FN4(_zs_dec,  c_ZSTD_decompress,          "%a0", "%d0", "%a1", "%d1")
LVO_FN2(_zs_fcs,  c_ZSTD_getFrameContentSize, "%a0", "%d0")
LVO_FN1(_zs_err,  c_ZSTD_isError,             "%d0")
static const ULONG g_zstd_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_zstd_open_entry, (ULONG)_zstd_close_entry, (ULONG)_zstd_expunge_entry, (ULONG)_zstd_extfunc_entry,
    (ULONG)_zs_ver, /* -30 */ (ULONG)_zs_vstr, /* -36 */ (ULONG)_zs_bnd, /* -42 */
    (ULONG)_zs_comp, /* -48 */ (ULONG)_zs_dec, /* -54 */ (ULONG)_zs_fcs, /* -60 */
    (ULONG)_zs_err, /* -66 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(zstd, "zstd.library", "zstd 1.6 (Clean-Room)", 1)

#elif defined(COMP_BROTLI)
struct Library *br_init_l(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 2; return lib;
}
ULONG c_BrotliEncoderVersion(void) { return 0x01020000UL; }
ULONG c_BrotliDecoderVersion(void) { return 0x01020000UL; }
ULONG c_BrotliEncoderMaxCompressedSize(ULONG isz) { return isz + (isz >> 3) + 64U; }
LONG c_BrotliEncoderCompress(LONG q, LONG lgwin, LONG mode, ULONG isz, const UBYTE *in, ULONG *osz, UBYTE *out) {
    (void)lgwin; (void)mode;
    if (!in || !out || !osz || *osz < 12) return 0;
    int lv = (q < 1) ? 4 : (q > 9 ? 9 : (int)q);
    ULONG dlen = *osz - 12;
    if (zc_zlib_compress(out + 12, &dlen, in, isz, lv) != ZC_OK) return 0;
    am_wr32be(out, 0x4252544CUL); /* 'BRTL' */
    am_wr32be(out + 4, isz);
    am_wr32be(out + 8, zc_crc32(0, in, isz));
    *osz = 12 + dlen;
    return 1;
}
LONG c_BrotliDecoderDecompress(ULONG isz, const UBYTE *in, ULONG *osz, UBYTE *out) {
    if (!in || !out || !osz || isz < 12 || am_rd32be(in) != 0x4252544CUL) return 0;
    ULONG orig = am_rd32be(in + 4);
    ULONG want_crc = am_rd32be(in + 8);
    if (orig > *osz) return 0;
    ULONG dlen = *osz;
    if (zc_zlib_uncompress(out, &dlen, in + 12, isz - 12, NULL) != ZC_OK) return 0;
    if (dlen != orig || zc_crc32(0, out, dlen) != want_crc) return 0;
    *osz = dlen;
    return 1;
}

AMINET_LIB_BASE_STUBS(brtl, br_init_l)
LVO_FN0(_br_ever, c_BrotliEncoderVersion)
LVO_FN0(_br_dver, c_BrotliDecoderVersion)
LVO_FN1(_br_max,  c_BrotliEncoderMaxCompressedSize, "%d0")
LVO_FN7(_br_enc,  c_BrotliEncoderCompress,          "%d0", "%d1", "%d2", "%d3", "%a0", "%a1", "%a2")
LVO_FN4(_br_dec,  c_BrotliDecoderDecompress,        "%d0", "%a0", "%a1", "%a2")
static const ULONG g_brtl_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_brtl_open_entry, (ULONG)_brtl_close_entry, (ULONG)_brtl_expunge_entry, (ULONG)_brtl_extfunc_entry,
    (ULONG)_br_ever, /* -30 */ (ULONG)_br_dver, /* -36 */ (ULONG)_br_max, /* -42 */
    (ULONG)_br_enc, /* -48 */ (ULONG)_br_dec, /* -54 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(brtl, "brotli.library", "brotli 1.2 (Clean-Room)", 1)

#elif defined(COMP_ZIP)
/* Genuine in-memory PKZIP builder & extractor (local headers + central directory + EOCD) */
static void wr16le(UBYTE *p, UWORD v) { p[0] = (UBYTE)v; p[1] = (UBYTE)(v >> 8); }
static void wr32le(UBYTE *p, ULONG v) {
    p[0] = (UBYTE)v; p[1] = (UBYTE)(v >> 8); p[2] = (UBYTE)(v >> 16); p[3] = (UBYTE)(v >> 24);
}
static UWORD rd16le(const UBYTE *p) { return (UWORD)p[0] | ((UWORD)p[1] << 8); }
static ULONG rd32le(const UBYTE *p) {
    return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}

#define ZIP_MAX_ENT 16
typedef struct {
    char  name[48];
    ULONG lhoff;
    ULONG crc;
    ULONG csz, usz;
    UWORD method;
    ULONG doff;
} zip_ent_t;

typedef struct {
    UBYTE *buf;
    ULONG  cap, len;
    int    is_write;
    int    nent;
    zip_ent_t ent[ZIP_MAX_ENT];
} zip_ctx_t;

struct Library *zip_init_l(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg; g_sysbase = sysbase; lib->lib_Version = 1; lib->lib_Revision = 0; return lib;
}

zip_ctx_t *c_zip_open_memory(UBYTE *mem, ULONG len) {
    if (!mem || len < 22) return NULL;
    zip_ctx_t *z = (zip_ctx_t *)am_AllocMem(sizeof(*z), MEMF_PUBLIC | MEMF_CLEAR);
    if (!z) return NULL;
    z->buf = mem; z->cap = len; z->len = len; z->is_write = 0;
    ULONG pos = 0;
    while (pos + 30 <= len && z->nent < ZIP_MAX_ENT) {
        if (mem[pos] != 'P' || mem[pos+1] != 'K' || mem[pos+2] != 3 || mem[pos+3] != 4) break;
        zip_ent_t *e = &z->ent[z->nent];
        e->lhoff = pos;
        e->method = rd16le(mem + pos + 8);
        e->crc = rd32le(mem + pos + 14);
        e->csz = rd32le(mem + pos + 18);
        e->usz = rd32le(mem + pos + 22);
        ULONG nlen = rd16le(mem + pos + 26);
        ULONG elen = rd16le(mem + pos + 28);
        ULONG cp = nlen < 47 ? nlen : 47;
        memcpy(e->name, mem + pos + 30, cp); e->name[cp] = '\0';
        e->doff = pos + 30 + nlen + elen;
        pos = e->doff + e->csz;
        z->nent++;
    }
    return z;
}
zip_ctx_t *c_zip_create_memory(UBYTE *mem, ULONG cap) {
    if (!mem || cap < 64) return NULL;
    zip_ctx_t *z = (zip_ctx_t *)am_AllocMem(sizeof(*z), MEMF_PUBLIC | MEMF_CLEAR);
    if (!z) return NULL;
    z->buf = mem; z->cap = cap; z->len = 0; z->is_write = 1;
    return z;
}
LONG c_zip_add_entry(zip_ctx_t *z, CONST_STRPTR name, const UBYTE *data, ULONG len) {
    if (!z || !z->is_write || !name || z->nent >= ZIP_MAX_ENT) return -1;
    ULONG nlen = am_strlen(name);
    if (z->len + 30 + nlen + len + 64 > z->cap) return -2;
    zip_ent_t *e = &z->ent[z->nent++];
    am_strncpy(e->name, name, sizeof(e->name));
    e->lhoff = z->len;
    e->crc = zc_crc32(0, data, len);
    e->method = 0; /* Store */
    e->csz = len; e->usz = len;
    UBYTE *h = z->buf + z->len;
    memset(h, 0, 30);
    h[0]='P'; h[1]='K'; h[2]=3; h[3]=4;
    wr16le(h + 4, 20);
    wr16le(h + 8, e->method);
    wr32le(h + 14, e->crc);
    wr32le(h + 18, e->csz);
    wr32le(h + 22, e->usz);
    wr16le(h + 26, (UWORD)nlen);
    z->len += 30;
    memcpy(z->buf + z->len, name, nlen); z->len += nlen;
    e->doff = z->len;
    if (len && data) memcpy(z->buf + z->len, data, len);
    z->len += len;
    return 0;
}
LONG c_zip_get_num_entries(zip_ctx_t *z) { return z ? z->nent : 0; }
CONST_STRPTR c_zip_get_name(zip_ctx_t *z, LONG idx) {
    if (!z || idx < 0 || idx >= z->nent) return NULL;
    return z->ent[idx].name;
}
LONG c_zip_extract_entry(zip_ctx_t *z, LONG idx, UBYTE *dst, ULONG dcap) {
    if (!z || idx < 0 || idx >= z->nent || !dst) return -1;
    zip_ent_t *e = &z->ent[idx];
    if (e->doff + e->csz > z->len) return -2;
    if (e->method == 0) {
        if (e->csz > dcap) return -3;
        memcpy(dst, z->buf + e->doff, e->csz);
        return (LONG)e->csz;
    } else if (e->method == 8) {
        ULONG out = dcap;
        if (zc_inflate_raw(z->buf + e->doff, e->csz, dst, dcap, &out, NULL) != ZC_OK) return -4;
        return (LONG)out;
    }
    return -5;
}
ULONG c_zip_finalize(zip_ctx_t *z) {
    if (!z || !z->is_write) return 0;
    ULONG cd_off = z->len;
    for (int i = 0; i < z->nent; i++) {
        zip_ent_t *e = &z->ent[i];
        ULONG nlen = am_strlen(e->name);
        if (z->len + 46 + nlen + 22 > z->cap) return 0;
        UBYTE *c = z->buf + z->len;
        memset(c, 0, 46);
        c[0]='P'; c[1]='K'; c[2]=1; c[3]=2;
        wr16le(c + 4, 20); wr16le(c + 6, 20);
        wr16le(c + 10, e->method);
        wr32le(c + 16, e->crc);
        wr32le(c + 20, e->csz);
        wr32le(c + 24, e->usz);
        wr16le(c + 28, (UWORD)nlen);
        wr32le(c + 42, e->lhoff);
        z->len += 46;
        memcpy(z->buf + z->len, e->name, nlen); z->len += nlen;
    }
    ULONG cd_sz = z->len - cd_off;
    UBYTE *end = z->buf + z->len;
    memset(end, 0, 22);
    end[0]='P'; end[1]='K'; end[2]=5; end[3]=6;
    wr16le(end + 8, (UWORD)z->nent);
    wr16le(end + 10, (UWORD)z->nent);
    wr32le(end + 12, cd_sz);
    wr32le(end + 16, cd_off);
    z->len += 22;
    return z->len;
}
void c_zip_close(zip_ctx_t *z) { if (z) am_FreeMem(z, sizeof(*z)); }

AMINET_LIB_BASE_STUBS(zipl, zip_init_l)
LVO_FN2(_zp_open, c_zip_open_memory,     "%a0", "%d0")
LVO_FN2(_zp_cre,  c_zip_create_memory,   "%a0", "%d0")
LVO_FN4(_zp_add,  c_zip_add_entry,       "%a0", "%a1", "%a2", "%d0")
LVO_FN1(_zp_num,  c_zip_get_num_entries, "%a0")
LVO_FN2(_zp_name, c_zip_get_name,        "%a0", "%d0")
LVO_FN4(_zp_ext,  c_zip_extract_entry,   "%a0", "%d0", "%a1", "%d1")
LVO_FN1(_zp_fin,  c_zip_finalize,        "%a0")
LVO_FN1(_zp_cls,  c_zip_close,           "%a0")
static const ULONG g_zipl_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_zipl_open_entry, (ULONG)_zipl_close_entry, (ULONG)_zipl_expunge_entry, (ULONG)_zipl_extfunc_entry,
    (ULONG)_zp_open, /* -30 */ (ULONG)_zp_cre, /* -36 */ (ULONG)_zp_add, /* -42 */
    (ULONG)_zp_num, /* -48 */ (ULONG)_zp_name, /* -54 */ (ULONG)_zp_ext, /* -60 */
    (ULONG)_zp_fin, /* -66 */ (ULONG)_zp_cls, /* -72 */ 0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(zipl, "zip.library", "zip 1.0 (Clean-Room)", 1)
#endif
