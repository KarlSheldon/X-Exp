#include "aixpacker.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#include <bzlib.h>
#include <lzma.h>
#include <zlib.h>
#include <zstd.h>

/* ==================== Buffer helpers ==================== */

int aix_buf_reserve(aix_buf_t *b, size_t add) {
    if (b->len + add <= b->cap) return 0;
    size_t ncap = b->cap ? b->cap * 2U : 4096U;
    while (ncap < b->len + add) ncap *= 2U;
    uint8_t *nd = (uint8_t *)realloc(b->data, ncap);
    if (!nd) return -1;
    b->data = nd;
    b->cap = ncap;
    return 0;
}

int aix_buf_put(aix_buf_t *b, const void *src, size_t n) {
    if (n == 0) return 0;
    if (aix_buf_reserve(b, n) != 0) return -1;
    memcpy(b->data + b->len, src, n);
    b->len += n;
    return 0;
}

int aix_buf_put_u8(aix_buf_t *b, uint8_t v) {
    if (aix_buf_reserve(b, 1) != 0) return -1;
    b->data[b->len++] = v;
    return 0;
}

void aix_buf_free(aix_buf_t *b) {
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

/* ==================== Checksums ==================== */

uint32_t aix_crc32_update(uint32_t crc, const uint8_t *d, size_t n) {
    if (n == 0) return crc;
    /* Match zlib's crc32 convention when caller passes inverted crc (0xFFFFFFFF seed). */
    uLong zc = (uLong)(~crc);
    zc = crc32(zc, d, (uInt)n);
    return (uint32_t)(~zc);
}

uint32_t aix_crc32(const uint8_t *d, size_t n) {
    if (n == 0) return 0U;
    return (uint32_t)crc32(0L, d, (uInt)n);
}

uint16_t aix_crc16_arc(const uint8_t *d, size_t n) {
    uint16_t crc = 0;
    for (size_t i = 0; i < n; i++) {
        crc ^= (uint16_t)d[i];
        for (int b = 0; b < 8; b++) {
            if (crc & 1U) crc = (uint16_t)((crc >> 1) ^ 0xA001U);
            else crc >>= 1;
        }
    }
    return crc;
}

uint16_t aix_crc16_ccitt(const uint8_t *d, size_t n) {
    return aix_crc16_arc(d, n);
}

/* ==================== String & format helpers ==================== */

const char *aix_basename(const char *p) {
    if (!p) return "";
    const char *s = p;
    for (const char *q = p; *q; q++) {
        if (*q == '/' || *q == '\\' || *q == ':') s = q + 1;
    }
    return s;
}

int aix_strcasecmp(const char *a, const char *b) {
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++; b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

int aix_strncasecmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb) return ca - cb;
        if (ca == 0) return 0;
    }
    return 0;
}

const char *aix_fmt_name(aix_fmt_t f) {
    switch (f) {
        case FMT_ZIP:     return "zip";
        case FMT_7Z:      return "7z";
        case FMT_LHA:     return "lha";
        case FMT_LHZ:     return "lhz";
        case FMT_RAR:     return "rar";
        case FMT_TAR:     return "tar";
        case FMT_TAR_GZ:  return "tar.gz";
        case FMT_TAR_BZ2: return "tar.bz2";
        case FMT_TAR_XZ:  return "tar.xz";
        case FMT_TAR_ZST: return "tar.zst";
        case FMT_GZ:      return "gz";
        case FMT_BZ2:     return "bz2";
        case FMT_XZ:      return "xz";
        case FMT_ZST:     return "zst";
        case FMT_DMS:     return "dms";
        case FMT_PP20:    return "pp20";
        case FMT_XPK:     return "xpk";
        default:          return "unknown";
    }
}

aix_fmt_t aix_fmt_from_str(const char *s) {
    if (!s || !*s) return FMT_UNKNOWN;
    if (*s == '.') s++;
    if (aix_strcasecmp(s, "zip") == 0) return FMT_ZIP;
    if (aix_strcasecmp(s, "7z") == 0 || aix_strcasecmp(s, "7zip") == 0) return FMT_7Z;
    if (aix_strcasecmp(s, "lha") == 0 || aix_strcasecmp(s, "lzh") == 0) return FMT_LHA;
    if (aix_strcasecmp(s, "lhz") == 0) return FMT_LHZ;
    if (aix_strcasecmp(s, "rar") == 0 || aix_strcasecmp(s, "rar5") == 0) return FMT_RAR;
    if (aix_strcasecmp(s, "tar") == 0) return FMT_TAR;
    if (aix_strcasecmp(s, "tar.gz") == 0 || aix_strcasecmp(s, "tgz") == 0) return FMT_TAR_GZ;
    if (aix_strcasecmp(s, "tar.bz2") == 0 || aix_strcasecmp(s, "tbz2") == 0 || aix_strcasecmp(s, "tbz") == 0) return FMT_TAR_BZ2;
    if (aix_strcasecmp(s, "tar.xz") == 0 || aix_strcasecmp(s, "txz") == 0) return FMT_TAR_XZ;
    if (aix_strcasecmp(s, "tar.zst") == 0 || aix_strcasecmp(s, "tzst") == 0) return FMT_TAR_ZST;
    if (aix_strcasecmp(s, "gz") == 0 || aix_strcasecmp(s, "gzip") == 0) return FMT_GZ;
    if (aix_strcasecmp(s, "bz2") == 0 || aix_strcasecmp(s, "bzip2") == 0) return FMT_BZ2;
    if (aix_strcasecmp(s, "xz") == 0 || aix_strcasecmp(s, "lzma") == 0) return FMT_XZ;
    if (aix_strcasecmp(s, "zst") == 0 || aix_strcasecmp(s, "zstd") == 0) return FMT_ZST;
    if (aix_strcasecmp(s, "dms") == 0) return FMT_DMS;
    if (aix_strcasecmp(s, "pp") == 0 || aix_strcasecmp(s, "pp20") == 0 || aix_strcasecmp(s, "powerpacker") == 0) return FMT_PP20;
    if (aix_strcasecmp(s, "xpk") == 0 || aix_strcasecmp(s, "xpkf") == 0) return FMT_XPK;
    return FMT_UNKNOWN;
}

static bool ends_with_ci(const char *s, const char *sfx) {
    if (!s || !sfx) return false;
    size_t sl = strlen(s), xl = strlen(sfx);
    if (sl < xl) return false;
    return aix_strcasecmp(s + sl - xl, sfx) == 0;
}

static aix_fmt_t fmt_from_ext(const char *name) {
    if (!name) return FMT_UNKNOWN;
    if (ends_with_ci(name, ".tar.gz") || ends_with_ci(name, ".tgz")) return FMT_TAR_GZ;
    if (ends_with_ci(name, ".tar.bz2") || ends_with_ci(name, ".tbz2") || ends_with_ci(name, ".tbz")) return FMT_TAR_BZ2;
    if (ends_with_ci(name, ".tar.xz") || ends_with_ci(name, ".txz")) return FMT_TAR_XZ;
    if (ends_with_ci(name, ".tar.zst") || ends_with_ci(name, ".tzst")) return FMT_TAR_ZST;
    if (ends_with_ci(name, ".tar")) return FMT_TAR;
    if (ends_with_ci(name, ".zip") || ends_with_ci(name, ".jar") || ends_with_ci(name, ".cbz")) return FMT_ZIP;
    if (ends_with_ci(name, ".7z") || ends_with_ci(name, ".7zip")) return FMT_7Z;
    if (ends_with_ci(name, ".lha") || ends_with_ci(name, ".lzh")) return FMT_LHA;
    if (ends_with_ci(name, ".lhz")) return FMT_LHZ;
    if (ends_with_ci(name, ".rar")) return FMT_RAR;
    if (ends_with_ci(name, ".dms")) return FMT_DMS;
    if (ends_with_ci(name, ".pp") || ends_with_ci(name, ".pp20")) return FMT_PP20;
    if (ends_with_ci(name, ".xpk")) return FMT_XPK;
    if (ends_with_ci(name, ".gz")) return FMT_GZ;
    if (ends_with_ci(name, ".bz2")) return FMT_BZ2;
    if (ends_with_ci(name, ".xz")) return FMT_XZ;
    if (ends_with_ci(name, ".zst")) return FMT_ZST;
    return FMT_UNKNOWN;
}

