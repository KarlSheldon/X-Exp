#include <lzma.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zdict.h>
#include <zlib.h>
#include <zstd.h>

static int g_pass = 0;
static int g_fail = 0;

static void check(int ok, const char *name) {
    if (ok) {
        g_pass++;
    } else {
        g_fail++;
        printf("FAIL [COMP]: %s\n", name);
        fflush(stdout);
    }
}

static void fill_payload(unsigned char *buf, size_t n) {
    const char *pat = "AmigaOS68k compression compliance payload 0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ! ";
    size_t pl = strlen(pat);
    for (size_t i = 0; i < n; i++) {
        buf[i] = (unsigned char)pat[(i + (i / 131)) % pl];
    }
}

static int zlib_stream_roundtrip(const unsigned char *src, size_t src_len,
                                 int wbits_enc, int wbits_dec,
                                 const unsigned char *dict, uInt dict_len) {
    size_t c_cap = src_len + src_len / 4 + 256;
    unsigned char *comp = (unsigned char *)malloc(c_cap);
    unsigned char *out = (unsigned char *)malloc(src_len + 64);
    if (!comp || !out) { free(comp); free(out); return 0; }

    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, wbits_enc, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        free(comp); free(out); return 0;
    }
    if (dict && dict_len > 0 && deflateSetDictionary(&zs, dict, dict_len) != Z_OK) {
        deflateEnd(&zs); free(comp); free(out); return 0;
    }
    zs.next_in = (Bytef *)src;
    zs.avail_in = (uInt)src_len;
    zs.next_out = comp;
    zs.avail_out = (uInt)c_cap;
    int ret = deflate(&zs, Z_FINISH);
    size_t comp_len = zs.total_out;
    deflateEnd(&zs);
    if (ret != Z_STREAM_END) { free(comp); free(out); return 0; }

    z_stream iz;
    memset(&iz, 0, sizeof(iz));
    if (inflateInit2(&iz, wbits_dec) != Z_OK) { free(comp); free(out); return 0; }
    iz.next_in = comp;
    iz.avail_in = (uInt)comp_len;
    iz.next_out = out;
    iz.avail_out = (uInt)(src_len + 64);
    ret = inflate(&iz, Z_NO_FLUSH);
    if (ret == Z_NEED_DICT && dict && dict_len > 0) {
        if (inflateSetDictionary(&iz, dict, dict_len) != Z_OK) {
            inflateEnd(&iz); free(comp); free(out); return 0;
        }
        ret = inflate(&iz, Z_FINISH);
    } else if (ret == Z_OK) {
        ret = inflate(&iz, Z_FINISH);
    }
    size_t out_len = iz.total_out;
    inflateEnd(&iz);
    int ok = (ret == Z_STREAM_END && out_len == src_len && memcmp(src, out, src_len) == 0);
    free(comp);
    free(out);
    return ok;
}

static void test_zlib(const unsigned char *src, size_t src_len) {
    const char *ver = zlibVersion();
    printf("[COMP] zlib=%s\n", ver);
    check(ver && strncmp(ver, "1.3.", 4) == 0, "zlib version 1.3.x");

    uLongf c_len = compressBound((uLong)src_len);
    unsigned char *comp = (unsigned char *)malloc(c_len);
    unsigned char *out = (unsigned char *)malloc(src_len + 64);
    uLongf out_len = (uLongf)src_len;
    uLong used = (uLong)src_len;
    int rc = compress2(comp, &c_len, src, (uLong)src_len, 6);
    int ru = (rc == Z_OK) ? uncompress2(out, &out_len, comp, &c_len) : -1;
    (void)used;
    check(rc == Z_OK && ru == Z_OK && out_len == src_len && memcmp(src, out, src_len) == 0,
          "zlib compress2/uncompress2");
    free(comp);
    free(out);

    check(zlib_stream_roundtrip(src, src_len, 15, 15, NULL, 0), "zlib stream default");
    check(zlib_stream_roundtrip(src, src_len, -15, -15, NULL, 0), "zlib stream raw deflate");
    check(zlib_stream_roundtrip(src, src_len, 15 + 16, 15 + 32, NULL, 0), "zlib stream gzip auto-detect");

    const unsigned char dict[] = "AmigaOS68k compression compliance payload 0123456789";
    check(zlib_stream_roundtrip(src, src_len, 15, 15, dict, (uInt)(sizeof(dict) - 1)), "zlib preset dictionary");

    const char *gzpath = "/tmp/test_z.gz";
    gzFile gf = gzopen(gzpath, "wb6");
    int gw = gf ? gzwrite(gf, src, (unsigned int)src_len) : 0;
    if (gf) gzclose(gf);
    check(gw == (int)src_len, "zlib gzopen/gzwrite");

    gf = gzopen(gzpath, "rb");
    unsigned char *gzbuf = (unsigned char *)malloc(src_len + 16);
    int gr = gf ? gzread(gf, gzbuf, (unsigned int)src_len) : 0;
    z_off_t pos = gf ? gzseek(gf, 10, SEEK_SET) : -1;
    unsigned char ten[16];
    int gr2 = (gf && pos == 10) ? gzread(gf, ten, 16) : 0;
    if (gf) gzclose(gf);
    check(gr == (int)src_len && memcmp(src, gzbuf, src_len) == 0 && gr2 == 16 && memcmp(src + 10, ten, 16) == 0,
          "zlib gzread/gzseek");
    free(gzbuf);
    remove(gzpath);

    size_t half = src_len / 2;
    uLong c1 = crc32(0L, src, (uInt)half);
    uLong c2 = crc32(0L, src + half, (uInt)(src_len - half));
    uLong cfull = crc32(0L, src, (uInt)src_len);
    check(crc32_combine(c1, c2, (z_off_t)(src_len - half)) == cfull, "zlib crc32_combine");

    uLong a1 = adler32(1L, src, (uInt)half);
    uLong a2 = adler32(1L, src + half, (uInt)(src_len - half));
    uLong afull = adler32(1L, src, (uInt)src_len);
    check(adler32_combine(a1, a2, (z_off_t)(src_len - half)) == afull, "zlib adler32_combine");
}

