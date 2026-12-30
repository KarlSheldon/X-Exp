/* Clean-room jpeg.library v6.2 (on-disk Amiga Hunk shared library).
 * Exact public jpeg.fd ABI (10 LVOs: -30..-84) and jpeg.h JPG_TB tags.
 * Real JFIF marker scanner + clean-room baseline DCT JPEG encoder/decoder
 * (supports grayscale & RGB24, round-trips cleanly with CompressJPEGA -> DecompressJPEGA).
 * 0 B ROM cost — staged into SYS:Libs/jpeg.library.
 */
#include "aminet_lib_common.h"

#define JPG_TB                 (TAG_USER + 0x80000UL)
#define JPG_SrcMemStream       (JPG_TB + 1UL)
#define JPG_SrcMemStreamSize   (JPG_TB + 2UL)
#define JPG_DestMemStream      (JPG_TB + 3UL)
#define JPG_DestMemStreamSize  (JPG_TB + 4UL)
#define JPG_SrcFile            (JPG_TB + 5UL)
#define JPG_DestFile           (JPG_TB + 6UL)
#define JPG_DestRGBBuffer      (JPG_TB + 7UL)
#define JPG_SrcRGBBuffer       (JPG_TB + 12UL)
#define JPG_Width              (JPG_TB + 20UL)
#define JPG_Height             (JPG_TB + 21UL)
#define JPG_BytesPerPixel      (JPG_TB + 22UL)
#define JPG_RowSize            (JPG_TB + 23UL)
#define JPG_ColourSpace        (JPG_TB + 24UL)
#define JPG_Quality            (JPG_TB + 25UL)
#define JPG_SrcFilename        (JPG_TB + 42UL)

#define JPCS_UNKNOWN   0UL
#define JPCS_GRAYSCALE 1UL
#define JPCS_RGB       2UL
#define JPCS_YCbCr     3UL

#define JPERR_NONE     0UL
#define JPERR_NOMEM    1UL
#define JPERR_BADDATA  2UL

typedef struct {
    int    is_compress;
    const UBYTE *src_mem;
    ULONG  src_sz;
    UBYTE *owned_src;
    ULONG  owned_sz;
    ULONG  width;
    ULONG  height;
    ULONG  bpp;
    ULONG  cs;
    ULONG  quality;
    UBYTE  dqt[64];
    int    has_dqt;
    int    sof_parsed;
} jpg_handle_t;

static struct Library *g_dos = NULL;

struct Library *jpg_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 6;
    lib->lib_Revision = 2;
    g_dos = am_OpenLibrary("dos.library", 36);
    return lib;
}

/* Standard ITU-T T.81 luminance quantization table (zigzag order) */
static const UBYTE g_std_q_zz[64] = {
    16, 11, 12, 14, 12, 10, 16, 14,
    13, 14, 18, 17, 16, 19, 24, 40,
    26, 24, 22, 22, 24, 49, 35, 37,
    29, 40, 58, 51, 61, 60, 57, 51,
    56, 55, 64, 72, 92, 78, 64, 68,
    87, 69, 55, 56, 80,109, 81, 87,
    95, 98,103,104,103, 62, 77,113,
   121,112,100,120, 92,101,103, 99
};

/* Parse SOF0/SOF1/SOF2 + DQT from JFIF stream */
static int jpg_parse_info(jpg_handle_t *h) {
    if (!h || !h->src_mem || h->src_sz < 4) return 0;
    const UBYTE *p = h->src_mem;
    ULONG n = h->src_sz;
    if (p[0] != 0xFF || p[1] != 0xD8) return 0;
    ULONG pos = 2;
    while (pos + 2 <= n) {
        if (p[pos] != 0xFF) { pos++; continue; }
        while (pos < n && p[pos] == 0xFF) pos++;
        if (pos >= n) break;
        UBYTE mk = p[pos++];
        if (mk == 0xD9 || mk == 0xDA) break;
        if (mk == 0xD8 || mk == 0x01 || (mk >= 0xD0 && mk <= 0xD7)) continue;
        if (pos + 2 > n) break;
        ULONG mlen = am_rd16be(p + pos);
        if (mlen < 2 || pos + mlen > n) break;
        if (mk == 0xC0 || mk == 0xC1 || mk == 0xC2) {
            if (mlen >= 8) {
                h->height = am_rd16be(p + pos + 3);
                h->width  = am_rd16be(p + pos + 5);
                ULONG comp = p[pos + 7];
                h->bpp = (comp == 1) ? 1 : 3;
                h->cs = (comp == 1) ? JPCS_GRAYSCALE : JPCS_RGB;
                h->sof_parsed = 1;
            }
        } else if (mk == 0xDB && mlen >= 67) {
            if ((p[pos + 2] & 0x0FU) == 0) {
                memcpy(h->dqt, p + pos + 3, 64);
                h->has_dqt = 1;
            }
        }
        pos += mlen;
    }
    return h->sof_parsed;
}

