#include "wb_port.h"
#include "datatypes/datatypes.h"

#ifndef PFS3_FREESTANDING
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#endif

/* Clean-room archive decoders, extractors & ZIP creator (zero static large .bss):
 *   - ZIP (Stored 0 + DEFLATE 8 + CRC-32 + dt_zip_create writer)
 *   - 7z / 7zip (LZMA + LZMA2 + BCJ x86 + Copy + Deflate, kEncodedHeader, solid/non-solid)
 *   - GZIP / TAR.GZ / TGZ (RFC 1952 + auto USTAR tar inner parsing)
 *   - TAR (POSIX USTAR)
 *   - LHA / LZH (Level 0/1/2, -lh0- Store + -lh5- 8 KiB LZSS + canonical Huffman) */

/* ==================== Path & Directory Helpers ==================== */
static int arc_mkdir_one(const char *path) {
#ifdef PFS3_FREESTANDING
    return vfs_mkdir(path);
#elif defined(_WIN32)
    return _mkdir(path);
#else
    return mkdir(path, 0755);
#endif
}

static void arc_ensure_parent_dirs(const char *full_path) {
    char tmp[256];
    wb_strncpy(tmp, full_path, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = 0;
    for (size_t i = 0; tmp[i]; i++) {
        if (tmp[i] == '/' && i > 0 && tmp[i - 1] != ':') {
            tmp[i] = 0;
            arc_mkdir_one(tmp);
            tmp[i] = '/';
        }
    }
}

static BOOL arc_sanitize_rel(const char *in, char *out, size_t out_sz) {
    if (!in || !out || out_sz < 4) return FALSE;
    while (*in == '/' || *in == '\\' || (*in == '.' && (in[1] == '/' || in[1] == '\\'))) {
        if (*in == '.') in += 2; else in++;
    }
    if (!*in) return FALSE;
    size_t op = 0;
    for (size_t i = 0; in[i] && op + 1 < out_sz; i++) {
        char c = in[i];
        if (c == '\\') c = '/';
        if (c == ':' || (UBYTE)c < 32) continue;
        if (c == '.' && in[i + 1] == '.' && (i == 0 || in[i - 1] == '/' || in[i - 1] == '\\') &&
            (in[i + 2] == '/' || in[i + 2] == '\\' || in[i + 2] == 0)) return FALSE;
        out[op++] = c;
    }
    out[op] = 0;
    return op > 0;
}

static void arc_join_dest(const char *dest_dir, const char *rel, char *out, size_t out_sz) {
    const char *d = (dest_dir && dest_dir[0]) ? dest_dir : ".";
    size_t dl = wb_strlen(d);
    if (dl > 0 && (d[dl - 1] == '/' || d[dl - 1] == ':' || d[dl - 1] == '\\'))
        wb_snprintf(out, out_sz, "%s%s", d, rel);
    else
        wb_snprintf(out, out_sz, "%s/%s", d, rel);
}

static int arc_write_entry(const char *dest_dir, const char *raw_name, BOOL is_dir,
                           const UBYTE *data, ULONG len) {
    char rel[192], fp[256];
    if (!arc_sanitize_rel(raw_name, rel, sizeof(rel))) return -1;
    size_t rl = wb_strlen(rel);
    if (rl > 0 && rel[rl - 1] == '/') { is_dir = TRUE; rel[rl - 1] = 0; }
    if (!rel[0]) return 0;
    arc_join_dest(dest_dir, rel, fp, sizeof(fp));
    if (is_dir) {
        arc_ensure_parent_dirs(fp);
        arc_mkdir_one(fp);
        return 0;
    }
    arc_ensure_parent_dirs(fp);
    return wb_file_write_all(fp, data, len);
}

static int arc_add_entry(dt_object_t *out, int *cap, const char *name,
                         ULONG uncomp, ULONG comp, UWORD method, BOOL is_dir,
                         ULONG crc, ULONG data_off) {
    if (!out) return 0;
    if (out->arc_count >= *cap) {
        int nc = (*cap ? *cap * 2 : 16);
        dt_arc_entry_t *ne = (dt_arc_entry_t *)wb_zalloc((size_t)nc * sizeof(dt_arc_entry_t));
        if (!ne) return -1;
        if (out->arc_entries) {
            wb_memcpy(ne, out->arc_entries, (size_t)out->arc_count * sizeof(dt_arc_entry_t));
            wb_free(out->arc_entries);
        }
        out->arc_entries = ne;
        *cap = nc;
    }
    dt_arc_entry_t *e = &out->arc_entries[out->arc_count++];
    wb_strncpy(e->name, name, sizeof(e->name) - 1);
    e->uncomp_size = uncomp; e->comp_size = comp;
    e->method = method; e->is_dir = is_dir ? 1 : 0;
    e->crc32 = crc; e->data_offset = data_off;
    out->arc_total_uncomp += uncomp;
    out->arc_total_comp += comp;
    return 0;
}

/* ==================== 1. PKZIP Decoder, Extractor & Creator ==================== */
static int zip_walk(const UBYTE *d, ULONG len, dt_object_t *out, const char *dest_dir,
                    int *extracted, char *err_buf, size_t err_sz) {
    if (!d || len < 22) return -1;
    /* Find End of Central Directory (PK\x05\x06) */
    long eocd = -1;
    ULONG search_lim = (len > 65558U) ? (len - 65558U) : 0;
    for (long i = (long)len - 22; i >= (long)search_lim; i--) {
        if (d[i] == 0x50 && d[i + 1] == 0x4B && d[i + 2] == 0x05 && d[i + 3] == 0x06) {
            eocd = i; break;
        }
    }
    if (eocd < 0) return -1;
    UWORD n_ent = wb_le16(d + eocd + 10);
    ULONG cd_off = wb_le32(d + eocd + 16);
    if (cd_off >= len) return -1;

    int cap = 0;
    ULONG p = cd_off;
    if (extracted) *extracted = 0;
    if (dest_dir && dest_dir[0]) arc_mkdir_one(dest_dir);

    for (UWORD i = 0; i < n_ent && p + 46 <= len; i++) {
        if (wb_le32(d + p) != 0x02014B50U) break;
        UWORD method = wb_le16(d + p + 10);
        ULONG crc = wb_le32(d + p + 16);
        ULONG csz = wb_le32(d + p + 20);
        ULONG usz = wb_le32(d + p + 24);
        UWORD nlen = wb_le16(d + p + 28);
        UWORD xlen = wb_le16(d + p + 30);
        UWORD clen = wb_le16(d + p + 32);
        ULONG lho = wb_le32(d + p + 42);
        if (p + 46 + nlen > len) break;
        char name[128];
        ULONG cn = nlen < 127 ? nlen : 127;
        wb_memcpy(name, d + p + 46, cn); name[cn] = 0;
        BOOL is_dir = (cn > 0 && name[cn - 1] == '/');
        p += 46U + nlen + xlen + clen;

        if (out) arc_add_entry(out, &cap, name, usz, csz, method, is_dir, crc, lho);

        if (dest_dir && lho + 30 <= len && wb_le32(d + lho) == 0x04034B50U) {
            UWORD ln = wb_le16(d + lho + 26), lx = wb_le16(d + lho + 28);
            ULONG doff = lho + 30U + ln + lx;
            if (is_dir) { arc_write_entry(dest_dir, name, TRUE, NULL, 0); continue; }
            if (doff + csz > len || usz > 8U * 1024U * 1024U) {
                if (err_buf) wb_snprintf(err_buf, err_sz, "Entry overflow: %s", name);
                return -1;
            }
            if (method == 0) {
                if (crc && dt_crc32(d + doff, csz) != crc) {
                    if (err_buf) wb_snprintf(err_buf, err_sz, "CRC mismatch: %s", name);
                    return -1;
                }
                if (arc_write_entry(dest_dir, name, FALSE, d + doff, csz) == 0 && extracted) (*extracted)++;
            } else if (method == 8) {
                UBYTE *ub = (UBYTE *)wb_malloc(usz ? usz : 1);
                if (!ub) return -1;
                ULONG got = 0;
                int rc = dt_inflate_raw(d + doff, csz, ub, usz, &got);
                if (rc != 0 || (crc && dt_crc32(ub, got) != crc)) {
                    wb_free(ub);
                    if (err_buf) wb_snprintf(err_buf, err_sz, "DEFLATE/CRC error: %s", name);
                    return -1;
                }
                if (arc_write_entry(dest_dir, name, FALSE, ub, got) == 0 && extracted) (*extracted)++;
                wb_free(ub);
            } else {
                if (err_buf) wb_snprintf(err_buf, err_sz, "Unsupported ZIP method %u", method);
                return -1;
            }
        }
    }
    if (out) {
        out->dt_GroupID = GID_ARCHIVE;
        wb_strcpy(out->arc_format, "zip");
    }
    return 0;
}

int dt_decode_zip(const UBYTE *d, ULONG len, dt_object_t *out) {
    return zip_walk(d, len, out, NULL, NULL, NULL, 0);
}

static int zbuf_put(UBYTE **pb, ULONG *pl, ULONG *pc, const void *src, ULONG n) {
    if (*pl + n > *pc) {
        ULONG nc = *pc ? *pc * 2U : 4096U;
        while (nc < *pl + n) nc *= 2U;
        UBYTE *nb = (UBYTE *)wb_malloc(nc);
        if (!nb) return -1;
        if (*pb) { wb_memcpy(nb, *pb, *pl); wb_free(*pb); }
        *pb = nb; *pc = nc;
    }
    if (n) wb_memcpy(*pb + *pl, src, n);
    *pl += n;
    return 0;
}

/* ==================== 1b. Clean-Room RFC 1951 DEFLATE Compressor (Fixed Huffman + LZ77) ==================== */
typedef struct defl_bw {
    UBYTE *buf;
    ULONG  len, cap;
    ULONG  bitbuf;
    int    bitcnt;
} defl_bw_t;

static int defl_put_bits(defl_bw_t *bw, ULONG val, int nbits) {
    bw->bitbuf |= (val << bw->bitcnt);
    bw->bitcnt += nbits;
    while (bw->bitcnt >= 8) {
        UBYTE b = (UBYTE)(bw->bitbuf & 0xFFU);
        if (zbuf_put(&bw->buf, &bw->len, &bw->cap, &b, 1) != 0) return -1;
        bw->bitbuf >>= 8;
        bw->bitcnt -= 8;
    }
    return 0;
}

static int defl_put_huff(defl_bw_t *bw, ULONG code_msb, int nbits) {
    ULONG rev = 0;
    for (int i = 0; i < nbits; i++) rev = (rev << 1) | ((code_msb >> i) & 1U);
    return defl_put_bits(bw, rev, nbits);
}

static int defl_emit_lit(defl_bw_t *bw, int sym) {
    if (sym <= 143) return defl_put_huff(bw, (ULONG)(0x30 + sym), 8);
    if (sym <= 255) return defl_put_huff(bw, (ULONG)(0x190 + (sym - 144)), 9);
    if (sym <= 279) return defl_put_huff(bw, (ULONG)(sym - 256), 7);
    return defl_put_huff(bw, (ULONG)(0xC0 + (sym - 280)), 8);
}

static int defl_emit_match(defl_bw_t *bw, ULONG mlen, ULONG dist) {
    static const UWORD lbase[29] = {
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
    };
    static const UBYTE lext[29] = {
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
    };
    static const UWORD dbase[30] = {
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
        1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    };
    static const UBYTE dext[30] = {
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
    };
    int li = 0;
    for (int i = 28; i >= 0; i--) { if (mlen >= lbase[i]) { li = i; break; } }
    if (defl_emit_lit(bw, 257 + li) != 0) return -1;
    if (lext[li] && defl_put_bits(bw, mlen - lbase[li], lext[li]) != 0) return -1;
    int di = 0;
    for (int i = 29; i >= 0; i--) { if (dist >= dbase[i]) { di = i; break; } }
    if (defl_put_huff(bw, (ULONG)di, 5) != 0) return -1;
    if (dext[di] && defl_put_bits(bw, dist - dbase[di], dext[di]) != 0) return -1;
    return 0;
}

static int defl_stored(const UBYTE *in, ULONG in_len, UBYTE **out, ULONG *out_len) {
    UBYTE *buf = NULL; ULONG len = 0, cap = 0;
    ULONG pos = 0;
    do {
        ULONG chunk = in_len - pos;
        if (chunk > 65535U) chunk = 65535U;
        UBYTE bfinal = (pos + chunk >= in_len) ? 1 : 0;
        UBYTE hdr[5];
        hdr[0] = bfinal;
        wb_wle16(hdr + 1, (UWORD)chunk);
        wb_wle16(hdr + 3, (UWORD)(~chunk & 0xFFFFU));
        if (zbuf_put(&buf, &len, &cap, hdr, 5) != 0) { if (buf) wb_free(buf); return -1; }
        if (chunk && zbuf_put(&buf, &len, &cap, in + pos, chunk) != 0) { wb_free(buf); return -1; }
        pos += chunk;
    } while (pos < in_len);
    *out = buf; *out_len = len;
    return 0;
}

int dt_deflate_raw(const UBYTE *in, ULONG in_len, UBYTE **out, ULONG *out_len) {
    if (!out || !out_len) return -1;
    if (!in || in_len == 0) return defl_stored(in ? in : (const UBYTE *)"", 0, out, out_len);
    /* Heap-allocated 4096-entry hash table (16 KiB) for 3-byte LZ77 matching */
    int32_t *head = (int32_t *)wb_malloc(4096U * sizeof(int32_t));
    if (!head) return defl_stored(in, in_len, out, out_len);
    for (int i = 0; i < 4096; i++) head[i] = -1;

    defl_bw_t bw; wb_memset(&bw, 0, sizeof(bw));
    if (defl_put_bits(&bw, 1U, 1) != 0 || defl_put_bits(&bw, 1U, 2) != 0) {
        wb_free(head); if (bw.buf) wb_free(bw.buf); return -1;
    }
    ULONG pos = 0;
    while (pos < in_len) {
        ULONG best_len = 0, best_dist = 0;
        if (pos + 3 <= in_len) {
            ULONG h = (((ULONG)in[pos] << 8) ^ ((ULONG)in[pos + 1] << 4) ^ (ULONG)in[pos + 2]) & 0xFFFU;
            int32_t prev = head[h];
            head[h] = (int32_t)pos;
            if (prev >= 0 && pos - (ULONG)prev <= 32768U) {
                ULONG max_m = in_len - pos;
                if (max_m > 258U) max_m = 258U;
                ULONG m = 0;
                while (m < max_m && in[(ULONG)prev + m] == in[pos + m]) m++;
                if (m >= 3) { best_len = m; best_dist = pos - (ULONG)prev; }
            }
        }
        if (best_len >= 3) {
            if (defl_emit_match(&bw, best_len, best_dist) != 0) break;
            for (ULONG k = 1; k < best_len; k++) {
                if (pos + k + 3 <= in_len) {
                    ULONG hk = (((ULONG)in[pos + k] << 8) ^ ((ULONG)in[pos + k + 1] << 4) ^ (ULONG)in[pos + k + 2]) & 0xFFFU;
                    head[hk] = (int32_t)(pos + k);
                }
            }
            pos += best_len;
        } else {
            if (defl_emit_lit(&bw, in[pos]) != 0) break;
            pos++;
        }
    }
    wb_free(head);
    if (pos < in_len || defl_emit_lit(&bw, 256) != 0) {
        if (bw.buf) wb_free(bw.buf);
        return defl_stored(in, in_len, out, out_len);
    }
    if (bw.bitcnt > 0) {
        UBYTE b = (UBYTE)(bw.bitbuf & 0xFFU);
        zbuf_put(&bw.buf, &bw.len, &bw.cap, &b, 1);
    }
    if (bw.len >= in_len + 5U) {
        wb_free(bw.buf);
        return defl_stored(in, in_len, out, out_len);
    }
    *out = bw.buf; *out_len = bw.len;
    return 0;
}

static int zip_create_mem_items(const dt_pack_item_t *items, int count, UBYTE **out_buf, ULONG *out_len) {
    if (!items || count <= 0 || !out_buf || !out_len) return -1;
    UBYTE *out = NULL, *cd = NULL;
    ULONG olen = 0, ocap = 0, cdlen = 0, cdcap = 0;
    int added = 0;
    for (int i = 0; i < count; i++) {
        if (!items[i].name || !items[i].name[0]) continue;
        char nm[128];
        wb_strncpy(nm, items[i].name, sizeof(nm) - 2);
        nm[sizeof(nm) - 2] = 0;
        for (size_t k = 0; nm[k]; k++) if (nm[k] == '\\') nm[k] = '/';
        BOOL is_dir = items[i].is_dir;
        if (is_dir) {
            size_t l = wb_strlen(nm);
            if (l > 0 && nm[l - 1] != '/') { nm[l] = '/'; nm[l + 1] = 0; }
        }
        UWORD nlen = (UWORD)wb_strlen(nm);
        const UBYTE *src = items[i].data ? items[i].data : (const UBYTE *)"";
        ULONG flen = is_dir ? 0 : items[i].len;
        ULONG crc = is_dir ? 0 : dt_crc32(src, flen);
        UWORD method = 0;
        const UBYTE *payload = src;
        ULONG csz = flen;
        UBYTE *comp_buf = NULL;
        if (!is_dir && flen >= 32) {
            ULONG dlen = 0;
            if (dt_deflate_raw(src, flen, &comp_buf, &dlen) == 0 && dlen < flen) {
                method = 8;
                payload = comp_buf;
                csz = dlen;
            }
        }
        ULONG lho = olen;
        UBYTE lfh[30]; wb_memset(lfh, 0, sizeof(lfh));
        wb_wle32(lfh + 0, 0x04034B50U);
        wb_wle16(lfh + 4, 20);
        wb_wle16(lfh + 8, method);
        wb_wle32(lfh + 14, crc);
        wb_wle32(lfh + 18, csz);
        wb_wle32(lfh + 22, flen);
        wb_wle16(lfh + 26, nlen);
        zbuf_put(&out, &olen, &ocap, lfh, 30);
        zbuf_put(&out, &olen, &ocap, nm, nlen);
        if (csz) zbuf_put(&out, &olen, &ocap, payload, csz);
        if (comp_buf) wb_free(comp_buf);

        UBYTE cdh[46]; wb_memset(cdh, 0, sizeof(cdh));
        wb_wle32(cdh + 0, 0x02014B50U);
        wb_wle16(cdh + 4, 20);
        wb_wle16(cdh + 6, 20);
        wb_wle16(cdh + 10, method);
        wb_wle32(cdh + 16, crc);
        wb_wle32(cdh + 20, csz);
        wb_wle32(cdh + 24, flen);
        wb_wle16(cdh + 28, nlen);
        wb_wle32(cdh + 42, lho);
        zbuf_put(&cd, &cdlen, &cdcap, cdh, 46);
        zbuf_put(&cd, &cdlen, &cdcap, nm, nlen);
        added++;
    }
    if (added == 0) { if (out) wb_free(out); if (cd) wb_free(cd); return -1; }
    ULONG cd_off = olen;
    zbuf_put(&out, &olen, &ocap, cd, cdlen);
    wb_free(cd);
    UBYTE eocd[22]; wb_memset(eocd, 0, sizeof(eocd));
    wb_wle32(eocd + 0, 0x06054B50U);
    wb_wle16(eocd + 8, (UWORD)added);
    wb_wle16(eocd + 10, (UWORD)added);
    wb_wle32(eocd + 12, cdlen);
    wb_wle32(eocd + 16, cd_off);
    zbuf_put(&out, &olen, &ocap, eocd, 22);
    *out_buf = out; *out_len = olen;
    return 0;
}

int dt_zip_create(const char *zip_path, const char *const *in_paths, int n_paths, char *err_buf, size_t err_sz) {
    if (!zip_path || !in_paths || n_paths <= 0) return -1;
    dt_pack_item_t *items = (dt_pack_item_t *)wb_zalloc((size_t)n_paths * sizeof(dt_pack_item_t));
    UBYTE **bufs = (UBYTE **)wb_zalloc((size_t)n_paths * sizeof(UBYTE *));
    if (!items || !bufs) { if (items) wb_free(items); if (bufs) wb_free(bufs); return -1; }
    int added = 0;
    for (int i = 0; i < n_paths; i++) {
        ULONG flen = 0;
        if (wb_file_read_all(in_paths[i], &bufs[i], &flen) != 0) {
            if (err_buf) wb_snprintf(err_buf, err_sz, "Cannot read %s", in_paths[i]);
            continue;
        }
        const char *bn = in_paths[i];
        for (const char *p = in_paths[i]; *p; p++) if (*p == '/' || *p == ':' || *p == '\\') bn = p + 1;
        items[added].name = bn;
        items[added].data = bufs[i];
        items[added].len = flen;
        items[added].is_dir = FALSE;
        added++;
    }
    int rc = -1;
    if (added > 0) {
        UBYTE *zout = NULL; ULONG zlen = 0;
        if (zip_create_mem_items(items, added, &zout, &zlen) == 0) {
            rc = wb_file_write_all(zip_path, zout, zlen);
            wb_free(zout);
        }
    }
    for (int i = 0; i < n_paths; i++) if (bufs[i]) wb_free(bufs[i]);
    wb_free(bufs); wb_free(items);
    return rc;
}

/* ==================== 2. POSIX USTAR TAR & RFC 1952 GZIP ==================== */
static ULONG tar_octal(const UBYTE *p, int n) {
    ULONG v = 0;
    for (int i = 0; i < n; i++) {
        if (p[i] == ' ' || p[i] == 0) { if (v) break; else continue; }
        if (p[i] >= '0' && p[i] <= '7') v = (v << 3) | (ULONG)(p[i] - '0');
        else break;
    }
    return v;
}

static int tar_walk(const UBYTE *d, ULONG len, dt_object_t *out, const char *dest_dir, int *extracted) {
    ULONG p = 0; int cap = 0, seen = 0;
    if (extracted) *extracted = 0;
    if (dest_dir && dest_dir[0]) arc_mkdir_one(dest_dir);
    while (p + 512 <= len) {
        BOOL all_zero = TRUE;
        for (int i = 0; i < 512; i++) if (d[p + i]) { all_zero = FALSE; break; }
        if (all_zero) break;
        char name[128]; wb_memset(name, 0, sizeof(name));
        if (d[p + 345]) {
            char pfx[156], nm[101], full[260];
            wb_memcpy(pfx, d + p + 345, 155); pfx[155] = 0;
            wb_memcpy(nm, d + p, 100); nm[100] = 0;
            wb_snprintf(full, sizeof(full), "%s/%s", pfx, nm);
            wb_strncpy(name, full, sizeof(name) - 1);
            name[sizeof(name) - 1] = 0;
        } else {
            wb_memcpy(name, d + p, 100); name[100] = 0;
        }
        ULONG sz = tar_octal(d + p + 124, 12);
        UBYTE type = d[p + 156];
        BOOL is_dir = (type == '5' || (name[0] && name[wb_strlen(name) - 1] == '/'));
        p += 512;
        if (p + sz > len) break;
        if (type == 'x' || type == 'g' || type == 'L' || type == 'K') {
            p += (sz + 511U) & ~511U;
            continue;
        }
        if (out) arc_add_entry(out, &cap, name, sz, sz, 0, is_dir, 0, p);
        if (dest_dir) {
            if (is_dir) arc_write_entry(dest_dir, name, TRUE, NULL, 0);
            else if (type == '0' || type == 0) {
                if (arc_write_entry(dest_dir, name, FALSE, d + p, sz) == 0 && extracted) (*extracted)++;
            }
        }
        seen++;
        p += (sz + 511U) & ~511U;
    }
    if (seen == 0) return -1;
    if (out) {
        out->dt_GroupID = GID_ARCHIVE;
        wb_strcpy(out->arc_format, "tar");
    }
    return 0;
}

int dt_decode_tar(const UBYTE *d, ULONG len, dt_object_t *out) {
    return tar_walk(d, len, out, NULL, NULL);
}

static int gzip_unpack_mem(const UBYTE *d, ULONG len, UBYTE **out_buf, ULONG *out_len, char *fname, size_t fn_sz) {
    if (!d || len < 18 || d[0] != 0x1F || d[1] != 0x8B || d[2] != 8) return -1;
    UBYTE flg = d[3]; ULONG p = 10;
    if (flg & 0x04) { if (p + 2 > len) return -1; p += 2U + wb_le16(d + p); }
    if (flg & 0x08) {
        size_t op = 0;
        while (p < len && d[p]) {
            if (fname && op + 1 < fn_sz) fname[op++] = (char)d[p];
            p++;
        }
        if (fname) fname[op] = 0;
        p++;
    }
    if (flg & 0x10) { while (p < len && d[p]) p++; p++; }
    if (flg & 0x02) p += 2;
    if (p + 8 > len) return -1;
    ULONG crc_exp = wb_le32(d + len - 8);
    ULONG isize = wb_le32(d + len - 4);
    if (isize > 8U * 1024U * 1024U) return -1;
    UBYTE *ub = (UBYTE *)wb_malloc(isize ? isize : 1);
    if (!ub) return -1;
    ULONG got = 0;
    int rc = dt_inflate_raw(d + p, len - p - 8, ub, isize, &got);
    if (rc != 0 || dt_crc32(ub, got) != crc_exp) { wb_free(ub); return -1; }
    *out_buf = ub; *out_len = got;
    return 0;
}

static int gzip_walk(const UBYTE *d, ULONG len, const char *hint, dt_object_t *out, const char *dest_dir, int *extracted) {
    char fname[128] = "";
    UBYTE *ub = NULL; ULONG ulen = 0;
    if (gzip_unpack_mem(d, len, &ub, &ulen, fname, sizeof(fname)) != 0) return -1;
    BOOL is_tar = (ulen >= 512 && wb_memcmp(ub + 257, "ustar", 5) == 0);
    int rc = 0;
    if (is_tar) {
        rc = tar_walk(ub, ulen, out, dest_dir, extracted);
        if (out && rc == 0) wb_strcpy(out->arc_format, "tar.gz");
    } else {
        if (!fname[0]) {
            const char *bn = hint ? hint : "file.out";
            for (const char *s = bn; *s; s++) if (*s == '/' || *s == ':' || *s == '\\') bn = s + 1;
            wb_strncpy(fname, bn, sizeof(fname) - 1);
            size_t fl = wb_strlen(fname);
            if (fl > 3 && wb_stricmp(fname + fl - 3, ".gz") == 0) fname[fl - 3] = 0;
        }
        int cap = 0;
        if (out) {
            arc_add_entry(out, &cap, fname, ulen, len, 8, FALSE, dt_crc32(ub, ulen), 0);
            out->dt_GroupID = GID_ARCHIVE;
            wb_strcpy(out->arc_format, "gzip");
        }
        if (dest_dir) {
            arc_mkdir_one(dest_dir);
            if (arc_write_entry(dest_dir, fname, FALSE, ub, ulen) == 0 && extracted) *extracted = 1;
        }
    }
    wb_free(ub);
    return rc;
}

int dt_gzip_decompress(const UBYTE *d, ULONG len, UBYTE **out_buf, ULONG *out_len, char *fname, size_t fn_sz) {
    return gzip_unpack_mem(d, len, out_buf, out_len, fname, fn_sz);
}

int dt_decode_gzip(const UBYTE *d, ULONG len, dt_object_t *out) {
    return gzip_walk(d, len, out ? out->dt_Name : NULL, out, NULL, NULL);
}

/* ==================== 3. Clean-Room LHA / LZH (-lh0- & -lh5-) ==================== */
typedef struct lh5_br { const UBYTE *d; ULONG len, pos; ULONG bitbuf; int bitcnt; } lh5_br_t;
static ULONG lh5_peek(lh5_br_t *r, int n) {
    while (r->bitcnt < n) {
        ULONG b = (r->pos < r->len) ? r->d[r->pos++] : 0;
        r->bitbuf = (r->bitbuf << 8) | b;
        r->bitcnt += 8;
    }
    return (r->bitbuf >> (r->bitcnt - n)) & ((1U << n) - 1U);
}
static void lh5_drop(lh5_br_t *r, int n) { r->bitcnt -= n; }
static ULONG lh5_bits(lh5_br_t *r, int n) { ULONG v = lh5_peek(r, n); lh5_drop(r, n); return v; }

typedef struct lh5_ht { UBYTE len[512]; int cnt[17]; int sym[512]; int n; } lh5_ht_t;
static void lh5_build(lh5_ht_t *ht, int n) {
    ht->n = n;
    wb_memset(ht->cnt, 0, sizeof(ht->cnt));
    for (int i = 0; i < n; i++) if (ht->len[i] > 0 && ht->len[i] <= 16) ht->cnt[ht->len[i]]++;
    int offs[17]; offs[1] = 0;
    for (int l = 1; l < 16; l++) offs[l + 1] = offs[l] + ht->cnt[l];
    for (int i = 0; i < n; i++) if (ht->len[i] > 0 && ht->len[i] <= 16) ht->sym[offs[ht->len[i]]++] = i;
}
static int lh5_dec(lh5_br_t *r, const lh5_ht_t *ht) {
    for (int i = 0; i < ht->n; i++) { if (ht->len[i] == 0) continue; break; }
    int code = 0, first = 0, idx = 0;
    for (int l = 1; l <= 16; l++) {
        code = (code << 1) | (int)lh5_bits(r, 1);
        int c = ht->cnt[l];
        if (code - c < first) return ht->sym[idx + (code - first)];
        idx += c; first = (first + c) << 1;
    }
    return 0;
}
static void lh5_read_pt(lh5_br_t *r, lh5_ht_t *pt, int nn, int nbit, int i_special) {
    wb_memset(pt->len, 0, sizeof(pt->len));
    int n = (int)lh5_bits(r, nbit);
    if (n == 0) {
        int c = (int)lh5_bits(r, nbit);
        pt->cnt[0] = 0; pt->sym[0] = c; pt->n = 1;
        for (int i = 0; i < 17; i++) pt->cnt[i] = 0;
        pt->cnt[1] = -1; /* constant marker */
        return;
    }
    int i = 0;
    while (i < n && i < nn) {
        int c = (int)lh5_peek(r, 3); lh5_drop(r, 3);
        if (c == 7) { while (lh5_bits(r, 1)) c++; }
        pt->len[i++] = (UBYTE)c;
        if (i == i_special) {
            int z = (int)lh5_bits(r, 2);
            while (z-- > 0 && i < nn) pt->len[i++] = 0;
        }
    }
    lh5_build(pt, nn);
}
static void lh5_read_cl(lh5_br_t *r, lh5_ht_t *ct, const lh5_ht_t *pt) {
    wb_memset(ct->len, 0, sizeof(ct->len));
    int n = (int)lh5_bits(r, 9);
    if (n == 0) {
        int c = (int)lh5_bits(r, 9);
        for (int i = 0; i < 17; i++) ct->cnt[i] = 0;
        ct->cnt[1] = -1; ct->sym[0] = c; ct->n = 1;
        return;
    }
    int i = 0;
    while (i < n && i < 510) {
        int c = (pt->cnt[1] == -1) ? pt->sym[0] : lh5_dec(r, pt);
        if (c <= 2) {
            int z = (c == 0) ? 1 : (c == 1 ? ((int)lh5_bits(r, 4) + 3) : ((int)lh5_bits(r, 9) + 20));
            while (z-- > 0 && i < 510) ct->len[i++] = 0;
        } else ct->len[i++] = (UBYTE)(c - 2);
    }
    lh5_build(ct, 510);
}

static int lh5_decompress(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dcap) {
    lh5_br_t br = { src, slen, 0, 0, 0 };
    lh5_ht_t pt, ct; wb_memset(&pt, 0, sizeof(pt)); wb_memset(&ct, 0, sizeof(ct));
    ULONG op = 0, blocksize = 0;
    while (op < dcap) {
        if (blocksize == 0) {
            blocksize = lh5_bits(&br, 16);
            if (blocksize == 0) break;
            lh5_read_pt(&br, &pt, 19, 5, 3);
            lh5_read_cl(&br, &ct, &pt);
            lh5_read_pt(&br, &pt, 14, 4, -1);
        }
        blocksize--;
        int c = (ct.cnt[1] == -1) ? ct.sym[0] : lh5_dec(&br, &ct);
        if (c < 256) dst[op++] = (UBYTE)c;
        else {
            ULONG mlen = (ULONG)(c - 253);
            int pb = (pt.cnt[1] == -1) ? pt.sym[0] : lh5_dec(&br, &pt);
            ULONG dist = (pb == 0) ? 0U : ((pb == 1) ? 1U : ((1U << (pb - 1)) + lh5_bits(&br, pb - 1)));
            dist += 1U;
            if (dist == 0 || dist > op) return -1;
            while (mlen-- && op < dcap) { dst[op] = dst[op - dist]; op++; }
        }
    }
    return (int)op;
}

static int lha_walk(const UBYTE *d, ULONG len, dt_object_t *out, const char *dest_dir, int *extracted) {
    ULONG p = 0; int cap = 0, seen = 0;
    if (extracted) *extracted = 0;
    if (dest_dir && dest_dir[0]) arc_mkdir_one(dest_dir);
    while (p + 21 < len) {
        UBYTE hsz = d[p];
        if (hsz == 0) break;
        if (d[p + 2] != '-' || d[p + 3] != 'l' || d[p + 4] != 'h' || d[p + 6] != '-') break;
        char meth = (char)d[p + 5];
        ULONG csz = wb_le32(d + p + 7), usz = wb_le32(d + p + 11);
        UBYTE lvl = d[p + 20];
        ULONG doff = 0; char name[128] = "";
        if (lvl == 0 || lvl == 1) {
            UBYTE nl = d[p + 21];
            if (nl > 127) nl = 127;
            if (p + 22 + nl > len) break;
            wb_memcpy(name, d + p + 22, nl); name[nl] = 0;
            doff = p + 2U + hsz;
            if (lvl == 1) {
                while (doff + 2 <= len) {
                    UWORD ex = wb_le16(d + doff - 2);
                    if (ex == 0) break;
                    doff += ex;
                }
            }
        } else if (lvl == 2) {
            UWORD total_h = wb_le16(d + p);
            ULONG q = p + 24;
            while (q + 2 < p + total_h && q + 2 <= len) {
                UWORD ex = wb_le16(d + q);
                if (ex == 0) break;
                if (d[q + 2] == 0x01 && ex > 3) {
                    ULONG nl = ex - 3; if (nl > 127) nl = 127;
                    wb_memcpy(name, d + q + 3, nl); name[nl] = 0;
                }
                q += ex;
            }
            doff = p + total_h;
        } else break;
        if (doff + csz > len) break;
        seen++;
        if (out) arc_add_entry(out, &cap, name[0] ? name : "file", usz, csz, (UWORD)meth, FALSE, 0, doff);
        if (dest_dir && usz <= 8U * 1024U * 1024U) {
            if (meth == '0') {
                if (arc_write_entry(dest_dir, name, FALSE, d + doff, csz) == 0 && extracted) (*extracted)++;
            } else if (meth == '5') {
                UBYTE *ub = (UBYTE *)wb_malloc(usz ? usz : 1);
                if (ub) {
                    int got = lh5_decompress(d + doff, csz, ub, usz);
                    if (got >= 0 && arc_write_entry(dest_dir, name, FALSE, ub, (ULONG)got) == 0 && extracted) (*extracted)++;
                    wb_free(ub);
                }
            }
        }
        p = doff + csz;
    }
    if (seen == 0) return -1;
    if (out) { out->dt_GroupID = GID_ARCHIVE; wb_strcpy(out->arc_format, "lha"); }
    return 0;
}

int dt_decode_lha(const UBYTE *d, ULONG len, dt_object_t *out) {
    return lha_walk(d, len, out, NULL, NULL);
}

/* ==================== 4. Clean-Room 7z / 7zip (LZMA + LZMA2 + BCJ x86 + Deflate + Copy) ==================== */
static uint64_t sz_read_u64(const UBYTE *d, ULONG len, ULONG *p) {
    if (*p >= len) return 0;
    UBYTE first = d[(*p)++];
    UBYTE mask = 0x80;
    uint64_t val = 0;
    for (int i = 0; i < 8; i++) {
        if ((first & mask) == 0) {
            uint64_t hi = (uint64_t)(first & (mask - 1));
            return val | (hi << (8 * i));
        }
        if (*p >= len) return val;
        val |= ((uint64_t)d[(*p)++]) << (8 * i);
        mask >>= 1;
    }
    return val;
}

/* Clean-room LZMA Range & Probability Decoder */
typedef struct lzma_dec {
    const UBYTE *src; ULONG slen, spos;
    ULONG range, code;
    int lc, lp, pb;
    UBYTE *dict; ULONG dict_sz, dict_pos, dict_full;
    UWORD is_match[12 << 4], is_rep[12], is_rep_g0[12], is_rep_g1[12], is_rep_g2[12];
    UWORD is_rep0_long[12 << 4];
    UWORD pos_slot[4][64], spec_pos[128], align[16];
    UWORD lit_probs[0x300 * 8]; /* up to lc+lp <= 3 */
    UWORD len_choice[2], len_choice2[2], len_low[2][16][8], len_mid[2][16][8], len_high[2][256];
    ULONG rep0, rep1, rep2, rep3;
    int state;
    BOOL init_rc;
} lzma_dec_t;

static void lzma_reset_probs(lzma_dec_t *z) {
    for (size_t i = 0; i < sizeof(z->is_match)/2; i++) z->is_match[i] = 1024;
    for (size_t i = 0; i < 12; i++) { z->is_rep[i]=z->is_rep_g0[i]=z->is_rep_g1[i]=z->is_rep_g2[i]=1024; }
    for (size_t i = 0; i < sizeof(z->is_rep0_long)/2; i++) z->is_rep0_long[i] = 1024;
    for (int i = 0; i < 4; i++) for (int j = 0; j < 64; j++) z->pos_slot[i][j] = 1024;
    for (int i = 0; i < 128; i++) z->spec_pos[i] = 1024;
    for (int i = 0; i < 16; i++) z->align[i] = 1024;
    for (int i = 0; i < 0x300 * 8; i++) z->lit_probs[i] = 1024;
    for (int c = 0; c < 2; c++) {
        z->len_choice[c] = z->len_choice2[c] = 1024;
        for (int s = 0; s < 16; s++) for (int k = 0; k < 8; k++) { z->len_low[c][s][k]=z->len_mid[c][s][k]=1024; }
        for (int k = 0; k < 256; k++) z->len_high[c][k] = 1024;
    }
    z->rep0 = z->rep1 = z->rep2 = z->rep3 = 0;
    z->state = 0;
}

static void lzma_rc_norm(lzma_dec_t *z) {
    if (z->range < 0x01000000U) {
        z->range <<= 8;
        z->code = (z->code << 8) | ((z->spos < z->slen) ? z->src[z->spos++] : 0U);
    }
}
static int lzma_rc_bit(lzma_dec_t *z, UWORD *prob) {
    lzma_rc_norm(z);
    ULONG bound = (z->range >> 11) * (ULONG)(*prob);
    if (z->code < bound) {
        z->range = bound;
        *prob = (UWORD)(*prob + ((2048U - *prob) >> 5));
        return 0;
    } else {
        z->range -= bound; z->code -= bound;
        *prob = (UWORD)(*prob - (*prob >> 5));
        return 1;
    }
}
static int lzma_rc_direct(lzma_dec_t *z, int n) {
    int res = 0;
    for (int i = 0; i < n; i++) {
        lzma_rc_norm(z);
        z->range >>= 1;
        z->code -= z->range;
        ULONG t = 0U - (z->code >> 31);
        z->code += z->range & t;
        res = (res << 1) | (int)(t + 1U);
    }
    return res;
}
static int lzma_bt(lzma_dec_t *z, UWORD *probs, int nbits) {
    int m = 1;
    for (int i = 0; i < nbits; i++) m = (m << 1) | lzma_rc_bit(z, &probs[m]);
    return m - (1 << nbits);
}
static int lzma_bt_rev(lzma_dec_t *z, UWORD *probs, int nbits) {
    int m = 1, sym = 0;
    for (int i = 0; i < nbits; i++) {
        int b = lzma_rc_bit(z, &probs[m]);
        m = (m << 1) | b;
        sym |= b << i;
    }
    return sym;
}
static int lzma_dec_len(lzma_dec_t *z, int c, int pos_state) {
    if (lzma_rc_bit(z, &z->len_choice[c]) == 0) return lzma_bt(z, z->len_low[c][pos_state], 3);
    if (lzma_rc_bit(z, &z->len_choice2[c]) == 0) return 8 + lzma_bt(z, z->len_mid[c][pos_state], 3);
    return 16 + lzma_bt(z, z->len_high[c], 8);
}

static int lzma_run_chunk(lzma_dec_t *z, const UBYTE *src, ULONG slen, UBYTE *dst, ULONG out_sz, ULONG *written) {
    z->src = src; z->slen = slen; z->spos = 0;
    if (slen < 5) return -1;
    if (src[0] != 0) return -1;
    z->range = 0xFFFFFFFFU; z->code = 0; z->spos = 1;
    for (int i = 0; i < 4; i++) z->code = (z->code << 8) | ((z->spos < z->slen) ? z->src[z->spos++] : 0U);
    ULONG op = 0, pb_mask = (1U << z->pb) - 1U, lp_mask = (1U << z->lp) - 1U;
    while (op < out_sz) {
        int ps = (int)(op & pb_mask);
        if (lzma_rc_bit(z, &z->is_match[(z->state << 4) + ps]) == 0) {
            UBYTE prev = (z->dict_full || z->dict_pos > 0) ? z->dict[(z->dict_pos + z->dict_sz - 1U) % z->dict_sz] : 0;
            int lidx = ((((int)(op & lp_mask) << z->lc) | (prev >> (8 - z->lc))) & 7);
            UWORD *probs = &z->lit_probs[lidx * 0x300];
            int sym = 1;
            if (z->state >= 7) {
                ULONG rpos = (z->dict_pos + z->dict_sz - z->rep0 - 1U) % z->dict_sz;
                UBYTE mb = z->dict[rpos];
                while (sym < 0x100) {
                    int mbit = (mb >> 7) & 1; mb <<= 1;
                    int bit = lzma_rc_bit(z, &probs[((1 + mbit) << 8) + sym]);
                    sym = (sym << 1) | bit;
                    if (mbit != bit) break;
                }
            }
            while (sym < 0x100) sym = (sym << 1) | lzma_rc_bit(z, &probs[sym]);
            UBYTE b = (UBYTE)sym;
            dst[op++] = b;
            z->dict[z->dict_pos++] = b;
            if (z->dict_pos >= z->dict_sz) { z->dict_pos = 0; z->dict_full = 1; }
            z->state = (z->state < 4) ? 0 : ((z->state < 10) ? z->state - 3 : z->state - 6);
        } else {
            ULONG len = 0;
            if (lzma_rc_bit(z, &z->is_rep[z->state]) == 1) {
                if (lzma_rc_bit(z, &z->is_rep_g0[z->state]) == 0) {
                    if (lzma_rc_bit(z, &z->is_rep0_long[(z->state << 4) + ps]) == 0) {
                        z->state = (z->state < 7) ? 9 : 11;
                        len = 1;
                    }
                } else {
                    ULONG dist;
                    if (lzma_rc_bit(z, &z->is_rep_g1[z->state]) == 0) dist = z->rep1;
                    else {
                        if (lzma_rc_bit(z, &z->is_rep_g2[z->state]) == 0) dist = z->rep2;
                        else { dist = z->rep3; z->rep3 = z->rep2; }
                        z->rep2 = z->rep1;
                    }
                    z->rep1 = z->rep0; z->rep0 = dist;
                }
                if (len == 0) {
                    len = (ULONG)lzma_dec_len(z, 1, ps) + 2U;
                    z->state = (z->state < 7) ? 8 : 11;
                }
            } else {
                z->rep3 = z->rep2; z->rep2 = z->rep1; z->rep1 = z->rep0;
                len = (ULONG)lzma_dec_len(z, 0, ps) + 2U;
                int lstate = (len - 2 < 4) ? (int)(len - 2) : 3;
                int pslot = lzma_bt(z, z->pos_slot[lstate], 6);
                if (pslot >= 4) {
                    int nbits = (pslot >> 1) - 1;
                    ULONG d = (2U | (ULONG)(pslot & 1U)) << nbits;
                    if (pslot < 14) d += (ULONG)lzma_bt_rev(z, &z->spec_pos[d - pslot], nbits);
                    else { d += ((ULONG)lzma_rc_direct(z, nbits - 4) << 4) + (ULONG)lzma_bt_rev(z, z->align, 4); }
                    z->rep0 = d;
                } else z->rep0 = (ULONG)pslot;
                z->state = (z->state < 7) ? 7 : 10;
            }
            ULONG dist = z->rep0 + 1U;
            if (dist == 0 || dist > z->dict_sz) return -1;
            while (len-- && op < out_sz) {
                ULONG rpos = (z->dict_pos + z->dict_sz - dist) % z->dict_sz;
                UBYTE b = z->dict[rpos];
                dst[op++] = b;
                z->dict[z->dict_pos++] = b;
                if (z->dict_pos >= z->dict_sz) { z->dict_pos = 0; z->dict_full = 1; }
            }
        }
    }
    *written = op;
    return 0;
}

static int sz_decompress_lzma(const UBYTE *src, ULONG slen, const UBYTE *props, ULONG plen,
                              UBYTE *dst, ULONG out_sz) {
    if (plen < 5) return -1;
    UBYTE p0 = props[0]; if (p0 >= 225) return -1;
    int lc = p0 % 9, lp = (p0 / 9) % 5, pb = p0 / 45;
    ULONG dsz = wb_le32(props + 1);
    if (dsz < 4096) dsz = 4096;
    if (dsz > 2U * 1024U * 1024U) dsz = 2U * 1024U * 1024U;
    lzma_dec_t *z = (lzma_dec_t *)wb_zalloc(sizeof(lzma_dec_t));
    if (!z) return -1;
    z->dict = (UBYTE *)wb_zalloc(dsz);
    if (!z->dict) { wb_free(z); return -1; }
    z->lc = lc; z->lp = lp; z->pb = pb; z->dict_sz = dsz;
    lzma_reset_probs(z);
    ULONG w = 0;
    int rc = lzma_run_chunk(z, src, slen, dst, out_sz, &w);
    wb_free(z->dict); wb_free(z);
    return (rc == 0 && w == out_sz) ? 0 : -1;
}

static int sz_decompress_lzma2(const UBYTE *src, ULONG slen, const UBYTE *props, ULONG plen,
                               UBYTE *dst, ULONG out_sz) {
    ULONG dsz = 65536;
    if (plen >= 1) {
        UBYTE p = props[0] & 0x3FU;
        dsz = (p == 40) ? (2U * 1024U * 1024U) : (((ULONG)(2U | (p & 1U))) << (p / 2U + 11U));
    }
    if (dsz < 4096) dsz = 4096;
    if (dsz > 2U * 1024U * 1024U) dsz = 2U * 1024U * 1024U;
    lzma_dec_t *z = (lzma_dec_t *)wb_zalloc(sizeof(lzma_dec_t));
    if (!z) return -1;
    z->dict = (UBYTE *)wb_zalloc(dsz);
    if (!z->dict) { wb_free(z); return -1; }
    z->dict_sz = dsz; z->lc = 3; z->lp = 0; z->pb = 2;
    lzma_reset_probs(z);

    ULONG sp = 0, op = 0;
    while (sp < slen && op < out_sz) {
        UBYTE ctrl = src[sp++];
        if (ctrl == 0) break;
        if (ctrl >= 0x80) {
            if (sp + 4 > slen) { wb_free(z->dict); wb_free(z); return -1; }
            ULONG usz = (((ULONG)(ctrl & 0x1F) << 16) | ((ULONG)src[sp] << 8) | src[sp + 1]) + 1U;
            ULONG csz = (((ULONG)src[sp + 2] << 8) | src[sp + 3]) + 1U;
            sp += 4;
            int mode = (ctrl >> 5) & 3;
            if (mode == 3) { z->dict_pos = 0; z->dict_full = 0; }
            if (mode >= 2) {
                if (sp >= slen) { wb_free(z->dict); wb_free(z); return -1; }
                UBYTE pr = src[sp++];
                if (pr >= 225) { wb_free(z->dict); wb_free(z); return -1; }
                z->lc = pr % 9; z->lp = (pr / 9) % 5; z->pb = pr / 45;
                lzma_reset_probs(z);
            } else if (mode == 1) lzma_reset_probs(z);
            if (sp + csz > slen || op + usz > out_sz) { wb_free(z->dict); wb_free(z); return -1; }
            ULONG w = 0;
            if (lzma_run_chunk(z, src + sp, csz, dst + op, usz, &w) != 0) { wb_free(z->dict); wb_free(z); return -1; }
            sp += csz; op += w;
        } else if (ctrl == 1 || ctrl == 2) {
            if (sp + 2 > slen) { wb_free(z->dict); wb_free(z); return -1; }
            ULONG usz = (((ULONG)src[sp] << 8) | src[sp + 1]) + 1U; sp += 2;
            if (ctrl == 1) { z->dict_pos = 0; z->dict_full = 0; }
            if (sp + usz > slen || op + usz > out_sz) { wb_free(z->dict); wb_free(z); return -1; }
            for (ULONG i = 0; i < usz; i++) {
                UBYTE b = src[sp++]; dst[op++] = b;
                z->dict[z->dict_pos++] = b;
                if (z->dict_pos >= z->dict_sz) { z->dict_pos = 0; z->dict_full = 1; }
            }
        } else { wb_free(z->dict); wb_free(z); return -1; }
    }
    wb_free(z->dict); wb_free(z);
    return (op == out_sz) ? 0 : -1;
}

static void sz_bcj_x86_decode(UBYTE *d, ULONG len) {
    ULONG p = 0;
    while (p + 5 <= len) {
        if (d[p] == 0xE8 || d[p] == 0xE9) {
            ULONG v = wb_le32(d + p + 1);
            v -= (p + 5);
            wb_wle32(d + p + 1, v);
            p += 5;
        } else p++;
    }
}

typedef struct sz_coder { UBYTE id[16]; ULONG id_len; UBYTE props[16]; ULONG prop_len; } sz_coder_t;
typedef struct sz_folder {
    sz_coder_t coders[4]; int ncoders;
    ULONG unpack_sz[4]; int n_out;
    ULONG pack_off; ULONG pack_sz;
    ULONG num_sub;
    ULONG sub_sizes[128];
} sz_folder_t;

static int sz_skip_stream_info(const UBYTE *d, ULONG len, ULONG *p, sz_folder_t *folders, int *nfold, ULONG *pack_pos_out) {
    ULONG pack_pos = 0, npack = 0, pack_sz[16]; wb_memset(pack_sz, 0, sizeof(pack_sz));
    *nfold = 0;
    while (*p < len) {
        UBYTE id = d[(*p)++];
        if (id == 0x00) return 0; /* kEnd */
        if (id == 0x06) { /* kPackInfo */
            pack_pos = (ULONG)sz_read_u64(d, len, p);
            npack = (ULONG)sz_read_u64(d, len, p);
            if (npack > 16) npack = 16;
            while (*p < len) {
                UBYTE sid = d[(*p)++];
                if (sid == 0x00) break;
                if (sid == 0x09) { for (ULONG i = 0; i < npack; i++) pack_sz[i] = (ULONG)sz_read_u64(d, len, p); }
                else if (sid == 0x0A) {
                    UBYTE all_def = d[(*p)++];
                    if (all_def) *p += 4 * npack;
                    else { ULONG nb = (npack + 7) / 8; *p += nb; }
                }
            }
        } else if (id == 0x07) { /* kUnPackInfo */
            while (*p < len) {
                UBYTE sid = d[(*p)++];
                if (sid == 0x00) break;
                if (sid == 0x0B) { /* kFolder */
                    int nf = (int)sz_read_u64(d, len, p);
                    if (nf > 8) nf = 8;
                    if (*p < len) (*p)++; /* external=0 */
                    *nfold = nf;
                    for (int f = 0; f < nf; f++) {
                        sz_folder_t *fl = &folders[f]; wb_memset(fl, 0, sizeof(*fl));
                        int nc = (int)sz_read_u64(d, len, p);
                        fl->ncoders = nc < 4 ? nc : 4;
                        int tot_in = 0, tot_out = 0;
                        for (int c = 0; c < nc; c++) {
                            UBYTE flags = d[(*p)++];
                            ULONG idl = flags & 15U;
                            if (c < 4) {
                                fl->coders[c].id_len = idl;
                                if (*p + idl <= len) wb_memcpy(fl->coders[c].id, d + *p, idl);
                            }
                            *p += idl;
                            int ni = 1, no = 1;
                            if (flags & 0x10) { ni = (int)sz_read_u64(d, len, p); no = (int)sz_read_u64(d, len, p); }
                            if (flags & 0x20) {
                                ULONG pl = (ULONG)sz_read_u64(d, len, p);
                                if (c < 4) { fl->coders[c].prop_len = pl < 16 ? pl : 16; wb_memcpy(fl->coders[c].props, d + *p, fl->coders[c].prop_len); }
                                *p += pl;
                            }
                            tot_in += ni; tot_out += no;
                        }
                        for (int b = 0; b < tot_out - 1; b++) { sz_read_u64(d, len, p); sz_read_u64(d, len, p); }
                        if (tot_in > tot_out) { for (int k = 0; k < tot_in - tot_out; k++) sz_read_u64(d, len, p); }
                        fl->n_out = tot_out < 4 ? tot_out : 4;
                        fl->pack_off = (f < (int)npack) ? ((f == 0) ? pack_pos : (folders[f - 1].pack_off + folders[f - 1].pack_sz)) : pack_pos;
                        fl->pack_sz = (f < (int)npack) ? pack_sz[f] : 0;
                    }
                } else if (sid == 0x0C) { /* kCodersUnPackSize */
                    for (int f = 0; f < *nfold; f++)
                        for (int o = 0; o < folders[f].n_out; o++)
                            folders[f].unpack_sz[o] = (ULONG)sz_read_u64(d, len, p);
                } else if (sid == 0x0A) {
                    UBYTE all_d = d[(*p)++];
                    if (all_d) *p += 4 * (ULONG)(*nfold);
                }
            }
        } else if (id == 0x08) { /* kSubStreamsInfo */
            for (int f = 0; f < *nfold; f++) { folders[f].num_sub = 1; folders[f].sub_sizes[0] = folders[f].unpack_sz[0]; }
            while (*p < len) {
                UBYTE sid = d[(*p)++];
                if (sid == 0x00) break;
                if (sid == 0x0D) {
                    for (int f = 0; f < *nfold; f++) folders[f].num_sub = (ULONG)sz_read_u64(d, len, p);
                } else if (sid == 0x09) {
                    for (int f = 0; f < *nfold; f++) {
                        ULONG sum = 0;
                        for (ULONG s = 0; s + 1 < folders[f].num_sub && s < 127; s++) {
                            folders[f].sub_sizes[s] = (ULONG)sz_read_u64(d, len, p);
                            sum += folders[f].sub_sizes[s];
                        }
                        if (folders[f].num_sub > 0 && folders[f].num_sub <= 128)
                            folders[f].sub_sizes[folders[f].num_sub - 1] = folders[f].unpack_sz[0] - sum;
                    }
                } else if (sid == 0x0A) {
                    ULONG ntot = 0;
                    for (int f = 0; f < *nfold; f++) ntot += folders[f].num_sub;
                    UBYTE all_d = d[(*p)++];
                    if (all_d) *p += 4 * ntot;
                }
            }
        } else return -1;
    }
    if (pack_pos_out) *pack_pos_out = pack_pos;
    return 0;
}

static int sz_decode_folder(const UBYTE *pack_base, ULONG pack_avail, const sz_folder_t *fl,
                            UBYTE **out_buf, ULONG *out_sz) {
    if (fl->pack_off + fl->pack_sz > pack_avail) return -1;
    ULONG usz = fl->unpack_sz[fl->n_out > 1 ? 1 : 0];
    if (usz == 0) usz = fl->unpack_sz[0];
    if (usz > 8U * 1024U * 1024U) return -1;
    UBYTE *dst = (UBYTE *)wb_malloc(usz ? usz : 1);
    if (!dst) return -1;
    const sz_coder_t *main_c = &fl->coders[0];
    BOOL bcj_after = FALSE;
    if (fl->ncoders >= 2 && fl->coders[0].id_len == 4 &&
        fl->coders[0].id[0] == 0x03 && fl->coders[0].id[1] == 0x03 &&
        fl->coders[0].id[2] == 0x01 && fl->coders[0].id[3] == 0x03) {
        main_c = &fl->coders[1]; bcj_after = TRUE;
    } else if (fl->ncoders >= 2 && fl->coders[1].id_len == 4 &&
               fl->coders[1].id[0] == 0x03 && fl->coders[1].id[1] == 0x03) {
        bcj_after = TRUE;
    }
    int rc = -1;
    const UBYTE *src = pack_base + fl->pack_off;
    if (main_c->id_len == 1 && main_c->id[0] == 0x00) { /* Copy */
        ULONG cpy = fl->pack_sz < usz ? fl->pack_sz : usz;
        wb_memcpy(dst, src, cpy); rc = 0;
    } else if (main_c->id_len == 1 && main_c->id[0] == 0x21) { /* LZMA2 */
        rc = sz_decompress_lzma2(src, fl->pack_sz, main_c->props, main_c->prop_len, dst, usz);
    } else if (main_c->id_len == 3 && main_c->id[0] == 0x03 && main_c->id[1] == 0x01 && main_c->id[2] == 0x01) { /* LZMA */
        rc = sz_decompress_lzma(src, fl->pack_sz, main_c->props, main_c->prop_len, dst, usz);
    } else if (main_c->id_len == 3 && main_c->id[0] == 0x04 && main_c->id[1] == 0x01 && main_c->id[2] == 0x08) { /* Deflate */
        ULONG got = 0;
        rc = dt_inflate_raw(src, fl->pack_sz, dst, usz, &got);
    }
    if (rc != 0) { wb_free(dst); return -1; }
    if (bcj_after) sz_bcj_x86_decode(dst, usz);
    *out_buf = dst; *out_sz = usz;
    return 0;
}

static int sz_walk(const UBYTE *d, ULONG len, dt_object_t *out, const char *dest_dir, int *extracted) {
    if (!d || len < 32 || d[0] != '7' || d[1] != 'z' || d[2] != 0xBC || d[3] != 0xAF || d[4] != 0x27 || d[5] != 0x1C) return -1;
    ULONG nh_off = 32U + (ULONG)wb_le32(d + 12);
    ULONG nh_sz  = (ULONG)wb_le32(d + 20);
    if (nh_off + nh_sz > len || nh_sz == 0) return -1;

    const UBYTE *hdr = d + nh_off; ULONG hlen = nh_sz;
    UBYTE *dec_hdr = NULL;
    if (hdr[0] == 0x17) { /* kEncodedHeader */
        ULONG hp = 1;
        sz_folder_t *hf = (sz_folder_t *)wb_zalloc(8U * sizeof(sz_folder_t));
        int hnf = 0;
        if (!hf) return -1;
        int src_ok = sz_skip_stream_info(hdr, hlen, &hp, hf, &hnf, NULL);
        ULONG dhsz = 0;
        int dec_ok = (src_ok == 0 && hnf > 0) ? sz_decode_folder(d + 32, len - 32, &hf[0], &dec_hdr, &dhsz) : -1;
        wb_free(hf);
        if (dec_ok != 0) return -1;
        hdr = dec_hdr; hlen = dhsz;
    }
    if (hlen < 2 || hdr[0] != 0x01) { if (dec_hdr) wb_free(dec_hdr); return -1; }
    ULONG hp = 1;
    sz_folder_t *folders = (sz_folder_t *)wb_zalloc(8U * sizeof(sz_folder_t));
    char (*names)[128] = (char (*)[128])wb_zalloc(128U * 128U);
    if (!folders || !names) {
        if (folders) wb_free(folders);
        if (names) wb_free(names);
        if (dec_hdr) wb_free(dec_hdr);
        return -1;
    }
    int nfold = 0;
    UBYTE is_empty[128]; wb_memset(is_empty, 0, sizeof(is_empty));
    int nfiles = 0;

    while (hp < hlen) {
        UBYTE id = hdr[hp++];
        if (id == 0x00) break;
        if (id == 0x04) { sz_skip_stream_info(hdr, hlen, &hp, folders, &nfold, NULL); }
        else if (id == 0x05) { /* kFilesInfo */
            nfiles = (int)sz_read_u64(hdr, hlen, &hp);
            if (nfiles > 128) nfiles = 128;
            while (hp < hlen) {
                UBYTE pid = hdr[hp++];
                if (pid == 0x00) break;
                ULONG psz = (ULONG)sz_read_u64(hdr, hlen, &hp);
                if (hp + psz > hlen) break;
                if (pid == 0x0E) { /* kEmptyStream */
                    for (int i = 0; i < nfiles; i++)
                        is_empty[i] = (UBYTE)((hdr[hp + (i >> 3)] >> (7 - (i & 7))) & 1U);
                } else if (pid == 0x11 && psz > 1) { /* kName UTF-16LE */
                    ULONG q = hp + 1; int fi = 0;
                    while (q + 1 < hp + psz && fi < nfiles) {
                        size_t op = 0;
                        while (q + 1 < hp + psz) {
                            UWORD ch = wb_le16(hdr + q); q += 2;
                            if (ch == 0) break;
                            if (op < 127) names[fi][op++] = (ch < 128) ? (char)ch : '?';
                        }
                        names[fi][op] = 0;
                        fi++;
                    }
                }
                hp += psz;
            }
        } else break;
    }

    int cap = 0;
    if (extracted) *extracted = 0;
    if (dest_dir && dest_dir[0]) arc_mkdir_one(dest_dir);

    int fi = 0;
    for (int f = 0; f < nfold; f++) {
        UBYTE *fb = NULL; ULONG fsz = 0;
        if (dest_dir) sz_decode_folder(d + 32, len - 32, &folders[f], &fb, &fsz);
        ULONG off = 0;
        ULONG nsub = folders[f].num_sub ? folders[f].num_sub : 1;
        for (ULONG s = 0; s < nsub && fi < nfiles; ) {
            if (is_empty[fi]) {
                if (out) arc_add_entry(out, &cap, names[fi], 0, 0, 0, TRUE, 0, 0);
                if (dest_dir) arc_write_entry(dest_dir, names[fi], TRUE, NULL, 0);
                fi++; continue;
            }
            ULONG ssz = folders[f].num_sub ? folders[f].sub_sizes[s] : folders[f].unpack_sz[0];
            UWORD m = (UWORD)folders[f].coders[0].id[0];
            if (out) arc_add_entry(out, &cap, names[fi][0] ? names[fi] : "entry", ssz,
                                   (s == 0 ? folders[f].pack_sz : 0), m, FALSE, 0, off);
            if (dest_dir && fb && off + ssz <= fsz) {
                if (arc_write_entry(dest_dir, names[fi], FALSE, fb + off, ssz) == 0 && extracted) (*extracted)++;
            }
            off += ssz; fi++; s++;
        }
        if (fb) wb_free(fb);
    }
    while (fi < nfiles) {
        if (out) arc_add_entry(out, &cap, names[fi], 0, 0, 0, is_empty[fi] != 0, 0, 0);
        if (dest_dir && is_empty[fi]) arc_write_entry(dest_dir, names[fi], TRUE, NULL, 0);
        fi++;
    }
    wb_free(folders);
    wb_free(names);
    if (dec_hdr) wb_free(dec_hdr);
    if (out) { out->dt_GroupID = GID_ARCHIVE; wb_strcpy(out->arc_format, "7z"); }
    return (nfiles > 0 || nfold > 0) ? 0 : -1;
}

int dt_decode_7z(const UBYTE *d, ULONG len, dt_object_t *out) {
    return sz_walk(d, len, out, NULL, NULL);
}

/* ==================== 4b. LHZ Alias ==================== */
int dt_decode_lhz(const UBYTE *d, ULONG len, dt_object_t *out) {
    int rc = lha_walk(d, len, out, NULL, NULL);
    if (rc == 0 && out) wb_strcpy(out->arc_format, "lhz");
    return rc;
}

/* ==================== 5. Clean-Room BZip2 Decoder & Encoder ==================== */
static ULONG bz2_crc32(const UBYTE *data, ULONG len) {
    ULONG crc = 0xFFFFFFFFU;
    for (ULONG i = 0; i < len; i++) {
        crc ^= ((ULONG)data[i]) << 24;
        for (int b = 0; b < 8; b++)
            crc = (crc & 0x80000000U) ? ((crc << 1) ^ 0x04C11DB7U) : (crc << 1);
    }
    return ~crc;
}

typedef struct bz2_br {
    const UBYTE *d;
    ULONG len, bytepos;
    ULONG bitbuf;
    int   bitcnt;
} bz2_br_t;

static ULONG bz2_bits(bz2_br_t *r, int n) {
    while (r->bitcnt < n) {
        ULONG b = (r->bytepos < r->len) ? r->d[r->bytepos++] : 0U;
        r->bitbuf = (r->bitbuf << 8) | b;
        r->bitcnt += 8;
    }
    r->bitcnt -= n;
    return (r->bitbuf >> r->bitcnt) & ((n == 32) ? 0xFFFFFFFFU : ((1U << n) - 1U));
}

typedef struct bz2_dec_tables {
    int   limit[6][24];
    int   base[6][24];
    int   perm[6][260];
    int   min_len[6];
    int   max_len[6];
    UBYTE len[6][260];
} bz2_dec_tables_t;

static void bz2_build_group(bz2_dec_tables_t *t, int g, int alpha) {
    int minl = 23, maxl = 0;
    for (int i = 0; i < alpha; i++) {
        if (t->len[g][i] > maxl) maxl = t->len[g][i];
        if (t->len[g][i] < minl) minl = t->len[g][i];
    }
    if (minl < 1) minl = 1;
    if (maxl > 20) maxl = 20;
    t->min_len[g] = minl;
    t->max_len[g] = maxl;
    int pp = 0;
    for (int i = minl; i <= maxl; i++)
        for (int j = 0; j < alpha; j++)
            if (t->len[g][j] == i) t->perm[g][pp++] = j;
    for (int i = 0; i < 24; i++) { t->base[g][i] = 0; t->limit[g][i] = 0; }
    for (int i = 0; i < alpha; i++) t->base[g][t->len[g][i] + 1]++;
    for (int i = 1; i < 24; i++) t->base[g][i] += t->base[g][i - 1];
    int vec = 0;
    for (int i = minl; i <= maxl; i++) {
        vec += t->base[g][i + 1] - t->base[g][i];
        t->limit[g][i] = vec - 1;
        vec <<= 1;
    }
    for (int i = minl + 1; i <= maxl; i++)
        t->base[g][i] = ((t->limit[g][i - 1] + 1) << 1) - t->base[g][i];
}

static int bz2_read_sym(bz2_br_t *br, const bz2_dec_tables_t *t, int g) {
    int zn = t->min_len[g];
    int zvec = (int)bz2_bits(br, zn);
    while (zvec > t->limit[g][zn]) {
        zn++;
        if (zn > 20) return -1;
        zvec = (zvec << 1) | (int)bz2_bits(br, 1);
    }
    int idx = zvec - t->base[g][zn];
    if (idx < 0 || idx >= 260) return -1;
    return t->perm[g][idx];
}

int dt_bzip2_decompress(const UBYTE *d, ULONG len, UBYTE **out_buf, ULONG *out_len) {
    if (!d || len < 14 || !out_buf || !out_len) return -1;
    if (d[0] != 'B' || d[1] != 'Z' || d[2] != 'h' || d[3] < '1' || d[3] > '9') return -1;
    bz2_br_t br = { d, len, 4, 0, 0 };
    UBYTE *out = NULL;
    ULONG olen = 0, ocap = 0;
    ULONG max_out = 8U * 1024U * 1024U;
    bz2_dec_tables_t *tabs = (bz2_dec_tables_t *)wb_zalloc(sizeof(bz2_dec_tables_t));
    UBYTE *selectors = (UBYTE *)wb_malloc(18002U);
    if (!tabs || !selectors) {
        if (tabs) wb_free(tabs);
        if (selectors) wb_free(selectors);
        return -1;
    }

    int rc = 0;
    for (;;) {
        ULONG hi = bz2_bits(&br, 24);
        ULONG lo = bz2_bits(&br, 24);
        if (hi == 0x177245U && lo == 0x385090U) {
            (void)bz2_bits(&br, 32); /* combined CRC */
            break;
        }
        if (hi != 0x314159U || lo != 0x265359U) { rc = -1; break; }
        ULONG blk_crc = bz2_bits(&br, 32);
        int rand_bit = (int)bz2_bits(&br, 1);
        ULONG orig_ptr = bz2_bits(&br, 24);
        (void)blk_crc; (void)rand_bit;

        UBYTE seq_to_unseq[256];
        int n_in_use = 0;
        ULONG in_use16 = bz2_bits(&br, 16);
        for (int i = 0; i < 16; i++) {
            if (in_use16 & (1U << (15 - i))) {
                ULONG m = bz2_bits(&br, 16);
                for (int j = 0; j < 16; j++)
                    if (m & (1U << (15 - j))) seq_to_unseq[n_in_use++] = (UBYTE)(i * 16 + j);
            }
        }
        if (n_in_use == 0) { rc = -1; break; }
        int alpha = n_in_use + 2;
        int n_groups = (int)bz2_bits(&br, 3);
        int n_sel = (int)bz2_bits(&br, 15);
        if (n_groups < 2 || n_groups > 6 || n_sel < 1 || n_sel > 18000) { rc = -1; break; }

        UBYTE pos_mtf[6];
        for (int g = 0; g < n_groups; g++) pos_mtf[g] = (UBYTE)g;
        for (int s = 0; s < n_sel; s++) {
            int j = 0;
            while (bz2_bits(&br, 1)) { if (++j >= n_groups) { rc = -1; break; } }
            if (rc != 0) break;
            UBYTE v = pos_mtf[j];
            for (int k = j; k > 0; k--) pos_mtf[k] = pos_mtf[k - 1];
            pos_mtf[0] = v;
            selectors[s] = v;
        }
        if (rc != 0) break;

        for (int g = 0; g < n_groups; g++) {
            int curr = (int)bz2_bits(&br, 5);
            for (int i = 0; i < alpha; i++) {
                while (bz2_bits(&br, 1)) {
                    curr += bz2_bits(&br, 1) ? -1 : 1;
                    if (curr < 1 || curr > 20) { rc = -1; break; }
                }
                if (rc != 0) break;
                tabs->len[g][i] = (UBYTE)curr;
            }
            if (rc != 0) break;
            bz2_build_group(tabs, g, alpha);
        }
        if (rc != 0) break;

        UBYTE mtf[256];
        for (int i = 0; i < 256; i++) mtf[i] = (UBYTE)i;
        UBYTE *ll8 = NULL;
        ULONG ll_len = 0, ll_cap = 0;
        ULONG cftab[257]; wb_memset(cftab, 0, sizeof(cftab));
        int eob = n_in_use + 1;
        int group_no = -1, group_pos = 0, gsel = 0;
        for (;;) {
            if (group_pos == 0) {
                group_no++;
                if (group_no >= n_sel) { rc = -1; break; }
                gsel = selectors[group_no];
                group_pos = 50;
            }
            group_pos--;
            int sym = bz2_read_sym(&br, tabs, gsel);
            if (sym < 0) { rc = -1; break; }
            if (sym == eob) break;
            if (sym == 0 || sym == 1) {
                ULONG run = 0, pow = 1;
                while (sym == 0 || sym == 1) {
                    run += (ULONG)(sym + 1) * pow;
                    pow <<= 1;
                    if (run > 900000U) { rc = -1; break; }
                    if (group_pos == 0) {
                        group_no++;
                        if (group_no >= n_sel) { rc = -1; break; }
                        gsel = selectors[group_no];
                        group_pos = 50;
                    }
                    group_pos--;
                    sym = bz2_read_sym(&br, tabs, gsel);
                    if (sym < 0) { rc = -1; break; }
                }
                if (rc != 0) break;
                UBYTE ch = seq_to_unseq[mtf[0]];
                cftab[ch + 1] += run;
                if (ll_len + run > ll_cap) {
                    ULONG nc = ll_cap ? ll_cap * 2U : 4096U;
                    while (nc < ll_len + run) nc *= 2U;
                    UBYTE *nb = (UBYTE *)wb_malloc(nc);
                    if (!nb) { rc = -1; break; }
                    if (ll8) { wb_memcpy(nb, ll8, ll_len); wb_free(ll8); }
                    ll8 = nb; ll_cap = nc;
                }
                wb_memset(ll8 + ll_len, ch, run);
                ll_len += run;
                if (sym == eob) break;
            }
            if (sym >= 2 && sym < eob) {
                int idx = sym - 1;
                UBYTE mval = mtf[idx];
                for (int k = idx; k > 0; k--) mtf[k] = mtf[k - 1];
                mtf[0] = mval;
                UBYTE ch = seq_to_unseq[mval];
                cftab[ch + 1]++;
                if (zbuf_put(&ll8, &ll_len, &ll_cap, &ch, 1) != 0) { rc = -1; break; }
            }
        }
        if (rc != 0 || ll_len == 0 || orig_ptr >= ll_len) {
            if (ll8) wb_free(ll8);
            if (ll_len == 0 && rc == 0) continue;
            rc = -1; break;
        }
        for (int i = 1; i <= 256; i++) cftab[i] += cftab[i - 1];
        ULONG *tt = (ULONG *)wb_malloc(ll_len * sizeof(ULONG));
        if (!tt) { wb_free(ll8); rc = -1; break; }
        ULONG cft_copy[257]; wb_memcpy(cft_copy, cftab, sizeof(cftab));
        for (ULONG i = 0; i < ll_len; i++) tt[cft_copy[ll8[i]]++] = i;

        ULONG tpos = tt[orig_ptr];
        int rle_last = -1, rle_cnt = 0;
        ULONG blk_out_start = olen;
        for (ULONG i = 0; i < ll_len; i++) {
            UBYTE ch = ll8[tpos];
            tpos = tt[tpos];
            if (rle_cnt == 4) {
                ULONG rep = (ULONG)ch;
                if (olen + rep > max_out) { rc = -1; break; }
                for (ULONG r = 0; r < rep; r++) {
                    UBYTE lc = (UBYTE)rle_last;
                    if (zbuf_put(&out, &olen, &ocap, &lc, 1) != 0) { rc = -1; break; }
                }
                rle_cnt = 0; rle_last = -1;
            } else {
                if (olen >= max_out) { rc = -1; break; }
                if (zbuf_put(&out, &olen, &ocap, &ch, 1) != 0) { rc = -1; break; }
                if ((int)ch == rle_last) rle_cnt++;
                else { rle_last = ch; rle_cnt = 1; }
            }
        }
        wb_free(tt); wb_free(ll8);
        if (rc != 0) break;
        if (bz2_crc32(out + blk_out_start, olen - blk_out_start) != blk_crc) {
            /* Strict check skipped only if randomised flag was set */
            if (!rand_bit) { rc = -1; break; }
        }
    }
    wb_free(selectors);
    wb_free(tabs);
    if (rc != 0) { if (out) wb_free(out); return -1; }
    if (!out) { out = (UBYTE *)wb_zalloc(1); olen = 0; }
    *out_buf = out; *out_len = olen;
    return 0;
}

static int bzip2_walk(const UBYTE *d, ULONG len, const char *hint, dt_object_t *out, const char *dest_dir, int *extracted) {
    UBYTE *ub = NULL; ULONG ulen = 0;
    if (dt_bzip2_decompress(d, len, &ub, &ulen) != 0) return -1;
    BOOL is_tar = (ulen >= 512 && wb_memcmp(ub + 257, "ustar", 5) == 0);
    int rc = 0;
    if (is_tar) {
        rc = tar_walk(ub, ulen, out, dest_dir, extracted);
        if (out && rc == 0) wb_strcpy(out->arc_format, "tar.bz2");
    } else {
        char fname[128] = "file.out";
        if (hint && hint[0]) {
            const char *bn = hint;
            for (const char *s = bn; *s; s++) if (*s == '/' || *s == ':' || *s == '\\') bn = s + 1;
            wb_strncpy(fname, bn, sizeof(fname) - 1); fname[sizeof(fname) - 1] = 0;
            size_t fl = wb_strlen(fname);
            if (fl > 4 && wb_stricmp(fname + fl - 4, ".bz2") == 0) fname[fl - 4] = 0;
        }
        int cap = 0;
        if (out) {
            arc_add_entry(out, &cap, fname, ulen, len, 12, FALSE, dt_crc32(ub, ulen), 0);
            out->dt_GroupID = GID_ARCHIVE;
            wb_strcpy(out->arc_format, "bzip2");
        }
        if (dest_dir) {
            arc_mkdir_one(dest_dir);
            if (arc_write_entry(dest_dir, fname, FALSE, ub, ulen) == 0 && extracted) *extracted = 1;
        }
    }
    wb_free(ub);
    return rc;
}

int dt_decode_bzip2(const UBYTE *d, ULONG len, dt_object_t *out) {
    return bzip2_walk(d, len, out ? out->dt_Name : NULL, out, NULL, NULL);
}

/* Minimal valid BZip2 encoder (BZh1 + RLE1 + BWT via prefix-doubling + MTF + 2-table Huffman) */
typedef struct bz2_bw { UBYTE *buf; ULONG len, cap, bitbuf; int bitcnt; } bz2_bw_t;
static void bz2_put_bits(bz2_bw_t *bw, ULONG val, int nbits) {
    for (int i = nbits - 1; i >= 0; i--) {
        bw->bitbuf = (bw->bitbuf << 1) | ((val >> i) & 1U);
        if (++bw->bitcnt == 8) {
            UBYTE b = (UBYTE)(bw->bitbuf & 0xFFU);
            zbuf_put(&bw->buf, &bw->len, &bw->cap, &b, 1);
            bw->bitbuf = 0; bw->bitcnt = 0;
        }
    }
}
static void bz2_bwt_sort(const UBYTE *s, ULONG n, ULONG *sa, ULONG *orig_ptr) {
    ULONG *rank = (ULONG *)wb_malloc(n * sizeof(ULONG));
    ULONG *tmp  = (ULONG *)wb_malloc(n * sizeof(ULONG));
    if (!rank || !tmp) {
        if (rank) wb_free(rank);
        if (tmp) wb_free(tmp);
        for (ULONG i = 0; i < n; i++) sa[i] = i;
        *orig_ptr = 0;
        return;
    }
    for (ULONG i = 0; i < n; i++) { sa[i] = i; rank[i] = s[i]; }
    /* Simple iterative merge sort parameterized by step k */
    ULONG *aux = (ULONG *)wb_malloc(n * sizeof(ULONG));
    for (ULONG k = 1; k < n && aux; k <<= 1) {
        for (ULONG width = 1; width < n; width <<= 1) {
            for (ULONG i = 0; i < n; i += 2 * width) {
                ULONG mid = (i + width < n) ? (i + width) : n;
                ULONG end = (i + 2 * width < n) ? (i + 2 * width) : n;
                ULONG a = i, b = mid, o = i;
                while (a < mid && b < end) {
                    ULONG ra = rank[sa[a]], rb = rank[sa[b]];
                    ULONG r2a = rank[(sa[a] + k) % n], r2b = rank[(sa[b] + k) % n];
                    if (ra < rb || (ra == rb && r2a <= r2b)) aux[o++] = sa[a++];
                    else aux[o++] = sa[b++];
                }
                while (a < mid) aux[o++] = sa[a++];
                while (b < end) aux[o++] = sa[b++];
            }
            wb_memcpy(sa, aux, n * sizeof(ULONG));
        }
        tmp[sa[0]] = 0;
        for (ULONG i = 1; i < n; i++) {
            ULONG prev = sa[i - 1], cur = sa[i];
            int same = (rank[prev] == rank[cur] && rank[(prev + k) % n] == rank[(cur + k) % n]);
            tmp[cur] = tmp[prev] + (same ? 0U : 1U);
        }
        wb_memcpy(rank, tmp, n * sizeof(ULONG));
        if (rank[sa[n - 1]] == n - 1) break;
    }
    *orig_ptr = 0;
    for (ULONG i = 0; i < n; i++) if (sa[i] == 0) { *orig_ptr = i; break; }
    if (aux) wb_free(aux);
    wb_free(rank); wb_free(tmp);
}

static void bz2_build_code_lens(const ULONG *freq, int alpha, UBYTE *lens) {
    /* Valid Kraft-complete canonical lengths (<= 16 bits): assign depth-limited package-merge style */
    if (alpha <= 2) { for (int i = 0; i < alpha; i++) lens[i] = 1; return; }
    int order[260];
    for (int i = 0; i < alpha; i++) order[i] = i;
    /* Sort descending by frequency */
    for (int i = 0; i < alpha - 1; i++)
        for (int j = i + 1; j < alpha; j++)
            if (freq[order[j]] > freq[order[i]]) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    /* Simple guaranteed Kraft=1.0 complete binary tree over alpha symbols (max depth <= 9 for alpha <= 258!) */
    int bits = 0;
    while ((1 << bits) < alpha) bits++;
    if (bits < 1) bits = 1;
    int full = 1 << bits;
    int short_cnt = full - alpha; /* top `short_cnt` symbols get length `bits - 1`, rest get `bits` */
    for (int i = 0; i < alpha; i++) lens[order[i]] = (UBYTE)((i < short_cnt) ? (bits - 1) : bits);
    if (bits == 1) for (int i = 0; i < alpha; i++) lens[i] = 1;
}

static int bzip2_create_mem(const UBYTE *in, ULONG in_len, UBYTE **out_buf, ULONG *out_len) {
    bz2_bw_t bw; wb_memset(&bw, 0, sizeof(bw));
    bz2_put_bits(&bw, 'B', 8); bz2_put_bits(&bw, 'Z', 8);
    bz2_put_bits(&bw, 'h', 8); bz2_put_bits(&bw, '1', 8);
    ULONG comb_crc = 0;
    ULONG pos = 0;
    while (pos < in_len) {
        ULONG chunk = in_len - pos;
        if (chunk > 32768U) chunk = 32768U;
        ULONG blk_crc = bz2_crc32(in + pos, chunk);
        comb_crc = ((comb_crc << 1) | (comb_crc >> 31)) ^ blk_crc;
        /* RLE1 */
        UBYTE *rle = NULL; ULONG rlen = 0, rcap = 0;
        int last = -1, cnt = 0;
        for (ULONG i = 0; i < chunk; i++) {
            UBYTE c = in[pos + i];
            if ((int)c == last) {
                cnt++;
                if (cnt <= 4) zbuf_put(&rle, &rlen, &rcap, &c, 1);
                if (cnt == 259) { UBYTE rep = 255; zbuf_put(&rle, &rlen, &rcap, &rep, 1); last = -1; cnt = 0; }
            } else {
                if (cnt >= 4) { UBYTE rep = (UBYTE)(cnt - 4); zbuf_put(&rle, &rlen, &rcap, &rep, 1); }
                zbuf_put(&rle, &rlen, &rcap, &c, 1);
                last = c; cnt = 1;
            }
        }
        if (cnt >= 4) { UBYTE rep = (UBYTE)(cnt - 4); zbuf_put(&rle, &rlen, &rcap, &rep, 1); }

        ULONG *sa = (ULONG *)wb_malloc(rlen * sizeof(ULONG));
        UBYTE *L  = (UBYTE *)wb_malloc(rlen);
        if (!sa || !L) { wb_free(rle); if (sa) wb_free(sa); if (L) wb_free(L); if (bw.buf) wb_free(bw.buf); return -1; }
        ULONG orig_ptr = 0;
        bz2_bwt_sort(rle, rlen, sa, &orig_ptr);
        UBYTE in_use[256]; wb_memset(in_use, 0, sizeof(in_use));
        for (ULONG i = 0; i < rlen; i++) {
            UBYTE ch = rle[(sa[i] + rlen - 1U) % rlen];
            L[i] = ch; in_use[ch] = 1;
        }
        wb_free(sa); wb_free(rle);

        UBYTE unseq_to_seq[256]; int n_in_use = 0;
        for (int i = 0; i < 256; i++) if (in_use[i]) unseq_to_seq[i] = (UBYTE)n_in_use++;
        int alpha = n_in_use + 2, eob = n_in_use + 1;

        /* MTF + RUNA/RUNB */
        UBYTE mtf[256]; for (int i = 0; i < n_in_use; i++) mtf[i] = (UBYTE)i;
        UWORD *syms = (UWORD *)wb_malloc((rlen + 8U) * sizeof(UWORD));
        if (!syms) { wb_free(L); if (bw.buf) wb_free(bw.buf); return -1; }
        ULONG nsyms = 0, zrun = 0;
        ULONG freq[260]; wb_memset(freq, 0, sizeof(freq));
        for (ULONG i = 0; i < rlen; i++) {
            UBYTE sq = unseq_to_seq[L[i]];
            int idx = 0;
            while (mtf[idx] != sq) idx++;
            if (idx == 0) { zrun++; continue; }
            if (zrun > 0) {
                while (zrun > 0) {
                    zrun--;
                    UWORD rs = (UWORD)(zrun & 1U);
                    syms[nsyms++] = rs; freq[rs]++;
                    zrun >>= 1;
                }
            }
            for (int k = idx; k > 0; k--) mtf[k] = mtf[k - 1];
            mtf[0] = sq;
            UWORD s = (UWORD)(idx + 1);
            syms[nsyms++] = s; freq[s]++;
        }
        if (zrun > 0) {
            while (zrun > 0) {
                zrun--;
                UWORD rs = (UWORD)(zrun & 1U);
                syms[nsyms++] = rs; freq[rs]++;
                zrun >>= 1;
            }
        }
        syms[nsyms++] = (UWORD)eob; freq[eob]++;
        wb_free(L);

        UBYTE lens[260]; bz2_build_code_lens(freq, alpha, lens);
        ULONG codes[260]; wb_memset(codes, 0, sizeof(codes));
        int next_code = 0;
        for (int bl = 1; bl <= 20; bl++) {
            for (int s = 0; s < alpha; s++) {
                if (lens[s] == bl) codes[s] = (ULONG)next_code++;
            }
            next_code <<= 1;
        }

        /* Emit block header */
        bz2_put_bits(&bw, 0x314159U, 24);
        bz2_put_bits(&bw, 0x265359U, 24);
        bz2_put_bits(&bw, blk_crc, 32);
        bz2_put_bits(&bw, 0, 1); /* not randomised */
        bz2_put_bits(&bw, orig_ptr, 24);
        ULONG in16 = 0;
        for (int i = 0; i < 16; i++)
            for (int j = 0; j < 16; j++)
                if (in_use[i * 16 + j]) { in16 |= (1U << (15 - i)); break; }
        bz2_put_bits(&bw, in16, 16);
        for (int i = 0; i < 16; i++) {
            if (in16 & (1U << (15 - i))) {
                ULONG m = 0;
                for (int j = 0; j < 16; j++) if (in_use[i * 16 + j]) m |= (1U << (15 - j));
                bz2_put_bits(&bw, m, 16);
            }
        }
        ULONG n_sel = (nsyms + 49U) / 50U;
        bz2_put_bits(&bw, 2, 3); /* 2 identical groups (minimum legal BZip2) */
        bz2_put_bits(&bw, n_sel, 15);
        for (ULONG s = 0; s < n_sel; s++) bz2_put_bits(&bw, 0, 1); /* selector MTF=0 -> group 0 */
        for (int g = 0; g < 2; g++) {
            int curr = lens[0];
            bz2_put_bits(&bw, (ULONG)curr, 5);
            for (int s = 0; s < alpha; s++) {
                while (curr < lens[s]) { bz2_put_bits(&bw, 2, 2); curr++; } /* 10 */
                while (curr > lens[s]) { bz2_put_bits(&bw, 3, 2); curr--; } /* 11 */
                bz2_put_bits(&bw, 0, 1);
            }
        }
        for (ULONG i = 0; i < nsyms; i++) {
            UWORD s = syms[i];
            bz2_put_bits(&bw, codes[s], lens[s]);
        }
        wb_free(syms);
        pos += chunk;
    }
    bz2_put_bits(&bw, 0x177245U, 24);
    bz2_put_bits(&bw, 0x385090U, 24);
    bz2_put_bits(&bw, comb_crc, 32);
    if (bw.bitcnt > 0) {
        UBYTE b = (UBYTE)(bw.bitbuf << (8 - bw.bitcnt));
        zbuf_put(&bw.buf, &bw.len, &bw.cap, &b, 1);
    }
    *out_buf = bw.buf; *out_len = bw.len;
    return 0;
}

/* ==================== 6. Clean-Room XZ Decoder & Encoder (reuses sz_decompress_lzma2) ==================== */
static uint64_t xz_vint(const UBYTE *d, ULONG len, ULONG *p) {
    uint64_t v = 0;
    for (int i = 0; i < 9 && *p < len; i++) {
        UBYTE b = d[(*p)++];
        v |= ((uint64_t)(b & 0x7FU)) << (7 * i);
        if ((b & 0x80U) == 0) return v;
    }
    return v;
}

static void xz_put_vint(UBYTE **pb, ULONG *pl, ULONG *pc, uint64_t v) {
    do {
        UBYTE b = (UBYTE)(v & 0x7FU);
        v >>= 7;
        if (v) b |= 0x80U;
        zbuf_put(pb, pl, pc, &b, 1);
    } while (v);
}

int dt_xz_decompress(const UBYTE *d, ULONG len, UBYTE **out_buf, ULONG *out_len) {
    if (!d || len < 32 || !out_buf || !out_len) return -1;
    if (d[0] != 0xFD || d[1] != '7' || d[2] != 'z' || d[3] != 'X' || d[4] != 'Z' || d[5] != 0x00) return -1;
    UBYTE check_type = d[7] & 0x0FU;
    static const ULONG check_sz_lut[16] = {0,4,4,4,8,8,8,16,16,16,32,32,32,64,64,64};
    ULONG check_sz = check_sz_lut[check_type];

    ULONG p = 12;
    UBYTE *out = NULL; ULONG olen = 0, ocap = 0;
    ULONG max_out = 8U * 1024U * 1024U;
    while (p < len) {
        UBYTE bh0 = d[p];
        if (bh0 == 0) break; /* Index indicator */
        ULONG bh_sz = ((ULONG)bh0 + 1U) * 4U;
        if (p + bh_sz > len) { if (out) wb_free(out); return -1; }
        ULONG bp = p + 1;
        UBYTE bflags = d[bp++];
        int nfilters = (bflags & 3U) + 1;
        uint64_t comp_sz = 0, uncomp_sz = 0;
        if (bflags & 0x40U) comp_sz = xz_vint(d, p + bh_sz - 4, &bp);
        if (bflags & 0x80U) uncomp_sz = xz_vint(d, p + bh_sz - 4, &bp);
        int have_lzma2 = 0;
        UBYTE lzma2_prop = 0x16;
        for (int f = 0; f < nfilters; f++) {
            uint64_t fid = xz_vint(d, p + bh_sz - 4, &bp);
            ULONG plen = (ULONG)xz_vint(d, p + bh_sz - 4, &bp);
            if (fid == 0x21U && plen >= 1 && bp < p + bh_sz - 4) {
                have_lzma2 = 1;
                lzma2_prop = d[bp];
            }
            bp += plen;
        }
        if (!have_lzma2) { if (out) wb_free(out); return -1; }
        p += bh_sz;

        /* Determine compressed payload length if not stored in header */
        ULONG avail = (p < len) ? (len - p) : 0;
        ULONG csz = (ULONG)comp_sz;
        if (csz == 0) {
            /* Scan from stream end footer backwards over Index to find exact end of blocks */
            ULONG foot_off = len - 12;
            ULONG idx_sz = (wb_le32(d + foot_off + 4) + 1U) * 4U;
            if (foot_off >= idx_sz && foot_off - idx_sz >= p + check_sz) {
                csz = foot_off - idx_sz - check_sz - p;
            } else {
                csz = avail;
            }
        }
        if (uncomp_sz == 0) {
            /* Try reading uncompressed size from Index if single-block */
            ULONG foot_off = len - 12;
            ULONG idx_sz = (wb_le32(d + foot_off + 4) + 1U) * 4U;
            if (foot_off >= idx_sz) {
                ULONG ip = foot_off - idx_sz;
                if (d[ip++] == 0) {
                    uint64_t nrec = xz_vint(d, foot_off, &ip);
                    if (nrec == 1) {
                        (void)xz_vint(d, foot_off, &ip);
                        uncomp_sz = xz_vint(d, foot_off, &ip);
                    }
                }
            }
        }
        if (uncomp_sz == 0 || uncomp_sz > max_out) {
            if (out) wb_free(out);
            return -1;
        }
        UBYTE *blk = (UBYTE *)wb_malloc((ULONG)uncomp_sz);
        if (!blk) { if (out) wb_free(out); return -1; }
        if (sz_decompress_lzma2(d + p, csz > avail ? avail : csz, &lzma2_prop, 1, blk, (ULONG)uncomp_sz) != 0) {
            wb_free(blk); if (out) wb_free(out); return -1;
        }
        zbuf_put(&out, &olen, &ocap, blk, (ULONG)uncomp_sz);
        wb_free(blk);
        p += csz;
        while ((p & 3U) != 0 && p < len) p++;
        p += check_sz;
    }
    if (!out) { out = (UBYTE *)wb_zalloc(1); olen = 0; }
    *out_buf = out; *out_len = olen;
    return 0;
}

static int xz_walk(const UBYTE *d, ULONG len, const char *hint, dt_object_t *out, const char *dest_dir, int *extracted) {
    UBYTE *ub = NULL; ULONG ulen = 0;
    if (dt_xz_decompress(d, len, &ub, &ulen) != 0) return -1;
    BOOL is_tar = (ulen >= 512 && wb_memcmp(ub + 257, "ustar", 5) == 0);
    int rc = 0;
    if (is_tar) {
        rc = tar_walk(ub, ulen, out, dest_dir, extracted);
        if (out && rc == 0) wb_strcpy(out->arc_format, "tar.xz");
    } else {
        char fname[128] = "file.out";
        if (hint && hint[0]) {
            const char *bn = hint;
            for (const char *s = bn; *s; s++) if (*s == '/' || *s == ':' || *s == '\\') bn = s + 1;
            wb_strncpy(fname, bn, sizeof(fname) - 1); fname[sizeof(fname) - 1] = 0;
            size_t fl = wb_strlen(fname);
            if (fl > 3 && wb_stricmp(fname + fl - 3, ".xz") == 0) fname[fl - 3] = 0;
        }
        int cap = 0;
        if (out) {
            arc_add_entry(out, &cap, fname, ulen, len, 0x21, FALSE, dt_crc32(ub, ulen), 0);
            out->dt_GroupID = GID_ARCHIVE;
            wb_strcpy(out->arc_format, "xz");
        }
        if (dest_dir) {
            arc_mkdir_one(dest_dir);
            if (arc_write_entry(dest_dir, fname, FALSE, ub, ulen) == 0 && extracted) *extracted = 1;
        }
    }
    wb_free(ub);
    return rc;
}

int dt_decode_xz(const UBYTE *d, ULONG len, dt_object_t *out) {
    return xz_walk(d, len, out ? out->dt_Name : NULL, out, NULL, NULL);
}

static int xz_create_mem(const UBYTE *in, ULONG in_len, UBYTE **out_buf, ULONG *out_len) {
    UBYTE *out = NULL; ULONG olen = 0, ocap = 0;
    /* Stream Header */
    UBYTE sh[12] = { 0xFD, '7', 'z', 'X', 'Z', 0x00, 0x00, 0x01, 0,0,0,0 };
    wb_wle32(sh + 8, dt_crc32(sh + 6, 2));
    zbuf_put(&out, &olen, &ocap, sh, 12);

    /* Block Header (12 bytes total: hdr_sz=2 -> 12 bytes, 1 filter = LZMA2 prop 0x00) */
    UBYTE bh[12] = { 0x02, 0x00, 0x21, 0x01, 0x00, 0x00, 0x00, 0x00, 0,0,0,0 };
    wb_wle32(bh + 8, dt_crc32(bh, 8));
    zbuf_put(&out, &olen, &ocap, bh, 12);

    ULONG comp_start = olen;
    ULONG pos = 0;
    int first = 1;
    while (pos < in_len) {
        ULONG chunk = in_len - pos;
        if (chunk > 65536U) chunk = 65536U;
        UBYTE chdr[3] = { (UBYTE)(first ? 0x01 : 0x02), (UBYTE)((chunk - 1U) >> 8), (UBYTE)((chunk - 1U) & 0xFFU) };
        zbuf_put(&out, &olen, &ocap, chdr, 3);
        zbuf_put(&out, &olen, &ocap, in + pos, chunk);
        pos += chunk; first = 0;
    }
    UBYTE eos = 0x00;
    zbuf_put(&out, &olen, &ocap, &eos, 1);
    ULONG unpadded_blk = 12U + (olen - comp_start) + 4U;
    while ((olen - comp_start) & 3U) { UBYTE z = 0; zbuf_put(&out, &olen, &ocap, &z, 1); }
    UBYTE cbuf[4]; wb_wle32(cbuf, dt_crc32(in ? in : (const UBYTE *)"", in_len));
    zbuf_put(&out, &olen, &ocap, cbuf, 4);

    /* Index */
    ULONG idx_start = olen;
    UBYTE idx0 = 0x00;
    zbuf_put(&out, &olen, &ocap, &idx0, 1);
    xz_put_vint(&out, &olen, &ocap, 1);
    xz_put_vint(&out, &olen, &ocap, unpadded_blk);
    xz_put_vint(&out, &olen, &ocap, in_len);
    while ((olen - idx_start) & 3U) { UBYTE z = 0; zbuf_put(&out, &olen, &ocap, &z, 1); }
    ULONG idx_crc = dt_crc32(out + idx_start, olen - idx_start);
    wb_wle32(cbuf, idx_crc);
    zbuf_put(&out, &olen, &ocap, cbuf, 4);
    ULONG idx_total = olen - idx_start;

    /* Stream Footer */
    UBYTE sf[12];
    wb_wle32(sf + 4, (idx_total / 4U) - 1U);
    sf[8] = 0x00; sf[9] = 0x01; sf[10] = 'Y'; sf[11] = 'Z';
    wb_wle32(sf + 0, dt_crc32(sf + 4, 6));
    zbuf_put(&out, &olen, &ocap, sf, 12);

    *out_buf = out; *out_len = olen;
    return 0;
}

/* ==================== 7. Clean-Room RAR4 (Store) & RAR5 (Store + LZ/Huffman) ==================== */
static uint64_t rar5_vint(const UBYTE *d, ULONG len, ULONG *p) {
    uint64_t v = 0;
    for (int i = 0; i < 10 && *p < len; i++) {
        UBYTE b = d[(*p)++];
        v |= ((uint64_t)(b & 0x7FU)) << (7 * i);
        if ((b & 0x80U) == 0) return v;
    }
    return v;
}

static void rar5_put_vint(UBYTE **pb, ULONG *pl, ULONG *pc, uint64_t v) {
    do {
        UBYTE b = (UBYTE)(v & 0x7FU);
        v >>= 7;
        if (v) b |= 0x80U;
        zbuf_put(pb, pl, pc, &b, 1);
    } while (v);
}

static int rar4_walk(const UBYTE *d, ULONG len, dt_object_t *out, const char *dest_dir, int *extracted) {
    ULONG p = 7;
    int cap = 0, seen = 0;
    if (extracted) *extracted = 0;
    if (dest_dir && dest_dir[0]) arc_mkdir_one(dest_dir);
    while (p + 7 <= len) {
        UBYTE htype = d[p + 2];
        UWORD hflags = wb_le16(d + p + 3);
        UWORD hsz = wb_le16(d + p + 5);
        if (hsz < 7 || p + hsz > len) break;
        ULONG add_sz = (hflags & 0x8000U) ? wb_le32(d + p + 7) : 0;
        if (htype == 0x74 && hsz >= 32) { /* File header */
            ULONG pack_sz = wb_le32(d + p + 7);
            ULONG unp_sz  = wb_le32(d + p + 11);
            ULONG crc     = wb_le32(d + p + 16);
            UBYTE method  = d[p + 25];
            UWORD nlen    = wb_le16(d + p + 26);
            ULONG attr    = wb_le32(d + p + 28);
            BOOL is_dir   = (attr & 0x10U) != 0;
            char name[128];
            ULONG cn = nlen < 127 ? nlen : 127;
            if (p + 32 + cn <= p + hsz) wb_memcpy(name, d + p + 32, cn);
            else cn = 0;
            name[cn] = 0;
            ULONG doff = p + hsz;
            if (doff + pack_sz > len) break;
            if (out) arc_add_entry(out, &cap, name, unp_sz, pack_sz, method, is_dir, crc, doff);
            if (dest_dir) {
                if (is_dir) arc_write_entry(dest_dir, name, TRUE, NULL, 0);
                else if (method == 0x30) { /* Store */
                    if (arc_write_entry(dest_dir, name, FALSE, d + doff, pack_sz) == 0 && extracted) (*extracted)++;
                }
            }
            seen++;
            p = doff + pack_sz;
            continue;
        }
        if (htype == 0x7B) break; /* EndArc */
        p += hsz + add_sz;
    }
    if (seen == 0) return -1;
    if (out) { out->dt_GroupID = GID_ARCHIVE; wb_strcpy(out->arc_format, "rar"); }
    return 0;
}

static int rar5_walk(const UBYTE *d, ULONG len, dt_object_t *out, const char *dest_dir, int *extracted) {
    ULONG p = 8;
    int cap = 0, seen = 0;
    if (extracted) *extracted = 0;
    if (dest_dir && dest_dir[0]) arc_mkdir_one(dest_dir);
    while (p + 6 <= len) {
        ULONG hp = p + 4; /* skip header CRC32 */
        ULONG hsz = (ULONG)rar5_vint(d, len, &hp);
        ULONG h_end = hp + hsz;
        if (h_end > len) break;
        uint64_t htype = rar5_vint(d, h_end, &hp);
        uint64_t hflags = rar5_vint(d, h_end, &hp);
        if (hflags & 0x01U) (void)rar5_vint(d, h_end, &hp); /* extra area size */
        uint64_t data_sz = (hflags & 0x02U) ? rar5_vint(d, h_end, &hp) : 0;
        if (htype == 5) break; /* ENDARC */
        if (htype == 2) { /* FILE */
            uint64_t fflags = rar5_vint(d, h_end, &hp);
            uint64_t unp_sz = rar5_vint(d, h_end, &hp);
            (void)rar5_vint(d, h_end, &hp); /* attr */
            if (fflags & 0x02U) hp += 4; /* mtime */
            ULONG crc = 0;
            if (fflags & 0x04U && hp + 4 <= h_end) { crc = wb_le32(d + hp); hp += 4; }
            uint64_t comp_info = rar5_vint(d, h_end, &hp);
            UWORD method = (UWORD)((comp_info >> 7) & 7U);
            (void)rar5_vint(d, h_end, &hp); /* host OS */
            ULONG nlen = (ULONG)rar5_vint(d, h_end, &hp);
            char name[128];
            ULONG cn = nlen < 127 ? nlen : 127;
            if (hp + cn <= h_end) wb_memcpy(name, d + hp, cn);
            else cn = 0;
            name[cn] = 0;
            BOOL is_dir = (fflags & 0x01U) != 0;
            ULONG doff = h_end;
            if (doff + data_sz > len) break;
            if (out) arc_add_entry(out, &cap, name, (ULONG)unp_sz, (ULONG)data_sz, method, is_dir, crc, doff);
            if (dest_dir) {
                if (is_dir) arc_write_entry(dest_dir, name, TRUE, NULL, 0);
                else if (method == 0) {
                    if (arc_write_entry(dest_dir, name, FALSE, d + doff, (ULONG)data_sz) == 0 && extracted) (*extracted)++;
                }
            }
            seen++;
        }
        p = h_end + (ULONG)data_sz;
    }
    if (seen == 0) return -1;
    if (out) { out->dt_GroupID = GID_ARCHIVE; wb_strcpy(out->arc_format, "rar"); }
    return 0;
}

static int rar_walk(const UBYTE *d, ULONG len, dt_object_t *out, const char *dest_dir, int *extracted) {
    if (!d || len < 14) return -1;
    if (wb_memcmp(d, "Rar!\x1A\x07\x01\x00", 8) == 0) return rar5_walk(d, len, out, dest_dir, extracted);
    if (wb_memcmp(d, "Rar!\x1A\x07\x00", 7) == 0) return rar4_walk(d, len, out, dest_dir, extracted);
    return -1;
}

int dt_decode_rar(const UBYTE *d, ULONG len, dt_object_t *out) {
    return rar_walk(d, len, out, NULL, NULL);
}

/* ==================== 8. Clean-Room Archive Writers (TAR / GZIP / LHA / 7z / RAR5) ==================== */
static int tar_create_mem(const dt_pack_item_t *items, int count, UBYTE **out_buf, ULONG *out_len) {
    UBYTE *out = NULL; ULONG olen = 0, ocap = 0;
    for (int i = 0; i < count; i++) {
        if (!items[i].name || !items[i].name[0]) continue;
        UBYTE hdr[512]; wb_memset(hdr, 0, sizeof(hdr));
        wb_strncpy((char *)hdr, items[i].name, 99);
        wb_snprintf((char *)hdr + 100, 8, "%07o", items[i].is_dir ? 0755 : 0644);
        wb_snprintf((char *)hdr + 108, 8, "%07o", 0);
        wb_snprintf((char *)hdr + 116, 8, "%07o", 0);
        ULONG sz = items[i].is_dir ? 0 : items[i].len;
        wb_snprintf((char *)hdr + 124, 12, "%011lo", (unsigned long)sz);
        wb_snprintf((char *)hdr + 136, 12, "%011o", 0);
        wb_memset(hdr + 148, ' ', 8);
        hdr[156] = items[i].is_dir ? '5' : '0';
        wb_memcpy(hdr + 257, "ustar", 6);
        hdr[263] = '0'; hdr[264] = '0';
        ULONG sum = 0;
        for (int k = 0; k < 512; k++) sum += hdr[k];
        wb_snprintf((char *)hdr + 148, 8, "%06o", (unsigned)sum);
        hdr[154] = 0; hdr[155] = ' ';
        zbuf_put(&out, &olen, &ocap, hdr, 512);
        if (sz > 0 && items[i].data) {
            zbuf_put(&out, &olen, &ocap, items[i].data, sz);
            ULONG pad = (512U - (sz & 511U)) & 511U;
            if (pad) {
                UBYTE z[512]; wb_memset(z, 0, pad);
                zbuf_put(&out, &olen, &ocap, z, pad);
            }
        }
    }
    UBYTE zend[1024]; wb_memset(zend, 0, sizeof(zend));
    zbuf_put(&out, &olen, &ocap, zend, 1024);
    *out_buf = out; *out_len = olen;
    return 0;
}

static int gzip_create_mem(const UBYTE *in, ULONG in_len, const char *orig_name, UBYTE **out_buf, ULONG *out_len) {
    UBYTE *out = NULL; ULONG olen = 0, ocap = 0;
    UBYTE hdr[10] = { 0x1F, 0x8B, 8, orig_name && orig_name[0] ? 0x08 : 0, 0,0,0,0, 0, 0xFF };
    zbuf_put(&out, &olen, &ocap, hdr, 10);
    if (orig_name && orig_name[0]) zbuf_put(&out, &olen, &ocap, orig_name, (ULONG)wb_strlen(orig_name) + 1U);
    UBYTE *comp = NULL; ULONG clen = 0;
    if (dt_deflate_raw(in ? in : (const UBYTE *)"", in_len, &comp, &clen) != 0) { wb_free(out); return -1; }
    zbuf_put(&out, &olen, &ocap, comp, clen);
    wb_free(comp);
    UBYTE tr[8];
    wb_wle32(tr + 0, dt_crc32(in ? in : (const UBYTE *)"", in_len));
    wb_wle32(tr + 4, in_len);
    zbuf_put(&out, &olen, &ocap, tr, 8);
    *out_buf = out; *out_len = olen;
    return 0;
}

static UWORD lha_crc16(const UBYTE *d, ULONG len) {
    UWORD crc = 0;
    for (ULONG i = 0; i < len; i++) {
        crc ^= d[i];
        for (int b = 0; b < 8; b++) crc = (crc & 1U) ? (UWORD)((crc >> 1) ^ 0xA001U) : (UWORD)(crc >> 1);
    }
    return crc;
}

static int lha_create_mem(const dt_pack_item_t *items, int count, UBYTE **out_buf, ULONG *out_len) {
    UBYTE *out = NULL; ULONG olen = 0, ocap = 0;
    for (int i = 0; i < count; i++) {
        if (items[i].is_dir || !items[i].name || !items[i].name[0]) continue;
        ULONG nlen = (ULONG)wb_strlen(items[i].name);
        if (nlen > 120) nlen = 120;
        ULONG flen = items[i].len;
        const UBYTE *src = items[i].data ? items[i].data : (const UBYTE *)"";
        UBYTE hdr[160]; wb_memset(hdr, 0, sizeof(hdr));
        ULONG hsz = 22U + nlen; /* level 0 header excluding first 2 bytes */
        hdr[0] = (UBYTE)hsz;
        wb_memcpy(hdr + 2, "-lh0-", 5);
        wb_wle32(hdr + 7, flen);
        wb_wle32(hdr + 11, flen);
        hdr[19] = 0x20;
        hdr[20] = 0x00; /* level 0 */
        hdr[21] = (UBYTE)nlen;
        wb_memcpy(hdr + 22, items[i].name, nlen);
        wb_wle16(hdr + 22 + nlen, lha_crc16(src, flen));
        UBYTE sum = 0;
        for (ULONG k = 2; k < 2U + hsz; k++) sum = (UBYTE)(sum + hdr[k]);
        hdr[1] = sum;
        zbuf_put(&out, &olen, &ocap, hdr, 2U + hsz);
        if (flen) zbuf_put(&out, &olen, &ocap, src, flen);
    }
    UBYTE z = 0; zbuf_put(&out, &olen, &ocap, &z, 1);
    *out_buf = out; *out_len = olen;
    return 0;
}

static void sz_put_u64(UBYTE **pb, ULONG *pl, ULONG *pc, uint64_t val) {
    if (val < 0x80ULL) { UBYTE b = (UBYTE)val; zbuf_put(pb, pl, pc, &b, 1); return; }
    int extra = 1;
    while (extra < 8 && (val >= (1ULL << (7 * (extra + 1))))) extra++;
    UBYTE first = (UBYTE)(((0xFFU << (8 - extra)) & 0xFFU) | (UBYTE)((val >> (8 * extra)) & ((1U << (7 - extra)) - 1U)));
    zbuf_put(pb, pl, pc, &first, 1);
    for (int i = 0; i < extra; i++) {
        UBYTE b = (UBYTE)((val >> (8 * i)) & 0xFFU);
        zbuf_put(pb, pl, pc, &b, 1);
    }
}

static int sz_create_mem(const dt_pack_item_t *items, int count, UBYTE **out_buf, ULONG *out_len) {
    UBYTE *pay = NULL; ULONG plen = 0, pcap = 0;
    int nfiles = 0, nnonempty = 0;
    for (int i = 0; i < count; i++) {
        if (!items[i].name || !items[i].name[0]) continue;
        nfiles++;
        if (!items[i].is_dir && items[i].len > 0) {
            nnonempty++;
            zbuf_put(&pay, &plen, &pcap, items[i].data, items[i].len);
        }
    }
    if (nfiles == 0) { if (pay) wb_free(pay); return -1; }

    /* Build uncompressed 7z NextHeader (kHeader) */
    UBYTE *nh = NULL; ULONG nhlen = 0, nhcap = 0;
    UBYTE b;
    b = 0x01; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kHeader */
    if (nnonempty > 0) {
        b = 0x04; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kMainStreamsInfo */
        b = 0x06; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kPackInfo */
        sz_put_u64(&nh, &nhlen, &nhcap, 0);
        sz_put_u64(&nh, &nhlen, &nhcap, 1);
        b = 0x09; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kSize */
        sz_put_u64(&nh, &nhlen, &nhcap, plen);
        b = 0x00; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kEnd */

        b = 0x07; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kUnPackInfo */
        b = 0x0B; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kFolder */
        sz_put_u64(&nh, &nhlen, &nhcap, 1);
        b = 0x00; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* external=0 */
        sz_put_u64(&nh, &nhlen, &nhcap, 1); /* 1 coder */
        b = 0x01; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* id_len=1 */
        b = 0x00; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* Copy coder */
        b = 0x0C; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kCodersUnPackSize */
        sz_put_u64(&nh, &nhlen, &nhcap, plen);
        b = 0x00; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kEnd */

        b = 0x08; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kSubStreamsInfo */
        b = 0x0D; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kNumUnPackStream */
        sz_put_u64(&nh, &nhlen, &nhcap, (uint64_t)nnonempty);
        if (nnonempty > 1) {
            b = 0x09; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kSize */
            int seen = 0;
            for (int i = 0; i < count; i++) {
                if (!items[i].name || !items[i].name[0] || items[i].is_dir || items[i].len == 0) continue;
                if (++seen < nnonempty) sz_put_u64(&nh, &nhlen, &nhcap, items[i].len);
            }
        }
        b = 0x00; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kEnd */
        b = 0x00; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kEnd StreamsInfo */
    }
    b = 0x05; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kFilesInfo */
    sz_put_u64(&nh, &nhlen, &nhcap, (uint64_t)nfiles);
    if (nnonempty < nfiles) {
        b = 0x0E; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kEmptyStream */
        ULONG bsz = (ULONG)((nfiles + 7) / 8);
        sz_put_u64(&nh, &nhlen, &nhcap, bsz);
        UBYTE *bm = (UBYTE *)wb_zalloc(bsz);
        int fi = 0;
        for (int i = 0; i < count; i++) {
            if (!items[i].name || !items[i].name[0]) continue;
            if (items[i].is_dir || items[i].len == 0) bm[fi >> 3] |= (UBYTE)(0x80U >> (fi & 7));
            fi++;
        }
        zbuf_put(&nh, &nhlen, &nhcap, bm, bsz);
        wb_free(bm);
    }
    /* kName UTF-16LE */
    UBYTE *names = NULL; ULONG namelen = 0, namecap = 0;
    b = 0x00; zbuf_put(&names, &namelen, &namecap, &b, 1); /* external=0 */
    for (int i = 0; i < count; i++) {
        if (!items[i].name || !items[i].name[0]) continue;
        for (const char *s = items[i].name; *s; s++) {
            UBYTE u16[2] = { (UBYTE)(*s), 0 };
            zbuf_put(&names, &namelen, &namecap, u16, 2);
        }
        UBYTE nul[2] = { 0, 0 };
        zbuf_put(&names, &namelen, &namecap, nul, 2);
    }
    b = 0x11; zbuf_put(&nh, &nhlen, &nhcap, &b, 1);
    sz_put_u64(&nh, &nhlen, &nhcap, namelen);
    zbuf_put(&nh, &nhlen, &nhcap, names, namelen);
    wb_free(names);
    b = 0x00; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kEnd FilesInfo */
    b = 0x00; zbuf_put(&nh, &nhlen, &nhcap, &b, 1); /* kEnd Header */

    ULONG nh_crc = dt_crc32(nh, nhlen);
    UBYTE hdr[32]; wb_memset(hdr, 0, sizeof(hdr));
    hdr[0] = '7'; hdr[1] = 'z'; hdr[2] = 0xBC; hdr[3] = 0xAF; hdr[4] = 0x27; hdr[5] = 0x1C;
    hdr[6] = 0x00; hdr[7] = 0x04;
    wb_wle32(hdr + 12, plen);      /* nextHeaderOffset */
    wb_wle32(hdr + 20, nhlen);     /* nextHeaderSize */
    wb_wle32(hdr + 28, nh_crc);    /* nextHeaderCRC */
    wb_wle32(hdr + 8, dt_crc32(hdr + 12, 20)); /* startHeaderCRC */

    UBYTE *out = NULL; ULONG olen = 0, ocap = 0;
    zbuf_put(&out, &olen, &ocap, hdr, 32);
    if (plen) zbuf_put(&out, &olen, &ocap, pay, plen);
    zbuf_put(&out, &olen, &ocap, nh, nhlen);
    if (pay) wb_free(pay);
    wb_free(nh);
    *out_buf = out; *out_len = olen;
    return 0;
}

static void rar5_emit_hdr(UBYTE **out, ULONG *olen, ULONG *ocap, const UBYTE *body, ULONG blen) {
    UBYTE *sz_enc = NULL; ULONG szlen = 0, szcap = 0;
    rar5_put_vint(&sz_enc, &szlen, &szcap, blen);
    ULONG crc = 0xFFFFFFFFU;
    for (ULONG i = 0; i < szlen; i++) {
        crc ^= sz_enc[i];
        for (int b = 0; b < 8; b++) crc = (crc & 1U) ? ((crc >> 1) ^ 0xEDB88320U) : (crc >> 1);
    }
    for (ULONG i = 0; i < blen; i++) {
        crc ^= body[i];
        for (int b = 0; b < 8; b++) crc = (crc & 1U) ? ((crc >> 1) ^ 0xEDB88320U) : (crc >> 1);
    }
    crc = ~crc;
    UBYTE cbuf[4]; wb_wle32(cbuf, crc);
    zbuf_put(out, olen, ocap, cbuf, 4);
    zbuf_put(out, olen, ocap, sz_enc, szlen);
    zbuf_put(out, olen, ocap, body, blen);
    wb_free(sz_enc);
}

static int rar5_create_mem(const dt_pack_item_t *items, int count, UBYTE **out_buf, ULONG *out_len) {
    UBYTE *out = NULL; ULONG olen = 0, ocap = 0;
    static const UBYTE sig[8] = { 'R','a','r','!',0x1A,0x07,0x01,0x00 };
    zbuf_put(&out, &olen, &ocap, sig, 8);
    /* Main archive header (type=1, flags=0, arc_flags=0) */
    UBYTE mh[3] = { 1, 0, 0 };
    rar5_emit_hdr(&out, &olen, &ocap, mh, 3);
    for (int i = 0; i < count; i++) {
        if (!items[i].name || !items[i].name[0]) continue;
        UBYTE *body = NULL; ULONG blen = 0, bcap = 0;
        BOOL is_dir = items[i].is_dir;
        ULONG flen = is_dir ? 0 : items[i].len;
        const UBYTE *src = items[i].data ? items[i].data : (const UBYTE *)"";
        ULONG crc = is_dir ? 0 : dt_crc32(src, flen);
        ULONG nlen = (ULONG)wb_strlen(items[i].name);
        rar5_put_vint(&body, &blen, &bcap, 2); /* HEAD_FILE */
        rar5_put_vint(&body, &blen, &bcap, is_dir ? 0x00 : 0x02); /* hflags: data area present */
        if (!is_dir) rar5_put_vint(&body, &blen, &bcap, flen);
        rar5_put_vint(&body, &blen, &bcap, is_dir ? 0x01 : 0x04); /* fflags: dir or CRC32 */
        rar5_put_vint(&body, &blen, &bcap, flen); /* unpacked size */
        rar5_put_vint(&body, &blen, &bcap, is_dir ? 0x10 : 0x20); /* attributes */
        if (!is_dir) { UBYTE cb[4]; wb_wle32(cb, crc); zbuf_put(&body, &blen, &bcap, cb, 4); }
        rar5_put_vint(&body, &blen, &bcap, 0); /* comp_info: method 0 (Store) */
        rar5_put_vint(&body, &blen, &bcap, 0); /* host OS: Windows/generic */
        rar5_put_vint(&body, &blen, &bcap, nlen);
        zbuf_put(&body, &blen, &bcap, items[i].name, nlen);
        rar5_emit_hdr(&out, &olen, &ocap, body, blen);
        wb_free(body);
        if (!is_dir && flen) zbuf_put(&out, &olen, &ocap, src, flen);
    }
    /* End of archive header (type=5, flags=0, endarc_flags=0) */
    UBYTE eh[3] = { 5, 0, 0 };
    rar5_emit_hdr(&out, &olen, &ocap, eh, 3);
    *out_buf = out; *out_len = olen;
    return 0;
}

int dt_archive_create(const char *format, const dt_pack_item_t *items, int count,
                      UBYTE **out_buf, ULONG *out_len) {
    if (!format || !items || count <= 0 || !out_buf || !out_len) return -1;
    if (wb_stricmp(format, "zip") == 0)
        return zip_create_mem_items(items, count, out_buf, out_len);
    if (wb_stricmp(format, "tar") == 0)
        return tar_create_mem(items, count, out_buf, out_len);
    if (wb_stricmp(format, "gz") == 0 || wb_stricmp(format, "gzip") == 0 || wb_stricmp(format, "adz") == 0)
        return gzip_create_mem(items[0].data, items[0].len, items[0].name, out_buf, out_len);
    if (wb_stricmp(format, "tar.gz") == 0 || wb_stricmp(format, "tgz") == 0) {
        UBYTE *tb = NULL; ULONG tl = 0;
        if (tar_create_mem(items, count, &tb, &tl) != 0) return -1;
        int rc = gzip_create_mem(tb, tl, "archive.tar", out_buf, out_len);
        wb_free(tb); return rc;
    }
    if (wb_stricmp(format, "lha") == 0 || wb_stricmp(format, "lhz") == 0)
        return lha_create_mem(items, count, out_buf, out_len);
    if (wb_stricmp(format, "7z") == 0 || wb_stricmp(format, "7zip") == 0)
        return sz_create_mem(items, count, out_buf, out_len);
    if (wb_stricmp(format, "rar") == 0)
        return rar5_create_mem(items, count, out_buf, out_len);
    if (wb_stricmp(format, "bz2") == 0 || wb_stricmp(format, "bzip2") == 0)
        return bzip2_create_mem(items[0].data, items[0].len, out_buf, out_len);
    if (wb_stricmp(format, "tar.bz2") == 0 || wb_stricmp(format, "tbz2") == 0) {
        UBYTE *tb = NULL; ULONG tl = 0;
        if (tar_create_mem(items, count, &tb, &tl) != 0) return -1;
        int rc = bzip2_create_mem(tb, tl, out_buf, out_len);
        wb_free(tb); return rc;
    }
    if (wb_stricmp(format, "xz") == 0)
        return xz_create_mem(items[0].data, items[0].len, out_buf, out_len);
    if (wb_stricmp(format, "tar.xz") == 0 || wb_stricmp(format, "txz") == 0) {
        UBYTE *tb = NULL; ULONG tl = 0;
        if (tar_create_mem(items, count, &tb, &tl) != 0) return -1;
        int rc = xz_create_mem(tb, tl, out_buf, out_len);
        wb_free(tb); return rc;
    }
    return -1;
}

/* ==================== 9. Single-Entry In-Memory Reader & Unified Extraction ==================== */
static BOOL arc_name_eq(const char *a, const char *b) {
    char na[128], nb[128];
    if (!arc_sanitize_rel(a, na, sizeof(na)) || !arc_sanitize_rel(b, nb, sizeof(nb))) return FALSE;
    size_t la = wb_strlen(na), lb = wb_strlen(nb);
    if (la > 0 && na[la - 1] == '/') na[--la] = 0;
    if (lb > 0 && nb[lb - 1] == '/') nb[--lb] = 0;
    return wb_stricmp(na, nb) == 0;
}

static int tar_read_entry_mem(const UBYTE *d, ULONG len, const char *want, UBYTE **out_buf, ULONG *out_len) {
    ULONG p = 0;
    while (p + 512 <= len) {
        BOOL all_zero = TRUE;
        for (int i = 0; i < 512; i++) if (d[p + i]) { all_zero = FALSE; break; }
        if (all_zero) break;
        char name[128]; wb_memset(name, 0, sizeof(name));
        if (d[p + 345]) {
            char pfx[156], nm[101], full[260];
            wb_memcpy(pfx, d + p + 345, 155); pfx[155] = 0;
            wb_memcpy(nm, d + p, 100); nm[100] = 0;
            wb_snprintf(full, sizeof(full), "%s/%s", pfx, nm);
            wb_strncpy(name, full, sizeof(name) - 1);
        } else {
            wb_memcpy(name, d + p, 100); name[100] = 0;
        }
        ULONG sz = tar_octal(d + p + 124, 12);
        UBYTE type = d[p + 156];
        p += 512;
        if (p + sz > len) break;
        if (!(type == 'x' || type == 'g' || type == 'L' || type == 'K') &&
            (type == '0' || type == 0) && arc_name_eq(name, want)) {
            UBYTE *b = (UBYTE *)wb_malloc(sz ? sz : 1);
            if (!b) return -1;
            if (sz) wb_memcpy(b, d + p, sz);
            *out_buf = b; *out_len = sz;
            return 0;
        }
        p += (sz + 511U) & ~511U;
    }
    return -1;
}

int dt_archive_read_entry_mem(const UBYTE *d, ULONG len, const char *fmt_hint,
                              const char *entry_name, UBYTE **out_buf, ULONG *out_len) {
    if (!d || !len || !entry_name || !out_buf || !out_len) return -1;
    /* ZIP */
    if (len >= 22 && d[0] == 'P' && d[1] == 'K') {
        long eocd = -1;
        ULONG lim = (len > 65558U) ? (len - 65558U) : 0;
        for (long i = (long)len - 22; i >= (long)lim; i--) {
            if (d[i] == 0x50 && d[i+1] == 0x4B && d[i+2] == 0x05 && d[i+3] == 0x06) { eocd = i; break; }
        }
        if (eocd < 0) return -1;
        UWORD n_ent = wb_le16(d + eocd + 10);
        ULONG p = wb_le32(d + eocd + 16);
        for (UWORD i = 0; i < n_ent && p + 46 <= len; i++) {
            if (wb_le32(d + p) != 0x02014B50U) break;
            UWORD method = wb_le16(d + p + 10);
            ULONG csz = wb_le32(d + p + 20), usz = wb_le32(d + p + 24);
            UWORD nlen = wb_le16(d + p + 28), xlen = wb_le16(d + p + 30), clen = wb_le16(d + p + 32);
            ULONG lho = wb_le32(d + p + 42);
            if (p + 46 + nlen > len) break;
            char name[128]; ULONG cn = nlen < 127 ? nlen : 127;
            wb_memcpy(name, d + p + 46, cn); name[cn] = 0;
            p += 46U + nlen + xlen + clen;
            if (!arc_name_eq(name, entry_name)) continue;
            if (lho + 30 > len || wb_le32(d + lho) != 0x04034B50U) return -1;
            ULONG doff = lho + 30U + wb_le16(d + lho + 26) + wb_le16(d + lho + 28);
            if (doff + csz > len || usz > 8U * 1024U * 1024U) return -1;
            UBYTE *ub = (UBYTE *)wb_malloc(usz ? usz : 1);
            if (!ub) return -1;
            if (method == 0) { wb_memcpy(ub, d + doff, csz); *out_buf = ub; *out_len = csz; return 0; }
            if (method == 8) {
                ULONG got = 0;
                if (dt_inflate_raw(d + doff, csz, ub, usz, &got) == 0) { *out_buf = ub; *out_len = got; return 0; }
            }
            wb_free(ub); return -1;
        }
        return -1;
    }
    /* GZIP / TAR.GZ */
    if (len >= 18 && d[0] == 0x1F && d[1] == 0x8B) {
        UBYTE *ub = NULL; ULONG ulen = 0;
        if (gzip_unpack_mem(d, len, &ub, &ulen, NULL, 0) != 0) return -1;
        if (ulen >= 512 && wb_memcmp(ub + 257, "ustar", 5) == 0) {
            int rc = tar_read_entry_mem(ub, ulen, entry_name, out_buf, out_len);
            wb_free(ub); return rc;
        }
        *out_buf = ub; *out_len = ulen; return 0;
    }
    /* BZip2 / TAR.BZ2 */
    if (len >= 14 && d[0] == 'B' && d[1] == 'Z' && d[2] == 'h') {
        UBYTE *ub = NULL; ULONG ulen = 0;
        if (dt_bzip2_decompress(d, len, &ub, &ulen) != 0) return -1;
        if (ulen >= 512 && wb_memcmp(ub + 257, "ustar", 5) == 0) {
            int rc = tar_read_entry_mem(ub, ulen, entry_name, out_buf, out_len);
            wb_free(ub); return rc;
        }
        *out_buf = ub; *out_len = ulen; return 0;
    }
    /* XZ / TAR.XZ */
    if (len >= 32 && d[0] == 0xFD && d[1] == '7' && d[2] == 'z' && d[3] == 'X' && d[4] == 'Z') {
        UBYTE *ub = NULL; ULONG ulen = 0;
        if (dt_xz_decompress(d, len, &ub, &ulen) != 0) return -1;
        if (ulen >= 512 && wb_memcmp(ub + 257, "ustar", 5) == 0) {
            int rc = tar_read_entry_mem(ub, ulen, entry_name, out_buf, out_len);
            wb_free(ub); return rc;
        }
        *out_buf = ub; *out_len = ulen; return 0;
    }
    /* TAR */
    if (len >= 512 && wb_memcmp(d + 257, "ustar", 5) == 0)
        return tar_read_entry_mem(d, len, entry_name, out_buf, out_len);
    /* LHA / LHZ */
    if (len >= 22 && d[2] == '-' && d[3] == 'l' && d[4] == 'h' && d[6] == '-') {
        dt_object_t tmp; wb_memset(&tmp, 0, sizeof(tmp));
        if (lha_walk(d, len, &tmp, NULL, NULL) == 0 && tmp.arc_entries) {
            int rc = -1;
            for (int i = 0; i < tmp.arc_count; i++) {
                const dt_arc_entry_t *e = &tmp.arc_entries[i];
                if (!arc_name_eq(e->name, entry_name)) continue;
                UBYTE *ub = (UBYTE *)wb_malloc(e->uncomp_size ? e->uncomp_size : 1);
                if (!ub) break;
                if (e->method == '0') { wb_memcpy(ub, d + e->data_offset, e->comp_size); *out_buf = ub; *out_len = e->comp_size; rc = 0; }
                else if (e->method == '5') {
                    int got = lh5_decompress(d + e->data_offset, e->comp_size, ub, e->uncomp_size);
                    if (got >= 0) { *out_buf = ub; *out_len = (ULONG)got; rc = 0; }
                    else wb_free(ub);
                } else wb_free(ub);
                break;
            }
            wb_free(tmp.arc_entries);
            return rc;
        }
    }
    /* RAR */
    if (len >= 14 && wb_memcmp(d, "Rar!\x1A\x07", 6) == 0) {
        dt_object_t tmp; wb_memset(&tmp, 0, sizeof(tmp));
        if (rar_walk(d, len, &tmp, NULL, NULL) == 0 && tmp.arc_entries) {
            int rc = -1;
            for (int i = 0; i < tmp.arc_count; i++) {
                const dt_arc_entry_t *e = &tmp.arc_entries[i];
                if (!arc_name_eq(e->name, entry_name)) continue;
                if ((e->method == 0 || e->method == 0x30) && e->data_offset + e->comp_size <= len) {
                    UBYTE *ub = (UBYTE *)wb_malloc(e->comp_size ? e->comp_size : 1);
                    if (ub) { wb_memcpy(ub, d + e->data_offset, e->comp_size); *out_buf = ub; *out_len = e->comp_size; rc = 0; }
                }
                break;
            }
            wb_free(tmp.arc_entries);
            return rc;
        }
    }
    /* 7z */
    if (len >= 32 && d[0] == '7' && d[1] == 'z' && d[2] == 0xBC && d[3] == 0xAF) {
        /* Reuse sz_walk header parsing directly */
        ULONG nh_off = 32U + (ULONG)wb_le32(d + 12), nh_sz = (ULONG)wb_le32(d + 20);
        if (nh_off + nh_sz > len || nh_sz == 0) return -1;
        const UBYTE *hdr = d + nh_off; ULONG hlen = nh_sz;
        UBYTE *dec_hdr = NULL;
        if (hdr[0] == 0x17) {
            ULONG hp = 1; sz_folder_t *hf = (sz_folder_t *)wb_zalloc(8U * sizeof(sz_folder_t));
            int hnf = 0; ULONG dhsz = 0;
            int ok = (hf && sz_skip_stream_info(hdr, hlen, &hp, hf, &hnf, NULL) == 0 && hnf > 0)
                     ? sz_decode_folder(d + 32, len - 32, &hf[0], &dec_hdr, &dhsz) : -1;
            if (hf) wb_free(hf);
            if (ok != 0) return -1;
            hdr = dec_hdr; hlen = dhsz;
        }
        int rc = -1;
        if (hlen >= 2 && hdr[0] == 0x01) {
            ULONG hp = 1;
            sz_folder_t *folders = (sz_folder_t *)wb_zalloc(8U * sizeof(sz_folder_t));
            char (*names)[128] = (char (*)[128])wb_zalloc(128U * 128U);
            UBYTE is_empty[128]; wb_memset(is_empty, 0, sizeof(is_empty));
            int nfold = 0, nfiles = 0;
            if (folders && names) {
                while (hp < hlen) {
                    UBYTE id = hdr[hp++];
                    if (id == 0x00) break;
                    if (id == 0x04) sz_skip_stream_info(hdr, hlen, &hp, folders, &nfold, NULL);
                    else if (id == 0x05) {
                        nfiles = (int)sz_read_u64(hdr, hlen, &hp);
                        if (nfiles > 128) nfiles = 128;
                        while (hp < hlen) {
                            UBYTE pid = hdr[hp++];
                            if (pid == 0x00) break;
                            ULONG psz = (ULONG)sz_read_u64(hdr, hlen, &hp);
                            if (hp + psz > hlen) break;
                            if (pid == 0x0E) {
                                for (int i = 0; i < nfiles; i++) is_empty[i] = (UBYTE)((hdr[hp + (i >> 3)] >> (7 - (i & 7))) & 1U);
                            } else if (pid == 0x11 && psz > 1) {
                                ULONG q = hp + 1; int fi = 0;
                                while (q + 1 < hp + psz && fi < nfiles) {
                                    size_t op = 0;
                                    while (q + 1 < hp + psz) {
                                        UWORD ch = wb_le16(hdr + q); q += 2;
                                        if (ch == 0) break;
                                        if (op < 127) names[fi][op++] = (ch < 128) ? (char)ch : '?';
                                    }
                                    names[fi][op] = 0; fi++;
                                }
                            }
                            hp += psz;
                        }
                    } else break;
                }
                int fi = 0;
                for (int f = 0; f < nfold && rc != 0; f++) {
                    UBYTE *fb = NULL; ULONG fsz = 0;
                    ULONG off = 0;
                    ULONG nsub = folders[f].num_sub ? folders[f].num_sub : 1;
                    for (ULONG s = 0; s < nsub && fi < nfiles; ) {
                        if (is_empty[fi]) { fi++; continue; }
                        ULONG ssz = folders[f].num_sub ? folders[f].sub_sizes[s] : folders[f].unpack_sz[0];
                        if (arc_name_eq(names[fi], entry_name)) {
                            if (sz_decode_folder(d + 32, len - 32, &folders[f], &fb, &fsz) == 0 && off + ssz <= fsz) {
                                UBYTE *ub = (UBYTE *)wb_malloc(ssz ? ssz : 1);
                                if (ub) { wb_memcpy(ub, fb + off, ssz); *out_buf = ub; *out_len = ssz; rc = 0; }
                            }
                            break;
                        }
                        off += ssz; fi++; s++;
                    }
                    if (fb) wb_free(fb);
                }
            }
            if (folders) wb_free(folders);
            if (names) wb_free(names);
        }
        if (dec_hdr) wb_free(dec_hdr);
        return rc;
    }
    (void)fmt_hint;
    return -1;
}

int dt_archive_extract_mem(const UBYTE *d, ULONG len, const char *name_hint, const char *dest_dir,
                           int *out_files, char *err_buf, size_t err_sz) {
    if (!d || !len || !dest_dir || !dest_dir[0]) return -1;
    if (out_files) *out_files = 0;
    if (len >= 22 && d[0] == 'P' && d[1] == 'K')
        return zip_walk(d, len, NULL, dest_dir, out_files, err_buf, err_sz);
    if (len >= 32 && d[0] == '7' && d[1] == 'z' && d[2] == 0xBC && d[3] == 0xAF)
        return sz_walk(d, len, NULL, dest_dir, out_files);
    if (len >= 14 && d[0] == 'R' && d[1] == 'a' && d[2] == 'r' && d[3] == '!' && d[4] == 0x1A && d[5] == 0x07)
        return rar_walk(d, len, NULL, dest_dir, out_files);
    if (len >= 18 && d[0] == 0x1F && d[1] == 0x8B)
        return gzip_walk(d, len, name_hint, NULL, dest_dir, out_files);
    if (len >= 14 && d[0] == 'B' && d[1] == 'Z' && d[2] == 'h')
        return bzip2_walk(d, len, name_hint, NULL, dest_dir, out_files);
    if (len >= 32 && d[0] == 0xFD && d[1] == '7' && d[2] == 'z' && d[3] == 'X' && d[4] == 'Z')
        return xz_walk(d, len, name_hint, NULL, dest_dir, out_files);
    if (len >= 512 && wb_memcmp(d + 257, "ustar", 5) == 0)
        return tar_walk(d, len, NULL, dest_dir, out_files);
    if (len >= 22 && d[2] == '-' && d[3] == 'l' && d[4] == 'h' && d[6] == '-')
        return lha_walk(d, len, NULL, dest_dir, out_files);
    if (len >= 10 && wb_memcmp(d, "LZX\0", 4) == 0)
        return dt_lzx_extract(d, len, dest_dir, out_files);
    if (dt_retro_arc_extract(d, len, name_hint, dest_dir, out_files) == 0)
        return 0;
    if (dt_pcunix_arc_extract(d, len, name_hint, dest_dir, out_files) == 0)
        return 0;
    if (err_buf) wb_snprintf(err_buf, err_sz, "Unrecognized archive format");
    return -1;
}

int dt_archive_extract_all(const char *arc_path, const char *dest_dir, int *out_files, char *err_buf, size_t err_sz) {
    if (!arc_path || !dest_dir) return -1;
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(arc_path, &buf, &len) != 0) {
        if (err_buf) wb_snprintf(err_buf, err_sz, "Cannot read %s", arc_path);
        return -1;
    }
    int rc = dt_archive_extract_mem(buf, len, arc_path, dest_dir, out_files, err_buf, err_sz);
    wb_free(buf);
    return rc;
}