aix_fmt_t aix_detect_fmt_mem(const uint8_t *d, size_t len, const char *name_hint) {
    if (d && len >= 4) {
        if (d[0] == 'P' && d[1] == 'K' && (d[2] == 3 || d[2] == 5 || d[2] == 7)) return FMT_ZIP;
        if (len >= 6 && memcmp(d, "7z\xBC\xAF\x27\x1C", 6) == 0) return FMT_7Z;
        if (len >= 7 && memcmp(d, "Rar!\x1A\x07", 6) == 0) return FMT_RAR;
        if (memcmp(d, "DMS!", 4) == 0) return FMT_DMS;
        if (memcmp(d, "PP20", 4) == 0) return FMT_PP20;
        if (memcmp(d, "PX20", 4) == 0 || memcmp(d, "XPKF", 4) == 0) return FMT_XPK;
        if (d[0] == 0x1F && d[1] == 0x8B) {
            return (fmt_from_ext(name_hint) == FMT_TAR_GZ) ? FMT_TAR_GZ : FMT_GZ;
        }
        if (d[0] == 'B' && d[1] == 'Z' && d[2] == 'h') {
            return (fmt_from_ext(name_hint) == FMT_TAR_BZ2) ? FMT_TAR_BZ2 : FMT_BZ2;
        }
        if (len >= 6 && memcmp(d, "\xFD" "7zXZ\x00", 6) == 0) {
            return (fmt_from_ext(name_hint) == FMT_TAR_XZ) ? FMT_TAR_XZ : FMT_XZ;
        }
        if (rd_le32(d) == 0xFD2FB528U) {
            return (fmt_from_ext(name_hint) == FMT_TAR_ZST) ? FMT_TAR_ZST : FMT_ZST;
        }
        if (len >= 7 && d[2] == '-' && d[3] == 'l' && d[4] == 'h' && d[6] == '-') {
            return (fmt_from_ext(name_hint) == FMT_LHZ) ? FMT_LHZ : FMT_LHA;
        }
        if (len >= 265 && memcmp(d + 257, "ustar", 5) == 0) return FMT_TAR;
    }
    return fmt_from_ext(name_hint);
}

/* ==================== File & path helpers ==================== */

uint8_t *aix_read_file(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0) { fclose(fp); return NULL; }
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1U);
    if (!buf) { fclose(fp); return NULL; }
    size_t got = sz > 0 ? fread(buf, 1, (size_t)sz, fp) : 0;
    fclose(fp);
    if (got != (size_t)sz) { free(buf); return NULL; }
    buf[got] = '\0';
    if (out_len) *out_len = got;
    return buf;
}

int aix_mkdir_p(const char *path) {
    if (!path || !*path) return 0;
    char tmp[1024];
    size_t n = strlen(path);
    if (n >= sizeof(tmp)) return -1;
    memcpy(tmp, path, n + 1);
    while (n > 1 && tmp[n - 1] == '/') tmp[--n] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
        struct stat st;
        if (stat(tmp, &st) == 0 && S_ISDIR(st.st_mode)) return 0;
        return -1;
    }
    return 0;
}

int aix_write_file(const char *path, const uint8_t *data, size_t len, bool overwrite) {
    if (!overwrite) {
        struct stat st;
        if (stat(path, &st) == 0) {
            fprintf(stderr, "AmI x64 Packer: '%s' exists (use -y or -f to overwrite)\n", path);
            return -1;
        }
    }
    char dir[1024];
    strncpy(dir, path, sizeof(dir) - 1);
    dir[sizeof(dir) - 1] = '\0';
    char *slash = strrchr(dir, '/');
    if (slash && slash != dir) {
        *slash = '\0';
        (void)aix_mkdir_p(dir);
    }
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        fprintf(stderr, "AmI x64 Packer: cannot write '%s': %s\n", path, strerror(errno));
        return -1;
    }
    size_t wr = len > 0 ? fwrite(data, 1, len, fp) : 0;
    fclose(fp);
    return (wr == len) ? 0 : -1;
}

bool aix_sanitize_rel(const char *in, char *out, size_t cap, bool flat) {
    if (!in || !out || cap < 2) return false;
    char tmp[512];
    size_t ti = 0;
    for (size_t i = 0; in[i] && ti + 1 < sizeof(tmp); i++) {
        char c = in[i];
        if (c == '\\') c = '/';
        if (c == ':' && ti > 0) { ti = 0; continue; } /* strip Amiga volume prefix */
        if (ti == 0 && c == '/') continue;
        tmp[ti++] = c;
    }
    tmp[ti] = '\0';
    while (ti > 0 && tmp[ti - 1] == '/') tmp[--ti] = '\0';
    if (ti == 0) return false;

    if (flat) {
        const char *bn = aix_basename(tmp);
        if (!*bn || strcmp(bn, ".") == 0 || strcmp(bn, "..") == 0) return false;
        strncpy(out, bn, cap - 1);
        out[cap - 1] = '\0';
        return true;
    }

    /* Drop any "." or ".." path components */
    size_t oi = 0;
    const char *p = tmp;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *q = p;
        while (*q && *q != '/') q++;
        size_t cl = (size_t)(q - p);
        if ((cl == 1 && p[0] == '.') || (cl == 2 && p[0] == '.' && p[1] == '.')) {
            p = q;
            continue;
        }
        if (oi > 0) {
            if (oi + 1 >= cap) break;
            out[oi++] = '/';
        }
        if (oi + cl >= cap) cl = cap - 1 - oi;
        memcpy(out + oi, p, cl);
        oi += cl;
        p = q;
    }
    out[oi] = '\0';
    return oi > 0;
}

int aix_write_extracted(const char *dest_dir, const char *raw_name, bool is_dir,
                        const uint8_t *data, size_t len, const aix_opts_t *opt) {
    if (!dest_dir) return 0;
    char rel[512];
    bool flat = opt ? opt->flat : false;
    if (!aix_sanitize_rel(raw_name, rel, sizeof(rel), flat)) {
        return is_dir ? 0 : -1;
    }
    char full[1024];
    int n = snprintf(full, sizeof(full), "%s/%s", dest_dir, rel);
    if (n <= 0 || (size_t)n >= sizeof(full)) return -1;
    if (is_dir) {
        if (flat) return 0;
        return aix_mkdir_p(full);
    }
    if (opt && opt->verbose && !opt->quiet) {
        printf("  x %s (%zu B)\n", rel, len);
    }
    return aix_write_file(full, data ? data : (const uint8_t *)"", len, opt ? opt->overwrite : true);
}

/* ==================== ZIP (Store 0 + DEFLATE 8) ==================== */

static int zip_inflate_raw(const uint8_t *src, size_t slen, uint8_t *dst, size_t dlen, size_t *out_len) {
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    zs.next_in = (Bytef *)src;
    zs.avail_in = (uInt)slen;
    zs.next_out = dst;
    zs.avail_out = (uInt)dlen;
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return -1;
    int rc = inflate(&zs, Z_FINISH);
    if (out_len) *out_len = zs.total_out;
    inflateEnd(&zs);
    return (rc == Z_STREAM_END || rc == Z_OK) ? 0 : -1;
}

