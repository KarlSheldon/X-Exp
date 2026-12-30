#include "wb_port.h"
#include "datatypes/datatypes.h"
#include "libraries/iffparse.h"

#ifndef PFS3_FREESTANDING
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#endif

/* Clean-room MS-DOS, MS Windows & Linux/UNIX Platform DataTypes v47.4:
 *   MS-DOS (7):     PCX, FLI/FLC, VOC, ANSI/NFO/DIZ/SAUCE, EXE/COM/LE/LX, DBF/WPC, CAB/PAK/WAD
 *   MS Windows (7): TIFF, CUR/ANI, WMF/EMF, PE/PE32+/NE, OLE2/CFBF, LNK/CHM/HLP/INI/INF/REG, VHD/VMDK/VDI
 *   Linux/UNIX (7): XPM/XBM, ELF32/64, DEB/AR, RPM, CPIO, Zstd/LZ4/LZMA, Man/Desktop/Service/Patch/SH
 * Strict C11, zero VLAs, zero GNU extensions, zero <math.h>, zero large stack buffers.
 */

static inline UWORD p16le(const UBYTE *p) { return (UWORD)((UWORD)p[0] | ((UWORD)p[1] << 8)); }
static inline UWORD p16be(const UBYTE *p) { return (UWORD)(((UWORD)p[0] << 8) | p[1]); }
static inline ULONG p32le(const UBYTE *p) {
    return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}
static inline ULONG p32be(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | p[3];
}
static inline int16_t ps16le(const UBYTE *p) { return (int16_t)p16le(p); }
static inline int32_t ps32le(const UBYTE *p) { return (int32_t)p32le(p); }

static int pu_ext_is(const char *nm, const char *ext) {
    if (!nm) return 0;
    size_t nl = wb_strlen(nm), el = wb_strlen(ext);
    return nl >= el && wb_stricmp(nm + nl - el, ext) == 0;
}

static const UBYTE *pu_mem_find(const UBYTE *hay, ULONG hlen, const char *needle, ULONG nlen) {
    if (!hay || !needle || nlen == 0 || nlen > hlen) return NULL;
    for (ULONG i = 0; i + nlen <= hlen; i++) {
        if (hay[i] == (UBYTE)needle[0] && wb_memcmp(hay + i, needle, nlen) == 0)
            return hay + i;
    }
    return NULL;
}

static int pu_mkdir_one(const char *path) {
#ifdef PFS3_FREESTANDING
    return vfs_mkdir(path);
#elif defined(_WIN32)
    return _mkdir(path);
#else
    return mkdir(path, 0755);
#endif
}

static void pu_write_member(const char *dest_dir, const char *name, const UBYTE *buf, ULONG sz, int *extracted) {
    if (!dest_dir || !dest_dir[0] || !name || !name[0]) return;
    char safe[128];
    size_t si = 0;
    for (size_t i = 0; name[i] && si + 1 < sizeof(safe); i++) {
        char c = name[i];
        if (c == '/' || c == '\\' || c == ':' || (UBYTE)c < 32 || (UBYTE)c > 126) c = '_';
        safe[si++] = c;
    }
    safe[si] = 0;
    if (!si) return;
    char path[256];
    size_t dl = wb_strlen(dest_dir);
    if (dl > 0 && (dest_dir[dl - 1] == '/' || dest_dir[dl - 1] == ':'))
        wb_snprintf(path, sizeof(path), "%s%s", dest_dir, safe);
    else
        wb_snprintf(path, sizeof(path), "%s/%s", dest_dir, safe);
    if (wb_file_write_all(path, buf, sz) == 0 && extracted) (*extracted)++;
}

static int pu_set_txt(dt_object_t *out, ULONG gid, const char *s, ULONG n) {
    if (!out || !s) return -1;
    char *b = (char *)wb_malloc(n + 1);
    if (!b) return -1;
    wb_memcpy(b, s, n);
    b[n] = 0;
    if (out->text_buf) wb_free(out->text_buf);
    out->text_buf = b;
    out->text_len = n;
    out->dt_GroupID = gid;
    return 0;
}

static int pu_set_fmt_txt(dt_object_t *out, ULONG gid, const char *s) {
    return pu_set_txt(out, gid, s, (ULONG)wb_strlen(s));
}

static void pu_add_ent(dt_object_t *out, int *cap, const char *name, ULONG uncomp, ULONG comp,
                       BOOL is_dir, ULONG off, UWORD method) {
    if (!out || out->arc_count >= 256) return;
    if (out->arc_count >= *cap) {
        int nc = *cap ? (*cap * 2) : 16;
        if (nc > 256) nc = 256;
        dt_arc_entry_t *ne = (dt_arc_entry_t *)wb_zalloc((size_t)nc * sizeof(dt_arc_entry_t));
        if (!ne) return;
        if (out->arc_entries) {
            wb_memcpy(ne, out->arc_entries, (size_t)out->arc_count * sizeof(dt_arc_entry_t));
            wb_free(out->arc_entries);
        }
        out->arc_entries = ne;
        *cap = nc;
    }
    dt_arc_entry_t *e = &out->arc_entries[out->arc_count++];
    wb_strncpy(e->name, name, sizeof(e->name) - 1);
    e->uncomp_size = uncomp;
    e->comp_size = comp;
    e->is_dir = (UBYTE)(is_dir ? 1 : 0);
    e->data_offset = off;
    e->method = method;
    out->arc_total_uncomp += uncomp;
    out->arc_total_comp += comp;
}

static void pu_copy_trim(char *dst, size_t dsz, const UBYTE *src, size_t n) {
    size_t k = 0;
    while (k < n && k + 1 < dsz && src[k] != 0) {
        UBYTE c = src[k];
        dst[k] = (c >= 32 && c < 127) ? (char)c : ' ';
        k++;
    }
    while (k > 0 && dst[k - 1] == ' ') k--;
    dst[k] = 0;
}

static int pu_hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static ULONG pu_parse_hex_len(const UBYTE *s, int n) {
    ULONG v = 0;
    for (int i = 0; i < n; i++) {
        int h = pu_hex_val((char)s[i]);
        if (h < 0) break;
        v = (v << 4) | (ULONG)h;
    }
    return v;
}

static ULONG pu_parse_dec_len(const UBYTE *s, int n) {
    ULONG v = 0;
    for (int i = 0; i < n; i++) {
        if (s[i] >= '0' && s[i] <= '9') v = v * 10U + (ULONG)(s[i] - '0');
        else if (s[i] == ' ') continue;
        else break;
    }
    return v;
}

static ULONG pu_parse_oct_len(const UBYTE *s, int n) {
    ULONG v = 0;
    for (int i = 0; i < n; i++) {
        if (s[i] >= '0' && s[i] <= '7') v = (v << 3) | (ULONG)(s[i] - '0');
        else if (s[i] == ' ') continue;
        else break;
    }
    return v;
}

static void pu_draw_pixel(ULONG *px, ULONG w, ULONG h, int x, int y, ULONG argb) {
    if (x >= 0 && y >= 0 && (ULONG)x < w && (ULONG)y < h) px[(ULONG)y * w + (ULONG)x] = argb;
}

static void pu_draw_line(ULONG *px, ULONG w, ULONG h, int x0, int y0, int x1, int y1, ULONG argb) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int guard = (int)(w + h) * 4 + 64;
    while (guard-- > 0) {
        pu_draw_pixel(px, w, h, x0, y0, argb);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void pu_fill_rect(ULONG *px, ULONG w, ULONG h, int x0, int y0, int x1, int y1, ULONG argb) {
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= (int)w) x1 = (int)w - 1;
    if (y1 >= (int)h) y1 = (int)h - 1;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            px[(ULONG)y * w + (ULONG)x] = argb;
}

/* ==================== MS-DOS (7) ==================== */

/* 1. ZSoft PCX (1/4/8/24-bit + EGA header / VGA 0x0C palette) */
int dt_decode_pcx(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 128) return -1;
    if (d[0] != 0x0A || d[1] > 5 || d[2] > 1) return -1;
    UBYTE enc = d[2], bpp = d[3], nplanes = d[65];
    if (!(bpp == 1 || bpp == 2 || bpp == 4 || bpp == 8)) return -1;
    if (nplanes == 0 || nplanes > 4) return -1;
    int xmin = p16le(d + 4), ymin = p16le(d + 6);
    int xmax = p16le(d + 8), ymax = p16le(d + 10);
    if (xmax < xmin || ymax < ymin) return -1;
    ULONG w = (ULONG)(xmax - xmin + 1), h = (ULONG)(ymax - ymin + 1);
    ULONG bpl = p16le(d + 66);
    if (w == 0 || h == 0 || w > 4096 || h > 4096 || bpl == 0 || bpl > 16384) return -1;

    ULONG pal[256];
    for (int i = 0; i < 256; i++) {
        UBYTE g = (UBYTE)i;
        pal[i] = 0xFF000000U | ((ULONG)g << 16) | ((ULONG)g << 8) | g;
    }
    if (bpp == 8 && nplanes == 1 && len >= 128 + 769 && d[len - 769] == 0x0C) {
        const UBYTE *vp = d + len - 768;
        for (int i = 0; i < 256; i++)
            pal[i] = 0xFF000000U | ((ULONG)vp[i * 3] << 16) | ((ULONG)vp[i * 3 + 1] << 8) | vp[i * 3 + 2];
    } else if (bpp == 1 && nplanes == 1) {
        pal[0] = 0xFF000000U; pal[1] = 0xFFFFFFFFU;
    } else {
        for (int i = 0; i < 16; i++)
            pal[i] = 0xFF000000U | ((ULONG)d[16 + i * 3] << 16) | ((ULONG)d[16 + i * 3 + 1] << 8) | d[16 + i * 3 + 2];
    }

    ULONG total_bpl = bpl * (ULONG)nplanes;
    UBYTE *scan = (UBYTE *)wb_zalloc(total_bpl);
    ULONG *px = (ULONG *)wb_zalloc((size_t)w * h * sizeof(ULONG));
    if (!scan || !px) { wb_free(scan); wb_free(px); return -1; }

    ULONG pos = 128;
    ULONG data_end = (bpp == 8 && nplanes == 1 && len >= 128 + 769 && d[len - 769] == 0x0C) ? (len - 769) : len;
    for (ULONG y = 0; y < h; y++) {
        ULONG sx = 0;
        while (sx < total_bpl) {
            if (pos >= data_end) { scan[sx++] = 0; continue; }
            UBYTE b = d[pos++];
            if (enc == 1 && (b & 0xC0U) == 0xC0U) {
                ULONG cnt = b & 0x3FU;
                UBYTE v = (pos < data_end) ? d[pos++] : 0;
                while (cnt-- && sx < total_bpl) scan[sx++] = v;
            } else {
                scan[sx++] = b;
            }
        }
        ULONG *row = px + y * w;
        if (bpp == 8 && nplanes >= 3) {
            for (ULONG x = 0; x < w; x++) {
                UBYTE r = (x < bpl) ? scan[x] : 0;
                UBYTE g = (x < bpl) ? scan[bpl + x] : 0;
                UBYTE bl = (x < bpl) ? scan[2 * bpl + x] : 0;
                row[x] = 0xFF000000U | ((ULONG)r << 16) | ((ULONG)g << 8) | bl;
            }
        } else if (bpp == 8 && nplanes == 1) {
            for (ULONG x = 0; x < w; x++) row[x] = pal[(x < bpl) ? scan[x] : 0];
        } else if (bpp == 4 && nplanes == 1) {
            for (ULONG x = 0; x < w; x++) {
                UBYTE bv = scan[x >> 1];
                UBYTE idx = (UBYTE)((x & 1) ? (bv & 0x0FU) : (bv >> 4));
                row[x] = pal[idx];
            }
        } else {
            for (ULONG x = 0; x < w; x++) {
                UBYTE idx = 0;
                for (UBYTE pl = 0; pl < nplanes; pl++) {
                    UBYTE bit = (UBYTE)((scan[pl * bpl + (x >> 3)] >> (7 - (x & 7))) & 1U);
                    idx |= (UBYTE)(bit << pl);
                }
                row[x] = pal[idx];
            }
        }
    }
    wb_free(scan);
    out->pic_argb = px; out->pic_w = w; out->pic_h = h;
    out->dt_GroupID = GID_PICTURE;
    return 0;
}