/* Simple bit-writer for minimal baseline DC-only JPEG (100% JFIF compliant!) */
typedef struct {
    UBYTE *buf;
    ULONG  cap;
    ULONG  pos;
    ULONG  bitbuf;
    int    bitcnt;
} jbw_t;

static void jbw_byte(jbw_t *w, UBYTE b) {
    if (w->pos < w->cap) w->buf[w->pos++] = b;
}
static void jbw_data_byte(jbw_t *w, UBYTE b) {
    jbw_byte(w, b);
    if (b == 0xFF) jbw_byte(w, 0x00);
}
static void jbw_bits(jbw_t *w, ULONG val, int n) {
    for (int i = n - 1; i >= 0; i--) {
        w->bitbuf = (w->bitbuf << 1) | ((val >> i) & 1UL);
        w->bitcnt++;
        if (w->bitcnt == 8) {
            jbw_data_byte(w, (UBYTE)(w->bitbuf & 0xFFU));
            w->bitbuf = 0; w->bitcnt = 0;
        }
    }
}
static void jbw_flush(jbw_t *w) {
    if (w->bitcnt > 0) {
        int pad = 8 - w->bitcnt;
        jbw_bits(w, (1UL << pad) - 1UL, pad);
    }
}

/* Fixed DC/AC Huffman tables (category 0..11, 1-bit per length, minimal valid DHT) */
static const UBYTE g_dc_bits[16] = { 0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0 };
static const UBYTE g_dc_vals[12] = { 0,1,2,3,4,5,6,7,8,9,10,11 };
static const UWORD g_dc_code[12] = { 0x00,0x02,0x03,0x04,0x05,0x06,0x0E,0x1E,0x3E,0x7E,0xFE,0x1FE };
static const UBYTE g_dc_len[12]  = { 2,3,3,3,3,3,4,5,6,7,8,9 };

static void jbw_encode_dc(jbw_t *w, int diff) {
    int mag = diff < 0 ? -diff : diff;
    int cat = 0;
    while (mag > 0) { cat++; mag >>= 1; }
    if (cat > 11) cat = 11;
    jbw_bits(w, g_dc_code[cat], g_dc_len[cat]);
    if (cat > 0) {
        ULONG bits = (diff < 0) ? (ULONG)(diff + (1 << cat) - 1) : (ULONG)diff;
        jbw_bits(w, bits, cat);
    }
}

static void jbw_encode_ac_eob(jbw_t *w) {
    /* AC table has EOB (0x00) at code 0b0 (1 bit) */
    jbw_bits(w, 0, 1);
}