static void test_zstd(const unsigned char *src, size_t src_len) {
    unsigned ver = ZSTD_versionNumber();
    printf("[COMP] zstd=%s (%u)\n", ZSTD_versionString(), ver);
    check(ver >= 10506, "zstd version >= 1.5.6");

    size_t c_cap = ZSTD_compressBound(src_len);
    unsigned char *comp = (unsigned char *)malloc(c_cap);
    unsigned char *out = (unsigned char *)malloc(src_len + 64);
    size_t csz = ZSTD_compress(comp, c_cap, src, src_len, 3);
    size_t dsz = (!ZSTD_isError(csz)) ? ZSTD_decompress(out, src_len + 64, comp, csz) : 0;
    check(!ZSTD_isError(csz) && !ZSTD_isError(dsz) && dsz == src_len && memcmp(src, out, src_len) == 0,
          "zstd simple compress/decompress");

    /* Streaming + checksum */
    ZSTD_CCtx *cctx = ZSTD_createCCtx();
    ZSTD_DCtx *dctx = ZSTD_createDCtx();
    ZSTD_CCtx_setParameter(cctx, ZSTD_c_compressionLevel, 3);
    ZSTD_CCtx_setParameter(cctx, ZSTD_c_checksumFlag, 1);
    ZSTD_inBuffer inb = { src, src_len, 0 };
    ZSTD_outBuffer outb = { comp, c_cap, 0 };
    size_t ret = ZSTD_compressStream2(cctx, &outb, &inb, ZSTD_e_end);
    int stream_ok = (ret == 0);
    if (stream_ok) {
        ZSTD_inBuffer din = { comp, outb.pos, 0 };
        ZSTD_outBuffer dout = { out, src_len + 64, 0 };
        size_t dr = ZSTD_decompressStream(dctx, &dout, &din);
        stream_ok = (dr == 0 && dout.pos == src_len && memcmp(src, out, src_len) == 0);
    }
    check(stream_ok, "zstd streaming compressStream2+checksum");

    /* Multithreaded compression */
    ZSTD_CCtx_reset(cctx, ZSTD_reset_session_and_parameters);
    size_t wret = ZSTD_CCtx_setParameter(cctx, ZSTD_c_nbWorkers, 2);
    int mt_ok = !ZSTD_isError(wret);
    if (mt_ok) {
        ZSTD_inBuffer minb = { src, src_len, 0 };
        ZSTD_outBuffer moutb = { comp, c_cap, 0 };
        size_t mr = ZSTD_compressStream2(cctx, &moutb, &minb, ZSTD_e_end);
        mt_ok = (mr == 0);
        if (mt_ok) {
            size_t mdsz = ZSTD_decompress(out, src_len + 64, comp, moutb.pos);
            mt_ok = (!ZSTD_isError(mdsz) && mdsz == src_len && memcmp(src, out, src_len) == 0);
        }
    }
    check(mt_ok, "zstd multithreaded nbWorkers=2");

    /* Dictionary training + CDict/DDict */
    enum { NSAMP = 40, SAMP_SZ = 512 };
    unsigned char *samples = (unsigned char *)malloc(NSAMP * SAMP_SZ);
    size_t sizes[NSAMP];
    for (int i = 0; i < NSAMP; i++) {
        sizes[i] = SAMP_SZ;
        fill_payload(samples + (size_t)i * SAMP_SZ, SAMP_SZ);
        samples[(size_t)i * SAMP_SZ] = (unsigned char)('A' + (i % 26));
    }
    size_t dict_cap = 16384;
    unsigned char *dict = (unsigned char *)malloc(dict_cap);
    size_t dict_sz = ZDICT_trainFromBuffer(dict, dict_cap, samples, sizes, NSAMP);
    int dict_ok = !ZDICT_isError(dict_sz) && dict_sz > 0;
    if (dict_ok) {
        ZSTD_CDict *cd = ZSTD_createCDict(dict, dict_sz, 3);
        ZSTD_DDict *dd = ZSTD_createDDict(dict, dict_sz);
        size_t dcsz = ZSTD_compress_usingCDict(cctx, comp, c_cap, src, src_len, cd);
        size_t ddsz = (!ZSTD_isError(dcsz)) ? ZSTD_decompress_usingDDict(dctx, out, src_len + 64, comp, dcsz, dd) : 0;
        dict_ok = (cd && dd && !ZSTD_isError(dcsz) && !ZSTD_isError(ddsz) &&
                   ddsz == src_len && memcmp(src, out, src_len) == 0);
        ZSTD_freeCDict(cd);
        ZSTD_freeDDict(dd);
    }
    check(dict_ok, "zstd ZDICT_trainFromBuffer + CDict/DDict");

    free(samples);
    free(dict);
    ZSTD_freeCCtx(cctx);
    ZSTD_freeDCtx(dctx);
    free(comp);
    free(out);
}