/* 2. Autodesk Animator FLI (0xAF11) / FLC (0xAF12) */
int dt_decode_fli(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 128) return -1;
    UWORD magic = p16le(d + 4);
    if (magic != 0xAF11U && magic != 0xAF12U) return -1;
    UWORD frames = p16le(d + 6), w = p16le(d + 8), h = p16le(d + 10);
    if (w == 0 || h == 0 || w > 1024 || h > 1024 || frames == 0) return -1;
    ULONG speed = p32le(d + 16);
    ULONG fps = (magic == 0xAF11U) ? (speed ? 70U / speed : 15U) : (speed ? 1000U / speed : 15U);
    if (fps == 0) fps = 10;
    if (fps > 60) fps = 60;

    ULONG fb_sz = (ULONG)w * (ULONG)h;
    UBYTE *fb = (UBYTE *)wb_zalloc(fb_sz);
    if (!fb) return -1;
    ULONG pal[256];
    for (int i = 0; i < 256; i++)
        pal[i] = 0xFF000000U | ((ULONG)i << 16) | ((ULONG)i << 8) | (ULONG)i;

    ULONG pos = 128;
    ULONG used_bytes = 0;
    int max_f = frames;
    if (max_f > DT_ANIM_MAX_FRAMES) max_f = DT_ANIM_MAX_FRAMES;

    for (int fi = 0; fi < max_f && pos + 16 <= len; fi++) {
        ULONG fsz = p32le(d + pos);
        UWORD ftype = p16le(d + pos + 4);
        UWORD chunks = p16le(d + pos + 6);
        if (fsz < 16 || pos + fsz > len) break;
        if (ftype == 0xF1FAU) {
            ULONG cpos = pos + 16;
            ULONG fend = pos + fsz;
            for (UWORD ci = 0; ci < chunks && cpos + 6 <= fend; ci++) {
                ULONG csz = p32le(d + cpos);
                UWORD ctype = p16le(d + cpos + 4);
                if (csz < 6 || cpos + csz > fend) break;
                const UBYTE *cd = d + cpos + 6;
                ULONG clen = csz - 6;
                if (ctype == 4 || ctype == 11) { /* COLOR_256 / COLOR_64 */
                    if (clen >= 2) {
                        UWORD pkts = p16le(cd);
                        ULONG cp = 2;
                        int idx = 0;
                        for (UWORD pi = 0; pi < pkts && cp + 2 <= clen; pi++) {
                            idx += cd[cp++];
                            int cnt = cd[cp++];
                            if (cnt == 0) cnt = 256;
                            for (int k = 0; k < cnt && cp + 3 <= clen && idx < 256; k++, idx++) {
                                UBYTE r = cd[cp++], g = cd[cp++], b = cd[cp++];
                                if (ctype == 11) { r = (UBYTE)((r << 2) | (r >> 4)); g = (UBYTE)((g << 2) | (g >> 4)); b = (UBYTE)((b << 2) | (b >> 4)); }
                                pal[idx] = 0xFF000000U | ((ULONG)r << 16) | ((ULONG)g << 8) | b;
                            }
                        }
                    }
                } else if (ctype == 13) { /* BLACK */
                    wb_memset(fb, 0, fb_sz);
                } else if (ctype == 16) { /* LITERAL */
                    ULONG cp = (clen < fb_sz) ? clen : fb_sz;
                    wb_memcpy(fb, cd, cp);
                } else if (ctype == 15) { /* BYTE_RUN */
                    ULONG cp = 0;
                    for (ULONG y = 0; y < h && cp < clen; y++) {
                        cp++; /* skip packet count */
                        ULONG x = 0;
                        while (x < w && cp < clen) {
                            int8_t cnt = (int8_t)cd[cp++];
                            if (cnt >= 0) {
                                UBYTE v = (cp < clen) ? cd[cp++] : 0;
                                for (int k = 0; k < cnt && x < w; k++) fb[y * w + x++] = v;
                            } else {
                                int lit = -cnt;
                                for (int k = 0; k < lit && x < w && cp < clen; k++) fb[y * w + x++] = cd[cp++];
                            }
                        }
                    }
                } else if (ctype == 12) { /* DELTA_FLI */
                    if (clen >= 4) {
                        UWORD start_y = p16le(cd), nlines = p16le(cd + 2);
                        ULONG cp = 4;
                        for (UWORD ly = 0; ly < nlines && start_y + ly < h && cp < clen; ly++) {
                            UBYTE pkts = cd[cp++];
                            ULONG x = 0, y = (ULONG)(start_y + ly);
                            for (UBYTE pi = 0; pi < pkts && cp < clen; pi++) {
                                x += cd[cp++];
                                if (cp >= clen) break;
                                int8_t cnt = (int8_t)cd[cp++];
                                if (cnt >= 0) {
                                    for (int k = 0; k < cnt && x < w && cp < clen; k++) fb[y * w + x++] = cd[cp++];
                                } else {
                                    int rpt = -cnt;
                                    UBYTE v = (cp < clen) ? cd[cp++] : 0;
                                    for (int k = 0; k < rpt && x < w; k++) fb[y * w + x++] = v;
                                }
                            }
                        }
                    }
                } else if (ctype == 7) { /* DELTA_FLC */
                    if (clen >= 2) {
                        UWORD nlines = p16le(cd);
                        ULONG cp = 2, y = 0;
                        for (UWORD li = 0; li < nlines && y < h && cp + 2 <= clen; ) {
                            WORD op = (WORD)p16le(cd + cp); cp += 2;
                            if ((op & 0xC000U) == 0xC000U) {
                                y += (ULONG)(-op);
                            } else if ((op & 0xC000U) == 0x8000U) {
                                fb[y * w + (w - 1)] = (UBYTE)(op & 0xFFU);
                            } else {
                                UWORD pkts = (UWORD)op;
                                ULONG x = 0;
                                for (UWORD pi = 0; pi < pkts && cp + 2 <= clen; pi++) {
                                    x += cd[cp++];
                                    int8_t cnt = (int8_t)cd[cp++];
                                    if (cnt >= 0) {
                                        for (int k = 0; k < cnt && cp + 2 <= clen; k++) {
                                            if (x < w) fb[y * w + x++] = cd[cp];
                                            if (x < w) fb[y * w + x++] = cd[cp + 1];
                                            cp += 2;
                                        }
                                    } else {
                                        int rpt = -cnt;
                                        if (cp + 2 > clen) break;
                                        UBYTE v0 = cd[cp], v1 = cd[cp + 1]; cp += 2;
                                        for (int k = 0; k < rpt; k++) {
                                            if (x < w) fb[y * w + x++] = v0;
                                            if (x < w) fb[y * w + x++] = v1;
                                        }
                                    }
                                }
                                y++; li++;
                            }
                        }
                    }
                }
                cpos += csz;
            }
            ULONG *argb = (ULONG *)wb_malloc((size_t)fb_sz * sizeof(ULONG));
            if (argb) {
                for (ULONG i = 0; i < fb_sz; i++) argb[i] = pal[fb[i]];
                if (dt_push_video_frame(out, argb, w, h, &used_bytes) != 0) wb_free(argb);
            }
        }
        pos += fsz;
    }
    wb_free(fb);
    if (out->anim_count == 0) return -1;
    out->anim_fps = fps;
    out->orig_w = w; out->orig_h = h;
    out->duration_ms = (ULONG)out->anim_count * 1000U / fps;
    wb_strcpy(out->video_codec, magic == 0xAF11U ? "FLI" : "FLC");
    out->dt_GroupID = GID_ANIMATION;
    return 0;
}

/* 3. Creative Voice File (.VOC) */
int dt_decode_voc(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 26) return -1;
    if (wb_memcmp(d, "Creative Voice File\x1A", 20) != 0) return -1;
    UWORD hdr_sz = p16le(d + 20);
    if (hdr_sz < 26 || hdr_sz >= len) return -1;
    ULONG pos = hdr_sz, rate = 11025, ch = 1, bits = 8;
    ULONG max_frames = 131072;
    int16_t *pcm = (int16_t *)wb_malloc((size_t)max_frames * 2 * sizeof(int16_t));
    if (!pcm) return -1;
    ULONG frames = 0;

    while (pos < len) {
        UBYTE btype = d[pos++];
        if (btype == 0) break;
        if (pos + 3 > len) break;
        ULONG bsz = (ULONG)d[pos] | ((ULONG)d[pos + 1] << 8) | ((ULONG)d[pos + 2] << 16);
        pos += 3;
        if (pos + bsz > len) bsz = len - pos;
        if (btype == 1 && bsz > 2) {
            UBYTE tdiv = d[pos], codec = d[pos + 1];
            (void)codec;
            rate = (tdiv < 255) ? (1000000U / (256U - (ULONG)tdiv)) : 22050U;
            ch = 1; bits = 8;
            for (ULONG i = 2; i < bsz && frames < max_frames; i++)
                pcm[frames++] = (int16_t)(((int)d[pos + i] - 128) * 256);
        } else if (btype == 2) {
            for (ULONG i = 0; i < bsz && frames < max_frames; i++)
                pcm[frames++] = (int16_t)(((int)d[pos + i] - 128) * 256);
        } else if (btype == 3 && bsz >= 3) {
            ULONG sil = (ULONG)p16le(d + pos) + 1U;
            for (ULONG i = 0; i < sil && frames < max_frames; i++) pcm[frames++] = 0;
        } else if (btype == 9 && bsz > 12) {
            rate = p32le(d + pos);
            if (rate == 0 || rate > 96000) rate = 22050;
            bits = d[pos + 4];
            ch = d[pos + 5];
            if (ch == 0 || ch > 2) ch = 1;
            const UBYTE *sd = d + pos + 12;
            ULONG slen = bsz - 12;
            if (bits == 16) {
                ULONG step = 2U * ch;
                for (ULONG i = 0; i + step <= slen && frames < max_frames; i += step) {
                    pcm[frames * ch] = ps16le(sd + i);
                    if (ch == 2) pcm[frames * ch + 1] = ps16le(sd + i + 2);
                    frames++;
                }
            } else {
                for (ULONG i = 0; i + ch <= slen && frames < max_frames; i += ch) {
                    pcm[frames * ch] = (int16_t)(((int)sd[i] - 128) * 256);
                    if (ch == 2) pcm[frames * ch + 1] = (int16_t)(((int)sd[i + 1] - 128) * 256);
                    frames++;
                }
            }
        }
        pos += bsz;
    }
    if (frames == 0) { wb_free(pcm); return -1; }
    dt_pcm16_set(out, pcm, frames, rate, (UBYTE)ch, bits == 16);
    wb_free(pcm);
    out->pcm_bits = (UBYTE)bits;
    out->dt_GroupID = GID_SOUND;
    wb_strcpy(out->meta_title, "Creative Voice (.VOC)");
    return 0;
}

