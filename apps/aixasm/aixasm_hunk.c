#include "aixasm.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rd32be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static uint16_t rd16be(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

typedef struct bw {
    uint8_t *buf;
    size_t   len;
    size_t   cap;
    int      err;
} bw_t;

static void bw_reserve(bw_t *b, size_t extra) {
    if (b->err) return;
    if (b->len + extra <= b->cap) return;
    size_t nc = b->cap ? b->cap * 2U : 4096U;
    while (nc < b->len + extra) nc *= 2U;
    uint8_t *nb = (uint8_t *)realloc(b->buf, nc);
    if (!nb) { b->err = 1; return; }
    b->buf = nb;
    b->cap = nc;
}

static void bw_u32(bw_t *b, uint32_t v) {
    bw_reserve(b, 4);
    if (b->err) return;
    b->buf[b->len++] = (uint8_t)((v >> 24) & 0xFFU);
    b->buf[b->len++] = (uint8_t)((v >> 16) & 0xFFU);
    b->buf[b->len++] = (uint8_t)((v >> 8)  & 0xFFU);
    b->buf[b->len++] = (uint8_t)(v & 0xFFU);
}

static void bw_bytes_padded(bw_t *b, const uint8_t *data, size_t sz) {
    size_t pad_sz = (sz + 3U) & ~3U;
    bw_reserve(b, pad_sz);
    if (b->err) return;
    if (data && sz > 0) memcpy(b->buf + b->len, data, sz);
    for (size_t i = sz; i < pad_sz; i++) b->buf[b->len + i] = 0;
    b->len += pad_sz;
}

static void bw_bstr(bw_t *b, const char *s, uint32_t tag_byte) {
    size_t sl = s ? strlen(s) : 0;
    uint32_t longs = (uint32_t)((sl + 3U) / 4U);
    bw_u32(b, (tag_byte << 24) | (longs & 0x00FFFFFFU));
    bw_bytes_padded(b, (const uint8_t *)s, sl);
}

int aixasm_write_file(const char *path, const void *buf, size_t sz) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t w = (sz > 0) ? fwrite(buf, 1, sz, f) : 0;
    fclose(f);
    return (w == sz) ? 0 : -1;
}

uint8_t *aixasm_read_file(const char *path, size_t *out_sz) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsz < 0 || fsz > 16 * 1024 * 1024) { fclose(f); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)fsz + 1U);
    if (!buf) { fclose(f); return NULL; }
    size_t r = (fsz > 0) ? fread(buf, 1, (size_t)fsz, f) : 0;
    buf[r] = 0;
    fclose(f);
    if (out_sz) *out_sz = r;
    return buf;
}

static uint32_t sec_hunk_type(aixasm_sec_type_t t) {
    if (t == AIXASM_SEC_DATA) return AIX_HUNK_DATA;
    if (t == AIXASM_SEC_BSS)  return AIX_HUNK_BSS;
    return AIX_HUNK_CODE;
}

