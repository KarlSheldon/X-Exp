#include "fw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Pure C99 IEEE 802.3 CRC-32, ZIP Store Writer, Central-Directory ZIP Reader,
 * and clean-room RFC 1951 DEFLATE Inflate (BTYPE 0/1/2) + zlib wrapper.
 * Zero external libraries; heap-allocated decode tables for Amiga 68060 stack safety.
 */

#define INF_MAX_OUTPUT (32U * 1024U * 1024U)
#define INF_MAXBITS    15

static uint16_t read_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int buf_grow(uint8_t **data, size_t *cap, size_t need)
{
    size_t ncap;
    uint8_t *nd;
    if (need <= *cap) return 1;
    if (need > INF_MAX_OUTPUT + 64) return 0;
    ncap = *cap ? *cap : 4096;
    while (ncap < need) {
        if (ncap > (INF_MAX_OUTPUT + 64) / 2) { ncap = need; break; }
        ncap *= 2;
    }
    nd = (uint8_t *)realloc(*data, ncap);
    if (!nd) return 0;
    *data = nd;
    *cap = ncap;
    return 1;
}

static void zw_bytes(FwZipWriter *zw, const void *src, size_t n)
{
    if (n == 0 || !buf_grow(&zw->data, &zw->cap, zw->len + n)) return;
    memcpy(zw->data + zw->len, src, n);
    zw->len += n;
}

static void zw_le16(FwZipWriter *zw, uint16_t v)
{
    uint8_t t[2];
    t[0] = (uint8_t)(v & 0xFFU);
    t[1] = (uint8_t)((v >> 8) & 0xFFU);
    zw_bytes(zw, t, 2);
}

static void zw_le32(FwZipWriter *zw, uint32_t v)
{
    uint8_t t[4];
    t[0] = (uint8_t)(v & 0xFFU);
    t[1] = (uint8_t)((v >> 8) & 0xFFU);
    t[2] = (uint8_t)((v >> 16) & 0xFFU);
    t[3] = (uint8_t)((v >> 24) & 0xFFU);
    zw_bytes(zw, t, 4);
}

#ifdef USE_SYSTEM_ZLIB
#include <zlib.h>
uint32_t fw_crc32(const uint8_t *data, size_t len)
{
    uLong c = crc32(0L, Z_NULL, 0);
    if (data && len > 0) c = crc32(c, (const Bytef *)data, (uInt)len);
    return (uint32_t)c;
}
#else
uint32_t fw_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFU;
    size_t i;
    int bit;
    for (i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (bit = 0; bit < 8; bit++) {
            crc = (crc & 1U) ? ((crc >> 1) ^ 0xEDB88320U) : (crc >> 1);
        }
    }
    return crc ^ 0xFFFFFFFFU;
}
#endif

void fw_zipw_init(FwZipWriter *zw)
{
    memset(zw, 0, sizeof(*zw));
}

void fw_zipw_free(FwZipWriter *zw)
{
    if (!zw) return;
    free(zw->data);
    memset(zw, 0, sizeof(*zw));
}

int fw_zipw_add(FwZipWriter *zw, const char *name, const void *buf, size_t len)
{
    FwZipEntry *ze;
    size_t nlen;
    if (!zw || !name || zw->count >= FW_ZIP_MAX_ENTRIES) return 0;
    nlen = strlen(name);
    ze = &zw->entries[zw->count++];
    fw_strlcpy(ze->name, name, sizeof(ze->name));
    ze->crc = fw_crc32((const uint8_t *)buf, len);
    ze->size = (uint32_t)len;
    ze->local_off = (uint32_t)zw->len;

    zw_le32(zw, 0x04034B50U);
    zw_le16(zw, 20);
    zw_le16(zw, 0);
    zw_le16(zw, 0); /* store */
    zw_le16(zw, 0);
    zw_le16(zw, 0x5D9DU); /* 2026-12-29 */
    zw_le32(zw, ze->crc);
    zw_le32(zw, ze->size);
    zw_le32(zw, ze->size);
    zw_le16(zw, (uint16_t)nlen);
    zw_le16(zw, 0);
    zw_bytes(zw, name, nlen);
    if (len > 0 && buf) zw_bytes(zw, buf, len);
    return 1;
}