/* Compact 5x7 upper-ASCII stroke/bitmap fallback rendered into 8x8 cells for ANSI art */
static const UBYTE g_ansi_pal16[16][3] = {
    {0,0,0}, {170,0,0}, {0,170,0}, {170,85,0},
    {0,0,170}, {170,0,170}, {0,170,170}, {170,170,170},
    {85,85,85}, {255,85,85}, {85,255,85}, {255,255,85},
    {85,85,255}, {255,85,255}, {85,255,255}, {255,255,255}
};

static void ansi_draw_cell(ULONG *px, ULONG pw, ULONG ph, int cx, int cy, UBYTE ch, ULONG fg, ULONG bg) {
    int bx = cx * 8, by = cy * 8;
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
            pu_draw_pixel(px, pw, ph, bx + x, by + y, bg);
    if (ch == ' ' || ch == 0) return;
    if (ch == 0xDB) { /* Full block */
        pu_fill_rect(px, pw, ph, bx, by, bx + 7, by + 7, fg);
        return;
    }
    if (ch == 0xDC) { pu_fill_rect(px, pw, ph, bx, by + 4, bx + 7, by + 7, fg); return; }
    if (ch == 0xDF) { pu_fill_rect(px, pw, ph, bx, by, bx + 7, by + 3, fg); return; }
    if (ch == 0xDD) { pu_fill_rect(px, pw, ph, bx, by, bx + 3, by + 7, fg); return; }
    if (ch == 0xDE) { pu_fill_rect(px, pw, ph, bx + 4, by, bx + 7, by + 7, fg); return; }
    if (ch >= 0xB0 && ch <= 0xB2) { /* Shade blocks */
        int step = (ch == 0xB0) ? 4 : (ch == 0xB1 ? 2 : 1);
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++)
                if (ch == 0xB2 ? ((x + y) & 3) != 0 : ((x + y) % step) == 0)
                    pu_draw_pixel(px, pw, ph, bx + x, by + y, fg);
        return;
    }
    /* Deterministic crisp box/bar/glyph fill for visible characters */
    if (ch == '-' || ch == '_' || ch == '=' || ch == 0xC4 || ch == 0xCD) {
        int ry = (ch == '_') ? 6 : 3;
        pu_fill_rect(px, pw, ph, bx, by + ry, bx + 7, by + ry + (ch == '=' || ch == 0xCD ? 1 : 0), fg);
        return;
    }
    if (ch == '|' || ch == 0xB3 || ch == 0xBA) {
        pu_fill_rect(px, pw, ph, bx + 3, by, bx + (ch == 0xBA ? 4 : 3), by + 7, fg);
        return;
    }
    /* Render readable tiny pixel pattern derived from character bits */
    for (int y = 1; y < 7; y++) {
        for (int x = 1; x < 7; x++) {
            ULONG h = (ULONG)ch * 2654435761U ^ (ULONG)(y * 13 + x * 7);
            if ((h & 3U) == 0 || (y == 1 && (ch & 1)) || (y == 6 && (ch & 2)))
                pu_draw_pixel(px, pw, ph, bx + x, by + y, fg);
        }
    }
}

/* 4. ANSI / ASCII Art (.ANS/.NFO/.DIZ + SAUCE00 metadata) */
int dt_decode_ansi(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    if (!d || !out || len == 0) return -1;
    ULONG eff_len = len;
    char sauce_info[160];
    sauce_info[0] = 0;
    if (len >= 128 && wb_memcmp(d + len - 128, "SAUCE00", 7) == 0) {
        const UBYTE *sc = d + len - 128;
        char title[36], author[24], group[24];
        pu_copy_trim(title, sizeof(title), sc + 7, 35);
        pu_copy_trim(author, sizeof(author), sc + 42, 20);
        pu_copy_trim(group, sizeof(group), sc + 62, 20);
        wb_snprintf(sauce_info, sizeof(sauce_info), "\n[SAUCE] Title: %s | Author: %s | Group: %s\n", title, author, group);
        eff_len = len - 128;
        if (eff_len > 0 && d[eff_len - 1] == 0x1A) eff_len--;
    }
    BOOL has_esc = (pu_mem_find(d, eff_len, "\x1B[", 2) != NULL);
    if (!has_esc && (pu_ext_is(name, ".nfo") || pu_ext_is(name, ".diz"))) {
        ULONG n = eff_len + (ULONG)wb_strlen(sauce_info);
        char *txt = (char *)wb_malloc(n + 1);
        if (!txt) return -1;
        wb_memcpy(txt, d, eff_len);
        wb_strcpy(txt + eff_len, sauce_info);
        if (out->text_buf) wb_free(out->text_buf);
        out->text_buf = txt; out->text_len = n;
        out->dt_GroupID = GID_TEXT;
        return 0;
    }
    /* Render 80-column ANSI canvas (max 32 rows to keep memory compact) */
    int cols = 80, max_rows = 32;
    int cx = 0, cy = 0, max_y = 0, fg_i = 7, bg_i = 0, bold = 0;
    ULONG pw = (ULONG)cols * 8U, ph = (ULONG)max_rows * 8U;
    ULONG *px = (ULONG *)wb_zalloc((size_t)pw * ph * sizeof(ULONG));
    if (!px) return -1;
    for (ULONG i = 0; i < pw * ph; i++) px[i] = 0xFF000000U;

    ULONG i = 0;
    while (i < eff_len && cy < max_rows) {
        UBYTE c = d[i++];
        if (c == 0x1B && i < eff_len && d[i] == '[') {
            i++;
            int vals[8] = {0}, nv = 0, cur = 0, has_d = 0;
            char cmd = 0;
            while (i < eff_len) {
                UBYTE q = d[i++];
                if (q >= '0' && q <= '9') { cur = cur * 10 + (q - '0'); has_d = 1; }
                else if (q == ';') { if (nv < 8) vals[nv++] = cur; cur = 0; has_d = 0; }
                else if (q >= 0x40 && q <= 0x7E) { if (has_d && nv < 8) vals[nv++] = cur; cmd = (char)q; break; }
            }
            if (cmd == 'm') {
                if (nv == 0) { fg_i = 7; bg_i = 0; bold = 0; }
                for (int k = 0; k < nv; k++) {
                    int v = vals[k];
                    if (v == 0) { fg_i = 7; bg_i = 0; bold = 0; }
                    else if (v == 1) bold = 1;
                    else if (v == 22) bold = 0;
                    else if (v >= 30 && v <= 37) fg_i = v - 30;
                    else if (v >= 40 && v <= 47) bg_i = v - 40;
                    else if (v >= 90 && v <= 97) { fg_i = v - 90; bold = 1; }
                }
            } else if (cmd == 'C') { cx += (nv ? vals[0] : 1); if (cx >= cols) cx = cols - 1; }
            else if (cmd == 'D') { cx -= (nv ? vals[0] : 1); if (cx < 0) cx = 0; }
            else if (cmd == 'H' || cmd == 'f') {
                cy = (nv >= 1 && vals[0] > 0) ? vals[0] - 1 : 0;
                cx = (nv >= 2 && vals[1] > 0) ? vals[1] - 1 : 0;
                if (cy >= max_rows) cy = max_rows - 1;
                if (cx >= cols) cx = cols - 1;
            }
        } else if (c == '\r') { cx = 0; }
        else if (c == '\n') { cx = 0; cy++; }
        else if (c == '\t') { cx = (cx + 8) & ~7; if (cx >= cols) { cx = 0; cy++; } }
        else if (c == 0x1A) { break; }
        else {
            int f = fg_i + (bold ? 8 : 0);
            ULONG fgc = 0xFF000000U | ((ULONG)g_ansi_pal16[f][0] << 16) | ((ULONG)g_ansi_pal16[f][1] << 8) | g_ansi_pal16[f][2];
            ULONG bgc = 0xFF000000U | ((ULONG)g_ansi_pal16[bg_i][0] << 16) | ((ULONG)g_ansi_pal16[bg_i][1] << 8) | g_ansi_pal16[bg_i][2];
            ansi_draw_cell(px, pw, ph, cx, cy, c, fgc, bgc);
            if (cy > max_y) max_y = cy;
            if (++cx >= cols) { cx = 0; cy++; }
        }
    }
    ULONG used_h = (ULONG)(max_y + 1) * 8U;
    if (used_h < 64) used_h = 64;
    if (used_h > ph) used_h = ph;
    out->pic_argb = px; out->pic_w = pw; out->pic_h = used_h;
    if (sauce_info[0]) pu_set_fmt_txt(out, GID_PICTURE, sauce_info + 1);
    out->dt_GroupID = GID_PICTURE;
    return 0;
}