int aixasm_emit_hunk_exe(aixasm_asm_result_t *res, int include_syms) {
    if (!res || res->sec_count <= 0) return -1;
    bw_t b;
    memset(&b, 0, sizeof(b));

    bw_u32(&b, AIX_HUNK_HEADER);
    bw_u32(&b, 0U); /* no resident libs */
    bw_u32(&b, (uint32_t)res->sec_count);
    bw_u32(&b, 0U); /* first hunk */
    bw_u32(&b, (uint32_t)(res->sec_count - 1)); /* last hunk */
    for (int i = 0; i < res->sec_count; i++) {
        uint32_t longs = (res->secs[i].size + 3U) / 4U;
        uint32_t flags = res->secs[i].mem_flags & (AIX_HUNKF_CHIP | AIX_HUNKF_FAST);
        bw_u32(&b, longs | flags);
    }

    for (int i = 0; i < res->sec_count; i++) {
        const aixasm_sec_t *sec = &res->secs[i];
        uint32_t longs = (sec->size + 3U) / 4U;
        bw_u32(&b, sec_hunk_type(sec->type) | (sec->mem_flags & (AIX_HUNKF_CHIP | AIX_HUNKF_FAST)));
        bw_u32(&b, longs);
        if (sec->type != AIXASM_SEC_BSS && longs > 0) {
            bw_bytes_padded(&b, sec->data, sec->size);
        }
        /* Internal HUNK_RELOC32 grouped by target hunk */
        if (sec->type != AIXASM_SEC_BSS) {
            int any_reloc = 0;
            for (int t = 0; t < res->sec_count; t++) {
                uint32_t cnt = 0;
                for (int r = 0; r < res->reloc_count; r++) {
                    if (res->relocs[r].sec_idx == i && res->relocs[r].sym_idx < 0 &&
                        res->relocs[r].target_sec == t && res->relocs[r].size == 4) {
                        cnt++;
                    }
                }
                if (cnt == 0) continue;
                if (!any_reloc) { bw_u32(&b, AIX_HUNK_RELOC32); any_reloc = 1; }
                bw_u32(&b, cnt);
                bw_u32(&b, (uint32_t)t);
                for (int r = 0; r < res->reloc_count; r++) {
                    if (res->relocs[r].sec_idx == i && res->relocs[r].sym_idx < 0 &&
                        res->relocs[r].target_sec == t && res->relocs[r].size == 4) {
                        bw_u32(&b, res->relocs[r].offset);
                    }
                }
            }
            if (any_reloc) bw_u32(&b, 0U);
        }
        if (include_syms) {
            int any_sym = 0;
            for (int s = 0; s < res->sym_count; s++) {
                const aixasm_sym_t *sym = &res->syms[s];
                if (sym->defined && sym->sec_idx == i && !sym->is_local && !sym->is_equ) {
                    if (!any_sym) { bw_u32(&b, AIX_HUNK_SYMBOL); any_sym = 1; }
                    bw_bstr(&b, sym->name, 0U);
                    bw_u32(&b, sym->value);
                }
            }
            if (any_sym) bw_u32(&b, 0U);
        }
        bw_u32(&b, AIX_HUNK_END);
    }

    if (b.err) { free(b.buf); return -1; }
    free(res->out_buf);
    res->out_buf = b.buf;
    res->out_size = b.len;
    return 0;
}

int aixasm_emit_hunk_obj(aixasm_asm_result_t *res) {
    if (!res || res->sec_count <= 0) return -1;
    bw_t b;
    memset(&b, 0, sizeof(b));

    bw_u32(&b, AIX_HUNK_UNIT);
    bw_bstr(&b, "aixasm_unit", 0U);

    for (int i = 0; i < res->sec_count; i++) {
        const aixasm_sec_t *sec = &res->secs[i];
        uint32_t longs = (sec->size + 3U) / 4U;
        if (sec->name[0]) {
            bw_u32(&b, AIX_HUNK_NAME);
            bw_bstr(&b, sec->name, 0U);
        }
        bw_u32(&b, sec_hunk_type(sec->type) | (sec->mem_flags & (AIX_HUNKF_CHIP | AIX_HUNKF_FAST)));
        bw_u32(&b, longs);
        if (sec->type != AIXASM_SEC_BSS && longs > 0) {
            bw_bytes_padded(&b, sec->data, sec->size);
        }
        /* Internal relocations */
        if (sec->type != AIXASM_SEC_BSS) {
            int any_reloc = 0;
            for (int t = 0; t < res->sec_count; t++) {
                uint32_t cnt = 0;
                for (int r = 0; r < res->reloc_count; r++) {
                    if (res->relocs[r].sec_idx == i && res->relocs[r].sym_idx < 0 &&
                        res->relocs[r].target_sec == t && res->relocs[r].size == 4) cnt++;
                }
                if (!cnt) continue;
                if (!any_reloc) { bw_u32(&b, AIX_HUNK_RELOC32); any_reloc = 1; }
                bw_u32(&b, cnt);
                bw_u32(&b, (uint32_t)t);
                for (int r = 0; r < res->reloc_count; r++) {
                    if (res->relocs[r].sec_idx == i && res->relocs[r].sym_idx < 0 &&
                        res->relocs[r].target_sec == t && res->relocs[r].size == 4) {
                        bw_u32(&b, res->relocs[r].offset);
                    }
                }
            }
            if (any_reloc) bw_u32(&b, 0U);
        }
        /* HUNK_EXT for XDEF & XREF */
        int any_ext = 0;
        for (int s = 0; s < res->sym_count; s++) {
            const aixasm_sym_t *sym = &res->syms[s];
            if (sym->is_xdef && sym->defined && sym->sec_idx == i) {
                if (!any_ext) { bw_u32(&b, AIX_HUNK_EXT); any_ext = 1; }
                bw_bstr(&b, sym->name, AIX_EXT_DEF);
                bw_u32(&b, sym->value);
            }
        }
        for (int s = 0; s < res->sym_count; s++) {
            const aixasm_sym_t *sym = &res->syms[s];
            if (!sym->is_xref) continue;
            uint32_t cnt = 0;
            for (int r = 0; r < res->reloc_count; r++) {
                if (res->relocs[r].sec_idx == i && res->relocs[r].sym_idx == s) cnt++;
            }
            if (!cnt) continue;
            if (!any_ext) { bw_u32(&b, AIX_HUNK_EXT); any_ext = 1; }
            bw_bstr(&b, sym->name, AIX_EXT_REF32);
            bw_u32(&b, cnt);
            for (int r = 0; r < res->reloc_count; r++) {
                if (res->relocs[r].sec_idx == i && res->relocs[r].sym_idx == s) {
                    bw_u32(&b, res->relocs[r].offset);
                }
            }
        }
        if (any_ext) bw_u32(&b, 0U);
        /* Local debug symbols */
        int any_sym = 0;
        for (int s = 0; s < res->sym_count; s++) {
            const aixasm_sym_t *sym = &res->syms[s];
            if (sym->defined && sym->sec_idx == i && !sym->is_local && !sym->is_equ) {
                if (!any_sym) { bw_u32(&b, AIX_HUNK_SYMBOL); any_sym = 1; }
                bw_bstr(&b, sym->name, 0U);
                bw_u32(&b, sym->value);
            }
        }
        if (any_sym) bw_u32(&b, 0U);
        bw_u32(&b, AIX_HUNK_END);
    }

    if (b.err) { free(b.buf); return -1; }
    free(res->out_buf);
    res->out_buf = b.buf;
    res->out_size = b.len;
    return 0;
}

