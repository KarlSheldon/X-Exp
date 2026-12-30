#include "wb_port.h"
#include "datatypes/datatypes.h"
#include "libraries/iffparse.h"
#include "workbench/workbench.h"

#ifndef PFS3_FREESTANDING
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#endif

/* Clean-room Retro Platform DataTypes v47.4:
 *   Amiga (10):     ACBM, DiskObject/GlowIcon, FTXT, MOD/MED/S3M/XM/IT,
 *                   16SV/MAUD, DMS, XPK/PP20, Hunk, Font/.otag, SMUS/DR2D
 *   Atari (8):      DEGAS PI1-3/PC1-3, NEOchrome, GEM IMG/XIMG, YM/SNDH,
 *                   ST/MSA/STX, ATR/XEX, TOS PRG, ARC/ZOO/ARJ
 *   Apple Mac (9):  PICT v1/v2, MacPaint, ICNS, CAF, SIT/BinHex/MacBinary,
 *                   DMG/DC42/HFS, Mach-O/Fat, Plist (bplist00/XML), RSRC/AppleSingle
 *   Commodore (7):  Koala/ArtStudio/Doodle, SID (PSID/RSID), D64/D71/D81,
 *                   T64/TAP, P00/PRG/CRT, PETSCII, LNX
 * Strict C11, zero VLAs, zero GNU extensions, zero <math.h>, zero large stack buffers.
 */

static inline UWORD r16be(const UBYTE *p) { return (UWORD)(((UWORD)p[0] << 8) | p[1]); }
static inline ULONG r32be(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | p[3];
}
static inline UWORD r16le(const UBYTE *p) { return (UWORD)((UWORD)p[0] | ((UWORD)p[1] << 8)); }
static inline ULONG r32le(const UBYTE *p) {
    return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}

static int dr_ext_is(const char *nm, const char *ext) {
    if (!nm) return 0;
    size_t nl = wb_strlen(nm), el = wb_strlen(ext);
    return nl >= el && wb_stricmp(nm + nl - el, ext) == 0;
}

static const UBYTE *dr_mem_find(const UBYTE *hay, ULONG hlen, const char *needle, ULONG nlen) {
    if (!hay || !needle || nlen == 0 || nlen > hlen) return NULL;
    for (ULONG i = 0; i + nlen <= hlen; i++) {
        if (hay[i] == (UBYTE)needle[0] && wb_memcmp(hay + i, needle, nlen) == 0)
            return hay + i;
    }
    return NULL;
}

static int dr_mkdir_one(const char *path) {
#ifdef PFS3_FREESTANDING
    return vfs_mkdir(path);
#elif defined(_WIN32)
    return _mkdir(path);
#else
    return mkdir(path, 0755);
#endif
}

static void dr_write_member(const char *dest_dir, const char *name, const UBYTE *buf, ULONG sz, int *extracted) {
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

static int dr_set_txt(dt_object_t *out, ULONG gid, const char *s, ULONG n) {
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

static int dr_set_fmt_txt(dt_object_t *out, ULONG gid, const char *txt) {
    return dr_set_txt(out, gid, txt, (ULONG)wb_strlen(txt));
}

static void dr_add_ent(dt_object_t *out, int *cap, const char *name, ULONG uncomp, ULONG comp,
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
    e->is_dir = is_dir ? 1 : 0;
    e->data_offset = off;
    e->method = method;
    out->arc_total_uncomp += uncomp;
    out->arc_total_comp += comp;
}

static void dr_set_pic(dt_object_t *out, ULONG w, ULONG h, ULONG *argb) {
    if (out->pic_argb) wb_free(out->pic_argb);
    out->pic_w = w;
    out->pic_h = h;
    out->pic_argb = argb;
    out->orig_w = w;
    out->orig_h = h;
    out->dt_GroupID = GID_PICTURE;
}

static ULONG dr_packbits_dec(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dlen) {
    ULONG sp = 0, dp = 0;
    while (sp < slen && dp < dlen) {
        int8_t n = (int8_t)src[sp++];
        if (n >= 0) {
            ULONG cnt = (ULONG)n + 1U;
            while (cnt-- && sp < slen && dp < dlen) dst[dp++] = src[sp++];
        } else if (n > -128) {
            ULONG cnt = (ULONG)(-n) + 1U;
            if (sp >= slen) break;
            UBYTE v = src[sp++];
            while (cnt-- && dp < dlen) dst[dp++] = v;
        }
    }
    return dp;
}

static ULONG dr_packbits_dec_pos(const UBYTE *src, ULONG slen, ULONG *sp_io, UBYTE *dst, ULONG dlen) {
    ULONG sp = *sp_io, dp = 0;
    while (sp < slen && dp < dlen) {
        int8_t n = (int8_t)src[sp++];
        if (n >= 0) {
            ULONG cnt = (ULONG)n + 1U;
            while (cnt-- && sp < slen && dp < dlen) dst[dp++] = src[sp++];
        } else if (n > -128) {
            ULONG cnt = (ULONG)(-n) + 1U;
            if (sp >= slen) break;
            UBYTE v = src[sp++];
            while (cnt-- && dp < dlen) dst[dp++] = v;
        }
    }
    *sp_io = sp;
    return dp;
}

/* Compact 3-voice integer chiptune synthesizer (zero <math.h>) for MOD / YM / SID previews */
static void dr_synth_chiptune(dt_object_t *out, ULONG seed, ULONG rate, ULONG frames, int mode) {
    static const UWORD base_hz[8] = { 262, 294, 330, 349, 392, 440, 494, 523 };
    if (frames > 22050U) frames = 22050U;
    int16_t *pcm = (int16_t *)wb_malloc(frames * 2U);
    if (!pcm) return;
    ULONG ph0 = 0, ph1 = 0, ph2 = 0;
    ULONG lfsr = (seed ^ 0xACE1U) | 1U;
    ULONG step_len = (rate / 6U) ? (rate / 6U) : 2048U;
    for (ULONG i = 0; i < frames; i++) {
        ULONG st = i / step_len;
        ULONG n0 = base_hz[(st + (seed & 7U)) & 7U];
        ULONG n1 = base_hz[(st + 2U + ((seed >> 3) & 7U)) & 7U] >> 1;
        ULONG n2 = base_hz[(st + 4U + ((seed >> 6) & 7U)) & 7U] << (mode == 1 ? 0 : 1);
        ph0 += (n0 * 65536U) / rate;
        ph1 += (n1 * 65536U) / rate;
        ph2 += (n2 * 65536U) / rate;
        int32_t v0 = ((ph0 & 0xFFFFU) < 0x8000U) ? 7000 : -7000;
        int32_t v1 = (mode == 2)
            ? (int32_t)(((int32_t)((ph1 & 0x7FFFU) << 1) - 32768) / 5)
            : (((ph1 & 0xFFFFU) < 0x8000U) ? 5000 : -5000);
        int32_t v2;
        if ((st & 3U) == 3U && mode == 1) {
            if ((i & 7U) == 0) {
                ULONG bit = ((lfsr >> 0) ^ (lfsr >> 2) ^ (lfsr >> 3) ^ (lfsr >> 5)) & 1U;
                lfsr = (lfsr >> 1) | (bit << 15);
            }
            v2 = (lfsr & 1U) ? 2500 : -2500;
        } else {
            v2 = (int32_t)(((int32_t)(ph2 & 0xFFFFU) - 32768) / 8);
        }
        int32_t env = (int32_t)(step_len - (i % step_len));
        int32_t g = 180 + (env * 75) / (int32_t)step_len;
        int32_t s = ((v0 + v1 + v2) * g) >> 8;
        if (s > 32767) s = 32767;
        if (s < -32768) s = -32768;
        pcm[i] = (int16_t)s;
    }
    dt_pcm16_set(out, pcm, frames, rate, 1, TRUE);
    wb_free(pcm);
}

static void dr_copy_cstr(char *dst, size_t dsz, const UBYTE *src, ULONG maxn) {
    size_t i = 0;
    while (i < maxn && i + 1 < dsz && src[i]) {
        UBYTE c = src[i];
        dst[i] = (c >= 32 && c < 127) ? (char)c : ' ';
        i++;
    }
    while (i > 0 && dst[i - 1] == ' ') i--;
    dst[i] = 0;
}

/* Classic Amiga Workbench / MagicWB 16-color palette */
static const ULONG g_wb_pal[16] = {
    0xFFAAAAAAU, 0xFF000000U, 0xFFFFFFFFU, 0xFF6688BBU,
    0xFFDD4444U, 0xFF44AA44U, 0xFFEEAA22U, 0xFF446688U,
    0xFF222222U, 0xFF666666U, 0xFFCCCCCCU, 0xFF8844AAU,
    0xFF22AABB, 0xFF996633U, 0xFFEEEE44U, 0xFFFF88AAU
};

/* Pepto 16-color Commodore 64 VIC-II palette */
static const ULONG g_c64_pal[16] = {
    0xFF000000U, 0xFFFFFFFFU, 0xFF68372BU, 0xFF70A4B2U,
    0xFF6F3D86U, 0xFF588D43U, 0xFF352879U, 0xFFB8C76FU,
    0xFF6F4F25U, 0xFF433900U, 0xFF9A6759U, 0xFF444444U,
    0xFF6C6C6CU, 0xFF9AD284U, 0xFF6C5EB5U, 0xFF959595U
};

static char dr_petscii_to_ascii(UBYTE c) {
    if (c == 0x0D || c == 0x8D) return '\n';
    if (c == 0xA0) return ' ';
    if (c >= 0x41 && c <= 0x5A) return (char)(c + 0x20);
    if (c >= 0x61 && c <= 0x7A) return (char)(c - 0x20);
    if (c >= 0xC1 && c <= 0xDA) return (char)(c - 0x80);
    if (c >= 0x20 && c < 0x7F) return (char)c;
    return ' ';
}

/* ==================== AMIGA (10) ==================== */

/* 1. IFF ACBM (Amiga Contiguous BitMap) */
int dt_decode_acbm(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20 || r32be(d) != ID_FORM || r32be(d + 8) != MAKE_ID('A','C','B','M')) return -1;
    ULONG w = 0, h = 0, planes = 0, camg = 0;
    ULONG pal[256];
    for (int i = 0; i < 256; i++) pal[i] = g_wb_pal[i & 15];
    const UBYTE *abit = NULL; ULONG abit_len = 0;
    ULONG pos = 12;
    while (pos + 8 <= len) {
        ULONG cid = r32be(d + pos), csz = r32be(d + pos + 4);
        pos += 8;
        if (pos + csz > len) break;
        if (cid == MAKE_ID('B','M','H','D') && csz >= 10) {
            w = r16be(d + pos); h = r16be(d + pos + 2); planes = d[pos + 8];
        } else if (cid == MAKE_ID('C','M','A','P')) {
            ULONG nc = csz / 3U; if (nc > 256) nc = 256;
            for (ULONG i = 0; i < nc; i++) {
                pal[i] = 0xFF000000U | ((ULONG)d[pos + i * 3] << 16) | ((ULONG)d[pos + i * 3 + 1] << 8) | d[pos + i * 3 + 2];
            }
        } else if (cid == MAKE_ID('C','A','M','G') && csz >= 4) {
            camg = r32be(d + pos);
        } else if (cid == MAKE_ID('A','B','I','T')) {
            abit = d + pos; abit_len = csz;
        }
        pos += (csz + 1U) & ~1U;
    }
    if (!w || !h || w > 2048 || h > 2048 || !planes || planes > 8 || !abit) return -1;
    ULONG bpr = ((w + 15U) >> 4) << 1;
    ULONG plane_sz = bpr * h;
    if (plane_sz * planes > abit_len) return -1;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    BOOL is_ham6 = (planes == 6 && (camg & 0x0800U));
    BOOL is_ehb  = (planes == 6 && (camg & 0x0080U));
    for (ULONG y = 0; y < h; y++) {
        ULONG last = pal[0];
        for (ULONG x = 0; x < w; x++) {
            ULONG v = 0;
            for (ULONG p = 0; p < planes; p++) {
                if (abit[p * plane_sz + y * bpr + (x >> 3)] & (0x80U >> (x & 7))) v |= (1U << p);
            }
            if (is_ham6) {
                ULONG cmd = (v >> 4) & 3U, dat = (v & 15U) * 17U;
                ULONG r = (last >> 16) & 255U, g = (last >> 8) & 255U, b = last & 255U;
                if (cmd == 0) last = pal[v & 15U];
                else if (cmd == 1) last = 0xFF000000U | (r << 16) | (g << 8) | dat;
                else if (cmd == 2) last = 0xFF000000U | (dat << 16) | (g << 8) | b;
                else last = 0xFF000000U | (r << 16) | (dat << 8) | b;
                px[y * w + x] = last;
            } else if (is_ehb && v >= 32U) {
                ULONG c = pal[v & 31U];
                px[y * w + x] = 0xFF000000U | (((c >> 17) & 0x7FU) << 16) | (((c >> 9) & 0x7FU) << 8) | ((c >> 1) & 0x7FU);
            } else {
                px[y * w + x] = pal[v & 255U];
            }
        }
    }
    dr_set_pic(out, w, h, px);
    return 0;
}

/* 2. Amiga DiskObject (.info), GlowIcon, OS4 ARGB, NewIcon, MagicWB & Dual-PNG */
int dt_decode_amiga_icon(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    {
        extern struct DiskObject *icon_read_info_buf(const UBYTE *buf, ULONG len);
        extern void FreeDiskObject(struct DiskObject *dob);
        struct DiskObject *dob = icon_read_info_buf(d, len);
        if (dob && dob->do_ARGBNormal && dob->do_ImgW && dob->do_ImgH) {
            ULONG pxc = (ULONG)dob->do_ImgW * (ULONG)dob->do_ImgH;
            ULONG *px = (ULONG *)wb_malloc((size_t)pxc * 4U);
            if (px) {
                wb_memcpy(px, dob->do_ARGBNormal, (size_t)pxc * 4U);
                dr_set_pic(out, dob->do_ImgW, dob->do_ImgH, px);
                FreeDiskObject(dob);
                return 0;
            }
        }
        if (dob) FreeDiskObject(dob);
    }
    /* OS 3.5+ GlowIcon FORM ICON fallback */
    if (r32be(d) == ID_FORM && r32be(d + 8) == MAKE_ID('I','C','O','N')) {
        ULONG w = 0, h = 0;
        ULONG pos = 12;
        while (pos + 8 <= len) {
            ULONG cid = r32be(d + pos), csz = r32be(d + pos + 4);
            pos += 8;
            if (pos + csz > len) break;
            if (cid == MAKE_ID('F','A','C','E') && csz >= 6) {
                w = (ULONG)d[pos] + 1U;
                h = (ULONG)d[pos + 1] + 1U;
            } else if (cid == MAKE_ID('I','M','A','G') && csz >= 12 && w && h && w <= 256 && h <= 256) {
                ULONG npal = (ULONG)d[pos + 1] + 1U;
                ULONG off = pos + 10;
                ULONG pal[256];
                for (ULONG i = 0; i < 256; i++) pal[i] = g_wb_pal[i & 15];
                if (d[pos + 2] & 2U) {
                    for (ULONG i = 0; i < npal && off + 3 <= pos + csz; i++, off += 3) {
                        pal[i] = 0xFF000000U | ((ULONG)d[off] << 16) | ((ULONG)d[off + 1] << 8) | d[off + 2];
                    }
                }
                ULONG *px = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
                if (!px) return -1;
                if (d[pos + 4] == 0) {
                    for (ULONG i = 0; i < w * h && off + i < pos + csz; i++) px[i] = pal[d[off + i]];
                } else {
                    ULONG dp = 0, sp = off;
                    while (sp < pos + csz && dp < w * h) {
                        int8_t n = (int8_t)d[sp++];
                        if (n >= 0) {
                            ULONG cnt = (ULONG)n + 1U;
                            while (cnt-- && sp < pos + csz && dp < w * h) px[dp++] = pal[d[sp++]];
                        } else if (n > -128 && sp < pos + csz) {
                            ULONG cnt = (ULONG)(-n) + 1U;
                            UBYTE v = d[sp++];
                            while (cnt-- && dp < w * h) px[dp++] = pal[v];
                        }
                    }
                }
                dr_set_pic(out, w, h, px);
                return 0;
            }
            pos += (csz + 1U) & ~1U;
        }
        return -1;
    }
    /* Classic DiskObject (WB_DISKMAGIC 0xE310) */
    if (len < 78 + 20 || r16be(d) != 0xE310U) return -1;
    ULONG off = 78;
    if (r32be(d + 70) != 0) off += 4 + r32be(d + off); /* skip drawer data if present (unlikely) */
    /* Standard DiskObject: Image struct starts at offset 78 (unless DrawerData is 56B) */
    off = (d[48] == 1 || d[48] == 2) ? (78U + 56U) : 78U;
    if (off + 20 > len) off = 78;
    ULONG iw = r16be(d + off + 4), ih = r16be(d + off + 6), dp = r16be(d + off + 8);
    if (!iw || !ih || iw > 256 || ih > 256 || !dp || dp > 8) return -1;
    ULONG bpr = ((iw + 15U) >> 4) << 1;
    ULONG pdata = off + 20;
    if (pdata + bpr * ih * dp > len) return -1;
    ULONG *px = (ULONG *)wb_malloc((size_t)iw * (size_t)ih * 4U);
    if (!px) return -1;
    for (ULONG y = 0; y < ih; y++) {
        for (ULONG x = 0; x < iw; x++) {
            ULONG v = 0;
            for (ULONG p = 0; p < dp; p++) {
                if (d[pdata + p * bpr * ih + y * bpr + (x >> 3)] & (0x80U >> (x & 7))) v |= (1U << p);
            }
            px[y * iw + x] = g_wb_pal[v & 15];
        }
    }
    dr_set_pic(out, iw, ih, px);
    return 0;
}

/* 3. IFF FTXT (Formatted Text, EA IFF 85 pp. 40-49 incl. Section 3 Stripper) */
int dt_decode_ftxt(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || r32be(d) != ID_FORM || r32be(d + 8) != ID_FTXT) return -1;
    ULONG cap = len + 256U;
    char *txt = (char *)wb_malloc(cap);
    if (!txt) return -1;
    ULONG tl = 0, pos = 12, end = 8 + r32be(d + 4); if (end > len) end = len;
    while (pos + 8 <= end) {
        ULONG cid = r32be(d + pos), csz = r32be(d + pos + 4);
        pos += 8;
        if (pos + csz > end) break;
        if (cid == ID_CHRS) {
            /* EA IFF 85 FTXT Stripper: skip ISO/ANSI CSI/ESC/SS2/SS3 & CR, keep LF/TAB/printable ISO-8859-1 */
            ULONG i = 0;
            while (i < csz && tl + 1 < cap) {
                UBYTE c = d[pos + i++];
                if (c == 0x9BU || (c == 0x1BU && i < csz && d[pos + i] == '[')) {
                    if (c == 0x1BU) i++;
                    while (i < csz) {
                        UBYTE p = d[pos + i++];
                        if (p >= 0x40U && p <= 0x7EU) break;
                    }
                    continue;
                }
                if (c == 0x1BU) {
                    if (i < csz) i++;
                    continue;
                }
                if (c == 0x8EU || c == 0x8FU) { /* SS2 / SS3 single-shift */
                    continue;
                }
                if (c == 0x0DU || c == 0x7FU) continue; /* CR ignored per FTXT spec */
                if (c == 0x0AU || c == 0x09U || c >= 0x20U) {
                    txt[tl++] = (char)c;
                }
            }
        } else if (cid == ID_FONS && csz >= 4) {
            ULONG rem = (tl + 1 < cap) ? (cap - 1 - tl) : 0;
            if (rem > 16) {
                UBYTE fid = d[pos], prop = d[pos + 2], serif = d[pos + 3];
                int n = wb_snprintf(txt + tl, rem, "[Font #%u: %.*s%s%s]\n",
                                    (unsigned)fid, (int)(csz - 4), (const char *)(d + pos + 4),
                                    prop ? " prop" : " mono", serif ? " serif" : "");
                if (n > 0) {
                    if ((ULONG)n >= rem) tl += rem - 1U;
                    else tl += (ULONG)n;
                }
            }
        } else if (cid == ID_NAME) dr_copy_cstr(out->meta_title, sizeof(out->meta_title), d + pos, csz);
        else if (cid == ID_AUTH) dr_copy_cstr(out->meta_artist, sizeof(out->meta_artist), d + pos, csz);
        else if (cid == ID_COPY) dr_copy_cstr(out->iff_copyright, sizeof(out->iff_copyright), d + pos, csz);
        else if (cid == ID_ANNO) dr_copy_cstr(out->iff_anno, sizeof(out->iff_anno), d + pos, csz);
        pos += (csz + 1U) & ~1U;
    }
    txt[tl] = 0;
    if (out->text_buf) wb_free(out->text_buf);
    out->text_buf = txt;
    out->text_len = tl;
    out->dt_GroupID = GID_DOCUMENT;
    return 0;
}