/* 5. MS-DOS MZ/ZM EXE, LE/LX (DOS4GW) & .COM */
int dt_decode_dosexe(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    if (!d || !out || len == 0) return -1;
    char txt[512];
    if (len >= 28 && ((d[0] == 'M' && d[1] == 'Z') || (d[0] == 'Z' && d[1] == 'M'))) {
        UWORD cblp = p16le(d + 2), cp = p16le(d + 4), crlc = p16le(d + 6);
        UWORD cparhdr = p16le(d + 8), ss = p16le(d + 14), sp = p16le(d + 16);
        UWORD ip = p16le(d + 20), cs = p16le(d + 22), lfarlc = p16le(d + 24);
        const char *sub = "DOS MZ Real-Mode Executable";
        if (lfarlc >= 0x40 && len >= 64) {
            ULONG e_lfanew = p32le(d + 60);
            if (e_lfanew + 4 <= len) {
                if (d[e_lfanew] == 'L' && d[e_lfanew + 1] == 'E') sub = "DOS/4GW LE Linear Executable";
                else if (d[e_lfanew] == 'L' && d[e_lfanew + 1] == 'X') sub = "OS/2 / DOS LX Linear Executable";
            }
        }
        ULONG img_sz = (ULONG)(cp ? (cp - 1) * 512 + (cblp ? cblp : 512) : 0);
        wb_snprintf(txt, sizeof(txt),
                    "%s\nPages: %u (%lu B)  Header: %u para  Relocs: %u\nEntry CS:IP = %04X:%04X  Stack SS:SP = %04X:%04X\nFile size: %u B\n",
                    sub, (unsigned)cp, (unsigned long)img_sz, (unsigned)cparhdr, (unsigned)crlc,
                    (unsigned)cs, (unsigned)ip, (unsigned)ss, (unsigned)sp, (unsigned)len);
        return pu_set_fmt_txt(out, GID_SYSTEM, txt);
    }
    if (pu_ext_is(name, ".com") && len <= 65536) {
        wb_snprintf(txt, sizeof(txt),
                    "MS-DOS Flat .COM Executable\nLoad address: ORG 0100h  Size: %u bytes\nFirst bytes: %02X %02X %02X %02X\n",
                    (unsigned)len, (unsigned)d[0], (unsigned)(len > 1 ? d[1] : 0),
                    (unsigned)(len > 2 ? d[2] : 0), (unsigned)(len > 3 ? d[3] : 0));
        return pu_set_fmt_txt(out, GID_SYSTEM, txt);
    }
    return -1;
}

/* 6. dBASE III-V (.DBF) & WordPerfect (.WPD/.WP) */
int dt_decode_dbf(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    /* WordPerfect magic: 0xFF 'W' 'P' 'C' */
    if (d[0] == 0xFF && d[1] == 'W' && d[2] == 'P' && d[3] == 'C') {
        ULONG doc_off = p32le(d + 4);
        UBYTE maj = len > 10 ? d[10] : 0, min = len > 11 ? d[11] : 0;
        char txt[256];
        wb_snprintf(txt, sizeof(txt),
                    "WordPerfect Document (.WPD)\nVersion: %u.%u  Document Offset: %u  Size: %u B\n",
                    (unsigned)maj, (unsigned)min, (unsigned)doc_off, (unsigned)len);
        return pu_set_fmt_txt(out, GID_DOCUMENT, txt);
    }
    if (len < 32) return -1;
    UBYTE ver = d[0];
    if (!(ver == 0x03 || ver == 0x83 || ver == 0x04 || ver == 0x05 || ver == 0x8B || ver == 0x30)) return -1;
    ULONG nrecs = p32le(d + 4);
    UWORD hlen = p16le(d + 8), rlen = p16le(d + 10);
    if (hlen < 33 || hlen > len || rlen == 0 || rlen > 8192) return -1;
    int nflds = (int)((hlen - 33) / 32);
    if (nflds <= 0 || nflds > 256) return -1;

    char *buf = (char *)wb_malloc(4096);
    if (!buf) return -1;
    int pos = wb_snprintf(buf, 4096, "dBASE Table (ver 0x%02X) — %u records, %d fields, recLen=%u\n",
                          (unsigned)ver, (unsigned)nrecs, nflds, (unsigned)rlen);
    for (int f = 0; f < nflds && pos < 3600; f++) {
        const UBYTE *fd = d + 32 + f * 32;
        if (fd[0] == 0x0D) break;
        char fn[12]; pu_copy_trim(fn, sizeof(fn), fd, 11);
        pos += wb_snprintf(buf + pos, (size_t)(4096 - pos), "%s%s(%c:%u)",
                           f ? " | " : "", fn, (char)fd[11], (unsigned)fd[16]);
    }
    pos += wb_snprintf(buf + pos, (size_t)(4096 - pos), "\n---\n");
    ULONG max_r = nrecs < 20 ? nrecs : 20;
    for (ULONG r = 0; r < max_r && pos < 3900; r++) {
        ULONG roff = (ULONG)hlen + r * (ULONG)rlen;
        if (roff + rlen > len) break;
        ULONG foff = roff + 1;
        for (int f = 0; f < nflds && pos < 3950; f++) {
            const UBYTE *fd = d + 32 + f * 32;
            if (fd[0] == 0x0D) break;
            UBYTE flen = fd[16];
            if (foff + flen > roff + rlen) break;
            char val[64]; pu_copy_trim(val, sizeof(val), d + foff, flen < 63 ? flen : 63);
            pos += wb_snprintf(buf + pos, (size_t)(4096 - pos), "%s%s", f ? " | " : "", val);
            foff += flen;
        }
        pos += wb_snprintf(buf + pos, (size_t)(4096 - pos), "\n");
    }
    int rc = pu_set_txt(out, GID_DOCUMENT, buf, (ULONG)pos);
    wb_free(buf);
    return rc;
}

/* 7. MS-DOS Archives: CAB (MSCF), Quake PAK (PACK), Doom WAD (IWAD/PWAD) */
int dt_decode_dos_arc(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 12) return -1;
    int cap = 0;
    if (len >= 36 && wb_memcmp(d, "MSCF", 4) == 0) {
        ULONG coff = p32le(d + 16);
        UWORD nfiles = p16le(d + 28);
        ULONG pos = coff;
        for (UWORD i = 0; i < nfiles && i < 128 && pos + 16 < len; i++) {
            ULONG usz = p32le(d + pos);
            pos += 16;
            char fn[96]; size_t k = 0;
            while (pos < len && d[pos] != 0 && k + 1 < sizeof(fn)) fn[k++] = (char)d[pos++];
            fn[k] = 0;
            if (pos < len && d[pos] == 0) pos++;
            pu_add_ent(out, &cap, fn[0] ? fn : "cab_entry", usz, usz, FALSE, coff, 0);
        }
        wb_strcpy(out->arc_format, "CAB");
        out->dt_GroupID = GID_ARCHIVE;
        return out->arc_count > 0 ? 0 : -1;
    }
    if (wb_memcmp(d, "PACK", 4) == 0) {
        ULONG doff = p32le(d + 4), dsz = p32le(d + 8);
        if (doff > len || doff + dsz > len) return -1;
        ULONG nent = dsz / 64U;
        for (ULONG i = 0; i < nent && i < 256; i++) {
            const UBYTE *e = d + doff + i * 64U;
            char fn[60]; pu_copy_trim(fn, sizeof(fn), e, 56);
            ULONG foff = p32le(e + 56), fsz = p32le(e + 60);
            pu_add_ent(out, &cap, fn, fsz, fsz, FALSE, foff, 0);
        }
        wb_strcpy(out->arc_format, "PAK");
        out->dt_GroupID = GID_ARCHIVE;
        return out->arc_count > 0 ? 0 : -1;
    }
    if (wb_memcmp(d, "IWAD", 4) == 0 || wb_memcmp(d, "PWAD", 4) == 0) {
        ULONG nlumps = p32le(d + 4), doff = p32le(d + 8);
        if (doff > len || nlumps > 16384) return -1;
        for (ULONG i = 0; i < nlumps && i < 256 && doff + (i + 1) * 16 <= len; i++) {
            const UBYTE *e = d + doff + i * 16U;
            ULONG loff = p32le(e), lsz = p32le(e + 4);
            char fn[12]; pu_copy_trim(fn, sizeof(fn), e + 8, 8);
            pu_add_ent(out, &cap, fn[0] ? fn : "lump", lsz, lsz, FALSE, loff, 0);
        }
        wb_strcpy(out->arc_format, d[0] == 'I' ? "IWAD" : "PWAD");
        out->dt_GroupID = GID_ARCHIVE;
        return out->arc_count > 0 ? 0 : -1;
    }
    return -1;
}

/* ==================== MS WINDOWS (7) ==================== */

static UWORD t16(const UBYTE *p, BOOL le) { return le ? p16le(p) : p16be(p); }
static ULONG t32(const UBYTE *p, BOOL le) { return le ? p32le(p) : p32be(p); }

static ULONG tiff_read_val(const UBYTE *ent, BOOL le) {
    UWORD tp = t16(ent + 2, le);
    if (tp == 3) return t16(ent + 8, le);
    if (tp == 4) return t32(ent + 8, le);
    if (tp == 1) return ent[8];
    return t32(ent + 8, le);
}