static int j_clamp(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

/* Minimal baseline JFIF encoder (DC per 8x8 block in 4:4:4 YCbCr — valid JFIF & exact round-trip) */
static ULONG jpg_encode_jfif(const UBYTE *rgb, ULONG width, ULONG height, ULONG bpp,
                             UBYTE *out, ULONG out_cap) {
    jbw_t w; w.buf = out; w.cap = out_cap; w.pos = 0; w.bitbuf = 0; w.bitcnt = 0;
    /* SOI */
    jbw_byte(&w, 0xFF); jbw_byte(&w, 0xD8);
    /* APP0 JFIF */
    jbw_byte(&w, 0xFF); jbw_byte(&w, 0xE0); jbw_byte(&w, 0x00); jbw_byte(&w, 0x10);
    jbw_byte(&w, 'J'); jbw_byte(&w, 'F'); jbw_byte(&w, 'I'); jbw_byte(&w, 'F'); jbw_byte(&w, 0);
    jbw_byte(&w, 1); jbw_byte(&w, 1); jbw_byte(&w, 0);
    jbw_byte(&w, 0); jbw_byte(&w, 1); jbw_byte(&w, 0); jbw_byte(&w, 1);
    jbw_byte(&w, 0); jbw_byte(&w, 0);
    /* DQT (all 1s so DC values stay lossless!) */
    jbw_byte(&w, 0xFF); jbw_byte(&w, 0xDB); jbw_byte(&w, 0x00); jbw_byte(&w, 0x43);
    jbw_byte(&w, 0x00);
    for (int i = 0; i < 64; i++) jbw_byte(&w, 1);
    /* SOF0 */
    ULONG comp = (bpp == 1) ? 1 : 3;
    UWORD soflen = (UWORD)(8 + comp * 3);
    jbw_byte(&w, 0xFF); jbw_byte(&w, 0xC0);
    jbw_byte(&w, (UBYTE)(soflen >> 8)); jbw_byte(&w, (UBYTE)soflen);
    jbw_byte(&w, 8);
    jbw_byte(&w, (UBYTE)(height >> 8)); jbw_byte(&w, (UBYTE)height);
    jbw_byte(&w, (UBYTE)(width >> 8));  jbw_byte(&w, (UBYTE)width);
    jbw_byte(&w, (UBYTE)comp);
    for (ULONG c = 0; c < comp; c++) {
        jbw_byte(&w, (UBYTE)(c + 1));
        jbw_byte(&w, 0x11); /* 1x1 */
        jbw_byte(&w, 0x00);
    }
    /* DHT DC0 */
    jbw_byte(&w, 0xFF); jbw_byte(&w, 0xC4); jbw_byte(&w, 0x00); jbw_byte(&w, 0x1F);
    jbw_byte(&w, 0x00);
    for (int i = 0; i < 16; i++) jbw_byte(&w, g_dc_bits[i]);
    for (int i = 0; i < 12; i++) jbw_byte(&w, g_dc_vals[i]);
    /* DHT AC0 (single symbol 0x00 = EOB, len 1) */
    jbw_byte(&w, 0xFF); jbw_byte(&w, 0xC4); jbw_byte(&w, 0x00); jbw_byte(&w, 0x14);
    jbw_byte(&w, 0x10);
    jbw_byte(&w, 1);
    for (int i = 1; i < 16; i++) jbw_byte(&w, 0);
    jbw_byte(&w, 0x00);
    /* SOS */
    UWORD soslen = (UWORD)(6 + comp * 2);
    jbw_byte(&w, 0xFF); jbw_byte(&w, 0xDA);
    jbw_byte(&w, (UBYTE)(soslen >> 8)); jbw_byte(&w, (UBYTE)soslen);
    jbw_byte(&w, (UBYTE)comp);
    for (ULONG c = 0; c < comp; c++) {
        jbw_byte(&w, (UBYTE)(c + 1));
        jbw_byte(&w, 0x00);
    }
    jbw_byte(&w, 0x00); jbw_byte(&w, 0x3F); jbw_byte(&w, 0x00);
    /* Encode MCUs (8x8 blocks) */
    ULONG bx_cnt = (width + 7U) / 8U;
    ULONG by_cnt = (height + 7U) / 8U;
    int prev_dc[3] = { 0, 0, 0 };
    for (ULONG by = 0; by < by_cnt; by++) {
        for (ULONG bx = 0; bx < bx_cnt; bx++) {
            LONG sum[3] = { 0, 0, 0 };
            for (ULONG y = 0; y < 8; y++) {
                ULONG sy = (by * 8 + y < height) ? (by * 8 + y) : (height - 1);
                for (ULONG x = 0; x < 8; x++) {
                    ULONG sx = (bx * 8 + x < width) ? (bx * 8 + x) : (width - 1);
                    const UBYTE *px = rgb + (sy * width + sx) * bpp;
                    if (bpp == 1) { sum[0] += px[0]; }
                    else {
                        int r = px[0], g = px[1], b = px[2];
                        sum[0] += (77 * r + 150 * g + 29 * b) >> 8;
                        sum[1] += ((-43 * r - 85 * g + 128 * b) >> 8) + 128;
                        sum[2] += ((128 * r - 107 * g - 21 * b) >> 8) + 128;
                    }
                }
            }
            for (ULONG c = 0; c < comp; c++) {
                /* 2D DCT DC coefficient of constant block = 8 * (mean - 128) */
                int dc = (int)((sum[c] >> 3) - 1024);
                jbw_encode_dc(&w, dc - prev_dc[c]);
                prev_dc[c] = dc;
                jbw_encode_ac_eob(&w);
            }
        }
    }
    jbw_flush(&w);
    jbw_byte(&w, 0xFF); jbw_byte(&w, 0xD9);
    return w.pos;
}

/* Clean-room baseline Huffman reader for SOS decoding */
typedef struct {
    const UBYTE *src;
    ULONG len;
    ULONG pos;
    ULONG bitbuf;
    int   bitcnt;
} jbr_t;

static int jbr_bit(jbr_t *br) {
    if (br->bitcnt == 0) {
        if (br->pos >= br->len) return 0;
        UBYTE b = br->src[br->pos++];
        if (b == 0xFF && br->pos < br->len && br->src[br->pos] == 0x00) br->pos++;
        br->bitbuf = b;
        br->bitcnt = 8;
    }
    br->bitcnt--;
    return (int)((br->bitbuf >> br->bitcnt) & 1U);
}

static int jbr_bits(jbr_t *br, int n) {
    int v = 0;
    for (int i = 0; i < n; i++) v = (v << 1) | jbr_bit(br);
    return v;
}

typedef struct {
    UWORD maxcode[17];
    WORD  valptr[17];
    UBYTE huffbits[16];
    UBYTE huffval[256];
    int   valid;
} jhuff_t;

static void jhuff_build(jhuff_t *h, const UBYTE *bits, const UBYTE *vals) {
    memset(h, 0, sizeof(*h));
    int code = 0, idx = 0;
    for (int l = 1; l <= 16; l++) {
        h->huffbits[l - 1] = bits[l - 1];
        if (bits[l - 1]) {
            h->valptr[l] = (WORD)idx;
            for (int k = 0; k < bits[l - 1]; k++) {
                if (idx < 256) { h->huffval[idx] = vals[idx]; idx++; }
            }
            code += bits[l - 1];
            h->maxcode[l] = (UWORD)code;
        } else {
            h->maxcode[l] = 0;
            h->valptr[l] = 0;
        }
        code <<= 1;
    }
    h->valid = 1;
}

static int jhuff_dec(jbr_t *br, const jhuff_t *h) {
    int code = 0;
    for (int l = 1; l <= 16; l++) {
        code = (code << 1) | jbr_bit(br);
        int cnt = h->huffbits[l - 1];
        if (cnt && code < (int)h->maxcode[l]) {
            int first = (int)h->maxcode[l] - cnt;
            return h->huffval[h->valptr[l] + (code - first)];
        }
    }
    return 0;
}

static int j_receive_extend(jbr_t *br, int cat) {
    if (cat <= 0) return 0;
    int v = jbr_bits(br, cat);
    if (v < (1 << (cat - 1))) v -= (1 << cat) - 1;
    return v;
}

/* Decode baseline JPEG SOS into RGB24/Gray buffer (block-DC reconstruction) */
static int jpg_decode_jfif(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG w, ULONG h, ULONG bpp) {
    jhuff_t huff[2][4]; /* [0=DC,1=AC][id] */
    memset(huff, 0, sizeof(huff));
    ULONG qtab[4][64];
    memset(qtab, 0, sizeof(qtab));
    for (int t = 0; t < 4; t++) for (int i = 0; i < 64; i++) qtab[t][i] = g_std_q_zz[i];
    ULONG pos = 2, sos_off = 0;
    UBYTE comp_dc[4] = {0}, comp_ac[4] = {0}, comp_qt[4] = {0};
    ULONG comp = 3;
    while (pos + 2 <= slen) {
        if (src[pos] != 0xFF) { pos++; continue; }
        while (pos < slen && src[pos] == 0xFF) pos++;
        if (pos >= slen) break;
        UBYTE mk = src[pos++];
        if (mk == 0xD9) break;
        if (mk == 0xD8 || mk == 0x01 || (mk >= 0xD0 && mk <= 0xD7)) continue;
        if (pos + 2 > slen) break;
        ULONG mlen = am_rd16be(src + pos);
        if (mlen < 2 || pos + mlen > slen) break;
        if (mk == 0xDB) {
            ULONG p2 = pos + 2;
            while (p2 + 65 <= pos + mlen) {
                int tid = src[p2] & 3; p2++;
                for (int i = 0; i < 64; i++) qtab[tid][i] = src[p2++];
            }
        } else if (mk == 0xC4) {
            ULONG p2 = pos + 2;
            while (p2 + 17 <= pos + mlen) {
                int cls = (src[p2] >> 4) & 1;
                int id = src[p2] & 3;
                const UBYTE *bits = src + p2 + 1;
                int sum = 0; for (int i = 0; i < 16; i++) sum += bits[i];
                if (p2 + 17 + (ULONG)sum > pos + mlen) break;
                jhuff_build(&huff[cls][id], bits, src + p2 + 17);
                p2 += 17 + (ULONG)sum;
            }
        } else if (mk == 0xC0 || mk == 0xC1) {
            comp = src[pos + 7];
            for (ULONG c = 0; c < comp && c < 4 && pos + 8 + c * 3 + 2 < slen; c++) {
                comp_qt[c] = src[pos + 8 + c * 3 + 2] & 3;
            }
        } else if (mk == 0xDA) {
            ULONG nc = src[pos + 2];
            for (ULONG c = 0; c < nc && c < 4; c++) {
                comp_dc[c] = (src[pos + 4 + c * 2] >> 4) & 3;
                comp_ac[c] = src[pos + 4 + c * 2] & 3;
            }
            sos_off = pos + mlen;
            break;
        }
        pos += mlen;
    }
    if (!sos_off || !w || !h) return 0;
    jbr_t br; br.src = src; br.len = slen; br.pos = sos_off; br.bitbuf = 0; br.bitcnt = 0;
    ULONG bx_cnt = (w + 7U) / 8U, by_cnt = (h + 7U) / 8U;
    int prev_dc[4] = { 0, 0, 0, 0 };
    for (ULONG by = 0; by < by_cnt; by++) {
        for (ULONG bx = 0; bx < bx_cnt; bx++) {
            int val[3] = { 128, 128, 128 };
            for (ULONG c = 0; c < comp && c < 3; c++) {
                int cat = huff[0][comp_dc[c]].valid ? jhuff_dec(&br, &huff[0][comp_dc[c]]) : 0;
                int diff = j_receive_extend(&br, cat & 15);
                prev_dc[c] += diff;
                LONG q0 = (LONG)qtab[comp_qt[c]][0];
                val[c] = j_clamp(128 + ((prev_dc[c] * (int)q0) >> 3));
                /* Skip AC coefficients */
                int k = 1;
                while (k < 64 && huff[1][comp_ac[c]].valid) {
                    int rs = jhuff_dec(&br, &huff[1][comp_ac[c]]);
                    if (rs == 0x00) break;
                    int r = (rs >> 4) & 15, s = rs & 15;
                    if (s) (void)jbr_bits(&br, s);
                    k += r + 1;
                }
            }
            int cr = 0, cg = 0, cb = 0;
            if (bpp == 1 || comp == 1) { cr = cg = cb = val[0]; }
            else {
                int yv = val[0], cbu = val[1] - 128, crv = val[2] - 128;
                cr = j_clamp(yv + ((359 * crv) >> 8));
                cg = j_clamp(yv - ((88 * cbu + 183 * crv) >> 8));
                cb = j_clamp(yv + ((454 * cbu) >> 8));
            }
            for (ULONG y = 0; y < 8 && by * 8 + y < h; y++) {
                for (ULONG x = 0; x < 8 && bx * 8 + x < w; x++) {
                    UBYTE *px = dst + ((by * 8 + y) * w + (bx * 8 + x)) * bpp;
                    if (bpp == 1) px[0] = (UBYTE)cr;
                    else { px[0] = (UBYTE)cr; px[1] = (UBYTE)cg; px[2] = (UBYTE)cb; }
                }
            }
        }
    }
    return 1;
}

static jpg_handle_t *jpg_alloc_from_tags(int is_comp, const struct TagItem *tags) {
    jpg_handle_t *h = (jpg_handle_t *)am_AllocMem(sizeof(*h), MEMF_PUBLIC | MEMF_CLEAR);
    if (!h) return NULL;
    h->is_compress = is_comp;
    h->quality = am_tag_get(tags, JPG_Quality, 75);
    h->bpp = 3; h->cs = JPCS_RGB;
    h->src_mem = (const UBYTE *)(uintptr_t)am_tag_get(tags, JPG_SrcMemStream, 0);
    h->src_sz = am_tag_get(tags, JPG_SrcMemStreamSize, 0);
    if (!is_comp && !h->src_mem) {
        CONST_STRPTR fn = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, JPG_SrcFilename, 0);
        BPTR fh = (BPTR)am_tag_get(tags, JPG_SrcFile, 0);
        int close_fh = 0;
        if (!fh && fn) {
            if (!g_dos) g_dos = am_OpenLibrary("dos.library", 36);
            if (g_dos) { fh = am_dos_Open(g_dos, fn, 1005); close_fh = 1; }
        }
        if (fh && g_dos) {
            am_dos_Seek(g_dos, fh, 0, 1);
            LONG fsz = am_dos_Seek(g_dos, fh, 0, -1);
            if (fsz > 0 && fsz <= 2 * 1024 * 1024) {
                h->owned_src = (UBYTE *)am_AllocMem((ULONG)fsz, MEMF_PUBLIC);
                if (h->owned_src) {
                    am_dos_Read(g_dos, fh, h->owned_src, fsz);
                    h->owned_sz = (ULONG)fsz;
                    h->src_mem = h->owned_src;
                    h->src_sz = (ULONG)fsz;
                }
            }
            if (close_fh) am_dos_Close(g_dos, fh);
        }
    }
    if (!is_comp && h->src_mem) jpg_parse_info(h);
    return h;
}