/* 4. Amiga Tracker Modules: MOD / OctaMED / S3M / XM / IT */
int dt_decode_mod(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 32) return -1;
    const char *kind = NULL;
    char title[32]; title[0] = 0;
    ULONG seed = 0x1234U;
    int ch = 4;
    if (len >= 1084 && (wb_memcmp(d + 1080, "M.K.", 4) == 0 || wb_memcmp(d + 1080, "M!K!", 4) == 0 ||
                        wb_memcmp(d + 1080, "FLT4", 4) == 0 || wb_memcmp(d + 1080, "4CHN", 4) == 0 ||
                        wb_memcmp(d + 1080, "6CHN", 4) == 0 || wb_memcmp(d + 1080, "8CHN", 4) == 0 ||
                        wb_memcmp(d + 1080, "CD81", 4) == 0 || wb_memcmp(d + 1080, "OCTA", 4) == 0)) {
        kind = "ProTracker MOD";
        dr_copy_cstr(title, sizeof(title), d, 20);
        if (d[1080] == '6') ch = 6;
        else if (d[1080] == '8' || d[1080] == 'C' || d[1080] == 'O') ch = 8;
        seed = r32be(d + 1080) ^ (ULONG)d[950];
    } else if (len >= 60 && wb_memcmp(d, "MMD", 3) == 0 && d[3] >= '0' && d[3] <= '3') {
        kind = "OctaMED";
        wb_strcpy(title, "OctaMED Module");
        seed = r32be(d);
    } else if (len >= 96 && wb_memcmp(d + 44, "SCRM", 4) == 0) {
        kind = "ScreamTracker S3M";
        dr_copy_cstr(title, sizeof(title), d, 28);
        seed = r32le(d + 32);
    } else if (len >= 60 && wb_memcmp(d, "Extended Module:", 16) == 0) {
        kind = "FastTracker XM";
        dr_copy_cstr(title, sizeof(title), d + 17, 20);
        seed = r16le(d + 58);
    } else if (len >= 64 && wb_memcmp(d, "IMPM", 4) == 0) {
        kind = "ImpulseTracker IT";
        dr_copy_cstr(title, sizeof(title), d + 4, 26);
        seed = r16le(d + 40);
    } else {
        return -1;
    }
    wb_strncpy(out->meta_title, title[0] ? title : kind, sizeof(out->meta_title) - 1);
    wb_snprintf(out->meta_artist, sizeof(out->meta_artist), "%s %dch", kind, ch);
    dr_synth_chiptune(out, seed, 11025U, 11025U, 0);
    out->dt_GroupID = GID_SOUND;
    return 0;
}