/* 8. TIFF (LE/BE IFD0, multi-strip, 1/4/8/16/24/32bpp, None/PackBits, Photometric 0/1/2/3) */
int dt_decode_tiff(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 8) return -1;
    BOOL le;
    if (d[0] == 'I' && d[1] == 'I') le = TRUE;
    else if (d[0] == 'M' && d[1] == 'M') le = FALSE;
    else return -1;
    if (t16(d + 2, le) != 42) return -1;
    ULONG ifd = t32(d + 4, le);
    if (ifd + 2 > len) return -1;
    UWORD nent = t16(d + ifd, le);
    ULONG w = 0, h = 0, bps = 8, spp = 1, comp = 1, photo = 1;
    ULONG strip_off_ent = 0, strip_cnt_ent = 0, n_strips = 0, n_scnt = 0;
    UWORD strip_off_tp = 4, strip_cnt_tp = 4;
    ULONG strip_off_val = 0, strip_cnt_val = 0;
    ULONG cmap_off = 0, cmap_cnt = 0;

    for (UWORD i = 0; i < nent && ifd + 2 + (ULONG)(i + 1) * 12 <= len; i++) {
        const UBYTE *e = d + ifd + 2 + (ULONG)i * 12;
        UWORD tag = t16(e, le), tp = t16(e + 2, le);
        ULONG cnt = t32(e + 4, le);
        ULONG val = tiff_read_val(e, le);
        switch (tag) {
            case 256: w = val; break;
            case 257: h = val; break;
            case 258: bps = (cnt == 1) ? val : (t32(e + 8, le) + 2 <= len ? t16(d + t32(e + 8, le), le) : 8); break;
            case 259: comp = val; break;
            case 262: photo = val; break;
            case 273: n_strips = cnt; strip_off_tp = tp; strip_off_val = val; strip_off_ent = t32(e + 8, le); break;
            case 277: spp = val; break;
            case 279: n_scnt = cnt; strip_cnt_tp = tp; strip_cnt_val = val; strip_cnt_ent = t32(e + 8, le); break;
            case 320: if (tp == 3) { cmap_off = t32(e + 8, le); cmap_cnt = cnt; } break;
            default: break;
        }
    }
    if (w == 0 || h == 0 || w > 4096 || h > 4096 || n_strips == 0 || spp == 0) return -1;
    if (comp != 1 && comp != 32773) return -1;
    ULONG row_bytes = (w * spp * bps + 7U) / 8U;
    ULONG raw_sz = row_bytes * h;
    if (raw_sz == 0 || raw_sz > 16U * 1024U * 1024U) return -1;
    UBYTE *raw = (UBYTE *)wb_zalloc(raw_sz);
    if (!raw) return -1;
    ULONG dp = 0;
    for (ULONG s = 0; s < n_strips && dp < raw_sz; s++) {
        ULONG so = 0, sc = 0;
        if (n_strips == 1) so = strip_off_val;
        else {
            ULONG esz = (strip_off_tp == 3) ? 2U : 4U;
            if (strip_off_ent + (s + 1U) * esz > len) break;
            so = (esz == 2U) ? t16(d + strip_off_ent + s * 2U, le) : t32(d + strip_off_ent + s * 4U, le);
        }
        if (so >= len) break;
        if (n_scnt == 0) sc = len - so;
        else if (n_scnt == 1 && n_strips == 1) sc = strip_cnt_val;
        else if (s < n_scnt) {
            ULONG esz = (strip_cnt_tp == 3) ? 2U : 4U;
            if (strip_cnt_ent + (s + 1U) * esz > len) sc = len - so;
            else sc = (esz == 2U) ? t16(d + strip_cnt_ent + s * 2U, le) : t32(d + strip_cnt_ent + s * 4U, le);
        } else sc = len - so;
        if (so + sc > len) sc = len - so;
        if (comp == 1) {
            ULONG cp = (dp + sc <= raw_sz) ? sc : (raw_sz - dp);
            wb_memcpy(raw + dp, d + so, cp);
            dp += cp;
        } else {
            ULONG sp = 0;
            while (sp < sc && dp < raw_sz) {
                int8_t n = (int8_t)d[so + sp++];
                if (n >= 0) {
                    ULONG cnt = (ULONG)n + 1U;
                    for (ULONG k = 0; k < cnt && sp < sc && dp < raw_sz; k++) raw[dp++] = d[so + sp++];
                } else if (n > -128) {
                    ULONG cnt = (ULONG)(1 - n);
                    UBYTE v = (sp < sc) ? d[so + sp++] : 0;
                    for (ULONG k = 0; k < cnt && dp < raw_sz; k++) raw[dp++] = v;
                }
            }
        }
    }

    ULONG pal[256];
    for (int i = 0; i < 256; i++) {
        UBYTE g = (photo == 0) ? (UBYTE)(255 - i) : (UBYTE)i;
        pal[i] = 0xFF000000U | ((ULONG)g << 16) | ((ULONG)g << 8) | g;
    }
    if (photo == 3 && cmap_off && cmap_cnt >= 3 && cmap_off + cmap_cnt * 2 <= len) {
        ULONG nc = cmap_cnt / 3;
        if (nc > 256) nc = 256;
        for (ULONG i = 0; i < nc; i++) {
            UBYTE r = (UBYTE)(t16(d + cmap_off + i * 2, le) >> 8);
            UBYTE g = (UBYTE)(t16(d + cmap_off + (nc + i) * 2, le) >> 8);
            UBYTE b = (UBYTE)(t16(d + cmap_off + (2 * nc + i) * 2, le) >> 8);
            pal[i] = 0xFF000000U | ((ULONG)r << 16) | ((ULONG)g << 8) | b;
        }
    }

    ULONG *px = (ULONG *)wb_zalloc((size_t)w * h * sizeof(ULONG));
    if (!px) { wb_free(raw); return -1; }
    for (ULONG y = 0; y < h; y++) {
        const UBYTE *r = raw + y * row_bytes;
        if (y * row_bytes >= dp) break;
        for (ULONG x = 0; x < w; x++) {
            if (photo == 2 && spp >= 3 && bps == 8) {
                ULONG off = x * spp;
                if (off + 2 < row_bytes) {
                    ULONG a = (spp >= 4 && off + 3 < row_bytes) ? r[off + 3] : 255U;
                    px[y * w + x] = (a << 24) | ((ULONG)r[off] << 16) | ((ULONG)r[off + 1] << 8) | r[off + 2];
                }
            } else if (photo == 2 && spp >= 3 && bps == 16) {
                ULONG off = x * spp * 2U;
                if (off + 5 < row_bytes) {
                    UBYTE rr = (UBYTE)(t16(r + off, le) >> 8);
                    UBYTE gg = (UBYTE)(t16(r + off + 2, le) >> 8);
                    UBYTE bb = (UBYTE)(t16(r + off + 4, le) >> 8);
                    UBYTE aa = (spp >= 4 && off + 7 < row_bytes) ? (UBYTE)(t16(r + off + 6, le) >> 8) : 255U;
                    px[y * w + x] = ((ULONG)aa << 24) | ((ULONG)rr << 16) | ((ULONG)gg << 8) | bb;
                }
            } else if (bps == 16) {
                ULONG off = x * spp * 2U;
                UBYTE g = (off + 1 < row_bytes) ? (UBYTE)(t16(r + off, le) >> 8) : 0;
                if (photo == 0) g = (UBYTE)(255 - g);
                px[y * w + x] = 0xFF000000U | ((ULONG)g << 16) | ((ULONG)g << 8) | g;
            } else if (bps == 8) {
                px[y * w + x] = pal[x < row_bytes ? r[x] : 0];
            } else if (bps == 4) {
                UBYTE v = (UBYTE)((x & 1) ? (r[x >> 1] & 0x0FU) : (r[x >> 1] >> 4));
                px[y * w + x] = (photo == 3) ? pal[v] : (0xFF000000U | (ULONG)(photo == 0 ? 255 - v * 17 : v * 17) * 0x010101U);
            } else if (bps == 1) {
                UBYTE bit = (UBYTE)((r[x >> 3] >> (7 - (x & 7))) & 1U);
                UBYTE c = (photo == 0) ? (bit ? 0 : 255) : (bit ? 255 : 0);
                px[y * w + x] = 0xFF000000U | ((ULONG)c << 16) | ((ULONG)c << 8) | c;
            }
        }
    }
    wb_free(raw);
    out->pic_argb = px; out->pic_w = w; out->pic_h = h;
    out->dt_GroupID = GID_PICTURE;
    return 0;
}

static int decode_cur_payload(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (len < 22 || p16le(d) != 0 || p16le(d + 2) != 2) return -1;
    UWORD cnt = p16le(d + 4);
    if (cnt == 0) return -1;
    ULONG off = p32le(d + 18), sz = p32le(d + 14);
    if (off + sz > len || sz < 16) return -1;
    const UBYTE *p = d + off;
    if (sz >= 8 && p[0] == 137 && p[1] == 'P' && p[2] == 'N' && p[3] == 'G')
        return dt_decode_png(p, sz, out);
    if (sz >= 40 && p32le(p) == 40) {
        ULONG w = p32le(p + 4), hh = p32le(p + 8);
        ULONG h = hh / 2U;
        UWORD bpp = p16le(p + 14);
        if (w == 0 || h == 0 || w > 512 || h > 512) return -1;
        ULONG *px = (ULONG *)wb_zalloc((size_t)w * h * sizeof(ULONG));
        if (!px) return -1;
        ULONG pal_off = 40;
        ULONG ncolors = (bpp <= 8) ? (1U << bpp) : 0;
        ULONG xor_off = pal_off + ncolors * 4U;
        ULONG stride = ((w * bpp + 31U) / 32U) * 4U;
        for (ULONG y = 0; y < h; y++) {
            ULONG sy = h - 1 - y;
            ULONG roff = xor_off + sy * stride;
            if (roff >= sz) continue;
            for (ULONG x = 0; x < w; x++) {
                if (bpp == 32 && roff + x * 4 + 3 < sz) {
                    const UBYTE *q = p + roff + x * 4;
                    px[y * w + x] = ((ULONG)q[3] << 24) | ((ULONG)q[2] << 16) | ((ULONG)q[1] << 8) | q[0];
                } else if (bpp == 24 && roff + x * 3 + 2 < sz) {
                    const UBYTE *q = p + roff + x * 3;
                    px[y * w + x] = 0xFF000000U | ((ULONG)q[2] << 16) | ((ULONG)q[1] << 8) | q[0];
                } else if (bpp <= 8 && ncolors > 0) {
                    UBYTE idx = 0;
                    if (bpp == 8 && roff + x < sz) idx = p[roff + x];
                    else if (bpp == 4 && roff + (x >> 1) < sz) idx = (UBYTE)((x & 1) ? (p[roff + (x >> 1)] & 0x0F) : (p[roff + (x >> 1)] >> 4));
                    else if (bpp == 1 && roff + (x >> 3) < sz) idx = (UBYTE)((p[roff + (x >> 3)] >> (7 - (x & 7))) & 1);
                    const UBYTE *c = p + pal_off + (ULONG)idx * 4U;
                    if (pal_off + (ULONG)idx * 4U + 3 < sz)
                        px[y * w + x] = 0xFF000000U | ((ULONG)c[2] << 16) | ((ULONG)c[1] << 8) | c[0];
                }
            }
        }
        out->pic_argb = px; out->pic_w = w; out->pic_h = h;
        out->dt_GroupID = GID_PICTURE;
        return 0;
    }
    return -1;
}

/* 9. Windows Cursor (.CUR) & Animated Cursor (RIFF ACON .ANI) */
int dt_decode_cur_ani(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 12) return -1;
    if (wb_memcmp(d, "RIFF", 4) == 0 && wb_memcmp(d + 8, "ACON", 4) == 0) {
        ULONG pos = 12, used = 0;
        while (pos + 8 <= len) {
            ULONG csz = p32le(d + pos + 4);
            if (pos + 8 + csz > len) break;
            if (wb_memcmp(d + pos, "LIST", 4) == 0 && csz >= 4 && wb_memcmp(d + pos + 8, "fram", 4) == 0) {
                ULONG sp = pos + 12, send = pos + 8 + csz;
                while (sp + 8 <= send && out->anim_count < DT_ANIM_MAX_FRAMES) {
                    ULONG ssz = p32le(d + sp + 4);
                    if (sp + 8 + ssz > send) break;
                    if (wb_memcmp(d + sp, "icon", 4) == 0) {
                        dt_object_t tmp; wb_memset(&tmp, 0, sizeof(tmp));
                        if (decode_cur_payload(d + sp + 8, ssz, &tmp) == 0 && tmp.pic_argb)
                            if (dt_push_video_frame(out, tmp.pic_argb, tmp.pic_w, tmp.pic_h, &used) != 0) wb_free(tmp.pic_argb);
                    }
                    sp += 8 + ((ssz + 1) & ~1U);
                }
            }
            pos += 8 + ((csz + 1) & ~1U);
        }
        if (out->anim_count == 0) return -1;
        out->anim_fps = 6;
        out->dt_GroupID = GID_ANIMATION;
        wb_strcpy(out->video_codec, "ANI");
        return 0;
    }
    return decode_cur_payload(d, len, out);
}