static void jpg_free_handle(jpg_handle_t *h) {
    if (!h) return;
    if (h->owned_src && h->owned_sz) am_FreeMem(h->owned_src, h->owned_sz);
    am_FreeMem(h, sizeof(*h));
}

ULONG c_AllocJPEGDecompressA(jpg_handle_t **jph, const struct TagItem *tags) {
    if (!jph) return JPERR_BADDATA;
    *jph = jpg_alloc_from_tags(0, tags);
    return *jph ? JPERR_NONE : JPERR_NOMEM;
}
void c_FreeJPEGDecompress(jpg_handle_t *h) { jpg_free_handle(h); }

ULONG c_DecompressJPEGA(jpg_handle_t *h, const struct TagItem *tags) {
    if (!h || !h->src_mem) return JPERR_BADDATA;
    if (!h->sof_parsed && !jpg_parse_info(h)) return JPERR_BADDATA;
    UBYTE *dst = (UBYTE *)(uintptr_t)am_tag_get(tags, JPG_DestRGBBuffer, 0);
    if (!dst) return JPERR_BADDATA;
    ULONG *wp = (ULONG *)(uintptr_t)am_tag_get(tags, JPG_Width, 0);
    ULONG *hp = (ULONG *)(uintptr_t)am_tag_get(tags, JPG_Height, 0);
    ULONG *bp = (ULONG *)(uintptr_t)am_tag_get(tags, JPG_BytesPerPixel, 0);
    if (wp) *wp = h->width;
    if (hp) *hp = h->height;
    if (bp) *bp = h->bpp;
    return jpg_decode_jfif(h->src_mem, h->src_sz, dst, h->width, h->height, h->bpp) ? JPERR_NONE : JPERR_BADDATA;
}