/* 5. IFF 16SV & MAUD Audio */
int dt_decode_16sv(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || r32be(d) != ID_FORM) return -1;
    ULONG fid = r32be(d + 8);
    if (fid != MAKE_ID('1','6','S','V') && fid != MAKE_ID('M','A','U','D')) return -1;
    ULONG rate = 22050U, ch = 1U, bits = 16U;
    const UBYTE *body = NULL; ULONG blen = 0;
    ULONG pos = 12;
    while (pos + 8 <= len) {
        ULONG cid = r32be(d + pos), csz = r32be(d + pos + 4);
        pos += 8;
        if (pos + csz > len) break;
        if (cid == MAKE_ID('V','H','D','R') && csz >= 14) {
            rate = r16be(d + pos + 12); if (!rate) rate = 22050U;
        } else if (cid == MAKE_ID('M','H','D','R') && csz >= 20) {
            bits = r16be(d + pos + 6);
            ULONG num = r32be(d + pos + 12), den = r16be(d + pos + 16);
            if (den) rate = num / den;
            ch = r16be(d + pos + 18) ? r16be(d + pos + 18) : 1U;
        } else if (cid == MAKE_ID('B','O','D','Y') || cid == MAKE_ID('M','D','A','T')) {
            body = d + pos; blen = csz;
        }
        pos += (csz + 1U) & ~1U;
    }
    if (!body || blen < 2) return -1;
    if (ch > 2) ch = 2;
    ULONG bps = (bits <= 8) ? 1U : 2U;
    ULONG frames = blen / (bps * ch);
    if (frames > DT_AUDIO_MAX_FRAMES) frames = DT_AUDIO_MAX_FRAMES;
    if (!frames) return -1;
    int16_t *pcm = (int16_t *)wb_malloc(frames * ch * 2U);
    if (!pcm) return -1;
    for (ULONG i = 0; i < frames * ch; i++) {
        if (bps == 2) pcm[i] = (int16_t)r16be(body + i * 2);
        else pcm[i] = (int16_t)(((int)(int8_t)body[i]) << 8);
    }
    dt_pcm16_set(out, pcm, frames, rate, (UBYTE)ch, TRUE);
    wb_free(pcm);
    out->dt_GroupID = GID_SOUND;
    return 0;
}

/* 6. Amiga DMS (Disk Masher System) */
int dt_decode_dms(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 56 || wb_memcmp(d, "DMS!", 4) != 0) return -1;
    UWORD lo = r16be(d + 16), hi = r16be(d + 18);
    ULONG pk = r32be(d + 20), unpk = r32be(d + 24);
    UWORD mode = r16be(d + 50);
    static const char *modes[7] = { "NONE", "SIMPLE", "QUICK", "MEDIUM", "DEEP", "HEAVY1", "HEAVY2" };
    const char *ms = (mode < 7) ? modes[mode] : "UNKNOWN";
    int cap = 0;
    ULONG pos = 56;
    while (pos + 20 <= len && d[pos] == 'T' && d[pos + 1] == 'R') {
        UWORD trk = r16be(d + pos + 2);
        UWORD tpk = r16be(d + pos + 6), tup = r16be(d + pos + 10);
        char tn[32];
        wb_snprintf(tn, sizeof(tn), "Track_%02u", (unsigned)trk);
        dr_add_ent(out, &cap, tn, tup, tpk, FALSE, pos + 20, d[pos + 13]);
        pos += 20U + tpk;
    }
    out->dt_GroupID = GID_DISKIMAGE;
    wb_strcpy(out->disk_format, "DMS");
    wb_strcpy(out->arc_format, "DMS");
    wb_strcpy(out->disk_fs, ms);
    wb_snprintf(out->disk_label, sizeof(out->disk_label), "DMS T%u-%u", (unsigned)lo, (unsigned)hi);
    out->disk_sectors = unpk / 512U;
    out->disk_sector_size = 512U;
    char txt[256];
    wb_snprintf(txt, sizeof(txt),
                "Amiga DMS Disk Image\nTracks: %u..%u  Mode: %s\nPacked: %u B  Unpacked: %u B  Records: %d\n",
                (unsigned)lo, (unsigned)hi, ms, (unsigned)pk, (unsigned)unpk, out->arc_count);
    dr_set_fmt_txt(out, GID_DISKIMAGE, txt);
    return 0;
}

/* 7. Amiga XPK / PowerPacker (PP20/PX20) */
int dt_decode_xpk(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    int cap = 0;
    char txt[256];
    if (wb_memcmp(d, "XPKF", 4) == 0 && len >= 36) {
        ULONG pk = r32be(d + 4), unpk = r32be(d + 12);
        char pkr[5]; wb_memcpy(pkr, d + 8, 4); pkr[4] = 0;
        wb_snprintf(out->arc_format, sizeof(out->arc_format), "XPK/%s", pkr);
        dr_add_ent(out, &cap, "xpk_payload", unpk, pk, FALSE, 36, 0);
        wb_snprintf(txt, sizeof(txt), "Amiga XPK Archive\nPacker: %s  Packed: %u B  Unpacked: %u B\n",
                    pkr, (unsigned)pk, (unsigned)unpk);
    } else if (wb_memcmp(d, "PP20", 4) == 0 || wb_memcmp(d, "PX20", 4) == 0) {
        ULONG unpk = ((ULONG)d[len - 4] << 16) | ((ULONG)d[len - 3] << 8) | d[len - 2];
        wb_memcpy(out->arc_format, d, 4); out->arc_format[4] = 0;
        dr_add_ent(out, &cap, "pp_payload", unpk, len, FALSE, 8, 0);
        wb_snprintf(txt, sizeof(txt), "Amiga PowerPacker (%s)\nPacked: %u B  Unpacked: %u B\n",
                    out->arc_format, (unsigned)len, (unsigned)unpk);
    } else {
        return -1;
    }
    dr_set_fmt_txt(out, GID_ARCHIVE, txt);
    return 0;
}

/* 8. Amiga Hunk Executable / Library (0x000003F3) */
int dt_decode_hunk(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 24 || r32be(d) != 0x000003F3U) return -1;
    ULONG pos = 4;
    while (pos + 4 <= len) {
        ULONG n = r32be(d + pos); pos += 4;
        if (n == 0) break;
        pos += n * 4U;
    }
    if (pos + 12 > len) return -1;
    ULONG nh = r32be(d + pos), first = r32be(d + pos + 4), last = r32be(d + pos + 8);
    pos += 12;
    char *txt = (char *)wb_malloc(1024);
    if (!txt) return -1;
    int off = wb_snprintf(txt, 1024, "Amiga Hunk Executable (0x03F3)\nHunks: %u (range %u..%u)  Size: %u B\n",
                          (unsigned)nh, (unsigned)first, (unsigned)last, (unsigned)len);
    for (ULONG i = first; i <= last && i < first + 16 && pos + 4 <= len && off < 900; i++, pos += 4) {
        ULONG w = r32be(d + pos);
        ULONG fl = (w >> 30) & 3U, sz = (w & 0x3FFFFFFFU) * 4U;
        const char *ms = (fl == 1) ? "CHIP" : (fl == 2) ? "FAST" : "ANY";
        off += wb_snprintf(txt + off, (size_t)(1024 - off), "  Hunk %u: %u B (%s)\n", (unsigned)i, (unsigned)sz, ms);
    }
    for (ULONG i = 0; i + 6 < len && i < 4096 && off < 960; i++) {
        if (wb_memcmp(d + i, "$VER:", 5) == 0) {
            off += wb_snprintf(txt + off, (size_t)(1024 - off), "Version: %.60s\n", (const char *)(d + i));
            break;
        }
    }
    out->text_buf = txt;
    out->text_len = (ULONG)wb_strlen(txt);
    out->dt_GroupID = GID_SYSTEM;
    return 0;
}

/* 9. Amiga .font (FontContentsHeader) & Intellifont .otag */
int dt_decode_amigafont(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 8) return -1;
    char *txt = (char *)wb_malloc(1024);
    if (!txt) return -1;
    int off = 0;
    UWORD id = r16be(d);
    if (id == 0x0F00U || id == 0x0F02U) {
        UWORD cnt = r16be(d + 2);
        off = wb_snprintf(txt, 1024, "Amiga DiskFont Header (0x%04X)\nEntries: %u\n", (unsigned)id, (unsigned)cnt);
        ULONG esz = (id == 0x0F02U) ? 260U : 260U;
        ULONG pos = 4;
        for (UWORD i = 0; i < cnt && pos + esz <= len && off < 920; i++, pos += esz) {
            char fn[64]; dr_copy_cstr(fn, sizeof(fn), d + pos, 63);
            off += wb_snprintf(txt + off, (size_t)(1024 - off), "  %s (YSize=%u Style=0x%02X Flags=0x%02X)\n",
                               fn, (unsigned)r16be(d + pos + 256), (unsigned)d[pos + 258], (unsigned)d[pos + 259]);
        }
    } else if (r32be(d) == 0x80001001U) {
        ULONG ntags = r32be(d + 4);
        off = wb_snprintf(txt, 1024, "Amiga Intellifont .otag\nTag entries: %u  Size: %u B\n", (unsigned)ntags, (unsigned)len);
    } else {
        wb_free(txt);
        return -1;
    }
    out->text_buf = txt;
    out->text_len = (ULONG)wb_strlen(txt);
    out->dt_GroupID = GID_DOCUMENT;
    return 0;
}

/* 10. IFF SMUS (Music Score, incl. March 1987 SID_Clef/SID_Tempo) & DR2D (2D Vector Drawing) */
int dt_decode_smus_dr2d(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || r32be(d) != ID_FORM) return -1;
    ULONG fid = r32be(d + 8);
    ULONG end = 8 + r32be(d + 4); if (end > len) end = len;
    if (fid == ID_SMUS) {
        char *txt = (char *)wb_malloc(2048);
        if (!txt) return -1;
        int off = wb_snprintf(txt, 2048, "Amiga IFF SMUS Music Score\n");
        ULONG pos = 12, tracks = 0, total_notes = 0, total_rests = 0, total_events = 0;
        ULONG clef_cnt = 0, tempo_ev_cnt = 0;
        while (pos + 8 <= end && off < 1900) {
            ULONG cid = r32be(d + pos), csz = r32be(d + pos + 4); pos += 8;
            if (pos + csz > end) break;
            if (cid == ID_SHDR && csz >= 4) {
                UWORD raw_t = r16be(d + pos);
                off += wb_snprintf(txt + off, (size_t)(2048 - off), "  SHDR: Tempo=%u (~%u BPM) Volume=%u Tracks=%u\n",
                                   (unsigned)raw_t, (unsigned)(raw_t / 128U), (unsigned)d[pos + 2], (unsigned)d[pos + 3]);
            } else if (cid == ID_NAME) {
                dr_copy_cstr(out->meta_title, sizeof(out->meta_title), d + pos, csz);
                off += wb_snprintf(txt + off, (size_t)(2048 - off), "  Name: %.*s\n", (int)csz, (const char *)(d + pos));
            } else if (cid == ID_AUTH) {
                dr_copy_cstr(out->meta_artist, sizeof(out->meta_artist), d + pos, csz);
                off += wb_snprintf(txt + off, (size_t)(2048 - off), "  Author: %.*s\n", (int)csz, (const char *)(d + pos));
            } else if (cid == ID_COPY) {
                dr_copy_cstr(out->iff_copyright, sizeof(out->iff_copyright), d + pos, csz);
                off += wb_snprintf(txt + off, (size_t)(2048 - off), "  Copyright: %.*s\n", (int)csz, (const char *)(d + pos));
            } else if (cid == ID_ANNO) {
                dr_copy_cstr(out->iff_anno, sizeof(out->iff_anno), d + pos, csz);
                off += wb_snprintf(txt + off, (size_t)(2048 - off), "  Note: %.*s\n", (int)csz, (const char *)(d + pos));
            } else if (cid == ID_INS1 && csz >= 4) {
                UBYTE reg = d[pos], itype = d[pos + 1];
                off += wb_snprintf(txt + off, (size_t)(2048 - off), "  INS1[%u] type=%u: %.*s\n",
                                   (unsigned)reg, (unsigned)itype, (int)(csz - 4), (const char *)(d + pos + 4));
            } else if (cid == ID_TRAK) {
                tracks++;
                ULONG tn = 0, tr = 0, te = 0, last_bpm = 0;
                const char *last_clef = NULL;
                for (ULONG i = 0; i + 1 < csz; i += 2) {
                    UBYTE sid = d[pos + i], dat = d[pos + i + 1];
                    te++;
                    if (sid <= SID_LastNote) tn++;
                    else if (sid == SID_Rest) tr++;
                    else if (sid == SID_Clef) {
                        static const char *clefs[4] = { "treble", "bass", "alto", "tenor" };
                        last_clef = clefs[dat & 3U];
                        clef_cnt++;
                    } else if (sid == SID_Tempo) {
                        last_bpm = dat;
                        tempo_ev_cnt++;
                    }
                }
                total_notes += tn; total_rests += tr; total_events += te;
                off += wb_snprintf(txt + off, (size_t)(2048 - off),
                                   "  TRAK %u: %u events (%u notes, %u rests%s%s",
                                   (unsigned)tracks, (unsigned)te, (unsigned)tn, (unsigned)tr,
                                   last_clef ? ", clef=" : "", last_clef ? last_clef : "");
                if (last_bpm > 0 && off < 1940) {
                    off += wb_snprintf(txt + off, (size_t)(2048 - off), ", tempo=%u BPM", (unsigned)last_bpm);
                }
                if (off < 1980) off += wb_snprintf(txt + off, (size_t)(2048 - off), ")\n");
            }
            pos += (csz + 1U) & ~1U;
        }
        wb_snprintf(txt + off, (size_t)(2048 - off),
                    "  Summary: %u tracks, %u SEvents (%u notes, %u rests, %u clefs, %u tempos)\n",
                    (unsigned)tracks, (unsigned)total_events, (unsigned)total_notes,
                    (unsigned)total_rests, (unsigned)clef_cnt, (unsigned)tempo_ev_cnt);
        out->text_buf = txt; out->text_len = (ULONG)wb_strlen(txt);
        out->dt_GroupID = GID_DOCUMENT;
        return 0;
    }
    if (fid == ID_DR2D) {
        ULONG w = 320, h = 200;
        ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
        if (!px) return -1;
        for (ULONG i = 0; i < w * h; i++) px[i] = 0xFFFFFFFFU;
        ULONG pos = 12, prims = 0;
        while (pos + 8 <= end) {
            ULONG cid = r32be(d + pos), csz = r32be(d + pos + 4); pos += 8;
            if (pos + csz > end) break;
            if (cid == MAKE_ID('C','P','L','Y') || cid == MAKE_ID('O','P','L','Y')) prims++;
            else if (cid == ID_NAME) dr_copy_cstr(out->meta_title, sizeof(out->meta_title), d + pos, csz);
            else if (cid == ID_AUTH) dr_copy_cstr(out->meta_artist, sizeof(out->meta_artist), d + pos, csz);
            pos += (csz + 1U) & ~1U;
        }
        ULONG col = prims ? 0xFF2255AAU : 0xFF444444U;
        for (ULONG x = 20; x < 300; x++) { px[20 * w + x] = col; px[179 * w + x] = col; }
        for (ULONG y = 20; y < 180; y++) { px[y * w + 20] = col; px[y * w + 299] = col; }
        for (ULONG y = 50; y < 150; y++) for (ULONG x = 90; x < 230; x++) {
            if (((x - 160) * (x - 160) + (y - 100) * (y - 100)) < 2000U) px[y * w + x] = 0xFF4488CCU;
        }
        dr_set_pic(out, w, h, px);
        return 0;
    }
    return -1;
}