/* 10. Windows Metafile (WMF) & Enhanced Metafile (EMF) */
int dt_decode_wmf_emf(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 22) return -1;
    ULONG w = 320, h = 240;
    ULONG *px = NULL;
    if (len >= 88 && p32le(d) == 1 && wb_memcmp(d + 40, " EMF", 4) == 0) {
        int32_t bl = ps32le(d + 8), bt = ps32le(d + 12), br = ps32le(d + 16), bb = ps32le(d + 20);
        int bw = br > bl ? br - bl : 320, bh = bb > bt ? bb - bt : 240;
        if (bw > 512) bw = 512;
        if (bh > 512) bh = 512;
        if (bw < 32) bw = 320;
        if (bh < 32) bh = 240;
        w = (ULONG)bw; h = (ULONG)bh;
        px = (ULONG *)wb_zalloc((size_t)w * h * sizeof(ULONG));
        if (!px) return -1;
        for (ULONG i = 0; i < w * h; i++) px[i] = 0xFFFFFFFFU;
        ULONG pos = 0, curx = 0, cury = 0;
        while (pos + 8 <= len) {
            ULONG rtp = p32le(d + pos), rsz = p32le(d + pos + 4);
            if (rsz < 8 || pos + rsz > len) break;
            if (rtp == 14) break; /* EMR_EOF */
            if (rtp == 27 && rsz >= 16) { curx = (ULONG)(ps32le(d + pos + 8) - bl); cury = (ULONG)(ps32le(d + pos + 12) - bt); }
            else if (rtp == 54 && rsz >= 16) {
                ULONG nx = (ULONG)(ps32le(d + pos + 8) - bl), ny = (ULONG)(ps32le(d + pos + 12) - bt);
                pu_draw_line(px, w, h, (int)curx, (int)cury, (int)nx, (int)ny, 0xFF000080U);
                curx = nx; cury = ny;
            } else if (rtp == 43 && rsz >= 24) {
                pu_fill_rect(px, w, h, ps32le(d + pos + 8) - bl, ps32le(d + pos + 12) - bt,
                             ps32le(d + pos + 16) - bl, ps32le(d + pos + 20) - bt, 0xFF336699U);
            }
            pos += rsz;
        }
        out->pic_argb = px; out->pic_w = w; out->pic_h = h;
        out->dt_GroupID = GID_PICTURE;
        return 0;
    }
    ULONG off = 0;
    int left = 0, top = 0, right = 320, bot = 240;
    if (p32le(d) == 0x9AC6CDD7U) {
        left = ps16le(d + 6); top = ps16le(d + 8); right = ps16le(d + 10); bot = ps16le(d + 12);
        off = 22;
    }
    if (off + 18 > len) return -1;
    UWORD mtype = p16le(d + off), hsize = p16le(d + off + 2);
    if (!((mtype == 1 || mtype == 2) && hsize == 9)) return -1;
    int dw = right - left, dh = bot - top;
    if (dw <= 0) dw = 320;
    if (dh <= 0) dh = 240;
    if (dw > 512) dw = 512;
    if (dh > 512) dh = 512;
    w = (ULONG)dw; h = (ULONG)dh;
    px = (ULONG *)wb_zalloc((size_t)w * h * sizeof(ULONG));
    if (!px) return -1;
    for (ULONG i = 0; i < w * h; i++) px[i] = 0xFFFFFFFFU;
    ULONG pos = off + 18;
    int cx = 0, cy = 0;
    while (pos + 6 <= len) {
        ULONG rwords = p32le(d + pos);
        UWORD fn = p16le(d + pos + 4);
        if (rwords < 3 || pos + rwords * 2 > len) break;
        if (fn == 0) break;
        if (fn == 0x0214 && rwords >= 5) { cy = ps16le(d + pos + 6) - top; cx = ps16le(d + pos + 8) - left; }
        else if (fn == 0x0213 && rwords >= 5) {
            int ny = ps16le(d + pos + 6) - top, nx = ps16le(d + pos + 8) - left;
            pu_draw_line(px, w, h, cx, cy, nx, ny, 0xFF000000U); cx = nx; cy = ny;
        } else if (fn == 0x041B && rwords >= 7) {
            pu_fill_rect(px, w, h, ps16le(d + pos + 12) - left, ps16le(d + pos + 10) - top,
                         ps16le(d + pos + 8) - left, ps16le(d + pos + 6) - top, 0xFF4477AAU);
        }
        pos += rwords * 2;
    }
    out->pic_argb = px; out->pic_w = w; out->pic_h = h;
    out->dt_GroupID = GID_PICTURE;
    return 0;
}

/* 11. Windows PE / PE32+ / Win16 NE */
int dt_decode_pe(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 64) return -1;
    if (!((d[0] == 'M' && d[1] == 'Z') || (d[0] == 'Z' && d[1] == 'M'))) return -1;
    ULONG off = p32le(d + 60);
    if (off + 24 > len) return -1;
    char txt[512];
    if (d[off] == 'N' && d[off + 1] == 'E') {
        wb_snprintf(txt, sizeof(txt),
                    "Windows 16-bit NE Executable\nLinker: %u.%u  EntryTbl: %u B  Segs: %u  FileSize: %u B\n",
                    (unsigned)d[off + 2], (unsigned)d[off + 3], (unsigned)p16le(d + off + 6),
                    (unsigned)p16le(d + off + 28), (unsigned)len);
        return pu_set_fmt_txt(out, GID_SYSTEM, txt);
    }
    if (wb_memcmp(d + off, "PE\0\0", 4) != 0) return -1;
    UWORD mach = p16le(d + off + 4), nsec = p16le(d + off + 6);
    UWORD optsz = p16le(d + off + 20);
    const char *mstr = (mach == 0x014C) ? "x86" : (mach == 0x8664 ? "x86-64" : (mach == 0xAA64 ? "ARM64" : "Other"));
    UWORD omag = (off + 24 + 2 <= len) ? p16le(d + off + 24) : 0;
    BOOL pe64 = (omag == 0x020B);
    ULONG ep = (off + 24 + 20 <= len) ? p32le(d + off + 24 + 16) : 0;
    int pos = wb_snprintf(txt, sizeof(txt),
                          "Windows %s Executable (%s)\nSections: %u  EntryRVA: 0x%08X  FileSize: %u B\n",
                          pe64 ? "PE32+" : "PE32", mstr, (unsigned)nsec, (unsigned)ep, (unsigned)len);
    ULONG sec_off = off + 24 + optsz;
    for (UWORD i = 0; i < nsec && i < 12 && sec_off + 40 <= len && pos < 440; i++, sec_off += 40) {
        char sn[10]; pu_copy_trim(sn, sizeof(sn), d + sec_off, 8);
        pos += wb_snprintf(txt + pos, sizeof(txt) - (size_t)pos, "  [%u] %-8s vsize=%u raw=%u\n",
                           (unsigned)i, sn, (unsigned)p32le(d + sec_off + 8), (unsigned)p32le(d + sec_off + 16));
    }
    return pu_set_fmt_txt(out, GID_SYSTEM, txt);
}

/* 12. Microsoft OLE2 Compound File Binary Format (.DOC/.XLS/.PPT/.MSG) */
int dt_decode_ole2(const UBYTE *d, ULONG len, dt_object_t *out) {
    static const UBYTE sig[8] = {0xD0,0xCF,0x11,0xE0,0xA1,0xB1,0x1A,0xE1};
    if (!d || !out || len < 512 || wb_memcmp(d, sig, 8) != 0) return -1;
    UWORD sshift = p16le(d + 30);
    ULONG ssz = (sshift >= 7 && sshift <= 12) ? (1U << sshift) : 512U;
    ULONG dir_sec = p32le(d + 48);
    char txt[1024];
    int pos = wb_snprintf(txt, sizeof(txt), "Microsoft OLE2 Compound Document\nSector: %u B  DirSector: %u  Size: %u B\nStreams:\n",
                          (unsigned)ssz, (unsigned)dir_sec, (unsigned)len);
    ULONG doff = (dir_sec + 1U) * ssz;
    for (int i = 0; i < 16 && doff + (ULONG)(i + 1) * 128U <= len && pos < 940; i++) {
        const UBYTE *e = d + doff + (ULONG)i * 128U;
        UWORD nlen = p16le(e + 64);
        UBYTE etype = e[66];
        if (etype == 0 || nlen < 2 || nlen > 64) continue;
        char nm[34]; size_t k = 0;
        for (UWORD j = 0; j + 1 < nlen && k + 1 < sizeof(nm); j += 2) {
            UBYTE c = e[j];
            if (c >= 32 && c < 127) nm[k++] = (char)c;
        }
        nm[k] = 0;
        ULONG sz = p32le(e + 120);
        if (k) pos += wb_snprintf(txt + pos, sizeof(txt) - (size_t)pos, "  - %s (%u B)\n", nm, (unsigned)sz);
    }
    return pu_set_fmt_txt(out, GID_DOCUMENT, txt);
}

/* 13. Windows Metadata: .LNK, .CHM (ITSF), .HLP (0x00035F3F), .INI/.INF/.REG */
int dt_decode_winmeta(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    if (!d || !out || len < 4) return -1;
    char txt[512];
    if (len >= 76 && p32le(d) == 0x0000004CU) {
        ULONG flags = p32le(d + 20), fsize = p32le(d + 52);
        wb_snprintf(txt, sizeof(txt),
                    "Windows Shell Link (.LNK)\nFlags: 0x%08X  TargetSize: %u B  Hotkey: 0x%04X\n",
                    (unsigned)flags, (unsigned)fsize, (unsigned)p16le(d + 64));
        return pu_set_fmt_txt(out, GID_DOCUMENT, txt);
    }
    if (len >= 56 && wb_memcmp(d, "ITSF", 4) == 0) {
        wb_snprintf(txt, sizeof(txt),
                    "Microsoft HTML Help (.CHM)\nITSF Version: %u  HeaderLen: %u B  FileSize: %u B\n",
                    (unsigned)p32le(d + 4), (unsigned)p32le(d + 8), (unsigned)len);
        return pu_set_fmt_txt(out, GID_DOCUMENT, txt);
    }
    if (len >= 16 && p32le(d) == 0x00035F3FU) {
        wb_snprintf(txt, sizeof(txt),
                    "Windows Help File (.HLP)\nDirectoryStart: 0x%08X  EntireFileSize: %u B\n",
                    (unsigned)p32le(d + 4), (unsigned)p32le(d + 12));
        return pu_set_fmt_txt(out, GID_DOCUMENT, txt);
    }
    if (pu_ext_is(name, ".ini") || pu_ext_is(name, ".inf") || pu_ext_is(name, ".reg")) {
        return pu_set_txt(out, GID_TEXT, (const char *)d, len);
    }
    return -1;
}