static int zip_deflate_raw(const uint8_t *src, size_t slen, int level, aix_buf_t *out) {
    if (level < 1) level = 1;
    if (level > 9) level = 9;
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    if (deflateInit2(&zs, level, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) return -1;
    uLong bound = deflateBound(&zs, (uLong)slen);
    if (aix_buf_reserve(out, (size_t)bound + 16U) != 0) { deflateEnd(&zs); return -1; }
    zs.next_in = (Bytef *)src;
    zs.avail_in = (uInt)slen;
    zs.next_out = out->data + out->len;
    zs.avail_out = (uInt)(out->cap - out->len);
    int rc = deflate(&zs, Z_FINISH);
    out->len += zs.total_out;
    deflateEnd(&zs);
    return (rc == Z_STREAM_END) ? 0 : -1;
}

int aix_zip_read(const uint8_t *d, size_t len, const char *dest, const aix_opts_t *opt, int *out_n) {
    if (out_n) *out_n = 0;
    if (len < 22) return -1;
    /* Locate EOCD */
    size_t eocd = SIZE_MAX;
    size_t min_p = (len > 65557U) ? (len - 65557U) : 0;
    for (size_t i = len - 22U; ; i--) {
        if (rd_le32(d + i) == 0x06054B50U) { eocd = i; break; }
        if (i == min_p) break;
    }
    if (eocd == SIZE_MAX) return -1;

    uint16_t count = rd_le16(d + eocd + 10);
    uint32_t cd_off = rd_le32(d + eocd + 16);
    if (cd_off >= len) return -1;

    if (opt && (opt->list_only || (opt->verbose && !dest && !opt->test_only)) && !opt->quiet) {
        printf("%-10s %-10s %-6s %-8s %-8s %s\n", "Original", "Packed", "Ratio", "Method", "CRC32", "Name");
        printf("---------- ---------- ------ -------- -------- ----------------------------\n");
    }

    size_t p = cd_off;
    int ok_n = 0, seen = 0;
    for (uint16_t i = 0; i < count && p + 46 <= len; i++) {
        if (rd_le32(d + p) != 0x02014B50U) break;
        uint16_t meth = rd_le16(d + p + 10);
        uint32_t crc = rd_le32(d + p + 16);
        uint32_t csz = rd_le32(d + p + 20);
        uint32_t usz = rd_le32(d + p + 24);
        uint16_t nlen = rd_le16(d + p + 28);
        uint16_t elen = rd_le16(d + p + 30);
        uint16_t clen = rd_le16(d + p + 32);
        uint32_t lhoff = rd_le32(d + p + 42);
        if (p + 46U + nlen + elen + clen > len) break;
        char name[512];
        size_t cp = nlen < sizeof(name) - 1 ? nlen : sizeof(name) - 1;
        memcpy(name, d + p + 46, cp);
        name[cp] = '\0';
        bool is_dir = (cp > 0 && (name[cp - 1] == '/' || name[cp - 1] == '\\'));
        seen++;

        if (opt && (opt->list_only || (opt->verbose && !dest && !opt->test_only)) && !opt->quiet) {
            int ratio = usz ? (int)((100ULL * csz) / usz) : 100;
            const char *ms = (meth == 0) ? "Store" : ((meth == 8) ? "Deflate" : "Other");
            printf("%10u %10u %5d%% %-8s %08X %s\n", usz, csz, ratio, ms, crc, name);
        }

        if (dest || (opt && opt->test_only)) {
            if (is_dir) {
                if (dest && aix_write_extracted(dest, name, true, NULL, 0, opt) == 0) ok_n++;
                else if (opt && opt->test_only) ok_n++;
            } else if (lhoff + 30U <= len && rd_le32(d + lhoff) == 0x04034B50U) {
                uint16_t lnlen = rd_le16(d + lhoff + 26);
                uint16_t lelen = rd_le16(d + lhoff + 28);
                size_t doff = lhoff + 30U + lnlen + lelen;
                if (doff + csz <= len) {
                    if (meth == 0) {
                        uint32_t got_crc = aix_crc32(d + doff, csz);
                        if (opt && opt->test_only) {
                            bool ok = (got_crc == crc);
                            if (!opt->quiet) printf("  [%s] %s (%u B)\n", ok ? "OK" : "CRC!", name, usz);
                            if (ok) ok_n++;
                        } else if (aix_write_extracted(dest, name, false, d + doff, csz, opt) == 0) {
                            ok_n++;
                        }
                    } else if (meth == 8) {
                        uint8_t *ub = (uint8_t *)malloc(usz ? usz : 1);
                        size_t got = 0;
                        if (ub && zip_inflate_raw(d + doff, csz, ub, usz, &got) == 0) {
                            uint32_t got_crc = aix_crc32(ub, got);
                            if (opt && opt->test_only) {
                                bool ok = (got_crc == crc && got == usz);
                                if (!opt->quiet) printf("  [%s] %s (%zu B)\n", ok ? "OK" : "CRC!", name, got);
                                if (ok) ok_n++;
                            } else if (aix_write_extracted(dest, name, false, ub, got, opt) == 0) {
                                ok_n++;
                            }
                        } else if (!opt || !opt->quiet) {
                            fprintf(stderr, "AmI x64 Packer: ZIP deflate failed for '%s'\n", name);
                        }
                        free(ub);
                    } else if (!opt || !opt->quiet) {
                        fprintf(stderr, "AmI x64 Packer: unsupported ZIP method %u for '%s'\n", meth, name);
                    }
                }
            }
        } else {
            ok_n++;
        }
        p += 46U + nlen + elen + clen;
    }
    if (out_n) *out_n = ok_n;
    return (seen > 0 || count == 0) ? 0 : -1;
}

int aix_zip_create(const aix_item_t *items, int count, const aix_opts_t *opt, aix_buf_t *out) {
    int level = opt ? opt->level : 6;
    aix_buf_t cd = {0};
    int written = 0;
    for (int i = 0; i < count; i++) {
        if (!items[i].name || !items[i].name[0]) continue;
        bool is_dir = items[i].is_dir;
        char ename[512];
        size_t nlen = strlen(items[i].name);
        if (nlen > sizeof(ename) - 2) nlen = sizeof(ename) - 2;
        memcpy(ename, items[i].name, nlen);
        if (is_dir && nlen > 0 && ename[nlen - 1] != '/') ename[nlen++] = '/';
        ename[nlen] = '\0';

        const uint8_t *src = (!is_dir && items[i].data) ? items[i].data : (const uint8_t *)"";
        size_t usz = is_dir ? 0 : items[i].len;
        uint32_t crc = is_dir ? 0 : aix_crc32(src, usz);
        uint16_t meth = 0;
        const uint8_t *pay = src;
        size_t csz = usz;
        aix_buf_t cbuf = {0};
        if (!is_dir && level > 0 && usz >= 32) {
            if (zip_deflate_raw(src, usz, level, &cbuf) == 0 && cbuf.len < usz) {
                meth = 8;
                pay = cbuf.data;
                csz = cbuf.len;
            }
        }
        uint32_t lhoff = (uint32_t)out->len;
        uint8_t lh[30];
        memset(lh, 0, sizeof(lh));
        wr_le32(lh + 0, 0x04034B50U);
        wr_le16(lh + 4, 20);
        wr_le16(lh + 8, meth);
        wr_le32(lh + 14, crc);
        wr_le32(lh + 18, (uint32_t)csz);
        wr_le32(lh + 22, (uint32_t)usz);
        wr_le16(lh + 26, (uint16_t)nlen);
        aix_buf_put(out, lh, 30);
        aix_buf_put(out, ename, nlen);
        if (csz) aix_buf_put(out, pay, csz);
        aix_buf_free(&cbuf);

        uint8_t ch[46];
        memset(ch, 0, sizeof(ch));
        wr_le32(ch + 0, 0x02014B50U);
        wr_le16(ch + 4, 20);
        wr_le16(ch + 6, 20);
        wr_le16(ch + 10, meth);
        wr_le32(ch + 16, crc);
        wr_le32(ch + 20, (uint32_t)csz);
        wr_le32(ch + 24, (uint32_t)usz);
        wr_le16(ch + 28, (uint16_t)nlen);
        wr_le32(ch + 38, is_dir ? 0x10U : 0x20U);
        wr_le32(ch + 42, lhoff);
        aix_buf_put(&cd, ch, 46);
        aix_buf_put(&cd, ename, nlen);
        written++;
    }
    uint32_t cd_off = (uint32_t)out->len;
    aix_buf_put(out, cd.data, cd.len);
    uint8_t eocd[22];
    memset(eocd, 0, sizeof(eocd));
    wr_le32(eocd + 0, 0x06054B50U);
    wr_le16(eocd + 8, (uint16_t)written);
    wr_le16(eocd + 10, (uint16_t)written);
    wr_le32(eocd + 12, (uint32_t)cd.len);
    wr_le32(eocd + 16, cd_off);
    aix_buf_put(out, eocd, 22);
    aix_buf_free(&cd);
    return 0;
}

/* ==================== 7z / 7zip (via liblzma) ==================== */

#define SZ_END              0x00
#define SZ_HEADER           0x01
#define SZ_MAIN_STREAMS     0x04
#define SZ_FILES_INFO       0x05
#define SZ_PACK_INFO        0x06
#define SZ_UNPACK_INFO      0x07
#define SZ_SUBSTREAMS_INFO  0x08
#define SZ_SIZE             0x09
#define SZ_CRC              0x0A
#define SZ_FOLDER           0x0B
#define SZ_CODERS_UNPACK    0x0C
#define SZ_NUM_UNPACK       0x0D
#define SZ_EMPTY_STREAM     0x0E
#define SZ_EMPTY_FILE       0x0F
#define SZ_NAME             0x11
#define SZ_ENCODED_HEADER   0x17

static uint64_t sz_get_u64(const uint8_t *d, size_t len, size_t *p) {
    if (*p >= len) return 0;
    uint8_t first = d[(*p)++];
    uint8_t mask = 0x80;
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) {
        if ((first & mask) == 0) {
            v |= ((uint64_t)(first & (mask - 1U))) << (8 * i);
            return v;
        }
        if (*p >= len) return v;
        v |= ((uint64_t)d[(*p)++]) << (8 * i);
        mask >>= 1;
    }
    return v;
}

static void sz_put_u64(aix_buf_t *b, uint64_t v) {
    if (v < 0x80ULL) { aix_buf_put_u8(b, (uint8_t)v); return; }
    uint8_t first = 0x80;
    uint8_t mask = 0x40;
    int extra = 1;
    uint64_t limit = 1ULL << 14;
    while (extra < 8 && v >= limit) {
        first |= mask;
        mask >>= 1;
        extra++;
        limit <<= 7;
    }
    if (extra == 8) {
        aix_buf_put_u8(b, 0xFF);
    } else {
        first |= (uint8_t)(v >> (8 * extra));
        aix_buf_put_u8(b, first);
    }
    for (int i = 0; i < extra; i++) {
        aix_buf_put_u8(b, (uint8_t)((v >> (8 * i)) & 0xFFU));
    }
}