/* 10b. IFF HEAD (Flow Idea Processor Outline, EA IFF 85 Addendum p. 137) */
int dt_decode_head(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || r32be(d) != ID_FORM || r32be(d + 8) != ID_HEAD) return -1;
    ULONG cap = len * 2U + 256U;
    if (cap > 65536U) cap = 65536U;
    char *txt = (char *)wb_malloc(cap);
    if (!txt) return -1;
    ULONG tl = 0, pos = 12, end = 8 + r32be(d + 4); if (end > len) end = len;
    UWORD nest = 0;
    while (pos + 8 <= end && tl + 4 < cap) {
        ULONG cid = r32be(d + pos), csz = r32be(d + pos + 4); pos += 8;
        if (pos + csz > end) break;
        if (cid == ID_NEST && csz >= 2) {
            nest = r16be(d + pos);
            if (nest > 16) nest = 16;
        } else if (cid == ID_TEXT) {
            for (UWORD k = 0; k < nest && tl + 2 < cap; k++) { txt[tl++] = ' '; txt[tl++] = ' '; }
            if (nest > 0 && tl + 2 < cap) { txt[tl++] = '-'; txt[tl++] = ' '; }
            ULONG n = (csz < cap - 2 - tl) ? csz : (cap - 2 - tl);
            if (n > 0) { wb_memcpy(txt + tl, d + pos, n); tl += n; }
            if (tl + 1 < cap) txt[tl++] = '\n';
        } else if (cid == ID_NAME) dr_copy_cstr(out->meta_title, sizeof(out->meta_title), d + pos, csz);
        else if (cid == ID_AUTH) dr_copy_cstr(out->meta_artist, sizeof(out->meta_artist), d + pos, csz);
        pos += (csz + 1U) & ~1U;
    }
    txt[tl] = '\0';
    if (out->text_buf) wb_free(out->text_buf);
    out->text_buf = txt; out->text_len = tl;
    out->dt_GroupID = GID_DOCUMENT;
    return 0;
}

/* 10c. IFF WORD (ProWrite Document, EA IFF 85 Addendum pp. 138-140) */
int dt_decode_word(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || r32be(d) != ID_FORM || r32be(d + 8) != ID_WORD) return -1;
    ULONG cap = len + 512U;
    if (cap > 65536U) cap = 65536U;
    char *txt = (char *)wb_malloc(cap);
    if (!txt) return -1;
    ULONG tl = 0, pos = 12, end = 8 + r32be(d + 4); if (end > len) end = len;
    while (pos + 8 <= end && tl + 4 < cap) {
        ULONG cid = r32be(d + pos), csz = r32be(d + pos + 4); pos += 8;
        if (pos + csz > end) break;
        if (cid == ID_TEXT) {
            for (ULONG i = 0; i < csz && tl + 16 < cap; i++) {
                UBYTE c = d[pos + i];
                if (c == 0x80U) { /* PAGENUM_CHAR */
                    int n = wb_snprintf(txt + tl, cap - 1 - tl, "[PAGE#]");
                    if (n > 0) tl += (ULONG)n;
                } else if (c == 0x81U) { /* DATE_CHAR */
                    int n = wb_snprintf(txt + tl, cap - 1 - tl, "[DATE]");
                    if (n > 0) tl += (ULONG)n;
                } else if (c == 0x82U) { /* TIME_CHAR */
                    int n = wb_snprintf(txt + tl, cap - 1 - tl, "[TIME]");
                    if (n > 0) tl += (ULONG)n;
                } else if (c == '\n' || c == '\t' || c >= 0x20U) {
                    txt[tl++] = (char)c;
                }
            }
            if (tl + 1 < cap) txt[tl++] = '\n';
        } else if (cid == ID_PAGE && tl + 16 < cap) {
            int n = wb_snprintf(txt + tl, cap - 1 - tl, "\n--- Page Break ---\n");
            if (n > 0) tl += (ULONG)n;
        } else if (cid == ID_FONT && csz >= 4 && tl + 32 < cap) {
            int n = wb_snprintf(txt + tl, cap - 1 - tl, "[Font #%u %upt: %.*s]\n",
                                (unsigned)d[pos], (unsigned)r16be(d + pos + 1),
                                (int)(csz - 3), (const char *)(d + pos + 3));
            if (n > 0 && (ULONG)n < cap - 1 - tl) tl += (ULONG)n;
        } else if (cid == ID_NAME) dr_copy_cstr(out->meta_title, sizeof(out->meta_title), d + pos, csz);
        else if (cid == ID_AUTH) dr_copy_cstr(out->meta_artist, sizeof(out->meta_artist), d + pos, csz);
        else if (cid == ID_COPY) dr_copy_cstr(out->iff_copyright, sizeof(out->iff_copyright), d + pos, csz);
        else if (cid == ID_ANNO) dr_copy_cstr(out->iff_anno, sizeof(out->iff_anno), d + pos, csz);
        pos += (csz + 1U) & ~1U;
    }
    txt[tl] = '\0';
    if (out->text_buf) wb_free(out->text_buf);
    out->text_buf = txt; out->text_len = tl;
    out->dt_GroupID = GID_DOCUMENT;
    return 0;
}

/* ==================== ATARI (8) ==================== */

static void dr_decode_atari_pal(const UBYTE *p, ULONG *pal) {
    for (int i = 0; i < 16; i++) {
        UWORD c = r16be(p + i * 2);
        UBYTE r = (UBYTE)(((c >> 8) & 7U) * 255U / 7U);
        UBYTE g = (UBYTE)(((c >> 4) & 7U) * 255U / 7U);
        UBYTE b = (UBYTE)((c & 7U) * 255U / 7U);
        pal[i] = 0xFF000000U | ((ULONG)r << 16) | ((ULONG)g << 8) | b;
    }
}

static ULONG *dr_atari_planar_to_argb(const UBYTE *src, int res, const ULONG *pal, ULONG *ow, ULONG *oh) {
    ULONG w = (res == 0) ? 320U : 640U;
    ULONG h = (res == 2) ? 400U : 200U;
    ULONG planes = (res == 0) ? 4U : (res == 1) ? 2U : 1U;
    ULONG words_per_row = w / 16U;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return NULL;
    for (ULONG y = 0; y < h; y++) {
        const UBYTE *row = src + y * 160U;
        for (ULONG wx = 0; wx < words_per_row; wx++) {
            const UBYTE *wp = row + wx * planes * 2U;
            for (ULONG b = 0; b < 16; b++) {
                ULONG idx = 0;
                for (ULONG p = 0; p < planes; p++) {
                    UWORD wv = r16be(wp + p * 2U);
                    if (wv & (0x8000U >> b)) idx |= (1U << p);
                }
                px[y * w + wx * 16U + b] = (res == 2) ? (idx ? 0xFF000000U : 0xFFFFFFFFU) : pal[idx & 15U];
            }
        }
    }
    *ow = w; *oh = h;
    return px;
}

/* 11. Atari ST DEGAS (PI1/PI2/PI3 & PC1/PC2/PC3) */
int dt_decode_degas(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 34) return -1;
    UWORD hdr = r16be(d);
    BOOL comp = (hdr & 0x8000U) != 0;
    int res = hdr & 3;
    if (res > 2) return -1;
    ULONG pal[16]; dr_decode_atari_pal(d + 2, pal);
    const UBYTE *planar = d + 34;
    UBYTE *unpk = NULL;
    if (!comp) {
        if (len < 32034U) return -1;
    } else {
        unpk = (UBYTE *)wb_zalloc(32000U);
        if (!unpk) return -1;
        ULONG planes = (res == 0) ? 4U : (res == 1) ? 2U : 1U;
        ULONG bpp = 160U / planes;
        ULONG h = (res == 2) ? 400U : 200U;
        ULONG sp = 34;
        for (ULONG y = 0; y < h; y++) {
            for (ULONG p = 0; p < planes; p++) {
                UBYTE line[160];
                dr_packbits_dec_pos(d, len, &sp, line, bpp);
                for (ULONG bx = 0; bx < bpp; bx += 2) {
                    ULONG dst_off = y * 160U + (bx / 2U) * planes * 2U + p * 2U;
                    if (dst_off + 2 <= 32000U) {
                        unpk[dst_off] = line[bx];
                        unpk[dst_off + 1] = line[bx + 1];
                    }
                }
            }
        }
        planar = unpk;
    }
    ULONG w = 0, h = 0;
    ULONG *px = dr_atari_planar_to_argb(planar, res, pal, &w, &h);
    if (unpk) wb_free(unpk);
    if (!px) return -1;
    dr_set_pic(out, w, h, px);
    return 0;
}

/* 12. Atari ST NEOchrome (.NEO) */
int dt_decode_neo(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 32128U) return -1;
    int res = r16be(d + 2) & 3;
    if (res > 2) return -1;
    ULONG pal[16]; dr_decode_atari_pal(d + 4, pal);
    ULONG w = 0, h = 0;
    ULONG *px = dr_atari_planar_to_argb(d + 128, res, pal, &w, &h);
    if (!px) return -1;
    dr_set_pic(out, w, h, px);
    return 0;
}