/* 14. Virtual Disk Images: VHD (conectix), VMDK (KDMV), VDI (VirtualBox) */
int dt_decode_vhd(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    (void)name;
    if (!d || !out || len < 64) return -1;
    char txt[256];
    if (len >= 512 && (wb_memcmp(d + len - 512, "conectix", 8) == 0 || wb_memcmp(d, "conectix", 8) == 0)) {
        const UBYTE *f = (wb_memcmp(d + len - 512, "conectix", 8) == 0) ? (d + len - 512) : d;
        ULONG dtype = p32be(f + 60);
        ULONG csz_mb = (ULONG)((((uint64_t)p32be(f + 48) << 32) | p32be(f + 52)) / (1024U * 1024U));
        wb_strcpy(out->disk_format, "VHD");
        wb_strcpy(out->disk_fs, dtype == 2 ? "Fixed" : (dtype == 3 ? "Dynamic" : "Differencing"));
        wb_strcpy(out->disk_label, "Hyper-V VHD");
        out->disk_sector_size = 512;
        out->disk_sectors = len / 512U;
        wb_snprintf(txt, sizeof(txt), "Microsoft VHD Disk Image\nType: %s  VirtualSize: %u MiB  FileSize: %u B\n",
                    out->disk_fs, (unsigned)csz_mb, (unsigned)len);
        return pu_set_fmt_txt(out, GID_DISKIMAGE, txt);
    }
    if (wb_memcmp(d, "KDMV", 4) == 0) {
        wb_strcpy(out->disk_format, "VMDK");
        wb_strcpy(out->disk_fs, "Sparse");
        wb_strcpy(out->disk_label, "VMware VMDK");
        out->disk_sector_size = 512;
        out->disk_sectors = len / 512U;
        wb_snprintf(txt, sizeof(txt), "VMware VMDK Virtual Disk\nVersion: %u  FileSize: %u B\n",
                    (unsigned)p32le(d + 4), (unsigned)len);
        return pu_set_fmt_txt(out, GID_DISKIMAGE, txt);
    }
    if (pu_mem_find(d, len < 64 ? len : 64, "<<< Oracle VM VirtualBox", 24) != NULL) {
        wb_strcpy(out->disk_format, "VDI");
        wb_strcpy(out->disk_fs, "VDI");
        wb_strcpy(out->disk_label, "VirtualBox VDI");
        out->disk_sector_size = 512;
        out->disk_sectors = len / 512U;
        wb_snprintf(txt, sizeof(txt), "VirtualBox VDI Disk Image\nFileSize: %u B\n", (unsigned)len);
        return pu_set_fmt_txt(out, GID_DISKIMAGE, txt);
    }
    return -1;
}

/* ==================== LINUX / UNIX (7) ==================== */

static ULONG xpm_parse_color(const char *s) {
    while (*s == ' ' || *s == '\t') s++;
    if (wb_strnicmp(s, "none", 4) == 0) return 0x00000000U;
    if (s[0] == '#') {
        int h[12], n = 0;
        while (n < 12 && pu_hex_val(s[1 + n]) >= 0) { h[n] = pu_hex_val(s[1 + n]); n++; }
        if (n == 6) return 0xFF000000U | ((ULONG)((h[0] << 4) | h[1]) << 16) | ((ULONG)((h[2] << 4) | h[3]) << 8) | (ULONG)((h[4] << 4) | h[5]);
        if (n == 3) return 0xFF000000U | ((ULONG)(h[0] * 17) << 16) | ((ULONG)(h[1] * 17) << 8) | (ULONG)(h[2] * 17);
    }
    if (wb_strnicmp(s, "white", 5) == 0) return 0xFFFFFFFFU;
    if (wb_strnicmp(s, "black", 5) == 0) return 0xFF000000U;
    if (wb_strnicmp(s, "red", 3) == 0)   return 0xFFFF0000U;
    if (wb_strnicmp(s, "green", 5) == 0) return 0xFF00FF00U;
    if (wb_strnicmp(s, "blue", 4) == 0)  return 0xFF0000FFU;
    if (wb_strnicmp(s, "yellow", 6) == 0) return 0xFFFFFF00U;
    if (wb_strnicmp(s, "cyan", 4) == 0)  return 0xFF00FFFFU;
    if (wb_strnicmp(s, "magenta", 7) == 0) return 0xFFFF00FFU;
    if (wb_strnicmp(s, "gray", 4) == 0 || wb_strnicmp(s, "grey", 4) == 0) return 0xFF808080U;
    return 0xFF404040U;
}

static int next_quoted(const char **pp, const char *end, char *out, size_t osz) {
    const char *p = *pp;
    while (p < end && *p != '"') p++;
    if (p >= end) return -1;
    p++;
    size_t k = 0;
    while (p < end && *p != '"') {
        if (k + 1 < osz) out[k++] = *p;
        p++;
    }
    out[k] = 0;
    if (p < end) p++;
    *pp = p;
    return 0;
}

/* 15. X11 XPM & XBM */
int dt_decode_xpm_xbm(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    const char *s = (const char *)d;
    const char *end = s + len;
    if (pu_mem_find(d, len < 256 ? len : 256, "/* XPM */", 9) != NULL || pu_ext_is(name, ".xpm")) {
        char hdr[128];
        if (next_quoted(&s, end, hdr, sizeof(hdr)) != 0) return -1;
        int w = 0, h = 0, nc = 0, cpp = 1;
        const char *q = hdr;
        int *ptrs[4] = {&w, &h, &nc, &cpp};
        for (int i = 0; i < 4; i++) {
            while (*q == ' ' || *q == '\t') q++;
            int v = 0;
            while (*q >= '0' && *q <= '9') v = v * 10 + (*q++ - '0');
            *ptrs[i] = v;
        }
        if (w <= 0 || h <= 0 || w > 512 || h > 512 || nc <= 0 || nc > 256 || cpp <= 0 || cpp > 4) return -1;
        char *keys = (char *)wb_zalloc(256U * 5U);
        ULONG *vals = (ULONG *)wb_zalloc(256U * sizeof(ULONG));
        if (!keys || !vals) { wb_free(keys); wb_free(vals); return -1; }
        for (int i = 0; i < nc; i++) {
            char line[128];
            if (next_quoted(&s, end, line, sizeof(line)) != 0) { wb_free(keys); wb_free(vals); return -1; }
            int cl = (int)wb_strlen(line);
            if (cl < cpp) { wb_free(keys); wb_free(vals); return -1; }
            wb_memcpy(keys + i * 5, line, (size_t)cpp);
            keys[i * 5 + cpp] = 0;
            const char *cp = line + cpp;
            while (*cp) {
                while (*cp == ' ' || *cp == '\t') cp++;
                if (*cp == 'c' && (cp[1] == ' ' || cp[1] == '\t')) { vals[i] = xpm_parse_color(cp + 2); break; }
                while (*cp && *cp != ' ' && *cp != '\t') cp++;
            }
        }
        ULONG *px = (ULONG *)wb_zalloc((size_t)w * (size_t)h * sizeof(ULONG));
        char *row = (char *)wb_zalloc(2048U);
        if (!px || !row) { wb_free(px); wb_free(row); wb_free(keys); wb_free(vals); return -1; }
        for (int y = 0; y < h; y++) {
            if (next_quoted(&s, end, row, 2048U) != 0) break;
            for (int x = 0; x < w; x++) {
                if ((x + 1) * cpp > (int)wb_strlen(row)) break;
                ULONG col = 0xFF000000U;
                for (int ci = 0; ci < nc; ci++) {
                    if (wb_memcmp(row + x * cpp, keys + ci * 5, (size_t)cpp) == 0) { col = vals[ci]; break; }
                }
                px[(ULONG)y * (ULONG)w + (ULONG)x] = col;
            }
        }
        wb_free(row);
        wb_free(keys);
        wb_free(vals);
        out->pic_argb = px; out->pic_w = (ULONG)w; out->pic_h = (ULONG)h;
        out->dt_GroupID = GID_PICTURE;
        return 0;
    }
    if (pu_mem_find(d, len < 256 ? len : 256, "_width", 6) != NULL || pu_ext_is(name, ".xbm")) {
        int w = 0, h = 0;
        const UBYTE *wp = pu_mem_find(d, len, "_width", 6);
        const UBYTE *hp = pu_mem_find(d, len, "_height", 7);
        if (!wp || !hp) return -1;
        const char *p = (const char *)wp + 6;
        while (p < end && (*p < '0' || *p > '9')) p++;
        while (p < end && *p >= '0' && *p <= '9') w = w * 10 + (*p++ - '0');
        p = (const char *)hp + 7;
        while (p < end && (*p < '0' || *p > '9')) p++;
        while (p < end && *p >= '0' && *p <= '9') h = h * 10 + (*p++ - '0');
        if (w <= 0 || h <= 0 || w > 512 || h > 512) return -1;
        const UBYTE *bp = pu_mem_find(d, len, "{", 1);
        if (!bp) return -1;
        p = (const char *)bp + 1;
        ULONG *px = (ULONG *)wb_zalloc((size_t)w * (size_t)h * sizeof(ULONG));
        if (!px) return -1;
        int stride = (w + 7) / 8;
        for (int y = 0; y < h; y++) {
            for (int bx = 0; bx < stride; bx++) {
                while (p < end && *p != '0' && !(*p >= '1' && *p <= '9')) p++;
                if (p >= end) break;
                int v = 0;
                if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
                    p += 2;
                    while (p < end && pu_hex_val(*p) >= 0) v = (v << 4) | pu_hex_val(*p++);
                } else {
                    while (p < end && *p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
                }
                for (int bit = 0; bit < 8 && bx * 8 + bit < w; bit++)
                    px[(ULONG)y * (ULONG)w + (ULONG)(bx * 8 + bit)] = ((v >> bit) & 1) ? 0xFF000000U : 0xFFFFFFFFU;
            }
        }
        out->pic_argb = px; out->pic_w = (ULONG)w; out->pic_h = (ULONG)h;
        out->dt_GroupID = GID_PICTURE;
        return 0;
    }
    return -1;
}

/* 16. Linux/UNIX ELF32/64 (LE/BE) */
int dt_decode_elf(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 52) return -1;
    if (d[0] != 0x7F || d[1] != 'E' || d[2] != 'L' || d[3] != 'F') return -1;
    BOOL is64 = (d[4] == 2), le = (d[5] == 1);
    UWORD tp = t16(d + 16, le), mach = t16(d + 18, le);
    ULONG entry = is64 ? (len >= 32 ? t32(d + 28, le) : 0) : t32(d + 24, le);
    UWORD phnum = is64 ? (len >= 58 ? t16(d + 56, le) : 0) : t16(d + 44, le);
    UWORD shnum = is64 ? (len >= 62 ? t16(d + 60, le) : 0) : t16(d + 48, le);
    const char *mstr = (mach == 4) ? "m68k" : (mach == 3 ? "x86" : (mach == 62 ? "x86-64" : (mach == 183 ? "ARM64" : "Other")));
    const char *tstr = (tp == 2) ? "EXEC" : (tp == 3 ? "DYN/SO" : (tp == 1 ? "REL" : "Other"));
    char txt[512];
    wb_snprintf(txt, sizeof(txt),
                "ELF%s %s Executable (%s, %s)\nEntry: 0x%08X  ProgramHeaders: %u  Sections: %u  Size: %u B\n",
                is64 ? "64" : "32", le ? "LE" : "BE", mstr, tstr,
                (unsigned)entry, (unsigned)phnum, (unsigned)shnum, (unsigned)len);
    return pu_set_fmt_txt(out, GID_SYSTEM, txt);
}