typedef struct sz_coder {
    uint8_t  id[16];
    uint8_t  id_len;
    uint8_t  props[32];
    size_t   props_len;
} sz_coder_t;

typedef struct sz_folder {
    sz_coder_t coders[4];
    int        ncoders;
    uint64_t   unpack_sizes[4];
    uint64_t   final_unpack;
} sz_folder_t;

typedef struct sz_streams {
    uint64_t     pack_pos;
    uint64_t    *pack_sizes;
    uint64_t     npack;
    sz_folder_t *folders;
    uint64_t     nfolders;
    uint64_t    *sub_sizes;
    uint32_t    *sub_crc;
    bool        *sub_has_crc;
    uint64_t     nsub;
} sz_streams_t;

static void sz_streams_free(sz_streams_t *s) {
    free(s->pack_sizes);
    free(s->folders);
    free(s->sub_sizes);
    free(s->sub_crc);
    free(s->sub_has_crc);
    memset(s, 0, sizeof(*s));
}

static int sz_skip_digests(const uint8_t *d, size_t len, size_t *p, uint64_t count,
                           uint32_t *out_crc, bool *out_has) {
    if (*p >= len) return -1;
    uint8_t all = d[(*p)++];
    bool *flags = (bool *)calloc(count ? (size_t)count : 1, sizeof(bool));
    if (!flags) return -1;
    if (all) {
        for (uint64_t i = 0; i < count; i++) flags[i] = true;
    } else {
        uint8_t b = 0, mask = 0;
        for (uint64_t i = 0; i < count; i++) {
            if (mask == 0) {
                if (*p >= len) { free(flags); return -1; }
                b = d[(*p)++];
                mask = 0x80;
            }
            flags[i] = (b & mask) != 0;
            mask >>= 1;
        }
    }
    for (uint64_t i = 0; i < count; i++) {
        if (flags[i]) {
            if (*p + 4 > len) { free(flags); return -1; }
            uint32_t c = rd_le32(d + *p);
            *p += 4;
            if (out_crc) out_crc[i] = c;
            if (out_has) out_has[i] = true;
        }
    }
    free(flags);
    return 0;
}

static int sz_parse_streams(const uint8_t *d, size_t len, size_t *p, sz_streams_t *st) {
    memset(st, 0, sizeof(*st));
    while (*p < len) {
        uint8_t id = d[(*p)++];
        if (id == SZ_END) break;
        if (id == SZ_PACK_INFO) {
            st->pack_pos = sz_get_u64(d, len, p);
            st->npack = sz_get_u64(d, len, p);
            st->pack_sizes = (uint64_t *)calloc(st->npack ? (size_t)st->npack : 1, sizeof(uint64_t));
            if (!st->pack_sizes) return -1;
            while (*p < len) {
                uint8_t pid = d[(*p)++];
                if (pid == SZ_END) break;
                if (pid == SZ_SIZE) {
                    for (uint64_t i = 0; i < st->npack; i++) st->pack_sizes[i] = sz_get_u64(d, len, p);
                } else if (pid == SZ_CRC) {
                    if (sz_skip_digests(d, len, p, st->npack, NULL, NULL) != 0) return -1;
                } else {
                    return -1;
                }
            }
        } else if (id == SZ_UNPACK_INFO) {
            while (*p < len) {
                uint8_t uid = d[(*p)++];
                if (uid == SZ_END) break;
                if (uid == SZ_FOLDER) {
                    st->nfolders = sz_get_u64(d, len, p);
                    uint8_t ext = (*p < len) ? d[(*p)++] : 0;
                    if (ext != 0) return -1;
                    st->folders = (sz_folder_t *)calloc(st->nfolders ? (size_t)st->nfolders : 1, sizeof(sz_folder_t));
                    if (!st->folders) return -1;
                    for (uint64_t fi = 0; fi < st->nfolders; fi++) {
                        uint64_t nc = sz_get_u64(d, len, p);
                        if (nc == 0 || nc > 4) return -1;
                        st->folders[fi].ncoders = (int)nc;
                        uint64_t total_in = 0, total_out = 0;
                        for (uint64_t ci = 0; ci < nc; ci++) {
                            if (*p >= len) return -1;
                            uint8_t fl = d[(*p)++];
                            uint8_t idl = fl & 0x0FU;
                            sz_coder_t *co = &st->folders[fi].coders[ci];
                            co->id_len = idl;
                            if (*p + idl > len) return -1;
                            memcpy(co->id, d + *p, idl);
                            *p += idl;
                            uint64_t nin = 1, nout = 1;
                            if (fl & 0x10U) {
                                nin = sz_get_u64(d, len, p);
                                nout = sz_get_u64(d, len, p);
                            }
                            if (fl & 0x20U) {
                                uint64_t plen = sz_get_u64(d, len, p);
                                if (*p + plen > len) return -1;
                                size_t cp = plen < sizeof(co->props) ? (size_t)plen : sizeof(co->props);
                                memcpy(co->props, d + *p, cp);
                                co->props_len = cp;
                                *p += (size_t)plen;
                            }
                            total_in += nin;
                            total_out += nout;
                        }
                        if (total_out > 1) {
                            for (uint64_t bi = 0; bi < total_out - 1; bi++) {
                                (void)sz_get_u64(d, len, p);
                                (void)sz_get_u64(d, len, p);
                            }
                        }
                        uint64_t npacked = total_in - (total_out - 1);
                        if (npacked > 1) {
                            for (uint64_t pi = 0; pi < npacked; pi++) (void)sz_get_u64(d, len, p);
                        }
                    }
                } else if (uid == SZ_CODERS_UNPACK) {
                    for (uint64_t fi = 0; fi < st->nfolders; fi++) {
                        uint64_t last = 0;
                        for (int ci = 0; ci < st->folders[fi].ncoders; ci++) {
                            last = sz_get_u64(d, len, p);
                            st->folders[fi].unpack_sizes[ci] = last;
                        }
                        st->folders[fi].final_unpack = last;
                    }
                } else if (uid == SZ_CRC) {
                    if (sz_skip_digests(d, len, p, st->nfolders, NULL, NULL) != 0) return -1;
                } else {
                    return -1;
                }
            }
        } else if (id == SZ_SUBSTREAMS_INFO) {
            uint64_t *num_in_folder = (uint64_t *)calloc(st->nfolders ? (size_t)st->nfolders : 1, sizeof(uint64_t));
            if (!num_in_folder) return -1;
            for (uint64_t fi = 0; fi < st->nfolders; fi++) num_in_folder[fi] = 1;
            uint64_t total_sub = st->nfolders;
            while (*p < len) {
                uint8_t sid = d[(*p)++];
                if (sid == SZ_END) break;
                if (sid == SZ_NUM_UNPACK) {
                    total_sub = 0;
                    for (uint64_t fi = 0; fi < st->nfolders; fi++) {
                        num_in_folder[fi] = sz_get_u64(d, len, p);
                        total_sub += num_in_folder[fi];
                    }
                } else if (sid == SZ_SIZE) {
                    free(st->sub_sizes);
                    st->sub_sizes = (uint64_t *)calloc(total_sub ? (size_t)total_sub : 1, sizeof(uint64_t));
                    st->nsub = total_sub;
                    uint64_t idx = 0;
                    for (uint64_t fi = 0; fi < st->nfolders; fi++) {
                        uint64_t sum = 0;
                        for (uint64_t k = 0; k + 1 < num_in_folder[fi]; k++) {
                            uint64_t s = sz_get_u64(d, len, p);
                            st->sub_sizes[idx++] = s;
                            sum += s;
                        }
                        if (num_in_folder[fi] > 0) {
                            uint64_t rem = (st->folders[fi].final_unpack >= sum) ? (st->folders[fi].final_unpack - sum) : 0;
                            st->sub_sizes[idx++] = rem;
                        }
                    }
                } else if (sid == SZ_CRC) {
                    free(st->sub_crc);
                    free(st->sub_has_crc);
                    st->sub_crc = (uint32_t *)calloc(total_sub ? (size_t)total_sub : 1, sizeof(uint32_t));
                    st->sub_has_crc = (bool *)calloc(total_sub ? (size_t)total_sub : 1, sizeof(bool));
                    st->nsub = total_sub;
                    if (sz_skip_digests(d, len, p, total_sub, st->sub_crc, st->sub_has_crc) != 0) {
                        free(num_in_folder);
                        return -1;
                    }
                } else {
                    free(num_in_folder);
                    return -1;
                }
            }
            if (!st->sub_sizes && st->nfolders > 0) {
                st->nsub = total_sub;
                st->sub_sizes = (uint64_t *)calloc(total_sub ? (size_t)total_sub : 1, sizeof(uint64_t));
                uint64_t idx = 0;
                for (uint64_t fi = 0; fi < st->nfolders; fi++) {
                    if (num_in_folder[fi] == 1) st->sub_sizes[idx++] = st->folders[fi].final_unpack;
                    else idx += num_in_folder[fi];
                }
            }
            free(num_in_folder);
        } else {
            return -1;
        }
    }
    return 0;
}