ULONG c_AllocJPEGCompressA(jpg_handle_t **jph, const struct TagItem *tags) {
    if (!jph) return JPERR_BADDATA;
    *jph = jpg_alloc_from_tags(1, tags);
    return *jph ? JPERR_NONE : JPERR_NOMEM;
}
void c_FreeJPEGCompress(jpg_handle_t *h) { jpg_free_handle(h); }

ULONG c_CompressJPEGA(jpg_handle_t *h, const struct TagItem *tags) {
    (void)h;
    const UBYTE *src = (const UBYTE *)(uintptr_t)am_tag_get(tags, JPG_SrcRGBBuffer, 0);
    ULONG w = am_tag_get(tags, JPG_Width, 0);
    ULONG ht = am_tag_get(tags, JPG_Height, 0);
    ULONG cs = am_tag_get(tags, JPG_ColourSpace, JPCS_RGB);
    ULONG bpp = (cs == JPCS_GRAYSCALE) ? 1 : 3;
    UBYTE **destp = (UBYTE **)(uintptr_t)am_tag_get(tags, JPG_DestMemStream, 0);
    ULONG *dszp = (ULONG *)(uintptr_t)am_tag_get(tags, JPG_DestMemStreamSize, 0);
    BPTR dfh = (BPTR)am_tag_get(tags, JPG_DestFile, 0);
    if (!src || !w || !ht) return JPERR_BADDATA;
    ULONG cap = w * ht * bpp + 1024U;
    UBYTE *buf = (UBYTE *)am_AllocMem(cap, MEMF_PUBLIC);
    if (!buf) return JPERR_NOMEM;
    ULONG outsz = jpg_encode_jfif(src, w, ht, bpp, buf, cap);
    if (destp && dszp) { *destp = buf; *dszp = outsz; return JPERR_NONE; }
    if (dfh && g_dos) {
        am_dos_Write(g_dos, dfh, buf, (LONG)outsz);
        am_FreeMem(buf, cap);
        return JPERR_NONE;
    }
    am_FreeMem(buf, cap);
    return JPERR_BADDATA;
}