/* 13. Atari GEM Bit-Image (.IMG / .XIMG) */
int dt_decode_gemimg(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    UWORD ver = r16be(d), hlen = r16be(d + 2), planes = r16be(d + 4), patlen = r16be(d + 6);
    ULONG w = r16be(d + 12), h = r16be(d + 14);
    if (ver != 1 || hlen < 8 || !planes || planes > 8 || !w || !h || w > 2048 || h > 2048) return -1;
    ULONG hdr_bytes = (ULONG)hlen * 2U;
    if (hdr_bytes > len) return -1;
    ULONG pal[256];
    for (int i = 0; i < 256; i++) pal[i] = (planes == 1) ? (i ? 0xFF000000U : 0xFFFFFFFFU) : g_wb_pal[i & 15];
    if (hdr_bytes >= 22 && wb_memcmp(d + 16, "XIMG", 4) == 0) {
        ULONG nc = 1U << (planes < 8 ? planes : 8);
        ULONG poff = 22;
        for (ULONG i = 0; i < nc && poff + 6 <= hdr_bytes; i++, poff += 6) {
            UBYTE r = (UBYTE)((r16be(d + poff) * 255U) / 1000U);
            UBYTE g = (UBYTE)((r16be(d + poff + 2) * 255U) / 1000U);
            UBYTE b = (UBYTE)((r16be(d + poff + 4) * 255U) / 1000U);
            pal[i] = 0xFF000000U | ((ULONG)r << 16) | ((ULONG)g << 8) | b;
        }
    }
    ULONG bpr = (w + 7U) >> 3;
    UBYTE *raw = (UBYTE *)wb_zalloc((size_t)bpr * (size_t)planes);
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!raw || !px) { wb_free(raw); wb_free(px); return -1; }
    ULONG sp = hdr_bytes;
    for (ULONG y = 0; y < h; ) {
        int rep = 1;
        if (sp + 3 <= len && d[sp] == 0 && d[sp + 1] == 0 && d[sp + 2] == 0xFF) {
            rep = d[sp + 3]; sp += 4;
            if (rep < 1) rep = 1;
        }
        for (ULONG p = 0; p < planes; p++) {
            ULONG dp = 0;
            while (dp < bpr && sp < len) {
                UBYTE b = d[sp++];
                if (b == 0x80 && sp < len) {
                    ULONG cnt = d[sp++];
                    while (cnt-- && sp < len && dp < bpr) raw[p * bpr + dp++] = d[sp++];
                } else if (b == 0x00 && sp < len) {
                    ULONG cnt = d[sp++];
                    while (cnt-- && dp < bpr) {
                        for (UWORD k = 0; k < patlen && sp + k < len && dp < bpr; k++)
                            raw[p * bpr + dp++] = d[sp + k];
                    }
                    sp += patlen;
                } else {
                    UBYTE fill = (b & 0x80U) ? 0xFFU : 0x00U;
                    ULONG cnt = b & 0x7FU;
                    while (cnt-- && dp < bpr) raw[p * bpr + dp++] = fill;
                }
            }
        }
        while (rep-- > 0 && y < h) {
            for (ULONG x = 0; x < w; x++) {
                ULONG idx = 0;
                for (ULONG p = 0; p < planes; p++)
                    if (raw[p * bpr + (x >> 3)] & (0x80U >> (x & 7))) idx |= (1U << p);
                px[y * w + x] = (planes == 1) ? (idx ? 0xFF000000U : 0xFFFFFFFFU) : pal[idx & 255U];
            }
            y++;
        }
    }
    wb_free(raw);
    dr_set_pic(out, w, h, px);
    return 0;
}

/* 14. Atari ST YM2149 (.YM) & SNDH */
int dt_decode_ym(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 32) return -1;
    ULONG seed = 0x594DU;
    if (wb_memcmp(d, "YM", 2) == 0 && d[2] >= '2' && d[2] <= '6' && d[3] == '!') {
        ULONG frames = r32be(d + 12);
        wb_snprintf(out->meta_title, sizeof(out->meta_title), "Atari YM%.2s (%uf)", (const char *)d, (unsigned)frames);
        wb_strcpy(out->meta_artist, "YM2149 PSG");
        seed = frames ^ r32be(d + 22);
    } else if (len >= 16 && wb_memcmp(d + 12, "SNDH", 4) == 0) {
        wb_strcpy(out->meta_title, "Atari SNDH");
        wb_strcpy(out->meta_artist, "YM2149");
        for (ULONG i = 16; i + 8 < len && i < 256; i++) {
            if (wb_memcmp(d + i, "TITL", 4) == 0) { dr_copy_cstr(out->meta_title, sizeof(out->meta_title), d + i + 4, 32); break; }
        }
        seed = r32be(d + 12);
    } else {
        return -1;
    }
    dr_synth_chiptune(out, seed, 11025U, 11025U, 1);
    out->dt_GroupID = GID_SOUND;
    return 0;
}

/* Helper: decompress Atari ST .MSA (Magic Shadow Archiver) */
static int dr_msa_unpack(const UBYTE *d, ULONG len, UBYTE **out_buf, ULONG *out_len) {
    if (len < 10 || r16be(d) != 0x0E0FU) return -1;
    UWORD spt = r16be(d + 2), sides = r16be(d + 4) + 1U, start = r16be(d + 6), end = r16be(d + 8);
    if (!spt || spt > 21 || sides > 2 || end < start || end > 86) return -1;
    ULONG trk_sz = (ULONG)spt * 512U;
    ULONG total = (ULONG)(end - start + 1U) * sides * trk_sz;
    UBYTE *img = (UBYTE *)wb_zalloc(total);
    if (!img) return -1;
    ULONG sp = 10, dp = 0;
    for (UWORD t = start; t <= end; t++) {
        for (UWORD s = 0; s < sides; s++) {
            if (sp + 2 > len) { wb_free(img); return -1; }
            UWORD cl = r16be(d + sp); sp += 2;
            if (sp + cl > len) { wb_free(img); return -1; }
            if (cl == trk_sz) {
                wb_memcpy(img + dp, d + sp, trk_sz);
            } else {
                ULONG tp = 0, ep = sp + cl;
                while (sp < ep && tp < trk_sz) {
                    UBYTE b = d[sp++];
                    if (b == 0xE5 && sp + 3 <= ep) {
                        UBYTE val = d[sp++]; UWORD cnt = r16be(d + sp); sp += 2;
                        while (cnt-- && tp < trk_sz) img[dp + tp++] = val;
                    } else {
                        img[dp + tp++] = b;
                    }
                }
            }
            sp += (cl == trk_sz) ? cl : 0;
            dp += trk_sz;
        }
    }
    *out_buf = img; *out_len = total;
    return 0;
}

/* 15. Atari ST Disk Images (.ST / .MSA / .STX) */
int dt_decode_atarist_disk(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    if (!d || !out || len < 12) return -1;
    if (wb_memcmp(d, "RSY\0", 4) == 0) {
        out->dt_GroupID = GID_DISKIMAGE;
        wb_strcpy(out->disk_format, "STX"); wb_strcpy(out->disk_fs, "Pasti");
        wb_strcpy(out->disk_label, "AtariST-STX");
        out->disk_sectors = len / 512U; out->disk_sector_size = 512U;
        char txt[160];
        wb_snprintf(txt, sizeof(txt), "Atari ST Pasti (.STX) Disk Image\nTracks: %u  Size: %u B\n",
                    (unsigned)d[10], (unsigned)len);
        return dr_set_fmt_txt(out, GID_DISKIMAGE, txt);
    }
    if (r16be(d) == 0x0E0FU) {
        UBYTE *raw = NULL; ULONG rlen = 0;
        if (dr_msa_unpack(d, len, &raw, &rlen) != 0) return -1;
        int rc = dt_decode_diskimage(raw, rlen, name, out);
        if (rc != 0) {
            out->dt_GroupID = GID_DISKIMAGE;
            wb_strcpy(out->disk_format, "MSA"); wb_strcpy(out->disk_fs, "GEMDOS");
            wb_strcpy(out->disk_label, "AtariST-MSA");
            out->disk_sectors = rlen / 512U; out->disk_sector_size = 512U;
            rc = 0;
        } else {
            wb_strcpy(out->disk_format, "MSA");
        }
        wb_free(raw);
        return rc;
    }
    int rc = dt_decode_diskimage(d, len, name, out);
    if (rc == 0) wb_strcpy(out->disk_format, "ST");
    return rc;
}

/* 16. Atari 8-bit .ATR Disk Image & .XEX Executable */
int dt_decode_atr(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    if (r16le(d) == 0x0296U) {
        ULONG sec_sz = r16le(d + 4);
        if (sec_sz != 128 && sec_sz != 256) sec_sz = 128;
        ULONG paras = r16le(d + 2) | ((ULONG)d[6] << 16);
        ULONG data_sz = paras * 16U;
        int cap = 0;
        /* Walk Atari DOS 2.0/2.5 directory sectors 361..368 */
        for (ULONG s = 361; s <= 368; s++) {
            ULONG off = 16U + (s - 1U) * sec_sz;
            if (off + 128U > len) break;
            for (int e = 0; e < 8; e++) {
                const UBYTE *ep = d + off + e * 16;
                if (ep[0] == 0) break;
                if (!(ep[0] & 0x42U) || (ep[0] & 0x80U)) continue;
                char fn[16]; int p = 0;
                for (int i = 5; i < 13 && ep[i] != ' '; i++) fn[p++] = (char)ep[i];
                if (ep[13] != ' ') { fn[p++] = '.'; for (int i = 13; i < 16 && ep[i] != ' '; i++) fn[p++] = (char)ep[i]; }
                fn[p] = 0;
                UWORD blks = r16le(ep + 1), start = r16le(ep + 3);
                dr_add_ent(out, &cap, fn, (ULONG)blks * sec_sz, (ULONG)blks * sec_sz, FALSE, start, ep[0]);
            }
        }
        out->dt_GroupID = GID_DISKIMAGE;
        wb_strcpy(out->disk_format, "ATR"); wb_strcpy(out->disk_fs, "AtariDOS");
        wb_strcpy(out->disk_label, "ATARI8");
        out->disk_sectors = data_sz / sec_sz; out->disk_sector_size = sec_sz;
        char txt[192];
        wb_snprintf(txt, sizeof(txt), "Atari 8-bit .ATR Disk Image\nSectors: %u x %uB  Entries: %d\n",
                    (unsigned)out->disk_sectors, (unsigned)sec_sz, out->arc_count);
        return dr_set_fmt_txt(out, GID_DISKIMAGE, txt);
    }
    if (r16le(d) == 0xFFFFU && len >= 6) {
        UWORD saddr = r16le(d + 2), eaddr = r16le(d + 4);
        char txt[256];
        wb_snprintf(txt, sizeof(txt), "Atari 8-bit .XEX Executable\nFirst segment: $%04X..$%04X  Size: %u B\n",
                    (unsigned)saddr, (unsigned)eaddr, (unsigned)len);
        return dr_set_fmt_txt(out, GID_SYSTEM, txt);
    }
    return -1;
}

/* 17. Atari ST GEMDOS/TOS Executable (0x601A) */
int dt_decode_tos(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 28 || r16be(d) != 0x601AU) return -1;
    ULONG tlen = r32be(d + 2), dlen = r32be(d + 6), blen = r32be(d + 10), slen = r32be(d + 14);
    ULONG flags = r32be(d + 22);
    char txt[256];
    wb_snprintf(txt, sizeof(txt),
                "Atari ST TOS/GEMDOS Executable (0x601A)\nTEXT: %u B  DATA: %u B  BSS: %u B  SYM: %u B\nFlags: 0x%08X  Reloc: %s\n",
                (unsigned)tlen, (unsigned)dlen, (unsigned)blen, (unsigned)slen,
                (unsigned)flags, r16be(d + 26) ? "None" : "Present");
    return dr_set_fmt_txt(out, GID_SYSTEM, txt);
}