static int sz_decode_coder(const sz_coder_t *co, const uint8_t *in, size_t in_len,
                           size_t out_len, aix_buf_t *out) {
    if (co->id_len == 1 && co->id[0] == 0x00) { /* Copy */
        return aix_buf_put(out, in, in_len);
    }
    if (co->id_len == 3 && co->id[0] == 0x04 && co->id[1] == 0x01 && co->id[2] == 0x08) { /* Deflate */
        uint8_t *tmp = (uint8_t *)malloc(out_len ? out_len : 1);
        size_t got = 0;
        if (!tmp) return -1;
        int rc = zip_inflate_raw(in, in_len, tmp, out_len, &got);
        if (rc == 0) rc = aix_buf_put(out, tmp, got);
        free(tmp);
        return rc;
    }
    if (co->id_len == 1 && co->id[0] == 0x21) { /* LZMA2 */
        lzma_filter filters[2];
        memset(filters, 0, sizeof(filters));
        filters[0].id = LZMA_FILTER_LZMA2;
        if (co->props_len > 0) {
            if (lzma_properties_decode(&filters[0], NULL, co->props, co->props_len) != LZMA_OK) return -1;
        }
        filters[1].id = LZMA_VLI_UNKNOWN;
        if (aix_buf_reserve(out, out_len ? out_len : 1) != 0) { free(filters[0].options); return -1; }
        size_t ip = 0, op = 0;
        lzma_ret lr = lzma_raw_buffer_decode(filters, NULL, in, &ip, in_len, out->data + out->len, &op, out_len);
        free(filters[0].options);
        if (lr != LZMA_OK) return -1;
        out->len += op;
        return 0;
    }
    if (co->id_len == 3 && co->id[0] == 0x03 && co->id[1] == 0x01 && co->id[2] == 0x01) { /* LZMA1 */
        if (co->props_len < 5) return -1;
        size_t al_len = 13U + in_len;
        uint8_t *al = (uint8_t *)malloc(al_len);
        if (!al) return -1;
        memcpy(al, co->props, 5);
        for (int i = 0; i < 8; i++) al[5 + i] = (uint8_t)((((uint64_t)out_len) >> (8 * i)) & 0xFFU);
        memcpy(al + 13, in, in_len);
        lzma_stream ls = LZMA_STREAM_INIT;
        if (lzma_alone_decoder(&ls, UINT64_MAX) != LZMA_OK) { free(al); return -1; }
        if (aix_buf_reserve(out, out_len ? out_len : 1) != 0) { lzma_end(&ls); free(al); return -1; }
        ls.next_in = al;
        ls.avail_in = al_len;
        ls.next_out = out->data + out->len;
        ls.avail_out = out_len;
        lzma_ret lr = lzma_code(&ls, LZMA_FINISH);
        size_t op = ls.total_out;
        lzma_end(&ls);
        free(al);
        if (lr != LZMA_OK && lr != LZMA_STREAM_END) return -1;
        out->len += op;
        return 0;
    }
    if (co->id_len == 4 && co->id[0] == 0x03 && co->id[1] == 0x03 && co->id[2] == 0x01 && co->id[3] == 0x03) { /* BCJ x86 */
        lzma_filter filters[2];
        memset(filters, 0, sizeof(filters));
        filters[0].id = LZMA_FILTER_X86;
        filters[1].id = LZMA_VLI_UNKNOWN;
        if (aix_buf_reserve(out, out_len ? out_len : 1) != 0) return -1;
        size_t ip = 0, op = 0;
        lzma_ret lr = lzma_raw_buffer_decode(filters, NULL, in, &ip, in_len, out->data + out->len, &op, out_len);
        if (lr != LZMA_OK) return -1;
        out->len += op;
        return 0;
    }
    return -1;
}

static int sz_decode_folder(const uint8_t *file_d, size_t file_len, const sz_streams_t *st,
                            uint64_t fi, aix_buf_t *out) {
    if (fi >= st->nfolders || fi >= st->npack) return -1;
    size_t pack_off = 32U + (size_t)st->pack_pos;
    for (uint64_t i = 0; i < fi; i++) pack_off += (size_t)st->pack_sizes[i];
    size_t pack_sz = (size_t)st->pack_sizes[fi];
    if (pack_off + pack_sz > file_len) return -1;

    const sz_folder_t *f = &st->folders[fi];
    if (f->ncoders == 1) {
        return sz_decode_coder(&f->coders[0], file_d + pack_off, pack_sz,
                               (size_t)f->final_unpack, out);
    }
    /* Support 2-coder chain (e.g. BCJ + LZMA2): decode coder[1] first, then filter coder[0] */
    if (f->ncoders == 2) {
        aix_buf_t mid = {0};
        if (sz_decode_coder(&f->coders[1], file_d + pack_off, pack_sz,
                            (size_t)f->unpack_sizes[1], &mid) != 0) {
            aix_buf_free(&mid);
            return -1;
        }
        int rc = sz_decode_coder(&f->coders[0], mid.data, mid.len,
                                 (size_t)f->unpack_sizes[0], out);
        aix_buf_free(&mid);
        return rc;
    }
    return -1;
}