int fw_zipw_finish(FwZipWriter *zw, const char *path, char *err, size_t errcap)
{
    uint32_t cd_off = (uint32_t)zw->len;
    uint32_t cd_size;
    int i;
    FILE *fp;
    if (!zw || !path) return 0;
    for (i = 0; i < zw->count; i++) {
        const FwZipEntry *ze = &zw->entries[i];
        size_t nlen = strlen(ze->name);
        zw_le32(zw, 0x02014B50U);
        zw_le16(zw, 20);
        zw_le16(zw, 20);
        zw_le16(zw, 0);
        zw_le16(zw, 0);
        zw_le16(zw, 0);
        zw_le16(zw, 0x5D9DU);
        zw_le32(zw, ze->crc);
        zw_le32(zw, ze->size);
        zw_le32(zw, ze->size);
        zw_le16(zw, (uint16_t)nlen);
        zw_le16(zw, 0);
        zw_le16(zw, 0);
        zw_le16(zw, 0);
        zw_le16(zw, 0);
        zw_le32(zw, 0);
        zw_le32(zw, ze->local_off);
        zw_bytes(zw, ze->name, nlen);
    }
    cd_size = (uint32_t)zw->len - cd_off;
    zw_le32(zw, 0x06054B50U);
    zw_le16(zw, 0);
    zw_le16(zw, 0);
    zw_le16(zw, (uint16_t)zw->count);
    zw_le16(zw, (uint16_t)zw->count);
    zw_le32(zw, cd_size);
    zw_le32(zw, cd_off);
    zw_le16(zw, 0);

    fp = fopen(path, "wb");
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot write %s", path);
        fw_zipw_free(zw);
        return 0;
    }
    if (zw->len > 0 && fwrite(zw->data, 1, zw->len, fp) != zw->len) {
        if (err && errcap) snprintf(err, errcap, "Write error on %s", path);
        fclose(fp);
        fw_zipw_free(zw);
        return 0;
    }
    fclose(fp);
    fw_zipw_free(zw);
    return 1;
}

/* ==================== RFC 1951 Inflate ==================== */
typedef struct InfHuff {
    int16_t count[INF_MAXBITS + 1];
    int16_t symbol[320];
} InfHuff;

typedef struct InfState {
    const uint8_t *in;
    size_t         in_len;
    size_t         in_pos;
    uint32_t       bitbuf;
    int            bitcnt;
    uint8_t       *out;
    size_t         out_len;
    size_t         out_cap;
    InfHuff        lencode;
    InfHuff        distcode;
    InfHuff        codecode;
    int16_t        lengths[320];
} InfState;

static int inf_bits(InfState *s, int need)
{
    uint32_t val = s->bitbuf;
    while (s->bitcnt < need) {
        if (s->in_pos >= s->in_len) return -1;
        val |= ((uint32_t)s->in[s->in_pos++]) << s->bitcnt;
        s->bitcnt += 8;
    }
    s->bitbuf = val >> need;
    s->bitcnt -= need;
    return (int)(val & ((1U << need) - 1U));
}

static int inf_construct(InfHuff *h, const int16_t *lengths, int n)
{
    int16_t offs[INF_MAXBITS + 1];
    int len, sym, left;
    for (len = 0; len <= INF_MAXBITS; len++) h->count[len] = 0;
    for (sym = 0; sym < n; sym++) {
        if (lengths[sym] > INF_MAXBITS || lengths[sym] < 0) return -1;
        h->count[lengths[sym]]++;
    }
    if (h->count[0] == n) return 0;
    left = 1;
    for (len = 1; len <= INF_MAXBITS; len++) {
        left <<= 1;
        left -= h->count[len];
        if (left < 0) return -1;
    }
    offs[1] = 0;
    for (len = 1; len < INF_MAXBITS; len++) {
        offs[len + 1] = (int16_t)(offs[len] + h->count[len]);
    }
    for (sym = 0; sym < n; sym++) {
        if (lengths[sym] != 0) {
            h->symbol[offs[lengths[sym]]++] = (int16_t)sym;
        }
    }
    return left;
}