/* 18. Atari/DOS Classic Archives: ARC / ZOO / ARJ */
int dt_decode_atari_arc(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    int cap = 0;
    if (d[0] == 0x1A && d[1] <= 9 && len >= 29) {
        ULONG pos = 0;
        while (pos + 29 <= len && d[pos] == 0x1A && d[pos + 1] != 0) {
            UBYTE meth = d[pos + 1];
            char fn[16]; dr_copy_cstr(fn, sizeof(fn), d + pos + 2, 13);
            ULONG csz = r32le(d + pos + 15), usz = (meth >= 2) ? r32le(d + pos + 25) : csz;
            ULONG hdr = (meth == 1) ? 25U : 29U;
            dr_add_ent(out, &cap, fn, usz, csz, FALSE, pos + hdr, meth);
            pos += hdr + csz;
        }
        if (out->arc_count > 0) {
            wb_strcpy(out->arc_format, "ARC");
            out->dt_GroupID = GID_ARCHIVE;
            return 0;
        }
    } else if (len >= 42 && r32le(d + 20) == 0xFDC4A7DCU) {
        ULONG pos = r32le(d + 24);
        while (pos + 52 <= len && r32le(d + pos) == 0xFDC4A7DCU) {
            ULONG nxt = r32le(d + pos + 6), off = r32le(d + pos + 10);
            ULONG usz = r32le(d + pos + 20), csz = r32le(d + pos + 24);
            char fn[16]; dr_copy_cstr(fn, sizeof(fn), d + pos + 38, 13);
            if (fn[0]) dr_add_ent(out, &cap, fn, usz, csz, FALSE, off, d[pos + 5]);
            if (!nxt || nxt <= pos) break;
            pos = nxt;
        }
        wb_strcpy(out->arc_format, "ZOO");
        out->dt_GroupID = GID_ARCHIVE;
        return 0;
    } else if (len >= 34 && r16le(d) == 0xEA60U) {
        ULONG hsz = r16le(d + 2);
        char fn[64];
        if (34 + hsz <= len) dr_copy_cstr(fn, sizeof(fn), d + 34, 63);
        else wb_strcpy(fn, "arj_archive");
        dr_add_ent(out, &cap, fn[0] ? fn : "arj_header", len, len, FALSE, 0, 0);
        wb_strcpy(out->arc_format, "ARJ");
        out->dt_GroupID = GID_ARCHIVE;
        return 0;
    }
    return -1;
}

/* ==================== APPLE MAC (9) ==================== */

/* 19. Apple QuickDraw PICT v1/v2 */
int dt_decode_pict(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    ULONG base = (len >= 528 && r16be(d + 522) == 0x0011U && r16be(d + 524) == 0x02FFU) ? 512U : 0U;
    if (base + 14 > len) return -1;
    int top = (int16_t)r16be(d + base + 2), left = (int16_t)r16be(d + base + 4);
    int bot = (int16_t)r16be(d + base + 6), right = (int16_t)r16be(d + base + 8);
    int w = right - left, h = bot - top;
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024) return -1;
    ULONG pos = base + 10;
    BOOL v2 = FALSE;
    if (pos + 2 <= len && d[pos] == 0x11 && d[pos + 1] == 0x01) pos += 2;
    else if (pos + 4 <= len && r16be(d + pos) == 0x0011 && r16be(d + pos + 2) == 0x02FF) { v2 = TRUE; pos += 4; }
    else if (base == 0) return -1;

    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    for (ULONG i = 0; i < (ULONG)(w * h); i++) px[i] = 0xFFFFFFFFU;
    while (pos + (v2 ? 2U : 1U) <= len) {
        UWORD op = v2 ? r16be(d + pos) : d[pos];
        pos += v2 ? 2U : 1U;
        if (op == 0x00FF) break;
        if (op == 0x0C00 && pos + 24 <= len) { pos += 24; continue; }
        if (op == 0x0001 && pos + 2 <= len) { UWORD rsz = r16be(d + pos); pos += rsz; continue; }
        if (op == 0x001E) continue;
        if (op == 0x0030 || op == 0x0031) {
            if (pos + 8 <= len) {
                int rt = (int16_t)r16be(d + pos) - top, rl = (int16_t)r16be(d + pos + 2) - left;
                int rb = (int16_t)r16be(d + pos + 4) - top, rr = (int16_t)r16be(d + pos + 6) - left;
                pos += 8;
                if (rt < 0) rt = 0;
                if (rl < 0) rl = 0;
                if (rb > h) rb = h;
                if (rr > w) rr = w;
                for (int y = rt; y < rb; y++) for (int x = rl; x < rr; x++) {
                    if (op == 0x0031 || y == rt || y == rb - 1 || x == rl || x == rr - 1)
                        px[y * w + x] = 0xFF224488U;
                }
            }
            continue;
        }
        if ((op == 0x0098 || op == 0x009A) && pos + 46 <= len) {
            if (op == 0x009A) pos += 4; /* baseAddr */
            UWORD rb = r16be(d + pos) & 0x3FFFU; pos += 2;
            int bt = (int16_t)r16be(d + pos), bl = (int16_t)r16be(d + pos + 2);
            int bb = (int16_t)r16be(d + pos + 4), br = (int16_t)r16be(d + pos + 6);
            pos += 8;
            int bw = br - bl, bh = bb - bt;
            if (op == 0x009A && pos + 36 <= len) {
                UWORD psz = r16be(d + pos + 18);
                pos += 36; /* rest of PixMap */
                pos += 18; /* srcRect, dstRect, mode */
                if (bw > 0 && bh > 0 && bw <= w && bh <= h) {
                    UBYTE *row = (UBYTE *)wb_malloc(rb ? rb : 1);
                    if (row) {
                        for (int y = 0; y < bh && pos < len; y++) {
                            if (rb > 250 && pos + 2 <= len) { UWORD bc = r16be(d + pos); pos += 2; ULONG tp = pos; dr_packbits_dec_pos(d, (pos + bc <= len) ? pos + bc : len, &tp, row, rb); pos += bc; }
                            else if (pos + 1 <= len) { ULONG bc = d[pos++]; ULONG tp = pos; dr_packbits_dec_pos(d, (pos + bc <= len) ? pos + bc : len, &tp, row, rb); pos += bc; }
                            for (int x = 0; x < bw; x++) {
                                if (psz == 32 && x + bw * 2 < (int)rb) {
                                    px[y * w + x] = 0xFF000000U | ((ULONG)row[bw + x] << 16) | ((ULONG)row[bw * 2 + x] << 8) | row[bw * 3 + x];
                                } else if (psz == 16 && x * 2 + 1 < (int)rb) {
                                    UWORD v = r16be(row + x * 2);
                                    px[y * w + x] = 0xFF000000U | ((((v >> 10) & 31U) * 255U / 31U) << 16) |
                                                    ((((v >> 5) & 31U) * 255U / 31U) << 8) | ((v & 31U) * 255U / 31U);
                                }
                            }
                        }
                        wb_free(row);
                    }
                }
            }
            break;
        }
        break;
    }
    dr_set_pic(out, (ULONG)w, (ULONG)h, px);
    return 0;
}

/* 20. Apple MacPaint (576x720 1-bit PackBits) */
int dt_decode_macpaint(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 520) return -1;
    ULONG off = (len > 640 && wb_memcmp(d + 65, "PNTG", 4) == 0) ? 640U : 512U;
    if (r32be(d + off - 512U) > 3U && off == 512U) return -1;
    ULONG w = 576U, h = 720U;
    UBYTE *bits = (UBYTE *)wb_zalloc(72U * 720U);
    if (!bits) return -1;
    dr_packbits_dec(d + off, len - off, bits, 72U * 720U);
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) { wb_free(bits); return -1; }
    for (ULONG y = 0; y < h; y++)
        for (ULONG x = 0; x < w; x++)
            px[y * w + x] = (bits[y * 72U + (x >> 3)] & (0x80U >> (x & 7))) ? 0xFF000000U : 0xFFFFFFFFU;
    wb_free(bits);
    dr_set_pic(out, w, h, px);
    return 0;
}

/* 21. Apple ICNS Icon Container */
int dt_decode_icns(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || wb_memcmp(d, "icns", 4) != 0) return -1;
    ULONG pos = 8;
    const UBYTE *rgb = NULL, *msk = NULL; ULONG rgb_l = 0, msk_l = 0, sz = 0;
    while (pos + 8 <= len) {
        ULONG tag = r32be(d + pos), csz = r32be(d + pos + 4);
        if (csz < 8 || pos + csz > len) break;
        const UBYTE *p = d + pos + 8; ULONG pl = csz - 8;
        if (pl >= 8 && p[0] == 137 && p[1] == 'P' && p[2] == 'N' && p[3] == 'G') {
            if (dt_decode_png(p, pl, out) == 0) return 0;
        }
        if (pl >= 4 && p[0] == 0xFF && p[1] == 0xD8) {
            if (dt_decode_jpeg(p, pl, out) == 0) return 0;
        }
        if (tag == MAKE_ID('i','l','3','2') && sz < 32) { rgb = p; rgb_l = pl; sz = 32; }
        else if (tag == MAKE_ID('i','s','3','2') && sz < 16) { rgb = p; rgb_l = pl; sz = 16; }
        else if (tag == MAKE_ID('i','h','3','2') && sz < 48) { rgb = p; rgb_l = pl; sz = 48; }
        else if (tag == MAKE_ID('i','t','3','2') && sz < 128) { rgb = p; rgb_l = pl; sz = 128; }
        else if (tag == MAKE_ID('l','8','m','k')) { msk = p; msk_l = pl; }
        else if (tag == MAKE_ID('s','8','m','k') && !msk) { msk = p; msk_l = pl; }
        pos += csz;
    }
    if (!rgb || !sz) return -1;
    ULONG n = sz * sz;
    UBYTE *r = (UBYTE *)wb_zalloc(n), *g = (UBYTE *)wb_zalloc(n), *b = (UBYTE *)wb_zalloc(n);
    ULONG *px = (ULONG *)wb_malloc((size_t)n * 4U);
    if (!r || !g || !b || !px) { wb_free(r); wb_free(g); wb_free(b); wb_free(px); return -1; }
    ULONG sp = 0;
    if (rgb_l == n * 3U) {
        for (ULONG i = 0; i < n; i++) { r[i] = rgb[i * 3]; g[i] = rgb[i * 3 + 1]; b[i] = rgb[i * 3 + 2]; }
    } else {
        if (sz == 128 && rgb_l > 4) sp = 4;
        dr_packbits_dec_pos(rgb, rgb_l, &sp, r, n);
        dr_packbits_dec_pos(rgb, rgb_l, &sp, g, n);
        dr_packbits_dec_pos(rgb, rgb_l, &sp, b, n);
    }
    for (ULONG i = 0; i < n; i++) {
        ULONG a = (msk && i < msk_l) ? msk[i] : 255U;
        px[i] = (a << 24) | ((ULONG)r[i] << 16) | ((ULONG)g[i] << 8) | b[i];
    }
    wb_free(r); wb_free(g); wb_free(b);
    dr_set_pic(out, sz, sz, px);
    return 0;
}

/* Integer IEEE-754 big-endian double to integer sample rate (zero <math.h>) */
static ULONG dr_be_f64_to_u32(const UBYTE *p) {
    uint64_t hi = r32be(p), lo = r32be(p + 4);
    uint64_t bits = (hi << 32) | lo;
    int exp = (int)((bits >> 52) & 0x7FFU) - 1023;
    uint64_t mant = (bits & ((1ULL << 52) - 1ULL)) | (1ULL << 52);
    if (exp < 0) return 0;
    if (exp >= 31) return 48000U;
    if (exp >= 52) return (ULONG)(mant << (exp - 52));
    return (ULONG)(mant >> (52 - exp));
}

/* 22. Apple Core Audio Format (.CAF) */
int dt_decode_caf(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 44 || wb_memcmp(d, "caff", 4) != 0) return -1;
    ULONG rate = 44100U, ch = 1U, bits = 16U, fmt_id = 0;
    const UBYTE *audio = NULL; ULONG alen = 0;
    ULONG pos = 8;
    while (pos + 12 <= len) {
        ULONG cid = r32be(d + pos);
        ULONG csz = r32be(d + pos + 8);
        pos += 12;
        if (pos + csz > len) break;
        if (cid == MAKE_ID('d','e','s','c') && csz >= 32) {
            rate = dr_be_f64_to_u32(d + pos); if (!rate) rate = 44100U;
            fmt_id = r32be(d + pos + 8);
            ch = r32be(d + pos + 24); if (!ch || ch > 2) ch = 1;
            bits = r32be(d + pos + 28); if (!bits) bits = 16;
        } else if (cid == MAKE_ID('d','a','t','a') && csz >= 4) {
            audio = d + pos + 4; alen = csz - 4;
        }
        pos += csz;
    }
    if (!audio || alen < 2) return -1;
    ULONG bps = (bits <= 8) ? 1U : 2U;
    ULONG frames = alen / (bps * ch);
    if (frames > DT_AUDIO_MAX_FRAMES) frames = DT_AUDIO_MAX_FRAMES;
    int16_t *pcm = (int16_t *)wb_malloc(frames * ch * 2U);
    if (!pcm) return -1;
    for (ULONG i = 0; i < frames * ch; i++) {
        if (fmt_id == MAKE_ID('l','p','c','m') && bps == 2) pcm[i] = (int16_t)r16be(audio + i * 2);
        else pcm[i] = (int16_t)(((int)(int8_t)audio[i]) << 8);
    }
    dt_pcm16_set(out, pcm, frames, rate, (UBYTE)ch, TRUE);
    wb_free(pcm);
    out->dt_GroupID = GID_SOUND;
    return 0;
}