int aix_7z_read(const uint8_t *d, size_t len, const char *dest, const aix_opts_t *opt, int *out_n) {
    if (out_n) *out_n = 0;
    if (len < 32 || memcmp(d, "7z\xBC\xAF\x27\x1C", 6) != 0) return -1;
    uint64_t nh_off = 0, nh_sz = 0;
    for (int i = 0; i < 8; i++) nh_off |= ((uint64_t)d[12 + i]) << (8 * i);
    for (int i = 0; i < 8; i++) nh_sz  |= ((uint64_t)d[20 + i]) << (8 * i);
    if (32U + nh_off + nh_sz > len) return -1;

    const uint8_t *hdr = d + 32U + nh_off;
    size_t hlen = (size_t)nh_sz;
    aix_buf_t dec_hdr = {0};

    if (hlen > 0 && hdr[0] == SZ_ENCODED_HEADER) {
        size_t hp = 1;
        sz_streams_t hst;
        if (sz_parse_streams(hdr, hlen, &hp, &hst) != 0 ||
            sz_decode_folder(d, len, &hst, 0, &dec_hdr) != 0) {
            sz_streams_free(&hst);
            aix_buf_free(&dec_hdr);
            return -1;
        }
        sz_streams_free(&hst);
        hdr = dec_hdr.data;
        hlen = dec_hdr.len;
    }

    if (hlen == 0 || hdr[0] != SZ_HEADER) {
        aix_buf_free(&dec_hdr);
        return -1;
    }

    size_t p = 1;
    sz_streams_t st;
    memset(&st, 0, sizeof(st));
    uint64_t nfiles = 0;
    char **names = NULL;
    bool *empty_stream = NULL;
    bool *empty_file = NULL;

    while (p < hlen) {
        uint8_t id = hdr[p++];
        if (id == SZ_END) break;
        if (id == SZ_MAIN_STREAMS) {
            if (sz_parse_streams(hdr, hlen, &p, &st) != 0) goto fail;
        } else if (id == SZ_FILES_INFO) {
            nfiles = sz_get_u64(hdr, hlen, &p);
            names = (char **)calloc(nfiles ? (size_t)nfiles : 1, sizeof(char *));
            empty_stream = (bool *)calloc(nfiles ? (size_t)nfiles : 1, sizeof(bool));
            empty_file = (bool *)calloc(nfiles ? (size_t)nfiles : 1, sizeof(bool));
            if (!names || !empty_stream || !empty_file) goto fail;
            uint64_t nempty = 0;
            while (p < hlen) {
                uint8_t pid = hdr[p++];
                if (pid == SZ_END) break;
                uint64_t psz = sz_get_u64(hdr, hlen, &p);
                size_t pend = p + (size_t)psz;
                if (pend > hlen) goto fail;
                if (pid == SZ_NAME && psz > 0) {
                    size_t q = p + 1; /* skip External=0 */
                    for (uint64_t fi = 0; fi < nfiles; fi++) {
                        char nm[512];
                        size_t ni = 0;
                        while (q + 2 <= pend) {
                            uint16_t ch = rd_le16(hdr + q); q += 2;
                            if (ch == 0) break;
                            if (ni + 1 < sizeof(nm)) nm[ni++] = (ch < 128) ? (char)ch : '?';
                        }
                        nm[ni] = '\0';
                        names[fi] = strdup(nm);
                    }
                } else if (pid == SZ_EMPTY_STREAM) {
                    uint8_t b = 0, mask = 0;
                    size_t q = p;
                    for (uint64_t fi = 0; fi < nfiles; fi++) {
                        if (mask == 0) { b = (q < pend) ? hdr[q++] : 0; mask = 0x80; }
                        if (b & mask) { empty_stream[fi] = true; nempty++; }
                        mask >>= 1;
                    }
                } else if (pid == SZ_EMPTY_FILE) {
                    uint8_t b = 0, mask = 0;
                    size_t q = p;
                    uint64_t ei = 0;
                    for (uint64_t fi = 0; fi < nfiles; fi++) {
                        if (!empty_stream[fi]) continue;
                        if (mask == 0) { b = (q < pend) ? hdr[q++] : 0; mask = 0x80; }
                        if (b & mask) empty_file[fi] = true;
                        mask >>= 1;
                        if (++ei >= nempty) break;
                    }
                }
                p = pend;
            }
        } else {
            break;
        }
    }

    if (opt && (opt->list_only || (opt->verbose && !dest && !opt->test_only)) && !opt->quiet) {
        printf("%-10s %-8s %-8s %s\n", "Original", "Method", "CRC32", "Name");
        printf("---------- -------- -------- ----------------------------\n");
    }

    aix_buf_t solid = {0};
    if (dest || (opt && opt->test_only)) {
        for (uint64_t fi = 0; fi < st.nfolders; fi++) {
            if (sz_decode_folder(d, len, &st, fi, &solid) != 0) {
                if (!opt || !opt->quiet) fprintf(stderr, "AmI x64 Packer: 7z decode failed on folder %llu\n", (unsigned long long)fi);
                aix_buf_free(&solid);
                goto fail;
            }
        }
    }

    uint64_t sidx = 0;
    size_t soff = 0;
    int ok_n = 0;
    for (uint64_t fi = 0; fi < nfiles; fi++) {
        const char *nm = (names[fi] && names[fi][0]) ? names[fi] : "entry";
        bool is_dir = empty_stream[fi] && !empty_file[fi];
        uint64_t sz = 0;
        uint32_t crc = 0;
        bool has_crc = false;
        if (!empty_stream[fi]) {
            if (st.sub_sizes && sidx < st.nsub) sz = st.sub_sizes[sidx];
            if (st.sub_crc && st.sub_has_crc && sidx < st.nsub && st.sub_has_crc[sidx]) {
                crc = st.sub_crc[sidx];
                has_crc = true;
            }
            sidx++;
        }
        if (opt && (opt->list_only || (opt->verbose && !dest && !opt->test_only)) && !opt->quiet) {
            const char *ms = is_dir ? "Dir" : (st.nfolders > 0 && st.folders[0].coders[0].id[0] == 0x21 ? "LZMA2" :
                             (st.nfolders > 0 && st.folders[0].coders[0].id[0] == 0x00 ? "Copy" : "7z"));
            printf("%10llu %-8s %08X %s%s\n", (unsigned long long)sz, ms, crc, nm, is_dir ? "/" : "");
        }
        if (dest || (opt && opt->test_only)) {
            if (is_dir) {
                if (dest && aix_write_extracted(dest, nm, true, NULL, 0, opt) == 0) ok_n++;
                else if (opt && opt->test_only) ok_n++;
            } else if (empty_stream[fi] && empty_file[fi]) {
                if (dest && aix_write_extracted(dest, nm, false, (const uint8_t *)"", 0, opt) == 0) ok_n++;
                else if (opt && opt->test_only) {
                    if (!opt->quiet) printf("  [OK] %s (0 B)\n", nm);
                    ok_n++;
                }
            } else if (soff + sz <= solid.len) {
                uint32_t got_crc = aix_crc32(solid.data + soff, (size_t)sz);
                if (opt && opt->test_only) {
                    bool ok = (!has_crc || got_crc == crc);
                    if (!opt->quiet) printf("  [%s] %s (%llu B)\n", ok ? "OK" : "CRC!", nm, (unsigned long long)sz);
                    if (ok) ok_n++;
                } else if (aix_write_extracted(dest, nm, false, solid.data + soff, (size_t)sz, opt) == 0) {
                    ok_n++;
                }
                soff += (size_t)sz;
            }
        } else {
            ok_n++;
        }
    }
    aix_buf_free(&solid);
    if (out_n) *out_n = ok_n;
    for (uint64_t fi = 0; fi < nfiles; fi++) free(names[fi]);
    free(names); free(empty_stream); free(empty_file);
    sz_streams_free(&st);
    aix_buf_free(&dec_hdr);
    return 0;

fail:
    if (names) { for (uint64_t fi = 0; fi < nfiles; fi++) free(names[fi]); }
    free(names); free(empty_stream); free(empty_file);
    sz_streams_free(&st);
    aix_buf_free(&dec_hdr);
    return -1;
}