static int inf_decode(InfState *s, const InfHuff *h)
{
    int len, code = 0, first = 0, index = 0;
    for (len = 1; len <= INF_MAXBITS; len++) {
        int b = inf_bits(s, 1);
        if (b < 0) return -1;
        code |= b;
        if (code - h->count[len] < first) {
            return (int)h->symbol[index + (code - first)];
        }
        index += h->count[len];
        first += h->count[len];
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

static int inf_codes(InfState *s, const InfHuff *lc, const InfHuff *dc)
{
    static const uint16_t lens[29] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static const uint8_t lext[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static const uint16_t dists[30] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
        8193, 12289, 16385, 24577
    };
    static const uint8_t dext[30] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };
    for (;;) {
        int sym = inf_decode(s, lc);
        if (sym < 0) return -1;
        if (sym < 256) {
            if (!buf_grow(&s->out, &s->out_cap, s->out_len + 2)) return -1;
            s->out[s->out_len++] = (uint8_t)sym;
        } else if (sym == 256) {
            return 0;
        } else {
            int lidx = sym - 257;
            int length, extra, dsym, dist, k;
            if (lidx < 0 || lidx >= 29) return -1;
            extra = inf_bits(s, lext[lidx]);
            if (extra < 0) return -1;
            length = (int)lens[lidx] + extra;
            dsym = inf_decode(s, dc);
            if (dsym < 0 || dsym >= 30) return -1;
            extra = inf_bits(s, dext[dsym]);
            if (extra < 0) return -1;
            dist = (int)dists[dsym] + extra;
            if ((size_t)dist > s->out_len) return -1;
            if (!buf_grow(&s->out, &s->out_cap, s->out_len + (size_t)length + 1)) return -1;
            for (k = 0; k < length; k++) {
                s->out[s->out_len] = s->out[s->out_len - (size_t)dist];
                s->out_len++;
            }
        }
    }
}

static int inf_stored(InfState *s)
{
    uint16_t len, nlen;
    s->bitbuf = 0;
    s->bitcnt = 0;
    if (s->in_pos + 4 > s->in_len) return -1;
    len = read_le16(s->in + s->in_pos);
    nlen = read_le16(s->in + s->in_pos + 2);
    s->in_pos += 4;
    if ((uint16_t)(~len) != nlen) return -1;
    if (s->in_pos + len > s->in_len) return -1;
    if (!buf_grow(&s->out, &s->out_cap, s->out_len + len + 1)) return -1;
    if (len > 0) {
        memcpy(s->out + s->out_len, s->in + s->in_pos, len);
        s->out_len += len;
        s->in_pos += len;
    }
    return 0;
}

static int inf_fixed(InfState *s)
{
    int sym;
    for (sym = 0; sym < 144; sym++) s->lengths[sym] = 8;
    for (; sym < 256; sym++) s->lengths[sym] = 9;
    for (; sym < 280; sym++) s->lengths[sym] = 7;
    for (; sym < 288; sym++) s->lengths[sym] = 8;
    inf_construct(&s->lencode, s->lengths, 288);
    for (sym = 0; sym < 32; sym++) s->lengths[sym] = 5;
    inf_construct(&s->distcode, s->lengths, 32);
    return inf_codes(s, &s->lencode, &s->distcode);
}

static int inf_dynamic(InfState *s)
{
    static const uint8_t order[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };
    int nlen, ndist, ncode, index;
    nlen = inf_bits(s, 5);
    ndist = inf_bits(s, 5);
    ncode = inf_bits(s, 4);
    if (nlen < 0 || ndist < 0 || ncode < 0) return -1;
    nlen += 257;
    ndist += 1;
    ncode += 4;
    if (nlen > 286 || ndist > 30) return -1;

    for (index = 0; index < ncode; index++) {
        int v = inf_bits(s, 3);
        if (v < 0) return -1;
        s->lengths[order[index]] = (int16_t)v;
    }
    for (; index < 19; index++) s->lengths[order[index]] = 0;
    if (inf_construct(&s->codecode, s->lengths, 19) != 0) return -1;

    index = 0;
    while (index < nlen + ndist) {
        int sym = inf_decode(s, &s->codecode);
        int len = 0, rep, ex;
        if (sym < 0) return -1;
        if (sym < 16) {
            s->lengths[index++] = (int16_t)sym;
        } else {
            if (sym == 16) {
                if (index == 0) return -1;
                len = s->lengths[index - 1];
                ex = inf_bits(s, 2);
                if (ex < 0) return -1;
                rep = 3 + ex;
            } else if (sym == 17) {
                ex = inf_bits(s, 3);
                if (ex < 0) return -1;
                rep = 3 + ex;
            } else {
                ex = inf_bits(s, 7);
                if (ex < 0) return -1;
                rep = 11 + ex;
            }
            if (index + rep > nlen + ndist) return -1;
            while (rep--) s->lengths[index++] = (int16_t)len;
        }
    }
    if (s->lengths[256] == 0) return -1;
    if (inf_construct(&s->lencode, s->lengths, nlen) < 0) return -1;
    if (inf_construct(&s->distcode, s->lengths + nlen, ndist) < 0) return -1;
    return inf_codes(s, &s->lencode, &s->distcode);
}

#ifdef USE_SYSTEM_ZLIB
int fw_inflate_raw(const uint8_t *in, size_t in_len, uint8_t **out, size_t *out_len)
{
    z_stream zs;
    size_t cap;
    uint8_t *buf;
    int ret;
    if (!in || !out || !out_len) return 0;
    *out = NULL;
    *out_len = 0;
    memset(&zs, 0, sizeof(zs));
    zs.next_in = (Bytef *)in;
    zs.avail_in = (uInt)in_len;
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return 0;
    cap = in_len * 4U + 1024U;
    if (cap < 4096U) cap = 4096U;
    if (cap > INF_MAX_OUTPUT) cap = INF_MAX_OUTPUT;
    buf = (uint8_t *)malloc(cap);
    if (!buf) { inflateEnd(&zs); return 0; }
    do {
        if (zs.total_out + 1024U >= cap) {
            size_t ncap = cap * 2U;
            if (ncap > INF_MAX_OUTPUT) { inflateEnd(&zs); free(buf); return 0; }
            uint8_t *nb = (uint8_t *)realloc(buf, ncap);
            if (!nb) { inflateEnd(&zs); free(buf); return 0; }
            buf = nb;
            cap = ncap;
        }
        zs.next_out = buf + zs.total_out;
        zs.avail_out = (uInt)(cap - zs.total_out - 1U);
        ret = inflate(&zs, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            inflateEnd(&zs);
            free(buf);
            return 0;
        }
    } while (ret != Z_STREAM_END);
    inflateEnd(&zs);
    buf[zs.total_out] = '\0';
    *out = buf;
    *out_len = (size_t)zs.total_out;
    return 1;
}
#else
int fw_inflate_raw(const uint8_t *in, size_t in_len, uint8_t **out, size_t *out_len)
{
    InfState *s;
    int last, type, err = 0;
    if (!in || !out || !out_len) return 0;
    *out = NULL;
    *out_len = 0;
    s = (InfState *)calloc(1, sizeof(InfState));
    if (!s) return 0;
    s->in = in;
    s->in_len = in_len;
    if (!buf_grow(&s->out, &s->out_cap, in_len * 2 + 256)) {
        free(s);
        return 0;
    }
    do {
        last = inf_bits(s, 1);
        type = inf_bits(s, 2);
        if (last < 0 || type < 0) { err = -1; break; }
        if (type == 0) err = inf_stored(s);
        else if (type == 1) err = inf_fixed(s);
        else if (type == 2) err = inf_dynamic(s);
        else err = -1;
    } while (!err && !last);

    if (err) {
        free(s->out);
        free(s);
        return 0;
    }
    if (buf_grow(&s->out, &s->out_cap, s->out_len + 1)) {
        s->out[s->out_len] = '\0';
    }
    *out = s->out;
    *out_len = s->out_len;
    free(s);
    return 1;
}
#endif

int fw_zlib_inflate(const uint8_t *in, size_t in_len, uint8_t **out, size_t *out_len)
{
    uint8_t cmf, flg;
    if (!in || in_len < 6) return 0;
    cmf = in[0];
    flg = in[1];
    if ((cmf & 0x0FU) != 8) return 0; /* deflate only */
    if (((((uint32_t)cmf << 8) + (uint32_t)flg) % 31U) != 0) return 0;
    if (flg & 0x20U) return 0; /* FDICT not supported */
    return fw_inflate_raw(in + 2, in_len - 2, out, out_len);
}

/* ==================== Central-Directory ZIP Reader ==================== */
static int find_eocd(const uint8_t *zip, size_t zlen, size_t *out_off)
{
    size_t min_off;
    size_t off;
    if (!zip || zlen < 22) return 0;
    min_off = (zlen > 65557U) ? (zlen - 65557U) : 0;
    off = zlen - 22;
    for (;;) {
        if (read_le32(zip + off) == 0x06054B50U) {
            *out_off = off;
            return 1;
        }
        if (off == min_off) break;
        off--;
    }
    return 0;
}

static int zip_find_entry(const uint8_t *zip, size_t zlen, const char *entry_name,
                          uint16_t *out_method, uint32_t *out_csize, uint32_t *out_usize,
                          uint32_t *out_lh_off)
{
    size_t eocd, cd_off, pos;
    uint16_t total, i;
    if (!find_eocd(zip, zlen, &eocd)) return 0;
    total = read_le16(zip + eocd + 10);
    cd_off = read_le32(zip + eocd + 16);
    if (cd_off >= zlen) return 0;
    pos = cd_off;
    for (i = 0; i < total && pos + 46 <= zlen; i++) {
        uint16_t nlen, elen, clen;
        const char *nm;
        if (read_le32(zip + pos) != 0x02014B50U) break;
        nlen = read_le16(zip + pos + 28);
        elen = read_le16(zip + pos + 30);
        clen = read_le16(zip + pos + 32);
        if (pos + 46 + nlen > zlen) break;
        nm = (const char *)(zip + pos + 46);
        if (strlen(entry_name) == nlen && fw_strncasecmp(nm, entry_name, nlen) == 0) {
            if (out_method) *out_method = read_le16(zip + pos + 10);
            if (out_csize)  *out_csize  = read_le32(zip + pos + 20);
            if (out_usize)  *out_usize  = read_le32(zip + pos + 24);
            if (out_lh_off) *out_lh_off = read_le32(zip + pos + 42);
            return 1;
        }
        pos += 46 + (size_t)nlen + (size_t)elen + (size_t)clen;
    }
    return 0;
}

int fw_zip_has_entry(const uint8_t *zip, size_t zlen, const char *entry_name)
{
    if (!zip || !entry_name) return 0;
    return zip_find_entry(zip, zlen, entry_name, NULL, NULL, NULL, NULL);
}

int fw_zip_find_first_prefix(const uint8_t *zip, size_t zlen, const char *prefix,
                             char *out_name, size_t out_cap)
{
    size_t eocd, cd_off, pos, plen;
    uint16_t total, i;
    if (!zip || !prefix || !out_name || out_cap == 0) return 0;
    if (!find_eocd(zip, zlen, &eocd)) return 0;
    plen = strlen(prefix);
    total = read_le16(zip + eocd + 10);
    cd_off = read_le32(zip + eocd + 16);
    if (cd_off >= zlen) return 0;
    pos = cd_off;
    for (i = 0; i < total && pos + 46 <= zlen; i++) {
        uint16_t nlen, elen, clen;
        const char *nm;
        if (read_le32(zip + pos) != 0x02014B50U) break;
        nlen = read_le16(zip + pos + 28);
        elen = read_le16(zip + pos + 30);
        clen = read_le16(zip + pos + 32);
        if (pos + 46 + nlen > zlen) break;
        nm = (const char *)(zip + pos + 46);
        if (nlen >= plen && fw_strncasecmp(nm, prefix, plen) == 0 && nlen > 4 &&
            fw_strncasecmp(nm + nlen - 4, ".xml", 4) == 0) {
            size_t cp = nlen < out_cap - 1 ? nlen : out_cap - 1;
            memcpy(out_name, nm, cp);
            out_name[cp] = '\0';
            return 1;
        }
        pos += 46 + (size_t)nlen + (size_t)elen + (size_t)clen;
    }
    return 0;
}

int fw_zip_read_entry(const uint8_t *zip, size_t zlen, const char *entry_name,
                      uint8_t **out, size_t *out_len)
{
    uint16_t method = 0, lnlen, lelen;
    uint32_t csize = 0, usize = 0, lh_off = 0;
    size_t data_off;
    if (!zip || !entry_name || !out || !out_len) return 0;
    *out = NULL;
    *out_len = 0;
    if (!zip_find_entry(zip, zlen, entry_name, &method, &csize, &usize, &lh_off)) return 0;
    if ((size_t)lh_off + 30 > zlen) return 0;
    if (read_le32(zip + lh_off) != 0x04034B50U) return 0;
    lnlen = read_le16(zip + lh_off + 26);
    lelen = read_le16(zip + lh_off + 28);
    data_off = (size_t)lh_off + 30 + (size_t)lnlen + (size_t)lelen;
    if (data_off + csize > zlen) return 0;

    if (method == 0) {
        uint8_t *buf = (uint8_t *)malloc((size_t)csize + 1);
        if (!buf) return 0;
        if (csize > 0) memcpy(buf, zip + data_off, csize);
        buf[csize] = '\0';
        *out = buf;
        *out_len = (size_t)csize;
        return 1;
    }
    if (method == 8) {
        (void)usize;
        return fw_inflate_raw(zip + data_off, (size_t)csize, out, out_len);
    }
    return 0;
}