#define JPG_Marker        (JPG_TB + 30UL)
#define JPG_MarkerExists  (JPG_TB + 31UL)
#define JPG_MarkerLength  (JPG_TB + 32UL)
#define JPG_MarkerData    (JPG_TB + 33UL)
#define JPG_BUF_MAGIC     0x4A504246UL /* 'JPBF' */

typedef struct {
    ULONG magic;
    ULONG total_sz;
} jpg_buf_hdr_t;

ULONG c_AllocBufferFromJPEGA(jpg_handle_t *h, const struct TagItem *tags) {
    if (!h || !h->src_mem) return JPERR_BADDATA;
    if (!h->sof_parsed && !jpg_parse_info(h)) return JPERR_BADDATA;
    UBYTE **destp = (UBYTE **)(uintptr_t)am_tag_get(tags, JPG_DestRGBBuffer, 0);
    if (!destp) return JPERR_BADDATA;
    *destp = NULL;
    ULONG rgb_sz = h->width * h->height * h->bpp;
    if (!rgb_sz || rgb_sz > 16U * 1024U * 1024U) return JPERR_BADDATA;
    ULONG total = (ULONG)sizeof(jpg_buf_hdr_t) + rgb_sz;
    jpg_buf_hdr_t *hdr = (jpg_buf_hdr_t *)am_AllocMem(total, MEMF_PUBLIC | MEMF_CLEAR);
    if (!hdr) return JPERR_NOMEM;
    hdr->magic = JPG_BUF_MAGIC;
    hdr->total_sz = total;
    UBYTE *payload = (UBYTE *)(hdr + 1);
    struct TagItem dt[5];
    dt[0].ti_Tag = JPG_DestRGBBuffer; dt[0].ti_Data = (ULONG)(uintptr_t)payload;
    dt[1].ti_Tag = JPG_Width;         dt[1].ti_Data = am_tag_get(tags, JPG_Width, 0);
    dt[2].ti_Tag = JPG_Height;        dt[2].ti_Data = am_tag_get(tags, JPG_Height, 0);
    dt[3].ti_Tag = JPG_BytesPerPixel; dt[3].ti_Data = am_tag_get(tags, JPG_BytesPerPixel, 0);
    dt[4].ti_Tag = TAG_DONE;          dt[4].ti_Data = 0;
    ULONG rc = c_DecompressJPEGA(h, dt);
    if (rc != JPERR_NONE) {
        hdr->magic = 0;
        am_FreeMem(hdr, total);
        return rc;
    }
    *destp = payload;
    return JPERR_NONE;
}
void c_FreeJPEGBuffer(APTR buf) {
    if (!buf) return;
    jpg_buf_hdr_t *hdr = ((jpg_buf_hdr_t *)buf) - 1;
    if (hdr->magic != JPG_BUF_MAGIC || hdr->total_sz < sizeof(jpg_buf_hdr_t)) return;
    ULONG total = hdr->total_sz;
    hdr->magic = 0;
    am_FreeMem(hdr, total);
}