/* ==================== Hunk Parser (Exe + Object) ==================== */
int aixasm_parse_hunk(const uint8_t *buf, size_t sz, aixasm_hunk_info_t *out) {
    if (!buf || !out || sz < 8) return -1;
    memset(out, 0, sizeof(*out));
    uint32_t magic = rd32be(buf);
    size_t pos = 4;

    if (magic == AIX_HUNK_HEADER) {
        out->is_object = 0;
        while (pos + 4 <= sz) {
            uint32_t nlen = rd32be(buf + pos); pos += 4;
            if (nlen == 0) break;
            pos += (size_t)nlen * 4U;
        }
        if (pos + 12 > sz) return -1;
        uint32_t tbl_sz = rd32be(buf + pos); pos += 4;
        uint32_t first  = rd32be(buf + pos); pos += 4;
        uint32_t last   = rd32be(buf + pos); pos += 4;
        (void)tbl_sz;
        uint32_t nhunks = (last >= first) ? (last - first + 1U) : 0U;
        if (nhunks > 16U) nhunks = 16U;
        for (uint32_t i = 0; i < nhunks && pos + 4 <= sz; i++) {
            uint32_t v = rd32be(buf + pos); pos += 4;
            out->hunks[i].index = (int)i;
            out->hunks[i].mem_flags = v & (AIX_HUNKF_CHIP | AIX_HUNKF_FAST);
            out->hunks[i].alloc_size = (v & 0x3FFFFFFFU) * 4U;
        }
    } else if (magic == AIX_HUNK_UNIT) {
        out->is_object = 1;
        if (pos + 4 <= sz) {
            uint32_t nlen = rd32be(buf + pos) & 0x00FFFFFFU; pos += 4;
            size_t nb = (size_t)nlen * 4U;
            if (pos + nb <= sz) {
                size_t cp = nb < 47U ? nb : 47U;
                memcpy(out->unit_name, buf + pos, cp);
                out->unit_name[cp] = 0;
            }
            pos += nb;
        }
    } else {
        return -1;
    }

    int cur = -1;
    char pending_name[40] = "";
    while (pos + 4 <= sz) {
        uint32_t raw_t = rd32be(buf + pos); pos += 4;
        uint32_t ht = raw_t & 0x3FFFFFFFU;
        uint32_t mf = raw_t & (AIX_HUNKF_CHIP | AIX_HUNKF_FAST);
        if (ht == AIX_HUNK_NAME) {
            if (pos + 4 > sz) break;
            uint32_t nlen = rd32be(buf + pos) & 0x00FFFFFFU; pos += 4;
            size_t nb = (size_t)nlen * 4U;
            if (pos + nb > sz) break;
            size_t cp = nb < 39U ? nb : 39U;
            memcpy(pending_name, buf + pos, cp);
            pending_name[cp] = 0;
            pos += nb;
        } else if (ht == AIX_HUNK_CODE || ht == AIX_HUNK_DATA || ht == AIX_HUNK_BSS) {
            if (pos + 4 > sz) break;
            uint32_t dlongs = rd32be(buf + pos); pos += 4;
            if (out->hunk_count < 16) {
                cur = out->hunk_count++;
                aixasm_hunk_entry_t *he = &out->hunks[cur];
                he->index = cur;
                he->type = ht;
                if (mf) he->mem_flags = mf;
                he->data_size = dlongs * 4U;
                if (!he->alloc_size) he->alloc_size = he->data_size;
                he->data_off = (uint32_t)pos;
                if (pending_name[0]) {
                    strncpy(he->name, pending_name, 39);
                    pending_name[0] = 0;
                }
            } else {
                cur = -1;
            }
            if (ht != AIX_HUNK_BSS) pos += (size_t)dlongs * 4U;
        } else if (ht == AIX_HUNK_RELOC32) {
            while (pos + 4 <= sz) {
                uint32_t cnt = rd32be(buf + pos); pos += 4;
                if (cnt == 0) break;
                if (pos + 4 + (size_t)cnt * 4U > sz) { pos = sz; break; }
                pos += 4; /* target hunk */
                pos += (size_t)cnt * 4U;
                if (cur >= 0) out->hunks[cur].reloc_count += (int)cnt;
                out->total_relocs += (int)cnt;
            }
        } else if (ht == AIX_HUNK_RELOC32SHORT) {
            while (pos + 2 <= sz) {
                uint16_t cnt = rd16be(buf + pos); pos += 2;
                if (cnt == 0) break;
                pos += 2 + (size_t)cnt * 2U;
                if (cur >= 0) out->hunks[cur].reloc_count += (int)cnt;
                out->total_relocs += (int)cnt;
            }
            pos = (pos + 3U) & ~3U;
        } else if (ht == AIX_HUNK_SYMBOL) {
            while (pos + 4 <= sz) {
                uint32_t nlen = rd32be(buf + pos); pos += 4;
                if (nlen == 0) break;
                size_t nb = (size_t)(nlen & 0x00FFFFFFU) * 4U;
                if (pos + nb + 4 > sz) { pos = sz; break; }
                if (out->total_syms < 128) {
                    aixasm_hunk_sym_t *hs = &out->syms[out->total_syms++];
                    size_t cp = nb < 47U ? nb : 47U;
                    memcpy(hs->name, buf + pos, cp);
                    hs->name[cp] = 0;
                    hs->value = rd32be(buf + pos + nb);
                    hs->kind = 0;
                }
                if (cur >= 0) out->hunks[cur].sym_count++;
                pos += nb + 4;
            }
        } else if (ht == AIX_HUNK_EXT) {
            while (pos + 4 <= sz) {
                uint32_t hdr = rd32be(buf + pos); pos += 4;
                if (hdr == 0) break;
                uint32_t etype = (hdr >> 24) & 0xFFU;
                size_t nb = (size_t)(hdr & 0x00FFFFFFU) * 4U;
                if (pos + nb + 4 > sz) { pos = sz; break; }
                char sn[48];
                size_t cp = nb < 47U ? nb : 47U;
                memcpy(sn, buf + pos, cp);
                sn[cp] = 0;
                pos += nb;
                if (etype == AIX_EXT_DEF || etype == AIX_EXT_ABS || etype == 3U) {
                    uint32_t val = rd32be(buf + pos); pos += 4;
                    if (out->total_syms < 128) {
                        aixasm_hunk_sym_t *hs = &out->syms[out->total_syms++];
                        strncpy(hs->name, sn, 47);
                        hs->value = val;
                        hs->kind = (etype == AIX_EXT_DEF) ? 1 : 2;
                    }
                } else {
                    uint32_t cnt = rd32be(buf + pos); pos += 4;
                    if (out->total_syms < 128) {
                        aixasm_hunk_sym_t *hs = &out->syms[out->total_syms++];
                        strncpy(hs->name, sn, 47);
                        hs->kind = (etype == AIX_EXT_REF16) ? 4 : 3;
                        hs->ref_count = (int)(cnt < 32U ? cnt : 32U);
                        for (int ri = 0; ri < hs->ref_count && pos + (size_t)ri * 4U + 4 <= sz; ri++) {
                            hs->refs[ri] = rd32be(buf + pos + (size_t)ri * 4U);
                        }
                    }
                    pos += (size_t)cnt * 4U;
                }
            }
        } else if (ht == AIX_HUNK_DEBUG) {
            if (pos + 4 > sz) break;
            uint32_t dlongs = rd32be(buf + pos); pos += 4;
            pos += (size_t)dlongs * 4U;
        } else if (ht == AIX_HUNK_END) {
            cur = -1;
        } else {
            break;
        }
    }
    out->is_valid = (out->hunk_count > 0);
    return out->is_valid ? 0 : -1;
}