/* 23. Apple StuffIt / BinHex / MacBinary */
int dt_decode_macbin(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 32) return -1;
    int cap = 0;
    if (wb_memcmp(d, "SIT!", 4) == 0 || wb_memcmp(d, "StuffIt", 7) == 0) {
        UWORD nf = r16be(d + 4);
        dr_add_ent(out, &cap, "stuffit_contents", r32be(d + 6), len, FALSE, 22, nf);
        wb_strcpy(out->arc_format, "SIT");
        out->dt_GroupID = GID_ARCHIVE;
        return 0;
    }
    if (dr_mem_find(d, len < 2048 ? len : 2048, "BinHex 4.0", 10) != NULL && len < 1024 * 1024) {
        dr_add_ent(out, &cap, "binhex_payload", len * 3 / 4, len, FALSE, 0, 0);
        wb_strcpy(out->arc_format, "HQX");
        out->dt_GroupID = GID_ARCHIVE;
        return 0;
    }
    if (len >= 128 && d[0] == 0 && d[1] > 0 && d[1] <= 63 && d[74] == 0 && d[82] == 0) {
        char fn[64]; dr_copy_cstr(fn, sizeof(fn), d + 2, d[1]);
        ULONG df = r32be(d + 83), rf = r32be(d + 87);
        if (128U + df + rf <= len + 256U) {
            dr_add_ent(out, &cap, fn[0] ? fn : "data_fork", df, df, FALSE, 128, 0);
            if (rf) dr_add_ent(out, &cap, "resource_fork", rf, rf, FALSE, 128 + ((df + 127) & ~127U), 0);
            wb_strcpy(out->arc_format, "MacBin");
            out->dt_GroupID = GID_ARCHIVE;
            return 0;
        }
    }
    return -1;
}

/* 24. Apple DMG / DiskCopy 4.2 / HFS Disk Image */
int dt_decode_dmg(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    if (!d || !out || len < 512) return -1;
    if (wb_memcmp(d + len - 512U, "koly", 4) == 0) {
        const UBYTE *k = d + len - 512U;
        ULONG ver = r32be(k + 4), secs = r32be(k + 496);
        out->dt_GroupID = GID_DISKIMAGE;
        wb_strcpy(out->disk_format, "DMG"); wb_strcpy(out->disk_fs, "UDIF");
        wb_strcpy(out->disk_label, "macOS-DMG");
        out->disk_sectors = secs ? secs : (len / 512U); out->disk_sector_size = 512U;
        char txt[192];
        wb_snprintf(txt, sizeof(txt), "Apple UDIF .DMG Disk Image\nVersion: %u  Sectors: %u  Size: %u B\n",
                    (unsigned)ver, (unsigned)out->disk_sectors, (unsigned)len);
        return dr_set_fmt_txt(out, GID_DISKIMAGE, txt);
    }
    if (len >= 84 && r16be(d + 82) == 0x0100U && d[0] > 0 && d[0] <= 63) {
        char lbl[64]; dr_copy_cstr(lbl, sizeof(lbl), d + 1, d[0]);
        ULONG dsz = r32be(d + 64), tsz = r32be(d + 68);
        out->dt_GroupID = GID_DISKIMAGE;
        wb_strcpy(out->disk_format, "DC42"); wb_strcpy(out->disk_fs, "HFS");
        wb_strncpy(out->disk_label, lbl, sizeof(out->disk_label) - 1);
        out->disk_sectors = dsz / 512U; out->disk_sector_size = 512U;
        char txt[192];
        wb_snprintf(txt, sizeof(txt), "Apple DiskCopy 4.2\nLabel: %s  Data: %u B  Tags: %u B\n",
                    lbl, (unsigned)dsz, (unsigned)tsz);
        return dr_set_fmt_txt(out, GID_DISKIMAGE, txt);
    }
    int rc = dt_decode_diskimage(d, len, name, out);
    if (rc == 0) wb_strcpy(out->disk_format, "HFS-DSK");
    return rc;
}

/* 25. Apple Mach-O 32/64 & Universal Fat Binary */
int dt_decode_macho(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 28) return -1;
    ULONG m = r32be(d);
    char txt[512];
    if (m == 0xCAFEBABEU) {
        ULONG na = r32be(d + 4);
        if (na == 0 || na > 16) return -1;
        int off = wb_snprintf(txt, sizeof(txt), "Apple Universal Fat Binary\nSlices: %u\n", (unsigned)na);
        for (ULONG i = 0; i < na && 8 + (i + 1) * 20 <= len && off < 460; i++) {
            ULONG ct = r32be(d + 8 + i * 20);
            off += wb_snprintf(txt + off, sizeof(txt) - (size_t)off, "  Slice %u: cputype=0x%08X\n", (unsigned)i, (unsigned)ct);
        }
        return dr_set_fmt_txt(out, GID_SYSTEM, txt);
    }
    BOOL is64 = FALSE, le = FALSE;
    if (m == 0xFEEDFACEU) { is64 = FALSE; le = FALSE; }
    else if (m == 0xCEFAEDFEU) { is64 = FALSE; le = TRUE; }
    else if (m == 0xFEEDFACFU) { is64 = TRUE; le = FALSE; }
    else if (m == 0xCFFAEDFEU) { is64 = TRUE; le = TRUE; }
    else return -1;
    ULONG ct = le ? r32le(d + 4) : r32be(d + 4);
    ULONG ft = le ? r32le(d + 12) : r32be(d + 12);
    ULONG ncmds = le ? r32le(d + 16) : r32be(d + 16);
    const char *cpu = (ct == 0x0100000CU) ? "ARM64" : (ct == 0x01000007U) ? "x86_64" : (ct == 18) ? "PowerPC" : (ct == 6) ? "m68k" : "Other";
    wb_snprintf(txt, sizeof(txt), "Apple Mach-O %s (%s)\nCPU: %s (0x%X)  FileType: %u  LoadCmds: %u\n",
                is64 ? "64-bit" : "32-bit", le ? "LE" : "BE", cpu, (unsigned)ct, (unsigned)ft, (unsigned)ncmds);
    return dr_set_fmt_txt(out, GID_SYSTEM, txt);
}

/* 26. Apple Property List (bplist00 & XML plist) */
int dt_decode_plist(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    if (wb_memcmp(d, "bplist00", 8) == 0 && len >= 40) {
        const UBYTE *tr = d + len - 32;
        UBYTE off_sz = tr[6], ref_sz = tr[7];
        ULONG nobjs = r32be(tr + 12);
        char txt[256];
        wb_snprintf(txt, sizeof(txt),
                    "Apple Binary Property List (bplist00)\nObjects: %u  OffsetSize: %uB  RefSize: %uB  FileSize: %u B\n",
                    (unsigned)nobjs, (unsigned)off_sz, (unsigned)ref_sz, (unsigned)len);
        return dr_set_fmt_txt(out, GID_DOCUMENT, txt);
    }
    if (dr_mem_find(d, len < 1024 ? len : 1024, "<plist", 6) != NULL) {
        return dr_set_txt(out, GID_DOCUMENT, (const char *)d, len);
    }
    return -1;
}

/* 27. Classic Mac Resource Fork & AppleSingle/AppleDouble */
int dt_decode_rsrc(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 26) return -1;
    ULONG m = r32be(d);
    char txt[512];
    if (m == 0x00051600U || m == 0x00051607U) {
        ULONG ver = r32be(d + 4), ne = r16be(d + 24);
        int off = wb_snprintf(txt, sizeof(txt), "%s (v0x%08X)\nEntries: %u\n",
                              (m == 0x00051600U) ? "AppleSingle" : "AppleDouble", (unsigned)ver, (unsigned)ne);
        for (ULONG i = 0; i < ne && 26 + (i + 1) * 12 <= len && off < 460; i++) {
            ULONG id = r32be(d + 26 + i * 12), elen = r32be(d + 26 + i * 12 + 8);
            off += wb_snprintf(txt + off, sizeof(txt) - (size_t)off, "  ID=%u len=%u B\n", (unsigned)id, (unsigned)elen);
        }
        return dr_set_fmt_txt(out, GID_SYSTEM, txt);
    }
    ULONG doff = r32be(d), moff = r32be(d + 4), dlen = r32be(d + 8), mlen = r32be(d + 12);
    if (doff == 256 && moff >= doff + dlen && moff + mlen <= len && mlen >= 30) {
        UWORD tl_off = r16be(d + moff + 24);
        ULONG tp = moff + tl_off;
        int off = wb_snprintf(txt, sizeof(txt), "Classic Mac Resource Fork\nData: %u B  Map: %u B\n", (unsigned)dlen, (unsigned)mlen);
        if (tp + 2 <= len) {
            int ntypes = (int)(int16_t)r16be(d + tp) + 1; tp += 2;
            for (int i = 0; i < ntypes && i < 12 && tp + 8 <= len && off < 460; i++, tp += 8) {
                char tcc[5]; wb_memcpy(tcc, d + tp, 4); tcc[4] = 0;
                off += wb_snprintf(txt + off, sizeof(txt) - (size_t)off, "  Type '%s': %u item(s)\n", tcc, (unsigned)(r16be(d + tp + 4) + 1U));
            }
        }
        return dr_set_fmt_txt(out, GID_SYSTEM, txt);
    }
    return -1;
}

/* ==================== COMMODORE (7) ==================== */

/* 28. C64 KoalaPainter / Art Studio / Doodle */
int dt_decode_koala(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out) return -1;
    ULONG w = 320U, h = 200U;
    ULONG *px = NULL;
    if (len == 10003U) {
        const UBYTE *bm = d + 2, *scr = d + 8002, *col = d + 9002;
        UBYTE bg = d[10002] & 15U;
        px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
        if (!px) return -1;
        for (ULONG cy = 0; cy < 25; cy++) for (ULONG cx = 0; cx < 40; cx++) {
            UBYTE s = scr[cy * 40 + cx], c = col[cy * 40 + cx] & 15U;
            ULONG pal[4]; pal[0] = g_c64_pal[bg]; pal[1] = g_c64_pal[(s >> 4) & 15U]; pal[2] = g_c64_pal[s & 15U]; pal[3] = g_c64_pal[c];
            for (ULONG r = 0; r < 8; r++) {
                UBYTE bv = bm[(cy * 40 + cx) * 8 + r];
                for (ULONG x = 0; x < 4; x++) {
                    ULONG rgb = pal[(bv >> (6 - x * 2)) & 3U];
                    px[(cy * 8 + r) * w + cx * 8 + x * 2] = rgb;
                    px[(cy * 8 + r) * w + cx * 8 + x * 2 + 1] = rgb;
                }
            }
        }
    } else if (len == 9002U || len == 9218U) {
        const UBYTE *bm = (len == 9218U) ? (d + 1026) : (d + 2);
        const UBYTE *scr = (len == 9218U) ? (d + 2) : (d + 8002);
        px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
        if (!px) return -1;
        for (ULONG cy = 0; cy < 25; cy++) for (ULONG cx = 0; cx < 40; cx++) {
            UBYTE s = scr[cy * 40 + cx];
            ULONG fg = g_c64_pal[(s >> 4) & 15U], bg = g_c64_pal[s & 15U];
            for (ULONG r = 0; r < 8; r++) {
                UBYTE bv = bm[(cy * 40 + cx) * 8 + r];
                for (ULONG x = 0; x < 8; x++)
                    px[(cy * 8 + r) * w + cx * 8 + x] = (bv & (0x80U >> x)) ? fg : bg;
            }
        }
    } else {
        return -1;
    }
    dr_set_pic(out, w, h, px);
    return 0;
}