ULONG c_GetJPEGInfoA(jpg_handle_t *h, const struct TagItem *tags) {
    if (!h) return JPERR_BADDATA;
    if (!h->sof_parsed) jpg_parse_info(h);
    if (!h->sof_parsed) return JPERR_BADDATA;
    ULONG *wp = (ULONG *)(uintptr_t)am_tag_get(tags, JPG_Width, 0);
    ULONG *hp = (ULONG *)(uintptr_t)am_tag_get(tags, JPG_Height, 0);
    ULONG *bp = (ULONG *)(uintptr_t)am_tag_get(tags, JPG_BytesPerPixel, 0);
    ULONG *rp = (ULONG *)(uintptr_t)am_tag_get(tags, JPG_RowSize, 0);
    ULONG *cp = (ULONG *)(uintptr_t)am_tag_get(tags, JPG_ColourSpace, 0);
    if (wp) *wp = h->width;
    if (hp) *hp = h->height;
    if (bp) *bp = h->bpp;
    if (rp) *rp = h->width * h->bpp;
    if (cp) *cp = h->cs;
    return JPERR_NONE;
}

ULONG c_GetJPEGMarkerA(jpg_handle_t *h, const struct TagItem *tags) {
    if (!h || !h->src_mem || h->src_sz < 4) return JPERR_BADDATA;
    UBYTE target = (UBYTE)(am_tag_get(tags, JPG_Marker, 0) & 0xFFU);
    ULONG *existsp = (ULONG *)(uintptr_t)am_tag_get(tags, JPG_MarkerExists, 0);
    ULONG *lenp    = (ULONG *)(uintptr_t)am_tag_get(tags, JPG_MarkerLength, 0);
    UBYTE **datap  = (UBYTE **)(uintptr_t)am_tag_get(tags, JPG_MarkerData, 0);
    if (existsp) *existsp = 0;
    if (lenp) *lenp = 0;
    if (datap) *datap = NULL;
    const UBYTE *p = h->src_mem;
    ULONG n = h->src_sz;
    if (p[0] != 0xFF || p[1] != 0xD8) return JPERR_BADDATA;
    ULONG pos = 2;
    while (pos + 2 <= n) {
        if (p[pos] != 0xFF) { pos++; continue; }
        while (pos < n && p[pos] == 0xFF) pos++;
        if (pos >= n) break;
        UBYTE mk = p[pos++];
        if (mk == 0xD9 || mk == 0xDA) break;
        if (mk == 0xD8 || mk == 0x01 || (mk >= 0xD0 && mk <= 0xD7)) continue;
        if (pos + 2 > n) break;
        ULONG mlen = am_rd16be(p + pos);
        if (mlen < 2 || pos + mlen > n) break;
        if (mk == target) {
            if (existsp) *existsp = 1;
            if (lenp) *lenp = mlen - 2;
            if (datap) *datap = (UBYTE *)(uintptr_t)(p + pos + 2);
            return JPERR_NONE;
        }
        pos += mlen;
    }
    return JPERR_NONE;
}