/* ==================== Multi-Object Hunk Linker ==================== */
typedef struct link_ext_ref {
    int      sec_idx;
    uint32_t off;
    uint8_t  size;
    char     name[48];
} link_ext_ref_t;

typedef struct link_def {
    char     name[48];
    int      sec_idx;
    uint32_t off;
    int      is_abs;
} link_def_t;

int aixasm_link_objects(const char **obj_paths, int obj_count, const char *out_exe,
                        char *log_buf, size_t log_cap) {
    if (!obj_paths || obj_count <= 0 || !out_exe) return -1;
    if (log_buf && log_cap) log_buf[0] = 0;

    aixasm_asm_result_t *res = (aixasm_asm_result_t *)calloc(1, sizeof(*res));
    link_def_t *defs = (link_def_t *)calloc(256, sizeof(*defs));
    link_ext_ref_t *refs = (link_ext_ref_t *)calloc(512, sizeof(*refs));
    if (!res || !defs || !refs) { free(res); free(defs); free(refs); return -1; }
    int def_cnt = 0, ref_cnt = 0;
    size_t lpos = 0;

    for (int oi = 0; oi < obj_count; oi++) {
        size_t osz = 0;
        uint8_t *obuf = aixasm_read_file(obj_paths[oi], &osz);
        if (!obuf || osz < 8) {
            free(obuf);
            if (log_buf && log_cap) snprintf(log_buf, log_cap, "LINK ERROR: cannot read '%s'\n", obj_paths[oi]);
            free(res); free(defs); free(refs);
            return -1;
        }
        uint32_t magic = rd32be(obuf);
        if (magic != AIX_HUNK_UNIT && magic != AIX_HUNK_HEADER) {
            free(obuf);
            if (log_buf && log_cap) snprintf(log_buf, log_cap, "LINK ERROR: '%s' is not an Amiga Hunk object\n", obj_paths[oi]);
            free(res); free(defs); free(refs);
            return -1;
        }
        size_t pos = 4;
        if (magic == AIX_HUNK_UNIT && pos + 4 <= osz) {
            uint32_t nl = rd32be(obuf + pos) & 0x00FFFFFFU; pos += 4 + (size_t)nl * 4U;
        } else if (magic == AIX_HUNK_HEADER) {
            while (pos + 4 <= osz) { uint32_t nl = rd32be(obuf + pos); pos += 4; if (!nl) break; pos += (size_t)nl * 4U; }
            if (pos + 12 <= osz) {
                uint32_t f = rd32be(obuf + pos + 4), l = rd32be(obuf + pos + 8);
                pos += 12 + (size_t)((l >= f) ? (l - f + 1U) : 0U) * 4U;
            }
        }
        int base_sec = res->sec_count;
        int cur = -1;
        char pname[40] = "";
        while (pos + 4 <= osz) {
            uint32_t rt = rd32be(obuf + pos); pos += 4;
            uint32_t ht = rt & 0x3FFFFFFFU;
            uint32_t mf = rt & (AIX_HUNKF_CHIP | AIX_HUNKF_FAST);
            if (ht == AIX_HUNK_NAME && pos + 4 <= osz) {
                uint32_t nl = rd32be(obuf + pos) & 0x00FFFFFFU; pos += 4;
                size_t nb = (size_t)nl * 4U;
                if (pos + nb <= osz) {
                    size_t cp = nb < 39U ? nb : 39U;
                    memcpy(pname, obuf + pos, cp); pname[cp] = 0;
                }
                pos += nb;
            } else if (ht == AIX_HUNK_CODE || ht == AIX_HUNK_DATA || ht == AIX_HUNK_BSS) {
                if (pos + 4 > osz) break;
                uint32_t dlongs = rd32be(obuf + pos); pos += 4;
                uint32_t dbytes = dlongs * 4U;
                if (res->sec_count < AIXASM_MAX_SECS) {
                    cur = res->sec_count++;
                    aixasm_sec_t *sec = &res->secs[cur];
                    sec->type = (ht == AIX_HUNK_DATA) ? AIXASM_SEC_DATA :
                                (ht == AIX_HUNK_BSS)  ? AIXASM_SEC_BSS  : AIXASM_SEC_CODE;
                    sec->mem_flags = mf;
                    sec->size = dbytes;
                    if (pname[0]) { strncpy(sec->name, pname, 39); pname[0] = 0; }
                    else snprintf(sec->name, sizeof(sec->name), "hunk_%d", cur);
                    if (sec->type != AIXASM_SEC_BSS && dbytes > 0 && pos + dbytes <= osz) {
                        sec->data = (uint8_t *)malloc(dbytes);
                        sec->cap = dbytes;
                        if (sec->data) memcpy(sec->data, obuf + pos, dbytes);
                    }
                }
                if (ht != AIX_HUNK_BSS) pos += dbytes;
            } else if (ht == AIX_HUNK_RELOC32) {
                while (pos + 4 <= osz) {
                    uint32_t cnt = rd32be(obuf + pos); pos += 4;
                    if (!cnt) break;
                    if (pos + 4 + (size_t)cnt * 4U > osz) { pos = osz; break; }
                    uint32_t tgt = rd32be(obuf + pos); pos += 4;
                    for (uint32_t r = 0; r < cnt; r++) {
                        uint32_t roff = rd32be(obuf + pos); pos += 4;
                        if (cur >= 0 && res->reloc_count < AIXASM_MAX_RELOCS) {
                            aixasm_reloc_t *rl = &res->relocs[res->reloc_count++];
                            rl->sec_idx = cur;
                            rl->offset = roff;
                            rl->target_sec = base_sec + (int)tgt;
                            rl->sym_idx = -1;
                            rl->size = 4;
                        }
                    }
                }
            } else if (ht == AIX_HUNK_EXT) {
                while (pos + 4 <= osz) {
                    uint32_t hdr = rd32be(obuf + pos); pos += 4;
                    if (!hdr) break;
                    uint32_t et = (hdr >> 24) & 0xFFU;
                    size_t nb = (size_t)(hdr & 0x00FFFFFFU) * 4U;
                    if (pos + nb + 4 > osz) { pos = osz; break; }
                    char sn[48];
                    size_t cp = nb < 47U ? nb : 47U;
                    memcpy(sn, obuf + pos, cp); sn[cp] = 0;
                    pos += nb;
                    if (et == AIX_EXT_DEF || et == AIX_EXT_ABS) {
                        uint32_t val = rd32be(obuf + pos); pos += 4;
                        if (def_cnt < 256) {
                            strncpy(defs[def_cnt].name, sn, 47);
                            defs[def_cnt].sec_idx = (et == AIX_EXT_ABS) ? -1 : cur;
                            defs[def_cnt].off = val;
                            defs[def_cnt].is_abs = (et == AIX_EXT_ABS);
                            def_cnt++;
                        }
                    } else {
                        uint32_t cnt = rd32be(obuf + pos); pos += 4;
                        for (uint32_t r = 0; r < cnt; r++) {
                            uint32_t roff = rd32be(obuf + pos); pos += 4;
                            if (cur >= 0 && ref_cnt < 512) {
                                refs[ref_cnt].sec_idx = cur;
                                refs[ref_cnt].off = roff;
                                refs[ref_cnt].size = (et == AIX_EXT_REF16) ? 2 : 4;
                                strncpy(refs[ref_cnt].name, sn, 47);
                                ref_cnt++;
                            }
                        }
                    }
                }
            } else if (ht == AIX_HUNK_SYMBOL) {
                while (pos + 4 <= osz) {
                    uint32_t nl = rd32be(obuf + pos); pos += 4;
                    if (!nl) break;
                    size_t nb = (size_t)(nl & 0x00FFFFFFU) * 4U;
                    if (pos + nb + 4 > osz) { pos = osz; break; }
                    if (cur >= 0 && res->sym_count < AIXASM_MAX_SYMS) {
                        aixasm_sym_t *sym = &res->syms[res->sym_count++];
                        size_t cp = nb < 47U ? nb : 47U;
                        memcpy(sym->name, obuf + pos, cp); sym->name[cp] = 0;
                        sym->value = rd32be(obuf + pos + nb);
                        sym->sec_idx = cur;
                        sym->defined = 1;
                    }
                    pos += nb + 4;
                }
            } else if (ht == AIX_HUNK_END) {
                cur = -1;
            } else if (ht == AIX_HUNK_DEBUG) {
                if (pos + 4 > osz) break;
                uint32_t dl = rd32be(obuf + pos); pos += 4 + (size_t)dl * 4U;
            } else {
                break;
            }
        }
        free(obuf);
    }

    /* Resolve external references against exported definitions */
    int unresolved = 0;
    for (int ri = 0; ri < ref_cnt; ri++) {
        int found = -1;
        for (int di = 0; di < def_cnt; di++) {
            if (strcmp(defs[di].name, refs[ri].name) == 0) { found = di; break; }
        }
        if (found < 0) {
            unresolved++;
            if (log_buf && lpos + 80 < log_cap) {
                lpos += (size_t)snprintf(log_buf + lpos, log_cap - lpos,
                                         "LINK ERROR: unresolved symbol '%s'\n", refs[ri].name);
            }
            continue;
        }
        aixasm_sec_t *sec = &res->secs[refs[ri].sec_idx];
        uint32_t roff = refs[ri].off;
        if (!sec->data || roff + refs[ri].size > sec->size) continue;
        uint32_t val = defs[found].off;
        if (refs[ri].size == 4) {
            sec->data[roff]     = (uint8_t)((val >> 24) & 0xFFU);
            sec->data[roff + 1] = (uint8_t)((val >> 16) & 0xFFU);
            sec->data[roff + 2] = (uint8_t)((val >> 8)  & 0xFFU);
            sec->data[roff + 3] = (uint8_t)(val & 0xFFU);
            if (!defs[found].is_abs && res->reloc_count < AIXASM_MAX_RELOCS) {
                aixasm_reloc_t *rl = &res->relocs[res->reloc_count++];
                rl->sec_idx = refs[ri].sec_idx;
                rl->offset = roff;
                rl->target_sec = defs[found].sec_idx;
                rl->sym_idx = -1;
                rl->size = 4;
            }
        }
    }

    int rc = -1;
    if (unresolved == 0 && aixasm_emit_hunk_exe(res, 1) == 0) {
        if (aixasm_write_file(out_exe, res->out_buf, res->out_size) == 0) {
            rc = 0;
            if (log_buf && lpos + 128 < log_cap) {
                snprintf(log_buf + lpos, log_cap - lpos,
                         "LINK OK: %d obj(s) -> %s (%lu B, %d hunk(s), %d reloc(s), %d ext resolved)\n",
                         obj_count, out_exe, (unsigned long)res->out_size,
                         res->sec_count, res->reloc_count, ref_cnt);
            }
        }
    }
    aixasm_result_free(res);
    free(res); free(defs); free(refs);
    return rc;
}