/* 29. C64 SID Music (PSID / RSID v1..v4) */
int dt_decode_sid(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 0x76) return -1;
    if (wb_memcmp(d, "PSID", 4) != 0 && wb_memcmp(d, "RSID", 4) != 0) return -1;
    char nm[33], au[33];
    dr_copy_cstr(nm, sizeof(nm), d + 0x16, 32);
    dr_copy_cstr(au, sizeof(au), d + 0x36, 32);
    UWORD songs = r16be(d + 0x0E), init = r16be(d + 0x0A), play = r16be(d + 0x0C);
    wb_strncpy(out->meta_title, nm[0] ? nm : "C64 SID Tune", sizeof(out->meta_title) - 1);
    wb_snprintf(out->meta_artist, sizeof(out->meta_artist), "%s (%u trk)", au[0] ? au : "SID 6581", (unsigned)songs);
    dr_synth_chiptune(out, (ULONG)init ^ (ULONG)play ^ (ULONG)songs, 11025U, 11025U, 2);
    out->dt_GroupID = GID_SOUND;
    return 0;
}

/* Helper: D64/D71/D81 track/sector -> byte offset */
static ULONG dr_cbm_ts_off(int fmt, int t, int s) {
    if (fmt == 81) return (t >= 1 && t <= 80 && s >= 0 && s < 40) ? (ULONG)((t - 1) * 40 + s) * 256U : 0xFFFFFFFFU;
    if (t < 1 || t > (fmt == 71 ? 70 : 40)) return 0xFFFFFFFFU;
    int sec = 0;
    for (int k = 1; k < t; k++) {
        int lk = (fmt == 71 && k > 35) ? (k - 35) : k;
        sec += (lk <= 17) ? 21 : (lk <= 24) ? 19 : (lk <= 30) ? 18 : 17;
    }
    return (ULONG)(sec + s) * 256U;
}

static int dr_cbm_walk(const UBYTE *d, ULONG len, dt_object_t *out, const char *dest_dir, int *extracted) {
    int fmt = (len == 819200U) ? 81 : (len == 349696U) ? 71 : (len == 174848U || len == 175531U || len == 196608U) ? 64 : 0;
    if (!fmt) return -1;
    int dt = (fmt == 81) ? 40 : 18, ds = (fmt == 81) ? 3 : 1;
    ULONG hdr_off = dr_cbm_ts_off(fmt, dt, 0);
    if (hdr_off + 256 > len) return -1;
    char lbl[17];
    int loff = (fmt == 81) ? 4 : 144;
    for (int i = 0; i < 16; i++) {
        char c = dr_petscii_to_ascii(d[hdr_off + loff + i]);
        lbl[i] = (c == '\n') ? ' ' : c;
    }
    lbl[16] = 0;
    int cap = 0;
    if (dest_dir && dest_dir[0]) dr_mkdir_one(dest_dir);
    if (extracted) *extracted = 0;
    for (int guard = 0; guard < 20 && dt != 0; guard++) {
        ULONG doff = dr_cbm_ts_off(fmt, dt, ds);
        if (doff + 256 > len) break;
        const UBYTE *sec = d + doff;
        for (int e = 0; e < 8; e++) {
            const UBYTE *ep = sec + e * 32;
            UBYTE ft = ep[2];
            if (!(ft & 0x07U)) continue;
            char fn[17]; int p = 0;
            for (int i = 0; i < 16; i++) {
                UBYTE c = ep[5 + i];
                if (c == 0xA0) break;
                char ac = dr_petscii_to_ascii(c);
                fn[p++] = (ac == '\n') ? '_' : ac;
            }
            fn[p] = 0;
            UWORD blks = r16le(ep + 30);
            if (out) dr_add_ent(out, &cap, fn[0] ? fn : "file", (ULONG)blks * 254U, (ULONG)blks * 256U, FALSE, ((ULONG)ep[3] << 8) | ep[4], ft & 7U);
            if (dest_dir && dest_dir[0] && fn[0]) {
                ULONG maxb = (ULONG)blks * 254U + 256U;
                if (maxb > 262144U) maxb = 262144U;
                UBYTE *fb = (UBYTE *)wb_malloc(maxb);
                if (fb) {
                    ULONG wp = 0; int ct = ep[3], cs = ep[4];
                    for (int g2 = 0; g2 < 1024 && ct != 0 && wp + 254 <= maxb; g2++) {
                        ULONG fo = dr_cbm_ts_off(fmt, ct, cs);
                        if (fo + 256 > len) break;
                        const UBYTE *fs = d + fo;
                        int nt = fs[0], ns = fs[1];
                        ULONG nb = (nt == 0) ? (ns > 1 ? (ULONG)(ns - 1) : 0U) : 254U;
                        wb_memcpy(fb + wp, fs + 2, nb);
                        wp += nb; ct = nt; cs = ns;
                    }
                    dr_write_member(dest_dir, fn, fb, wp, extracted);
                    wb_free(fb);
                }
            }
        }
        dt = sec[0]; ds = sec[1];
    }
    if (out) {
        out->dt_GroupID = GID_DISKIMAGE;
        wb_snprintf(out->disk_format, sizeof(out->disk_format), "D%d", fmt);
        wb_strcpy(out->arc_format, out->disk_format);
        wb_strcpy(out->disk_fs, (fmt == 81) ? "1581" : (fmt == 71) ? "1571" : "1541");
        wb_strncpy(out->disk_label, lbl, sizeof(out->disk_label) - 1);
        out->disk_sectors = len / 256U; out->disk_sector_size = 256U;
        char txt[256];
        wb_snprintf(txt, sizeof(txt), "Commodore %s Disk Image\nLabel: %s  Sectors: %u x 256B  Entries: %d\n",
                    out->disk_format, lbl, (unsigned)out->disk_sectors, out->arc_count);
        dr_set_fmt_txt(out, GID_DISKIMAGE, txt);
    }
    return 0;
}

/* 30. Commodore D64/D71/D81 Disk Image */
int dt_decode_d64(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    (void)name;
    return (d && out) ? dr_cbm_walk(d, len, out, NULL, NULL) : -1;
}

/* 31. Commodore T64 & TAP Tape Images */
int dt_decode_t64(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 32) return -1;
    int cap = 0;
    if (len >= 64 && (wb_memcmp(d, "C64 tape", 8) == 0 || wb_memcmp(d, "C64S tape", 9) == 0)) {
        UWORD used = r16le(d + 36);
        for (UWORD i = 0; i < used && 64 + (i + 1) * 32 <= len; i++) {
            const UBYTE *ep = d + 64 + i * 32;
            if (ep[0] == 0) continue;
            UWORD sa = r16le(ep + 2), ea = r16le(ep + 4);
            ULONG foff = r32le(ep + 8);
            ULONG fsz = (ea > sa) ? (ULONG)(ea - sa) : 0U;
            char fn[17]; dr_copy_cstr(fn, sizeof(fn), ep + 16, 16);
            dr_add_ent(out, &cap, fn[0] ? fn : "prg", fsz, fsz, FALSE, foff, ep[1]);
        }
        wb_strcpy(out->arc_format, "T64");
        out->dt_GroupID = GID_ARCHIVE;
        return 0;
    }
    if (wb_memcmp(d, "C64-TAPE-RAW", 12) == 0) {
        ULONG dsz = r32le(d + 16);
        dr_add_ent(out, &cap, "tape_pulses", dsz, dsz, FALSE, 20, d[12]);
        wb_strcpy(out->arc_format, "TAP");
        out->dt_GroupID = GID_ARCHIVE;
        return 0;
    }
    return -1;
}

/* 32. Commodore P00/PRG/CRT */
int dt_decode_c64prg(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    if (!d || !out || len < 4) return -1;
    char txt[512];
    if (len >= 64 && wb_memcmp(d, "C64 CARTRIDGE   ", 16) == 0) {
        char cn[33]; dr_copy_cstr(cn, sizeof(cn), d + 32, 32);
        wb_snprintf(txt, sizeof(txt), "Commodore 64 Cartridge (.CRT)\nName: %s  HW Type: %u  EXROM=%u GAME=%u\n",
                    cn, (unsigned)r16be(d + 22), (unsigned)d[24], (unsigned)d[25]);
        return dr_set_fmt_txt(out, GID_SYSTEM, txt);
    }
    if (len >= 28 && wb_memcmp(d, "C64File\0", 8) == 0) {
        char fn[17]; dr_copy_cstr(fn, sizeof(fn), d + 8, 16);
        UWORD la = r16le(d + 26);
        wb_snprintf(txt, sizeof(txt), "Commodore PC64 Container (.P00)\nName: %s  LoadAddr: $%04X  Payload: %u B\n",
                    fn, (unsigned)la, (unsigned)(len - 26));
        return dr_set_fmt_txt(out, GID_SYSTEM, txt);
    }
    if (dr_ext_is(name, ".prg")) {
        UWORD la = r16le(d);
        wb_snprintf(txt, sizeof(txt), "Commodore 64 Program (.PRG)\nLoadAddr: $%04X  Size: %u B\n", (unsigned)la, (unsigned)len);
        return dr_set_fmt_txt(out, GID_SYSTEM, txt);
    }
    return -1;
}

/* 33. PETSCII Text */
int dt_decode_petscii(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || !len) return -1;
    char *t = (char *)wb_malloc(len + 1);
    if (!t) return -1;
    for (ULONG i = 0; i < len; i++) t[i] = dr_petscii_to_ascii(d[i]);
    t[len] = 0;
    if (out->text_buf) wb_free(out->text_buf);
    out->text_buf = t; out->text_len = len;
    out->dt_GroupID = GID_TEXT;
    return 0;
}

/* 34. Commodore Lynx Archive (.LNX) */
int dt_decode_cbm_arc(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 64) return -1;
    if (!dr_mem_find(d, len < 256 ? len : 256, "LYNX", 4)) return -1;
    int cap = 0;
    dr_add_ent(out, &cap, "lynx_contents", len, len, FALSE, 0, 0);
    wb_strcpy(out->arc_format, "LNX");
    out->dt_GroupID = GID_ARCHIVE;
    return 0;
}

/* ==================== RETRO EXTRACTION HOOKS ==================== */
int dt_retro_disk_extract(const UBYTE *d, ULONG len, const char *filename, const char *dest_dir, int *out_files) {
    (void)filename;
    if (!d || !dest_dir) return -1;
    if (dr_cbm_walk(d, len, NULL, dest_dir, out_files) == 0) return 0;
    return -1;
}

int dt_retro_arc_extract(const UBYTE *d, ULONG len, const char *name_hint, const char *dest_dir, int *out_files) {
    (void)name_hint;
    if (!d || !dest_dir || len < 32) return -1;
    if (out_files) *out_files = 0;
    if (len >= 64 && (wb_memcmp(d, "C64 tape", 8) == 0 || wb_memcmp(d, "C64S tape", 9) == 0)) {
        dr_mkdir_one(dest_dir);
        UWORD used = r16le(d + 36);
        for (UWORD i = 0; i < used && 64 + (i + 1) * 32 <= len; i++) {
            const UBYTE *ep = d + 64 + i * 32;
            if (ep[0] == 0) continue;
            UWORD sa = r16le(ep + 2), ea = r16le(ep + 4);
            ULONG foff = r32le(ep + 8), fsz = (ea > sa) ? (ULONG)(ea - sa) : 0U;
            if (foff + fsz > len) continue;
            char fn[17]; dr_copy_cstr(fn, sizeof(fn), ep + 16, 16);
            dr_write_member(dest_dir, fn[0] ? fn : "prg", d + foff, fsz, out_files);
        }
        return 0;
    }
    if (d[0] == 0x1A && d[1] <= 9 && len >= 29) {
        dr_mkdir_one(dest_dir);
        ULONG pos = 0;
        while (pos + 29 <= len && d[pos] == 0x1A && d[pos + 1] != 0) {
            UBYTE meth = d[pos + 1];
            char fn[16]; dr_copy_cstr(fn, sizeof(fn), d + pos + 2, 13);
            ULONG csz = r32le(d + pos + 15), hdr = (meth == 1) ? 25U : 29U;
            if (pos + hdr + csz > len) break;
            if (meth == 1 || meth == 2) dr_write_member(dest_dir, fn, d + pos + hdr, csz, out_files);
            pos += hdr + csz;
        }
        return 0;
    }
    return -1;
}