static void test_lzma(const unsigned char *src, size_t src_len) {
    const char *ver = lzma_version_string();
    printf("[COMP] liblzma=%s\n", ver);
    check(ver && strncmp(ver, "5.6.", 4) == 0, "liblzma version 5.6.x");
    check(lzma_check_is_supported(LZMA_CHECK_SHA256) != 0, "liblzma SHA256 check supported");

    size_t c_cap = src_len + src_len / 4 + 4096;
    unsigned char *comp = (unsigned char *)malloc(c_cap);
    unsigned char *out = (unsigned char *)malloc(src_len + 64);

    /* Easy encoder + stream decoder + index_buffer_decode */
    lzma_stream strm = LZMA_STREAM_INIT;
    lzma_ret r = lzma_easy_encoder(&strm, 3, LZMA_CHECK_CRC64);
    strm.next_in = src; strm.avail_in = src_len;
    strm.next_out = comp; strm.avail_out = c_cap;
    if (r == LZMA_OK) r = lzma_code(&strm, LZMA_FINISH);
    size_t c_len = strm.total_out;
    lzma_end(&strm);

    lzma_stream dstrm = LZMA_STREAM_INIT;
    lzma_ret dr = lzma_stream_decoder(&dstrm, UINT64_MAX, 0);
    dstrm.next_in = comp; dstrm.avail_in = c_len;
    dstrm.next_out = out; dstrm.avail_out = src_len + 64;
    if (dr == LZMA_OK) dr = lzma_code(&dstrm, LZMA_FINISH);
    size_t d_len = dstrm.total_out;
    lzma_end(&dstrm);
    check(r == LZMA_STREAM_END && dr == LZMA_STREAM_END && d_len == src_len && memcmp(src, out, src_len) == 0,
          "liblzma easy_encoder/stream_decoder");

    lzma_stream_flags footer_flags;
    lzma_index *idx = NULL;
    uint64_t memlim = UINT64_MAX;
    int idx_ok = 0;
    if (c_len >= LZMA_STREAM_HEADER_SIZE * 2 &&
        lzma_stream_footer_decode(&footer_flags, comp + c_len - LZMA_STREAM_HEADER_SIZE) == LZMA_OK &&
        c_len >= LZMA_STREAM_HEADER_SIZE + footer_flags.backward_size) {
        size_t in_pos = c_len - LZMA_STREAM_HEADER_SIZE - footer_flags.backward_size;
        lzma_ret ir = lzma_index_buffer_decode(&idx, &memlim, NULL, comp, &in_pos, c_len - LZMA_STREAM_HEADER_SIZE);
        idx_ok = (ir == LZMA_OK && idx != NULL && lzma_index_uncompressed_size(idx) == src_len);
    }
    if (idx) lzma_index_end(idx, NULL);
    check(idx_ok, "liblzma index_buffer_decode");

    /* Legacy .lzma alone encoder/decoder */
    lzma_options_lzma opt1;
    lzma_lzma_preset(&opt1, 3);
    strm = (lzma_stream)LZMA_STREAM_INIT;
    r = lzma_alone_encoder(&strm, &opt1);
    strm.next_in = src; strm.avail_in = src_len;
    strm.next_out = comp; strm.avail_out = c_cap;
    if (r == LZMA_OK) r = lzma_code(&strm, LZMA_FINISH);
    c_len = strm.total_out;
    lzma_end(&strm);

    dstrm = (lzma_stream)LZMA_STREAM_INIT;
    dr = lzma_alone_decoder(&dstrm, UINT64_MAX);
    dstrm.next_in = comp; dstrm.avail_in = c_len;
    dstrm.next_out = out; dstrm.avail_out = src_len + 64;
    if (dr == LZMA_OK) dr = lzma_code(&dstrm, LZMA_FINISH);
    d_len = dstrm.total_out;
    lzma_end(&dstrm);
    check(r == LZMA_STREAM_END && dr == LZMA_STREAM_END && d_len == src_len && memcmp(src, out, src_len) == 0,
          "liblzma alone_encoder/alone_decoder");

    /* Raw LZMA2 filter */
    lzma_options_lzma opt2;
    lzma_lzma_preset(&opt2, 3);
    lzma_filter filters[2] = {
        { LZMA_FILTER_LZMA2, &opt2 },
        { LZMA_VLI_UNKNOWN, NULL }
    };
    strm = (lzma_stream)LZMA_STREAM_INIT;
    r = lzma_raw_encoder(&strm, filters);
    strm.next_in = src; strm.avail_in = src_len;
    strm.next_out = comp; strm.avail_out = c_cap;
    if (r == LZMA_OK) r = lzma_code(&strm, LZMA_FINISH);
    c_len = strm.total_out;
    lzma_end(&strm);

    dstrm = (lzma_stream)LZMA_STREAM_INIT;
    dr = lzma_raw_decoder(&dstrm, filters);
    dstrm.next_in = comp; dstrm.avail_in = c_len;
    dstrm.next_out = out; dstrm.avail_out = src_len + 64;
    if (dr == LZMA_OK) dr = lzma_code(&dstrm, LZMA_FINISH);
    d_len = dstrm.total_out;
    lzma_end(&dstrm);
    check(r == LZMA_STREAM_END && dr == LZMA_STREAM_END && d_len == src_len && memcmp(src, out, src_len) == 0,
          "liblzma raw LZMA2 filter");

    /* Multithreaded encoder */
    lzma_mt mt;
    memset(&mt, 0, sizeof(mt));
    mt.threads = 2;
    mt.block_size = 0;
    mt.timeout = 0;
    mt.preset = 3;
    mt.check = LZMA_CHECK_SHA256;
    strm = (lzma_stream)LZMA_STREAM_INIT;
    r = lzma_stream_encoder_mt(&strm, &mt);
    strm.next_in = src; strm.avail_in = src_len;
    strm.next_out = comp; strm.avail_out = c_cap;
    if (r == LZMA_OK) r = lzma_code(&strm, LZMA_FINISH);
    c_len = strm.total_out;
    lzma_end(&strm);

    size_t in_pos2 = 0, out_pos2 = 0;
    memlim = UINT64_MAX;
    dr = lzma_stream_buffer_decode(&memlim, 0, NULL, comp, &in_pos2, c_len, out, &out_pos2, src_len + 64);
    check(r == LZMA_STREAM_END && dr == LZMA_OK && out_pos2 == src_len && memcmp(src, out, src_len) == 0,
          "liblzma stream_encoder_mt");

    uint32_t c32 = lzma_crc32((const uint8_t *)"123456789", 9, 0);
    uint64_t c64 = lzma_crc64((const uint8_t *)"123456789", 9, 0);
    check(c32 == 0xCBF43926U && c64 == 0x995DC9BBDF1939FAULL, "liblzma crc32/crc64 vectors");

    free(comp);
    free(out);
}

int main(void) {
    size_t n = 32768;
    unsigned char *src = (unsigned char *)malloc(n);
    fill_payload(src, n);
    test_zlib(src, n);
    test_zstd(src, n);
    test_lzma(src, n);
    free(src);
    printf("[COMP-TEST] SUMMARY: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