int aix_7z_create(const aix_item_t *items, int count, const aix_opts_t *opt, aix_buf_t *out) {
    int level = opt ? opt->level : 6;
    aix_buf_t raw = {0};
    int n_nonempty = 0, n_empty = 0, total = 0;
    for (int i = 0; i < count; i++) {
        if (!items[i].name || !items[i].name[0]) continue;
        total++;
        if (items[i].is_dir || items[i].len == 0) n_empty++;
        else {
            n_nonempty++;
            if (items[i].data) aix_buf_put(&raw, items[i].data, items[i].len);
        }
    }

    bool use_lzma2 = (level > 0 && raw.len >= 32);
    uint8_t lzma2_prop[1] = { 0 };
    aix_buf_t packed = {0};
    if (use_lzma2) {
        lzma_options_lzma lopt;
        uint32_t preset = (uint32_t)((level > 9) ? 9 : level);
        if (preset > 6) preset = 6; /* keep RAM modest on 68k */
        if (lzma_lzma_preset(&lopt, preset)) {
            use_lzma2 = false;
        } else {
            lopt.dict_size = 1U << 20; /* 1 MiB dict: great ratio & fast on 68060 */
            lzma_filter filters[2] = {
                { .id = LZMA_FILTER_LZMA2, .options = &lopt },
                { .id = LZMA_VLI_UNKNOWN,  .options = NULL }
            };
            uint32_t psz = 0;
            if (lzma_properties_size(&psz, &filters[0]) == LZMA_OK && psz == 1 &&
                lzma_properties_encode(&filters[0], lzma2_prop) == LZMA_OK) {
                size_t cap = raw.len + raw.len / 8U + 128U;
                if (aix_buf_reserve(&packed, cap) == 0) {
                    size_t op = 0;
                    if (lzma_raw_buffer_encode(filters, NULL, raw.data, raw.len, packed.data, &op, cap) == LZMA_OK && op < raw.len) {
                        packed.len = op;
                    } else {
                        aix_buf_free(&packed);
                        use_lzma2 = false;
                    }
                } else {
                    use_lzma2 = false;
                }
            } else {
                use_lzma2 = false;
            }
        }
    }
    if (!use_lzma2 && raw.len > 0) {
        aix_buf_put(&packed, raw.data, raw.len);
    }

    /* Emit 32-byte placeholder StartHeader */
    uint8_t sh[32];
    memset(sh, 0, sizeof(sh));
    memcpy(sh, "7z\xBC\xAF\x27\x1C", 6);
    sh[6] = 0x00; sh[7] = 0x04;
    aix_buf_put(out, sh, 32);
    if (packed.len > 0) aix_buf_put(out, packed.data, packed.len);

    uint64_t nh_off = (uint64_t)packed.len;
    aix_buf_t nh = {0};
    aix_buf_put_u8(&nh, SZ_HEADER);
    if (n_nonempty > 0) {
        aix_buf_put_u8(&nh, SZ_MAIN_STREAMS);
        aix_buf_put_u8(&nh, SZ_PACK_INFO);
        sz_put_u64(&nh, 0);
        sz_put_u64(&nh, 1);
        aix_buf_put_u8(&nh, SZ_SIZE);
        sz_put_u64(&nh, packed.len);
        aix_buf_put_u8(&nh, SZ_END);

        aix_buf_put_u8(&nh, SZ_UNPACK_INFO);
        aix_buf_put_u8(&nh, SZ_FOLDER);
        sz_put_u64(&nh, 1);
        aix_buf_put_u8(&nh, 0); /* external = 0 */
        sz_put_u64(&nh, 1); /* 1 coder */
        if (use_lzma2) {
            aix_buf_put_u8(&nh, 0x21); /* id_len=1, has_props=0x20 */
            aix_buf_put_u8(&nh, 0x21); /* LZMA2 */
            sz_put_u64(&nh, 1);
            aix_buf_put_u8(&nh, lzma2_prop[0]);
        } else {
            aix_buf_put_u8(&nh, 0x01); /* id_len=1 */
            aix_buf_put_u8(&nh, 0x00); /* Copy */
        }
        aix_buf_put_u8(&nh, SZ_CODERS_UNPACK);
        sz_put_u64(&nh, raw.len);
        aix_buf_put_u8(&nh, SZ_END);

        aix_buf_put_u8(&nh, SZ_SUBSTREAMS_INFO);
        if (n_nonempty > 1) {
            aix_buf_put_u8(&nh, SZ_NUM_UNPACK);
            sz_put_u64(&nh, (uint64_t)n_nonempty);
            aix_buf_put_u8(&nh, SZ_SIZE);
            int seen_ne = 0;
            for (int i = 0; i < count; i++) {
                if (!items[i].name || !items[i].name[0] || items[i].is_dir || items[i].len == 0) continue;
                seen_ne++;
                if (seen_ne < n_nonempty) sz_put_u64(&nh, items[i].len);
            }
        }
        aix_buf_put_u8(&nh, SZ_CRC);
        aix_buf_put_u8(&nh, 1); /* AllAreDefined */
        for (int i = 0; i < count; i++) {
            if (!items[i].name || !items[i].name[0] || items[i].is_dir || items[i].len == 0) continue;
            uint32_t c = aix_crc32(items[i].data, items[i].len);
            uint8_t cb[4]; wr_le32(cb, c);
            aix_buf_put(&nh, cb, 4);
        }
        aix_buf_put_u8(&nh, SZ_END);
        aix_buf_put_u8(&nh, SZ_END); /* end MAIN_STREAMS */
    }

    aix_buf_put_u8(&nh, SZ_FILES_INFO);
    sz_put_u64(&nh, (uint64_t)total);

    if (n_empty > 0) {
        size_t nbytes = ((size_t)total + 7U) / 8U;
        uint8_t *eb = (uint8_t *)calloc(nbytes, 1);
        int bit = 0;
        for (int i = 0; i < count; i++) {
            if (!items[i].name || !items[i].name[0]) continue;
            if (items[i].is_dir || items[i].len == 0) eb[bit / 8] |= (uint8_t)(0x80U >> (bit % 8));
            bit++;
        }
        aix_buf_put_u8(&nh, SZ_EMPTY_STREAM);
        sz_put_u64(&nh, nbytes);
        aix_buf_put(&nh, eb, nbytes);
        free(eb);

        size_t efbytes = ((size_t)n_empty + 7U) / 8U;
        uint8_t *ef = (uint8_t *)calloc(efbytes, 1);
        int ei = 0;
        for (int i = 0; i < count; i++) {
            if (!items[i].name || !items[i].name[0]) continue;
            if (!items[i].is_dir && items[i].len == 0) ef[ei / 8] |= (uint8_t)(0x80U >> (ei % 8));
            if (items[i].is_dir || items[i].len == 0) ei++;
        }
        aix_buf_put_u8(&nh, SZ_EMPTY_FILE);
        sz_put_u64(&nh, efbytes);
        aix_buf_put(&nh, ef, efbytes);
        free(ef);
    }

    aix_buf_t nm_buf = {0};
    aix_buf_put_u8(&nm_buf, 0); /* External = 0 */
    for (int i = 0; i < count; i++) {
        if (!items[i].name || !items[i].name[0]) continue;
        for (const char *q = items[i].name; *q; q++) {
            aix_buf_put_u8(&nm_buf, (uint8_t)*q);
            aix_buf_put_u8(&nm_buf, 0);
        }
        aix_buf_put_u8(&nm_buf, 0);
        aix_buf_put_u8(&nm_buf, 0);
    }
    aix_buf_put_u8(&nh, SZ_NAME);
    sz_put_u64(&nh, nm_buf.len);
    aix_buf_put(&nh, nm_buf.data, nm_buf.len);
    aix_buf_free(&nm_buf);
    aix_buf_put_u8(&nh, SZ_END); /* end FILES_INFO */
    aix_buf_put_u8(&nh, SZ_END); /* end HEADER */

    aix_buf_put(out, nh.data, nh.len);
    uint32_t nh_crc = aix_crc32(nh.data, nh.len);
    for (int i = 0; i < 8; i++) out->data[12 + i] = (uint8_t)((nh_off >> (8 * i)) & 0xFFU);
    for (int i = 0; i < 8; i++) out->data[20 + i] = (uint8_t)((nh.len >> (8 * i)) & 0xFFU);
    wr_le32(out->data + 28, nh_crc);
    wr_le32(out->data + 8, aix_crc32(out->data + 12, 20));

    aix_buf_free(&nh);
    aix_buf_free(&packed);
    aix_buf_free(&raw);
    return 0;
}

/* ==================== TAR (POSIX USTAR + GNU LongName) ==================== */

static uint64_t tar_oct(const uint8_t *p, size_t n) {
    uint64_t v = 0;
    for (size_t i = 0; i < n && p[i]; i++) {
        if (p[i] == ' ') continue;
        if (p[i] < '0' || p[i] > '7') break;
        v = (v << 3) | (uint64_t)(p[i] - '0');
    }
    return v;
}

int aix_tar_read(const uint8_t *d, size_t len, const char *dest, const aix_opts_t *opt, int *out_n) {
    if (out_n) *out_n = 0;
    if (opt && (opt->list_only || (opt->verbose && !dest && !opt->test_only)) && !opt->quiet) {
        printf("%-10s %-6s %s\n", "Size", "Type", "Name");
        printf("---------- ------ ----------------------------\n");
    }
    size_t p = 0;
    int seen = 0, ok_n = 0;
    char long_name[512] = "";
    while (p + 512 <= len) {
        bool zero = true;
        for (size_t i = 0; i < 512; i++) if (d[p + i]) { zero = false; break; }
        if (zero) break;
        uint64_t sz = tar_oct(d + p + 124, 12);
        uint8_t tf = d[p + 156];
        size_t doff = p + 512;
        if (doff + sz > len) break;
        if (tf == 'L') {
            size_t cp = sz < sizeof(long_name) - 1 ? (size_t)sz : sizeof(long_name) - 1;
            memcpy(long_name, d + doff, cp);
            long_name[cp] = '\0';
            p = doff + (((size_t)sz + 511U) & ~511U);
            continue;
        }
        if (tf == 'x' || tf == 'g') {
            p = doff + (((size_t)sz + 511U) & ~511U);
            continue;
        }
        char name[512];
        if (long_name[0]) {
            size_t ln = strlen(long_name);
            if (ln >= sizeof(name)) ln = sizeof(name) - 1;
            memcpy(name, long_name, ln);
            name[ln] = '\0';
            long_name[0] = '\0';
        } else if (d[p + 345]) {
            char pfx[156], nm[101];
            memcpy(pfx, d + p + 345, 155); pfx[155] = '\0';
            memcpy(nm, d + p, 100); nm[100] = '\0';
            snprintf(name, sizeof(name), "%s/%s", pfx, nm);
        } else {
            memcpy(name, d + p, 100); name[100] = '\0';
        }
        bool is_dir = (tf == '5');
        seen++;
        if (opt && (opt->list_only || (opt->verbose && !dest && !opt->test_only)) && !opt->quiet) {
            printf("%10llu %-6s %s\n", (unsigned long long)sz, is_dir ? "dir" : "file", name);
        }
        if (dest) {
            if (aix_write_extracted(dest, name, is_dir, d + doff, (size_t)sz, opt) == 0) ok_n++;
        } else if (opt && opt->test_only) {
            if (!opt->quiet) printf("  [OK] %s (%llu B)\n", name, (unsigned long long)sz);
            ok_n++;
        } else {
            ok_n++;
        }
        p = doff + (((size_t)sz + 511U) & ~511U);
    }
    if (out_n) *out_n = ok_n;
    return (seen > 0) ? 0 : -1;
}