/* ==================== Formatters: Hunk / Hex / ASCII ==================== */
int aixasm_format_hunk_report(const aixasm_hunk_info_t *hi, char *out, size_t cap) {
    if (!hi || !out || cap == 0) return -1;
    size_t pos = 0;
    if (!hi->is_valid) {
        return snprintf(out, cap, "Not a valid AmigaOS Hunk file (expected 0x03F3 EXE or 0x03E7 OBJ).\n");
    }
    pos += (size_t)snprintf(out + pos, cap - pos,
        "Amiga Hunk %s | Hunks: %d | Relocs: %d | Symbols: %d%s%s\n",
        hi->is_object ? "OBJECT (.o, HUNK_UNIT)" : "EXECUTABLE (HUNK_HEADER)",
        hi->hunk_count, hi->total_relocs, hi->total_syms,
        hi->unit_name[0] ? " | Unit: " : "", hi->unit_name);
    pos += (size_t)snprintf(out + pos, cap - pos,
        "-----------------------------------------------------------------------\n"
        "Idx  Type   Mem    Alloc     Data      Off       Relocs  Syms  Name\n"
        "-----------------------------------------------------------------------\n");
    for (int i = 0; i < hi->hunk_count && pos + 96 < cap; i++) {
        const aixasm_hunk_entry_t *e = &hi->hunks[i];
        const char *ts = (e->type == AIX_HUNK_CODE) ? "CODE" :
                         (e->type == AIX_HUNK_DATA) ? "DATA" :
                         (e->type == AIX_HUNK_BSS)  ? "BSS " : "????";
        const char *ms = (e->mem_flags & AIX_HUNKF_CHIP) ? "CHIP" :
                         (e->mem_flags & AIX_HUNKF_FAST) ? "FAST" : "ANY ";
        pos += (size_t)snprintf(out + pos, cap - pos,
            "%-4d %s   %s   $%06X  $%06X  $%06X  %-6d  %-4d  %s\n",
            e->index, ts, ms, e->alloc_size, e->data_size, e->data_off,
            e->reloc_count, e->sym_count, e->name[0] ? e->name : "-");
    }
    if (hi->total_syms > 0 && pos + 64 < cap) {
        pos += (size_t)snprintf(out + pos, cap - pos, "\nSymbols / Externals:\n");
        for (int i = 0; i < hi->total_syms && pos + 72 < cap; i++) {
            const aixasm_hunk_sym_t *s = &hi->syms[i];
            const char *ks = (s->kind == 1) ? "XDEF " : (s->kind == 2) ? "XABS " :
                             (s->kind == 3) ? "REF32" : (s->kind == 4) ? "REF16" : "SYM  ";
            pos += (size_t)snprintf(out + pos, cap - pos,
                "  %s $%06X  %s\n", ks, s->value, s->name);
        }
    }
    return (int)pos;
}