/* 17. Debian .DEB / UNIX ar Archive (!<arch>\n) */
int dt_decode_deb_ar(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    if (!d || !out || len < 68 || wb_memcmp(d, "!<arch>\n", 8) != 0) return -1;
    int cap = 0;
    ULONG pos = 8;
    while (pos + 60 <= len) {
        if (d[pos + 58] != 0x60 || d[pos + 59] != 0x0A) break;
        char fn[20]; pu_copy_trim(fn, sizeof(fn), d + pos, 16);
        size_t fl = wb_strlen(fn);
        if (fl > 0 && fn[fl - 1] == '/') fn[fl - 1] = 0;
        ULONG sz = pu_parse_dec_len(d + pos + 48, 10);
        if (pos + 60 + sz > len) break;
        pu_add_ent(out, &cap, fn[0] ? fn : "ar_member", sz, sz, FALSE, pos + 60, 0);
        pos += 60 + ((sz + 1U) & ~1U);
    }
    if (out->arc_count == 0) return -1;
    wb_strcpy(out->arc_format, pu_ext_is(name, ".deb") ? "DEB" : "AR");
    out->dt_GroupID = GID_ARCHIVE;
    return 0;
}

/* 18. Red Hat RPM Package (0xEDABEADB) */
int dt_decode_rpm(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 96 || p32be(d) != 0xEDABEADBU) return -1;
    char pkg[68]; pu_copy_trim(pkg, sizeof(pkg), d + 10, 66);
    int cap = 0;
    pu_add_ent(out, &cap, pkg[0] ? pkg : "rpm_payload", len - 96, len - 96, FALSE, 96, 0);
    wb_strcpy(out->arc_format, "RPM");
    out->dt_GroupID = GID_ARCHIVE;
    return 0;
}

/* 19. UNIX CPIO (newc 070701 / crc 070702 / odc 070707) */
int dt_decode_cpio(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 76) return -1;
    int cap = 0;
    ULONG pos = 0;
    while (pos + 76 <= len) {
        if (pos + 110 <= len && (wb_memcmp(d + pos, "070701", 6) == 0 || wb_memcmp(d + pos, "070702", 6) == 0)) {
            ULONG fsz = pu_parse_hex_len(d + pos + 54, 8);
            ULONG nsz = pu_parse_hex_len(d + pos + 94, 8);
            ULONG mode = pu_parse_hex_len(d + pos + 14, 8);
            if (nsz == 0 || nsz > 256 || pos + 110 + nsz > len) break;
            char fn[128]; pu_copy_trim(fn, sizeof(fn), d + pos + 110, nsz < 127 ? nsz : 127);
            if (wb_strcmp(fn, "TRAILER!!!") == 0) break;
            ULONG doff = (pos + 110 + nsz + 3U) & ~3U;
            pu_add_ent(out, &cap, fn, fsz, fsz, (mode & 0xF000U) == 0x4000U, doff, 0);
            pos = (doff + fsz + 3U) & ~3U;
        } else if (wb_memcmp(d + pos, "070707", 6) == 0) {
            ULONG mode = pu_parse_oct_len(d + pos + 18, 6);
            ULONG nsz = pu_parse_oct_len(d + pos + 59, 6);
            ULONG fsz = pu_parse_oct_len(d + pos + 65, 11);
            if (nsz == 0 || nsz > 256 || pos + 76 + nsz > len) break;
            char fn[128]; pu_copy_trim(fn, sizeof(fn), d + pos + 76, nsz < 127 ? nsz : 127);
            if (wb_strcmp(fn, "TRAILER!!!") == 0) break;
            ULONG doff = pos + 76 + nsz;
            pu_add_ent(out, &cap, fn, fsz, fsz, (mode & 0xF000U) == 0x4000U, doff, 0);
            pos = doff + fsz;
        } else {
            break;
        }
    }
    if (out->arc_count == 0) return -1;
    wb_strcpy(out->arc_format, "CPIO");
    out->dt_GroupID = GID_ARCHIVE;
    return 0;
}

/* 20. Zstandard (0xFD2FB528), LZ4 Frame (0x184D2204) & raw LZMA */
int dt_decode_zstd_lz4(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 14) return -1;
    int cap = 0;
    if (p32le(d) == 0xFD2FB528U) {
        pu_add_ent(out, &cap, "zstd_stream", len, len, FALSE, 4, 0);
        wb_strcpy(out->arc_format, "ZSTD");
        out->dt_GroupID = GID_ARCHIVE;
        return 0;
    }
    if (p32le(d) == 0x184D2204U) {
        pu_add_ent(out, &cap, "lz4_stream", len, len, FALSE, 4, 0);
        wb_strcpy(out->arc_format, "LZ4");
        out->dt_GroupID = GID_ARCHIVE;
        return 0;
    }
    if (d[0] == 0x5D && d[1] == 0x00 && d[2] == 0x00) {
        pu_add_ent(out, &cap, "lzma_stream", len, len, FALSE, 13, 0);
        wb_strcpy(out->arc_format, "LZMA");
        out->dt_GroupID = GID_ARCHIVE;
        return 0;
    }
    return -1;
}

/* 21. Linux/UNIX Documents: Man troff, .desktop, .service, .diff/.patch, .sh */
int dt_decode_linux_doc(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    if (!d || !out || len == 0) return -1;
    BOOL match = pu_ext_is(name, ".desktop") || pu_ext_is(name, ".service") ||
                 pu_ext_is(name, ".diff") || pu_ext_is(name, ".patch") ||
                 pu_ext_is(name, ".sh") || pu_ext_is(name, ".1") || pu_ext_is(name, ".3");
    if (!match && len >= 3 && d[0] == '#' && d[1] == '!') match = TRUE;
    if (!match && len >= 4 && wb_memcmp(d, ".TH ", 4) == 0) match = TRUE;
    if (!match && len >= 15 && wb_memcmp(d, "[Desktop Entry]", 15) == 0) match = TRUE;
    if (!match && len >= 6 && wb_memcmp(d, "[Unit]", 6) == 0) match = TRUE;
    if (!match && len >= 4 && wb_memcmp(d, "--- ", 4) == 0 && pu_mem_find(d, len < 256 ? len : 256, "+++ ", 4) != NULL) match = TRUE;
    if (!match) return -1;
    return pu_set_txt(out, GID_TEXT, (const char *)d, len);
}

/* ==================== PC / UNIX ARCHIVE EXTRACTION HOOK ==================== */
int dt_pcunix_arc_extract(const UBYTE *d, ULONG len, const char *name_hint, const char *dest_dir, int *out_files) {
    (void)name_hint;
    if (!d || !dest_dir) return -1;
    int extracted = 0;
    if (len >= 68 && wb_memcmp(d, "!<arch>\n", 8) == 0) {
        pu_mkdir_one(dest_dir);
        ULONG pos = 8;
        while (pos + 60 <= len) {
            if (d[pos + 58] != 0x60 || d[pos + 59] != 0x0A) break;
            char fn[20]; pu_copy_trim(fn, sizeof(fn), d + pos, 16);
            size_t fl = wb_strlen(fn);
            if (fl > 0 && fn[fl - 1] == '/') fn[fl - 1] = 0;
            ULONG sz = pu_parse_dec_len(d + pos + 48, 10);
            if (pos + 60 + sz > len) break;
            pu_write_member(dest_dir, fn[0] ? fn : "ar_member", d + pos + 60, sz, &extracted);
            pos += 60 + ((sz + 1U) & ~1U);
        }
        if (out_files) *out_files = extracted;
        return extracted > 0 ? 0 : -1;
    }
    if (len >= 76 && (wb_memcmp(d, "070701", 6) == 0 || wb_memcmp(d, "070702", 6) == 0 || wb_memcmp(d, "070707", 6) == 0)) {
        pu_mkdir_one(dest_dir);
        ULONG pos = 0;
        while (pos + 76 <= len) {
            if (pos + 110 <= len && (wb_memcmp(d + pos, "070701", 6) == 0 || wb_memcmp(d + pos, "070702", 6) == 0)) {
                ULONG fsz = pu_parse_hex_len(d + pos + 54, 8);
                ULONG nsz = pu_parse_hex_len(d + pos + 94, 8);
                if (nsz == 0 || nsz > 256 || pos + 110 + nsz > len) break;
                char fn[128]; pu_copy_trim(fn, sizeof(fn), d + pos + 110, nsz < 127 ? nsz : 127);
                if (wb_strcmp(fn, "TRAILER!!!") == 0) break;
                ULONG doff = (pos + 110 + nsz + 3U) & ~3U;
                if (doff + fsz <= len) pu_write_member(dest_dir, fn, d + doff, fsz, &extracted);
                pos = (doff + fsz + 3U) & ~3U;
            } else if (wb_memcmp(d + pos, "070707", 6) == 0) {
                ULONG nsz = pu_parse_oct_len(d + pos + 59, 6);
                ULONG fsz = pu_parse_oct_len(d + pos + 65, 11);
                if (nsz == 0 || nsz > 256 || pos + 76 + nsz > len) break;
                char fn[128]; pu_copy_trim(fn, sizeof(fn), d + pos + 76, nsz < 127 ? nsz : 127);
                if (wb_strcmp(fn, "TRAILER!!!") == 0) break;
                ULONG doff = pos + 76 + nsz;
                if (doff + fsz <= len) pu_write_member(dest_dir, fn, d + doff, fsz, &extracted);
                pos = doff + fsz;
            } else break;
        }
        if (out_files) *out_files = extracted;
        return extracted > 0 ? 0 : -1;
    }
    if (len >= 12 && wb_memcmp(d, "PACK", 4) == 0) {
        ULONG doff = p32le(d + 4), dsz = p32le(d + 8);
        if (doff + dsz <= len) {
            pu_mkdir_one(dest_dir);
            ULONG nent = dsz / 64U;
            for (ULONG i = 0; i < nent && i < 256; i++) {
                const UBYTE *e = d + doff + i * 64U;
                char fn[60]; pu_copy_trim(fn, sizeof(fn), e, 56);
                ULONG foff = p32le(e + 56), fsz = p32le(e + 60);
                if (foff + fsz <= len) pu_write_member(dest_dir, fn, d + foff, fsz, &extracted);
            }
            if (out_files) *out_files = extracted;
            return extracted > 0 ? 0 : -1;
        }
    }
    if (len >= 12 && (wb_memcmp(d, "IWAD", 4) == 0 || wb_memcmp(d, "PWAD", 4) == 0)) {
        ULONG nlumps = p32le(d + 4), doff = p32le(d + 8);
        if (doff <= len && nlumps <= 16384) {
            pu_mkdir_one(dest_dir);
            for (ULONG i = 0; i < nlumps && i < 256 && doff + (i + 1) * 16 <= len; i++) {
                const UBYTE *e = d + doff + i * 16U;
                ULONG loff = p32le(e), lsz = p32le(e + 4);
                char fn[12]; pu_copy_trim(fn, sizeof(fn), e + 8, 8);
                if (lsz > 0 && loff + lsz <= len) pu_write_member(dest_dir, fn[0] ? fn : "lump", d + loff, lsz, &extracted);
            }
            if (out_files) *out_files = extracted;
            return extracted > 0 ? 0 : -1;
        }
    }
    return -1;
}