int aix_tar_create(const aix_item_t *items, int count, aix_buf_t *out) {
    for (int i = 0; i < count; i++) {
        if (!items[i].name || !items[i].name[0]) continue;
        uint8_t h[512];
        memset(h, 0, sizeof(h));
        size_t nl = strlen(items[i].name);
        if (nl <= 100) {
            memcpy(h, items[i].name, nl);
        } else {
            /* Emit GNU LongName header */
            uint8_t lh[512];
            memset(lh, 0, sizeof(lh));
            strcpy((char *)lh, "././@LongLink");
            snprintf((char *)lh + 100, 8, "%07o", 0);
            snprintf((char *)lh + 124, 12, "%011lo", (unsigned long)((nl + 1U) & 0xFFFFFFFFU));
            lh[156] = 'L';
            memcpy(lh + 257, "ustar ", 6);
            memcpy(lh + 263, " \0", 2);
            memset(lh + 148, ' ', 8);
            unsigned sum = 0;
            for (int k = 0; k < 512; k++) sum += lh[k];
            snprintf((char *)lh + 148, 7, "%06o", sum);
            lh[155] = ' ';
            aix_buf_put(out, lh, 512);
            aix_buf_put(out, items[i].name, nl + 1);
            size_t pad = (512U - ((nl + 1U) & 511U)) & 511U;
            while (pad--) aix_buf_put_u8(out, 0);
            memcpy(h, items[i].name, 100);
        }
        bool is_dir = items[i].is_dir;
        uint32_t mode = items[i].mode ? (items[i].mode & 07777U) : (is_dir ? 0755U : 0644U);
        size_t sz = is_dir ? 0 : items[i].len;
        snprintf((char *)h + 100, 8, "%07o", mode);
        snprintf((char *)h + 108, 8, "%07o", 0);
        snprintf((char *)h + 116, 8, "%07o", 0);
        snprintf((char *)h + 124, 12, "%011llo", (unsigned long long)sz);
        snprintf((char *)h + 136, 12, "%011llo", (unsigned long long)(items[i].mtime ? items[i].mtime : (uint32_t)time(NULL)));
        h[156] = is_dir ? '5' : '0';
        memcpy(h + 257, "ustar", 5);
        h[263] = '0'; h[264] = '0';
        memset(h + 148, ' ', 8);
        unsigned sum = 0;
        for (int k = 0; k < 512; k++) sum += h[k];
        snprintf((char *)h + 148, 7, "%06o", sum);
        h[155] = ' ';
        aix_buf_put(out, h, 512);
        if (sz > 0) {
            aix_buf_put(out, items[i].data, sz);
            size_t pad = (512U - (sz & 511U)) & 511U;
            while (pad--) aix_buf_put_u8(out, 0);
        }
    }
    uint8_t zero[1024];
    memset(zero, 0, sizeof(zero));
    aix_buf_put(out, zero, sizeof(zero));
    return 0;
}

/* ==================== GZ, BZ2, XZ, ZST ==================== */

int aix_gz_compress(const uint8_t *in, size_t len, const char *fname, int level, aix_buf_t *out) {
    if (level < 0) level = 6;
    if (level > 9) level = 9;
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    if (deflateInit2(&zs, level, Z_DEFLATED, MAX_WBITS + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK) return -1;
    gz_header gh;
    memset(&gh, 0, sizeof(gh));
    if (fname && *fname) gh.name = (Bytef *)fname;
    deflateSetHeader(&zs, &gh);
    uLong bound = deflateBound(&zs, (uLong)len) + (fname ? strlen(fname) + 1U : 0U) + 64U;
    if (aix_buf_reserve(out, (size_t)bound) != 0) { deflateEnd(&zs); return -1; }
    zs.next_in = (Bytef *)in;
    zs.avail_in = (uInt)len;
    zs.next_out = out->data + out->len;
    zs.avail_out = (uInt)(out->cap - out->len);
    int rc = deflate(&zs, Z_FINISH);
    out->len += zs.total_out;
    deflateEnd(&zs);
    return (rc == Z_STREAM_END) ? 0 : -1;
}

int aix_gz_decompress(const uint8_t *in, size_t len, aix_buf_t *out, char *fname, size_t fn_cap) {
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    zs.next_in = (Bytef *)in;
    zs.avail_in = (uInt)len;
    if (inflateInit2(&zs, MAX_WBITS + 16) != Z_OK) return -1;
    gz_header gh;
    memset(&gh, 0, sizeof(gh));
    if (fname && fn_cap > 0) {
        gh.name = (Bytef *)fname;
        gh.name_max = (uInt)fn_cap;
        inflateGetHeader(&zs, &gh);
    }
    int rc;
    uint8_t tmp[16384];
    do {
        zs.next_out = tmp;
        zs.avail_out = sizeof(tmp);
        rc = inflate(&zs, Z_NO_FLUSH);
        if (rc != Z_OK && rc != Z_STREAM_END) { inflateEnd(&zs); return -1; }
        size_t got = sizeof(tmp) - zs.avail_out;
        if (got && aix_buf_put(out, tmp, got) != 0) { inflateEnd(&zs); return -1; }
    } while (rc != Z_STREAM_END);
    inflateEnd(&zs);
    return 0;
}

int aix_bz2_compress(const uint8_t *in, size_t len, int level, aix_buf_t *out) {
    if (level < 1) level = 1;
    if (level > 9) level = 9;
    unsigned int cap = (unsigned int)(len + len / 100U + 600U + 64U);
    if (aix_buf_reserve(out, cap) != 0) return -1;
    int rc = BZ2_bzBuffToBuffCompress((char *)(out->data + out->len), &cap, (char *)in, (unsigned int)len, level, 0, 0);
    if (rc != BZ_OK) return -1;
    out->len += cap;
    return 0;
}

int aix_bz2_decompress(const uint8_t *in, size_t len, aix_buf_t *out) {
    bz_stream bs;
    memset(&bs, 0, sizeof(bs));
    if (BZ2_bzDecompressInit(&bs, 0, 0) != BZ_OK) return -1;
    bs.next_in = (char *)in;
    bs.avail_in = (unsigned int)len;
    uint8_t tmp[16384];
    int rc;
    do {
        bs.next_out = (char *)tmp;
        bs.avail_out = sizeof(tmp);
        rc = BZ2_bzDecompress(&bs);
        if (rc != BZ_OK && rc != BZ_STREAM_END) { BZ2_bzDecompressEnd(&bs); return -1; }
        size_t got = sizeof(tmp) - bs.avail_out;
        if (got && aix_buf_put(out, tmp, got) != 0) { BZ2_bzDecompressEnd(&bs); return -1; }
    } while (rc != BZ_STREAM_END);
    BZ2_bzDecompressEnd(&bs);
    return 0;
}

int aix_xz_compress(const uint8_t *in, size_t len, int level, aix_buf_t *out) {
    if (level < 0) level = 6;
    if (level > 6) level = 6;
    size_t cap = lzma_stream_buffer_bound(len);
    if (aix_buf_reserve(out, cap) != 0) return -1;
    size_t op = 0;
    lzma_ret lr = lzma_easy_buffer_encode((uint32_t)level, LZMA_CHECK_CRC64, NULL, in, len, out->data + out->len, &op, cap);
    if (lr != LZMA_OK) return -1;
    out->len += op;
    return 0;
}

int aix_xz_decompress(const uint8_t *in, size_t len, aix_buf_t *out) {
    lzma_stream ls = LZMA_STREAM_INIT;
    if (lzma_stream_decoder(&ls, UINT64_MAX, 0) != LZMA_OK) return -1;
    ls.next_in = in;
    ls.avail_in = len;
    uint8_t tmp[16384];
    lzma_ret lr;
    do {
        ls.next_out = tmp;
        ls.avail_out = sizeof(tmp);
        lr = lzma_code(&ls, LZMA_FINISH);
        if (lr != LZMA_OK && lr != LZMA_STREAM_END) { lzma_end(&ls); return -1; }
        size_t got = sizeof(tmp) - ls.avail_out;
        if (got && aix_buf_put(out, tmp, got) != 0) { lzma_end(&ls); return -1; }
    } while (lr != LZMA_STREAM_END);
    lzma_end(&ls);
    return 0;
}

int aix_zst_compress(const uint8_t *in, size_t len, int level, aix_buf_t *out) {
    if (level < 1) level = 3;
    if (level > 19) level = 19;
    size_t bound = ZSTD_compressBound(len);
    if (aix_buf_reserve(out, bound) != 0) return -1;
    size_t sz = ZSTD_compress(out->data + out->len, bound, in, len, level);
    if (ZSTD_isError(sz)) return -1;
    out->len += sz;
    return 0;
}

int aix_zst_decompress(const uint8_t *in, size_t len, aix_buf_t *out) {
    unsigned long long fsz = ZSTD_getFrameContentSize(in, len);
    if (fsz != ZSTD_CONTENTSIZE_ERROR && fsz != ZSTD_CONTENTSIZE_UNKNOWN) {
        if (aix_buf_reserve(out, (size_t)fsz) != 0) return -1;
        size_t got = ZSTD_decompress(out->data + out->len, (size_t)fsz, in, len);
        if (ZSTD_isError(got)) return -1;
        out->len += got;
        return 0;
    }
    ZSTD_DCtx *dc = ZSTD_createDCtx();
    if (!dc) return -1;
    ZSTD_inBuffer ib = { in, len, 0 };
    uint8_t tmp[16384];
    while (ib.pos < ib.size) {
        ZSTD_outBuffer ob = { tmp, sizeof(tmp), 0 };
        size_t rc = ZSTD_decompressStream(dc, &ob, &ib);
        if (ZSTD_isError(rc)) { ZSTD_freeDCtx(dc); return -1; }
        if (ob.pos && aix_buf_put(out, tmp, ob.pos) != 0) { ZSTD_freeDCtx(dc); return -1; }
    }
    ZSTD_freeDCtx(dc);
    return 0;
}