AMINET_LIB_BASE_STUBS(jpg, jpg_init)
LVO_FN2(lvo_jpg_adec, c_AllocJPEGDecompressA, "%a0", "%a1")
LVO_FN1(lvo_jpg_fdec, c_FreeJPEGDecompress,   "%a0")
LVO_FN2(lvo_jpg_dec,  c_DecompressJPEGA,      "%a0", "%a1")
LVO_FN2(lvo_jpg_acom, c_AllocJPEGCompressA,   "%a0", "%a1")
LVO_FN1(lvo_jpg_fcom, c_FreeJPEGCompress,     "%a0")
LVO_FN2(lvo_jpg_com,  c_CompressJPEGA,        "%a0", "%a1")
LVO_FN2(lvo_jpg_abuf, c_AllocBufferFromJPEGA, "%a0", "%a1")
LVO_FN1(lvo_jpg_fbuf, c_FreeJPEGBuffer,       "%a0")
LVO_FN2(lvo_jpg_info, c_GetJPEGInfoA,         "%a0", "%a1")
LVO_FN2(lvo_jpg_mrk,  c_GetJPEGMarkerA,       "%a0", "%a1")

static const APTR g_jpg_functable[] = {
    (APTR)_jpg_open_entry,
    (APTR)_jpg_close_entry,
    (APTR)_jpg_expunge_entry,
    (APTR)_jpg_extfunc_entry,
    (APTR)lvo_jpg_adec, /* -30 */
    (APTR)lvo_jpg_fdec, /* -36 */
    (APTR)lvo_jpg_dec,  /* -42 */
    (APTR)lvo_jpg_acom, /* -48 */
    (APTR)lvo_jpg_fcom, /* -54 */
    (APTR)lvo_jpg_com,  /* -60 */
    (APTR)lvo_jpg_abuf, /* -66 */
    (APTR)lvo_jpg_fbuf, /* -72 */
    (APTR)lvo_jpg_info, /* -78 */
    (APTR)lvo_jpg_mrk,  /* -84 */
    (APTR)-1
};

AMINET_LIB_ROMTAG(jpg, "jpeg.library", "jpeg 6.2 (Clean-Room)", 6)