int aixasm_format_hex_view(const uint8_t *buf, size_t sz, uint32_t base_addr,
                           int start_row, int max_rows, char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = 0;
    if (!buf || sz == 0) return 0;
    size_t pos = 0;
    int total_rows = (int)((sz + 15U) / 16U);
    if (start_row < 0) start_row = 0;
    for (int r = 0; r < max_rows && (start_row + r) < total_rows && pos + 84 < cap; r++) {
        size_t off = (size_t)(start_row + r) * 16U;
        char line[96];
        int lp = snprintf(line, sizeof(line), "%08X: ", base_addr + (uint32_t)off);
        for (int c = 0; c < 16; c++) {
            if (off + (size_t)c < sz)
                lp += snprintf(line + lp, sizeof(line) - (size_t)lp, "%02X ", buf[off + (size_t)c]);
            else
                lp += snprintf(line + lp, sizeof(line) - (size_t)lp, "   ");
            if (c == 7) line[lp++] = ' ';
        }
        line[lp++] = ' ';
        line[lp++] = '|';
        for (int c = 0; c < 16 && off + (size_t)c < sz; c++) {
            unsigned char ch = buf[off + (size_t)c];
            line[lp++] = (ch >= 32 && ch <= 126) ? (char)ch : '.';
        }
        line[lp++] = '|';
        line[lp++] = '\n';
        line[lp] = 0;
        memcpy(out + pos, line, (size_t)lp);
        pos += (size_t)lp;
        out[pos] = 0;
    }
    return (int)pos;
}

int aixasm_format_ascii_strings(const uint8_t *buf, size_t sz, uint32_t base_addr,
                                int min_len, char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = 0;
    if (!buf || sz == 0) return 0;
    if (min_len < 3) min_len = 4;
    size_t pos = 0;
    size_t i = 0;
    while (i < sz && pos + 96 < cap) {
        if (buf[i] >= 32 && buf[i] <= 126) {
            size_t s = i;
            while (i < sz && buf[i] >= 32 && buf[i] <= 126) i++;
            size_t l = i - s;
            if ((int)l >= min_len) {
                if (l > 64) l = 64;
                pos += (size_t)snprintf(out + pos, cap - pos, "%08X: \"", base_addr + (uint32_t)s);
                memcpy(out + pos, buf + s, l);
                pos += l;
                pos += (size_t)snprintf(out + pos, cap - pos, "\"\n");
            }
        } else {
            i++;
        }
    }
    return (int)pos;
}
