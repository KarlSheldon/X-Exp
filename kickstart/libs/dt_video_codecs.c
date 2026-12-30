#include "wb_port.h"
#include "datatypes/datatypes.h"

/* Clean-room video & container decoders (zero <math.h>, zero static large .bss):
 *   - RIFF AVI (MJPG, BI_RGB 8/24/32, YUY2, UYVY, I420, YV12, H264/AVC1, MPG1 + PCM/ADPCM/MP3/MP2 audio)
 *   - MPEG-1 Program Stream (0x000001BA) & Elementary Video (0x000001B3) + MP2/MP3 audio
 *   - ISO BMFF MP4 / MOV / M4V / M4A with H.264 Constrained Baseline (CAVLC, I_4x4/I_16x16/I_PCM,
 *     P_Skip/P_16x16/16x8/8x16/P_8x8, 6-tap half-pel/quarter-pel MC), MJPEG, PNG, raw + MP3/PCM audio */

static inline UBYTE vclamp_u8(int v) { return (UBYTE)(v < 0 ? 0 : (v > 255 ? 255 : v)); }

/* Big-endian MSB-first bit reader (MPEG-1 & H.264) */
typedef struct vbr { const UBYTE *d; ULONG len, bitpos; } vbr_t;
static ULONG vbr_peek(const vbr_t *r, int n) {
    ULONG v = 0;
    for (int i = 0; i < n; i++) {
        ULONG bp = r->bitpos + (ULONG)i;
        ULONG byte = bp >> 3;
        int sh = 7 - (int)(bp & 7U);
        v = (v << 1) | ((byte < r->len) ? ((r->d[byte] >> sh) & 1U) : 0U);
    }
    return v;
}
static ULONG vbr_bits(vbr_t *r, int n) {
    if (n <= 0) return 0;
    ULONG v = vbr_peek(r, n);
    r->bitpos += (ULONG)n;
    return v;
}
static int vbr_bit(vbr_t *r) { return (int)vbr_bits(r, 1); }
static int vbr_ue(vbr_t *r) {
    int zeros = 0;
    while (zeros < 24 && (r->bitpos >> 3) < r->len && vbr_bit(r) == 0) zeros++;
    if (zeros == 0) return 0;
    return (1 << zeros) - 1 + (int)vbr_bits(r, zeros);
}
static int vbr_se(vbr_t *r) {
    int k = vbr_ue(r);
    return (k & 1) ? ((k + 1) >> 1) : -(k >> 1);
}
static void vbr_align(vbr_t *r) {
    ULONG rem = r->bitpos & 7U;
    if (rem) r->bitpos += 8U - rem;
}
static BOOL vbr_eof(const vbr_t *r) { return (r->bitpos >> 3) >= r->len; }

/* Forward declarations for embedded elementary streams */
static int h264_decode_annexb_or_avcc(const UBYTE *sps, ULONG sps_len,
                                      const UBYTE *pps, ULONG pps_len,
                                      const UBYTE *stream, ULONG slen,
                                      int nal_len_sz, int max_frames,
                                      dt_object_t *out, ULONG *used_bytes);
static int mpeg1_decode_video_es(const UBYTE *es, ULONG es_len, int max_frames,
                                 dt_object_t *out, ULONG *used_bytes);

/* Helper: append raw bytes to growable buffer */
static int buf_push(UBYTE **pb, ULONG *plen, ULONG *pcap, const UBYTE *src, ULONG n) {
    if (!n) return 0;
    if (*plen + n > *pcap) {
        ULONG nc = *pcap ? *pcap * 2U : 8192U;
        while (nc < *plen + n) nc *= 2U;
        UBYTE *nb = (UBYTE *)wb_malloc(nc);
        if (!nb) return -1;
        if (*pb) { wb_memcpy(nb, *pb, *plen); wb_free(*pb); }
        *pb = nb; *pcap = nc;
    }
    wb_memcpy(*pb + *plen, src, n);
    *plen += n;
    return 0;
}

/* ==================== 1. MPEG-1 Video (ISO/IEC 11172-2) + MPEG-PS Demuxer ==================== */
static const UBYTE g_m1_zig[64] = {
     0, 1, 8,16, 9, 2, 3,10,17,24,32,25,18,11, 4, 5,12,19,26,33,40,48,41,34,27,20,13, 6, 7,14,21,28,
    35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63
};
static const UBYTE g_m1_intra_q[64] = {
     8,16,19,22,26,27,29,34,16,16,22,24,27,29,34,37,19,22,26,27,29,34,34,38,22,22,26,27,29,34,37,40,
    22,26,27,29,32,35,40,48,26,27,29,32,35,40,48,58,26,27,29,34,38,46,56,69,27,29,35,38,46,56,69,83
};
static const int16_t g_m1_cos[8][8] = {
    { 362, 362, 362, 362, 362, 362, 362, 362 },
    { 502, 426, 284, 100,-100,-284,-426,-502 },
    { 473, 196,-196,-473,-473,-196, 196, 473 },
    { 426,-100,-502,-284, 284, 502, 100,-426 },
    { 362,-362,-362, 362, 362,-362,-362, 362 },
    { 284,-502, 100, 426,-426,-100, 502,-284 },
    { 196,-473, 473,-196,-196, 473,-473, 196 },
    { 100,-284, 426,-502, 502,-426, 284,-100 },
};

static void m1_idct_8x8(const int32_t c[64], int16_t o[64]) {
    int32_t t[64];
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            int32_t s = 0;
            for (int u = 0; u < 8; u++) s += c[y * 8 + u] * g_m1_cos[u][x];
            t[y * 8 + x] = (s + 512) >> 10;
        }
    for (int x = 0; x < 8; x++)
        for (int y = 0; y < 8; y++) {
            int32_t s = 0;
            for (int v = 0; v < 8; v++) s += t[v * 8 + x] * g_m1_cos[v][y];
            o[y * 8 + x] = (int16_t)((s + 512) >> 10);
        }
}

typedef struct vlc_e { UWORD code; UBYTE len; int16_t val; } vlc_e_t;
static int vlc_match(vbr_t *r, const vlc_e_t *tab, int n, int *out_val) {
    for (int i = 0; i < n; i++) {
        if (vbr_peek(r, tab[i].len) == tab[i].code) {
            r->bitpos += tab[i].len;
            *out_val = tab[i].val;
            return 0;
        }
    }
    return -1;
}

/* ISO/IEC 11172-2 Table B.1 Macroblock address increment */
static int m1_dec_mba_inc(vbr_t *r) {
    static const vlc_e_t tab[] = {
        {1,1,1},{3,3,2},{2,3,3},{3,4,4},{2,4,5},{3,5,6},{2,5,7},{7,7,8},{6,7,9},
        {11,8,10},{10,8,11},{9,8,12},{8,8,13},{7,8,14},{6,8,15},
        {23,10,16},{22,10,17},{21,10,18},{20,10,19},{19,10,20},{18,10,21},
        {35,11,22},{34,11,23},{33,11,24},{32,11,25},{31,11,26},{30,11,27},
        {29,11,28},{28,11,29},{27,11,30},{26,11,31},{25,11,32},{24,11,33},
        {15,11,-1}, /* stuffing */
        {8,11,-2},  /* escape +33 */
    };
    int inc = 0;
    for (;;) {
        int v = 0;
        if (vlc_match(r, tab, (int)(sizeof(tab)/sizeof(tab[0])), &v) != 0) return -1;
        if (v == -1) continue;
        if (v == -2) { inc += 33; continue; }
        return inc + v;
    }
}

/* Table B.2 MB Type flags: bit0=quant, bit1=fwd, bit2=bwd, bit3=pattern, bit4=intra */
static int m1_dec_mb_type(vbr_t *r, int ptype) {
    if (ptype == 1) { /* I */
        if (vbr_bit(r)) return 0x10; /* Intra */
        if (vbr_bit(r)) return 0x11; /* Intra+Q */
        return 0x10;
    } else if (ptype == 2) { /* P */
        static const vlc_e_t ptab[] = {
            {1,1,0x0A}, /* MC+CBP */
            {1,2,0x08}, /* NoMC+CBP */
            {1,3,0x02}, /* MC */
            {3,5,0x10}, /* Intra */
            {2,5,0x0B}, /* MC+CBP+Q */
            {1,5,0x09}, /* NoMC+CBP+Q */
            {1,6,0x11}, /* Intra+Q */
        };
        int v = 0x0A; vlc_match(r, ptab, 7, &v); return v;
    } else { /* B */
        static const vlc_e_t btab[] = {
            {2,2,0x06}, {3,2,0x0E}, {2,3,0x04}, {3,3,0x0C}, {2,4,0x02}, {3,4,0x0A},
            {3,5,0x10}, {2,5,0x0F}, {3,6,0x0B}, {2,6,0x0D}, {1,6,0x11}
        };
        int v = 0x0E; vlc_match(r, btab, 11, &v); return v;
    }
}

static int m1_dec_mv_code(vbr_t *r) {
    /* ISO/IEC 11172-2 Table B.4: even codes are positive, odd codes (>1) are negative */
    static const vlc_e_t tab[] = {
        {1,1,0},{2,3,1},{3,3,-1},{2,4,2},{3,4,-2},{2,5,3},{3,5,-3},
        {6,7,4},{7,7,-4},{10,8,5},{11,8,-5},{8,8,6},{9,8,-6},{6,8,7},{7,8,-7},
        {22,10,8},{23,10,-8},{20,10,9},{21,10,-9},{18,10,10},{19,10,-10},
        {34,11,11},{35,11,-11},{32,11,12},{33,11,-12},{30,11,13},{31,11,-13},
        {28,11,14},{29,11,-14},{26,11,15},{27,11,-15},{24,11,16},{25,11,-16}
    };
    int v = 0; vlc_match(r, tab, (int)(sizeof(tab)/sizeof(tab[0])), &v); return v;
}

static int m1_dec_mv(vbr_t *r, int f_code, int full_pel, int *pred) {
    int r_size = (f_code > 0) ? (f_code - 1) : 0;
    int f = 1 << r_size;
    int code = m1_dec_mv_code(r);
    int delta = 0;
    if (f == 1 || code == 0) delta = code;
    else {
        int res = (int)vbr_bits(r, r_size);
        delta = ((code > 0 ? code : -code) - 1) * f + res + 1;
        if (code < 0) delta = -delta;
    }
    int range = 16 * f;
    int mv = *pred + delta;
    if (mv >= range) mv -= range * 2;
    else if (mv < -range) mv += range * 2;
    *pred = mv;
    return full_pel ? (mv << 1) : mv;
}

static int m1_dec_cbp(vbr_t *r) {
    /* Exact ISO/IEC 11172-2 / 13818-2 Table B.9 (all 64 entries) */
    static const vlc_e_t tab[] = {
        {7,3,60}, {10,4,32}, {11,4,16}, {12,4,8}, {13,4,4}, {8,5,62}, {9,5,2}, {10,5,61}, {11,5,1}, {12,5,56}, {13,5,52}, {14,5,44}, {15,5,28}, {16,5,40}, {17,5,20}, {18,5,48}, {19,5,12}, {12,6,63}, {13,6,3}, {14,6,36}, {15,6,24}, {16,7,34}, {17,7,18}, {18,7,10}, {19,7,6}, {20,7,33}, {21,7,17}, {22,7,9}, {23,7,5}, {4,8,58}, {5,8,54}, {6,8,46}, {7,8,30}, {8,8,57}, {9,8,53}, {10,8,45}, {11,8,29}, {12,8,38}, {13,8,26}, {14,8,37}, {15,8,25}, {16,8,43}, {17,8,23}, {18,8,51}, {19,8,15}, {20,8,42}, {21,8,22}, {22,8,50}, {23,8,14}, {24,8,41}, {25,8,21}, {26,8,49}, {27,8,13}, {28,8,35}, {29,8,19}, {30,8,11}, {31,8,7}, {1,9,0}, {2,9,39}, {3,9,27}, {4,9,59}, {5,9,55}, {6,9,47}, {7,9,31}
    };
    int v = 0;
    if (vlc_match(r, tab, (int)(sizeof(tab)/sizeof(tab[0])), &v) == 0) return v;
    return 0;
}

static int m1_dec_dc_size(vbr_t *r, BOOL chroma) {
    if (!chroma) {
        if (vbr_peek(r, 3) == 4) { r->bitpos += 3; return 0; }
        if (vbr_peek(r, 2) == 0) { r->bitpos += 2; return 1; }
        if (vbr_peek(r, 2) == 1) { r->bitpos += 2; return 2; }
        if (vbr_peek(r, 3) == 5) { r->bitpos += 3; return 3; }
        if (vbr_peek(r, 3) == 6) { r->bitpos += 3; return 4; }
        if (vbr_peek(r, 4) == 14) { r->bitpos += 4; return 5; }
        if (vbr_peek(r, 5) == 30) { r->bitpos += 5; return 6; }
        if (vbr_peek(r, 6) == 62) { r->bitpos += 6; return 7; }
        if (vbr_peek(r, 7) == 126) { r->bitpos += 7; return 8; }
        if (vbr_peek(r, 8) == 254) { r->bitpos += 8; return 9; }
        if (vbr_peek(r, 9) == 510) { r->bitpos += 9; return 10; }
        if (vbr_peek(r, 9) == 511) { r->bitpos += 9; return 11; }
        vbr_bit(r); return 0;
    } else {
        if (vbr_peek(r, 2) == 0) { r->bitpos += 2; return 0; }
        if (vbr_peek(r, 2) == 1) { r->bitpos += 2; return 1; }
        if (vbr_peek(r, 2) == 2) { r->bitpos += 2; return 2; }
        if (vbr_peek(r, 3) == 6) { r->bitpos += 3; return 3; }
        if (vbr_peek(r, 4) == 14) { r->bitpos += 4; return 4; }
        if (vbr_peek(r, 5) == 30) { r->bitpos += 5; return 5; }
        if (vbr_peek(r, 6) == 62) { r->bitpos += 6; return 6; }
        if (vbr_peek(r, 7) == 126) { r->bitpos += 7; return 7; }
        if (vbr_peek(r, 8) == 254) { r->bitpos += 8; return 8; }
        if (vbr_peek(r, 9) == 510) { r->bitpos += 9; return 9; }
        if (vbr_peek(r, 10) == 1022) { r->bitpos += 10; return 10; }
        if (vbr_peek(r, 10) == 1023) { r->bitpos += 10; return 11; }
        vbr_bit(r); return 0;
    }
}

static int m1_dec_ac_b14(vbr_t *r, BOOL first_coeff, int *run, int *level) {
    /* Exact ISO/IEC 11172-2 / 13818-2 Table B.14 (all 113 codes) */
    if (first_coeff && vbr_peek(r, 1) == 1) {
        r->bitpos += 1; *run = 0; *level = vbr_bit(r) ? -1 : 1; return 0;
    }
    if (!first_coeff && vbr_peek(r, 2) == 2) { r->bitpos += 2; return 1; } /* EOB */
    if (!first_coeff && vbr_peek(r, 2) == 3) {
        r->bitpos += 2; *run = 0; *level = vbr_bit(r) ? -1 : 1; return 0;
    }
    if (vbr_peek(r, 6) == 1) { /* Escape */
        r->bitpos += 6;
        *run = (int)vbr_bits(r, 6);
        int lv = (int)vbr_bits(r, 8);
        if (lv == 0) lv = (int)vbr_bits(r, 8);
        else if (lv == 128) lv = (int)vbr_bits(r, 8) - 256;
        else if (lv > 128) lv -= 256;
        *level = lv;
        return 0;
    }
    static const vlc_e_t ac[] = {
        {3,3,0x0101}, {4,4,0x0002}, {5,4,0x0201}, {5,5,0x0003}, {6,5,0x0401}, {7,5,0x0301}, {4,6,0x0701}, {5,6,0x0601}, {6,6,0x0102}, {7,6,0x0501}, {4,7,0x0202}, {5,7,0x0901}, {6,7,0x0004}, {7,7,0x0801}, {32,8,0x0D01}, {33,8,0x0006}, {34,8,0x0C01}, {35,8,0x0B01}, {36,8,0x0302}, {37,8,0x0103}, {38,8,0x0005}, {39,8,0x0A01}, {8,10,0x1001}, {9,10,0x0502}, {10,10,0x0007}, {11,10,0x0203}, {12,10,0x0104}, {13,10,0x0F01}, {14,10,0x0E01}, {15,10,0x0402}, {16,12,0x000B}, {17,12,0x0802}, {18,12,0x0403}, {19,12,0x000A}, {20,12,0x0204}, {21,12,0x0702}, {22,12,0x1501}, {23,12,0x1401}, {24,12,0x0009}, {25,12,0x1301}, {26,12,0x1201}, {27,12,0x0105}, {28,12,0x0303}, {29,12,0x0008}, {30,12,0x0602}, {31,12,0x1101}, {16,13,0x0A02}, {17,13,0x0902}, {18,13,0x0503}, {19,13,0x0304}, {20,13,0x0205}, {21,13,0x0107}, {22,13,0x0106}, {23,13,0x000F}, {24,13,0x000E}, {25,13,0x000D}, {26,13,0x000C}, {27,13,0x1A01}, {28,13,0x1901}, {29,13,0x1801}, {30,13,0x1701}, {31,13,0x1601}, {16,14,0x001F}, {17,14,0x001E}, {18,14,0x001D}, {19,14,0x001C}, {20,14,0x001B}, {21,14,0x001A}, {22,14,0x0019}, {23,14,0x0018}, {24,14,0x0017}, {25,14,0x0016}, {26,14,0x0015}, {27,14,0x0014}, {28,14,0x0013}, {29,14,0x0012}, {30,14,0x0011}, {31,14,0x0010}, {16,15,0x0028}, {17,15,0x0027}, {18,15,0x0026}, {19,15,0x0025}, {20,15,0x0024}, {21,15,0x0023}, {22,15,0x0022}, {23,15,0x0021}, {24,15,0x0020}, {25,15,0x010E}, {26,15,0x010D}, {27,15,0x010C}, {28,15,0x010B}, {29,15,0x010A}, {30,15,0x0109}, {31,15,0x0108}, {16,16,0x0112}, {17,16,0x0111}, {18,16,0x0110}, {19,16,0x010F}, {20,16,0x0603}, {21,16,0x1002}, {22,16,0x0F02}, {23,16,0x0E02}, {24,16,0x0D02}, {25,16,0x0C02}, {26,16,0x0B02}, {27,16,0x1F01}, {28,16,0x1E01}, {29,16,0x1D01}, {30,16,0x1C01}, {31,16,0x1B01}
    };
    int v = 0;
    if (vlc_match(r, ac, (int)(sizeof(ac)/sizeof(ac[0])), &v) == 0) {
        *run = v >> 8;
        int lv = v & 255;
        *level = vbr_bit(r) ? -lv : lv;
        return 0;
    }
    return 1;
}

static void m1_mc_copy(UBYTE *dst, int dstride, const UBYTE *ref, int rw, int rh,
                       int x, int y, int w, int h, int mx, int my, BOOL avg) {
    int hx = mx & 1, hy = my & 1;
    int rx = x + (mx >> 1), ry = y + (my >> 1);
    for (int py = 0; py < h; py++) {
        int y0 = ry + py; if (y0 < 0) y0 = 0; if (y0 >= rh) y0 = rh - 1;
        int y1 = y0 + hy; if (y1 >= rh) y1 = rh - 1;
        for (int px = 0; px < w; px++) {
            int x0 = rx + px; if (x0 < 0) x0 = 0; if (x0 >= rw) x0 = rw - 1;
            int x1 = x0 + hx; if (x1 >= rw) x1 = rw - 1;
            int p = (ref[y0 * rw + x0] + ref[y0 * rw + x1] + ref[y1 * rw + x0] + ref[y1 * rw + x1] + 2) >> 2;
            if (avg) dst[py * dstride + px] = (UBYTE)((dst[py * dstride + px] + p + 1) >> 1);
            else dst[py * dstride + px] = (UBYTE)p;
        }
    }
}

typedef struct m1_pic { UBYTE *y, *u, *v; int valid; } m1_pic_t;

static int mpeg1_decode_video_es(const UBYTE *es, ULONG es_len, int max_frames,
                                 dt_object_t *out, ULONG *used_bytes) {
    if (!es || es_len < 12) return -1;
    int w = 0, h = 0, mbw = 0, mbh = 0, fps = 25;
    UBYTE q_intra[64], q_inter[64];
    wb_memcpy(q_intra, g_m1_intra_q, 64);
    wb_memset(q_inter, 16, 64);
    m1_pic_t ref0 = {0}, ref1 = {0}, cur = {0};
    int cur_ptype = 1, f_fwd = 1, f_bwd = 1, fp_fwd = 0, fp_bwd = 0;
    int qscale = 8, dc_pred[3] = {128,128,128}, mv_fwd[2] = {0,0}, mv_bwd[2] = {0,0};
    int mb_addr = -1;
    BOOL have_frame = FALSE;

    static const UBYTE fps_lut[16] = {25,24,24,25,30,30,50,60,60,25,25,25,25,25,25,25};
    ULONG p = 0;
    while (p + 4 <= es_len && out->anim_count < max_frames) {
        if (!(es[p] == 0 && es[p + 1] == 0 && es[p + 2] == 1)) { p++; continue; }
        UBYTE sc = es[p + 3];
        ULONG next = p + 4;
        while (next + 3 < es_len && !(es[next] == 0 && es[next + 1] == 0 && es[next + 2] == 1)) next++;
        if (next + 3 >= es_len) next = es_len;
        ULONG slen = (next > p + 4) ? (next - (p + 4)) : 0;
        const UBYTE *sp = es + p + 4;

        if (sc == 0xB3 && slen >= 8) {
            int nw = ((int)sp[0] << 4) | (sp[1] >> 4);
            int nh = (((int)sp[1] & 15) << 8) | sp[2];
            fps = fps_lut[sp[3] & 15];
            if (nw > 0 && nh > 0 && nw <= 720 && nh <= 576 && (nw != w || nh != h)) {
                w = nw; h = nh;
                mbw = (w + 15) / 16; mbh = (h + 15) / 16;
                ULONG lsz = (ULONG)(mbw * 16) * (ULONG)(mbh * 16);
                ULONG csz = lsz >> 2;
                if (ref0.y) { wb_free(ref0.y); wb_free(ref1.y); wb_free(cur.y); }
                ref0.y = (UBYTE *)wb_zalloc(lsz + csz * 2); ref0.u = ref0.y + lsz; ref0.v = ref0.u + csz;
                ref1.y = (UBYTE *)wb_zalloc(lsz + csz * 2); ref1.u = ref1.y + lsz; ref1.v = ref1.u + csz;
                cur.y  = (UBYTE *)wb_zalloc(lsz + csz * 2); cur.u  = cur.y  + lsz; cur.v  = cur.u  + csz;
                wb_memset(ref0.u, 128, csz * 2); wb_memset(ref1.u, 128, csz * 2);
                wb_memset(cur.u, 128, csz * 2);
            }
            if (sp[7] & 2) {
                vbr_t br = { sp + 7, slen - 7, 7 };
                for (int i = 0; i < 64; i++) q_intra[g_m1_zig[i]] = (UBYTE)vbr_bits(&br, 8);
                if (vbr_bit(&br)) for (int i = 0; i < 64; i++) q_inter[g_m1_zig[i]] = (UBYTE)vbr_bits(&br, 8);
            }
        } else if (sc == 0x00 && slen >= 4 && cur.y) {
            if (have_frame) {
                ULONG *argb = NULL, ow = 0, oh = 0;
                dt_ycbcr_to_argb_fit(cur.y, (ULONG)(mbw * 16), cur.u, cur.v, (ULONG)(mbw * 8),
                                     (ULONG)w, (ULONG)h, TRUE, &argb, &ow, &oh);
                if (argb) dt_push_video_frame(out, argb, ow, oh, used_bytes);
                if (cur_ptype == 1 || cur_ptype == 2) {
                    m1_pic_t tmp = ref0; ref0 = ref1; ref1 = cur; cur = tmp;
                    ref1.valid = 1;
                }
            }
            vbr_t br = { sp, slen, 0 };
            vbr_bits(&br, 10); /* temporal_ref */
            cur_ptype = (int)vbr_bits(&br, 3);
            vbr_bits(&br, 16); /* vbv_delay */
            fp_fwd = 0; f_fwd = 1; fp_bwd = 0; f_bwd = 1;
            if (cur_ptype == 2 || cur_ptype == 3) { fp_fwd = vbr_bit(&br); f_fwd = (int)vbr_bits(&br, 3); }
            if (cur_ptype == 3) { fp_bwd = vbr_bit(&br); f_bwd = (int)vbr_bits(&br, 3); }
            have_frame = TRUE;
        } else if (sc >= 0x01 && sc <= 0xAF && cur.y && slen > 1) {
            int srow = (int)sc - 1;
            if (srow >= mbh) { p = next; continue; }
            vbr_t br = { sp, slen, 0 };
            qscale = (int)vbr_bits(&br, 5);
            while (vbr_bit(&br)) vbr_bits(&br, 8);
            dc_pred[0] = dc_pred[1] = dc_pred[2] = 128;
            mv_fwd[0] = mv_fwd[1] = mv_bwd[0] = mv_bwd[1] = 0;
            mb_addr = srow * mbw - 1;
            int stride_y = mbw * 16, stride_c = mbw * 8;
            while (!vbr_eof(&br) && vbr_peek(&br, 23) != 0) {
                int inc = m1_dec_mba_inc(&br);
                if (inc < 0) break;
                if (inc > 1) {
                    dc_pred[0] = dc_pred[1] = dc_pred[2] = 128;
                    if (cur_ptype == 2) mv_fwd[0] = mv_fwd[1] = 0;
                }
                for (int sk = 1; sk < inc; sk++) {
                    mb_addr++;
                    int mx = mb_addr % mbw, my = mb_addr / mbw;
                    if (my >= mbh) break;
                    const m1_pic_t *rp = (cur_ptype == 2) ? &ref1 : &ref0;
                    if (rp->y) {
                        m1_mc_copy(cur.y + my * 16 * stride_y + mx * 16, stride_y, rp->y, stride_y, mbh * 16, mx * 16, my * 16, 16, 16, mv_fwd[0], mv_fwd[1], FALSE);
                        m1_mc_copy(cur.u + my * 8 * stride_c + mx * 8, stride_c, rp->u, stride_c, mbh * 8, mx * 8, my * 8, 8, 8, mv_fwd[0] / 2, mv_fwd[1] / 2, FALSE);
                        m1_mc_copy(cur.v + my * 8 * stride_c + mx * 8, stride_c, rp->v, stride_c, mbh * 8, mx * 8, my * 8, 8, 8, mv_fwd[0] / 2, mv_fwd[1] / 2, FALSE);
                    }
                }
                mb_addr++;
                int mx = mb_addr % mbw, my = mb_addr / mbw;
                if (my >= mbh) break;
                int mbt = m1_dec_mb_type(&br, cur_ptype);
                if (mbt & 0x01) qscale = (int)vbr_bits(&br, 5);
                int fmx = 0, fmy = 0, bmx = 0, bmy = 0;
                if (mbt & 0x02) {
                    fmx = m1_dec_mv(&br, f_fwd, fp_fwd, &mv_fwd[0]);
                    fmy = m1_dec_mv(&br, f_fwd, fp_fwd, &mv_fwd[1]);
                } else if (cur_ptype == 2 && !(mbt & 0x10)) { mv_fwd[0] = mv_fwd[1] = 0; }
                if (mbt & 0x04) {
                    bmx = m1_dec_mv(&br, f_bwd, fp_bwd, &mv_bwd[0]);
                    bmy = m1_dec_mv(&br, f_bwd, fp_bwd, &mv_bwd[1]);
                }
                if (mbt & 0x10) { mv_fwd[0] = mv_fwd[1] = mv_bwd[0] = mv_bwd[1] = 0; }
                int cbp = (mbt & 0x10) ? 63 : ((mbt & 0x08) ? m1_dec_cbp(&br) : 0);
                if (!(mbt & 0x10)) {
                    const m1_pic_t *rp_f = (cur_ptype == 2) ? &ref1 : &ref0;
                    BOOL did_f = (mbt & 0x02) || !(mbt & 0x04);
                    if (did_f) {
                        m1_mc_copy(cur.y + my * 16 * stride_y + mx * 16, stride_y, rp_f->y, stride_y, mbh * 16, mx * 16, my * 16, 16, 16, fmx, fmy, FALSE);
                        m1_mc_copy(cur.u + my * 8 * stride_c + mx * 8, stride_c, rp_f->u, stride_c, mbh * 8, mx * 8, my * 8, 8, 8, fmx / 2, fmy / 2, FALSE);
                        m1_mc_copy(cur.v + my * 8 * stride_c + mx * 8, stride_c, rp_f->v, stride_c, mbh * 8, mx * 8, my * 8, 8, 8, fmx / 2, fmy / 2, FALSE);
                    }
                    if (mbt & 0x04) {
                        m1_mc_copy(cur.y + my * 16 * stride_y + mx * 16, stride_y, ref1.y, stride_y, mbh * 16, mx * 16, my * 16, 16, 16, bmx, bmy, did_f);
                        m1_mc_copy(cur.u + my * 8 * stride_c + mx * 8, stride_c, ref1.u, stride_c, mbh * 8, mx * 8, my * 8, 8, 8, bmx / 2, bmy / 2, did_f);
                        m1_mc_copy(cur.v + my * 8 * stride_c + mx * 8, stride_c, ref1.v, stride_c, mbh * 8, mx * 8, my * 8, 8, 8, bmx / 2, bmy / 2, did_f);
                    }
                    dc_pred[0] = dc_pred[1] = dc_pred[2] = 128;
                }
                for (int bi = 0; bi < 6; bi++) {
                    if (!((cbp >> (5 - bi)) & 1)) continue;
                    int32_t coeff[64]; wb_memset(coeff, 0, sizeof(coeff));
                    int k = 0;
                    if (mbt & 0x10) {
                        int cid = (bi < 4) ? 0 : (bi - 3);
                        int sz = m1_dec_dc_size(&br, bi >= 4);
                        int diff = 0;
                        if (sz > 0) {
                            diff = (int)vbr_bits(&br, sz);
                            if ((diff & (1 << (sz - 1))) == 0) diff -= (1 << sz) - 1;
                        }
                        dc_pred[cid] += diff;
                        coeff[0] = dc_pred[cid] * 8;
                        k = 1;
                    }
                    BOOL first = !(mbt & 0x10);
                    for (int ncoef = 0; ncoef < 68 && !vbr_eof(&br); ncoef++) {
                        int run = 0, lv = 0;
                        if (m1_dec_ac_b14(&br, first, &run, &lv) != 0) break;
                        first = FALSE;
                        k += run;
                        if (k < 64) {
                            int qm = (mbt & 0x10) ? q_intra[g_m1_zig[k]] : q_inter[g_m1_zig[k]];
                            int val;
                            if (mbt & 0x10) val = (2 * lv * qscale * qm) / 16;
                            else val = (((lv > 0 ? lv * 2 + 1 : lv * 2 - 1) * qscale * qm) / 16);
                            if ((val & 1) == 0 && val != 0) val += (val > 0 ? -1 : 1);
                            if (val > 2047) val = 2047;
                            if (val < -2048) val = -2048;
                            coeff[g_m1_zig[k]] = val;
                        }
                        k++;
                    }
                    int16_t pix[64]; m1_idct_8x8(coeff, pix);
                    UBYTE *dst = (bi < 4) ? (cur.y + (my * 16 + (bi >> 1) * 8) * stride_y + mx * 16 + (bi & 1) * 8)
                                          : (((bi == 4) ? cur.u : cur.v) + my * 8 * stride_c + mx * 8);
                    int dst_s = (bi < 4) ? stride_y : stride_c;
                    for (int py = 0; py < 8; py++)
                        for (int px = 0; px < 8; px++)
                            dst[py * dst_s + px] = vclamp_u8((mbt & 0x10) ? pix[py * 8 + px] : ((int)dst[py * dst_s + px] + pix[py * 8 + px]));
                }
            }
        }
        p = next;
    }
    if (have_frame && cur.y && out->anim_count < max_frames) {
        ULONG *argb = NULL, ow = 0, oh = 0;
        dt_ycbcr_to_argb_fit(cur.y, (ULONG)(mbw * 16), cur.u, cur.v, (ULONG)(mbw * 8),
                             (ULONG)w, (ULONG)h, TRUE, &argb, &ow, &oh);
        if (argb) dt_push_video_frame(out, argb, ow, oh, used_bytes);
    }
    if (ref0.y) { wb_free(ref0.y); wb_free(ref1.y); wb_free(cur.y); }
    if (out->anim_count == 0) return -1;
    out->orig_w = (ULONG)w; out->orig_h = (ULONG)h;
    out->anim_fps = (ULONG)fps;
    wb_strcpy(out->video_codec, "MPEG1");
    return 0;
}

int dt_decode_mpg(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 16) return -1;
    ULONG used = 0;
    if (d[0] == 0 && d[1] == 0 && d[2] == 1 && d[3] == 0xB3) {
        if (mpeg1_decode_video_es(d, len, DT_ANIM_MAX_FRAMES, out, &used) != 0) return -1;
        out->dt_GroupID = GID_MOVIE;
        return 0;
    }
    /* Demux MPEG-1 / MPEG-2 Program Stream */
    UBYTE *ves = NULL, *aes = NULL; ULONG vlen = 0, vcap = 0, alen = 0, acap = 0;
    ULONG p = 0;
    while (p + 6 <= len) {
        if (!(d[p] == 0 && d[p + 1] == 0 && d[p + 2] == 1)) { p++; continue; }
        UBYTE sc = d[p + 3];
        if (sc == 0xBA) { /* Pack header */
            if (p + 12 <= len && (d[p + 4] & 0xC0U) == 0x40U && p + 14 <= len) p += 14 + (d[p + 13] & 7U);
            else p += 12;
            continue;
        }
        if (sc == 0xB9) break;
        if (sc == 0xBB || (sc >= 0xBC && sc <= 0xEF)) {
            ULONG plen = wb_be16(d + p + 4);
            ULONG pay = p + 6;
            if (pay + plen > len) plen = len - pay;
            if ((sc >= 0xE0 && sc <= 0xEF) || (sc >= 0xC0 && sc <= 0xDF)) {
                ULONG off = 0;
                if (plen >= 3 && (d[pay] & 0xC0U) == 0x80U) { /* MPEG-2 PES */
                    off = 3U + d[pay + 2];
                } else { /* MPEG-1 PES */
                    while (off < plen && d[pay + off] == 0xFF) off++;
                    if (off < plen && (d[pay + off] & 0xC0U) == 0x40U) off += 2;
                    if (off < plen && (d[pay + off] & 0xF0U) == 0x20U) off += 5;
                    else if (off < plen && (d[pay + off] & 0xF0U) == 0x30U) off += 10;
                    else if (off < plen && d[pay + off] == 0x0F) off += 1;
                }
                if (off < plen) {
                    if (sc >= 0xE0) buf_push(&ves, &vlen, &vcap, d + pay + off, plen - off);
                    else buf_push(&aes, &alen, &acap, d + pay + off, plen - off);
                }
            }
            p = pay + plen;
            continue;
        }
        p += 4;
    }
    int vrc = -1;
    if (ves && vlen > 12) vrc = mpeg1_decode_video_es(ves, vlen, DT_ANIM_MAX_FRAMES, out, &used);
    if (aes && alen > 32) {
        if (dt_decode_mp2(aes, alen, out) != 0) dt_decode_mp3(aes, alen, out);
    }
    if (ves) wb_free(ves);
    if (aes) wb_free(aes);
    if (vrc != 0 && !out->pcm_samples) return -1;
    out->dt_GroupID = (out->anim_count > 0) ? GID_MOVIE : GID_SOUND;
    if (out->anim_count > 0 && out->anim_fps > 0)
        out->duration_ms = (ULONG)(((uint64_t)out->anim_count * 1000ULL) / (uint64_t)out->anim_fps);
    return 0;
}

/* ==================== 2. Clean-Room H.264 Constrained Baseline Decoder ==================== */
static const int g_h264_qpc[52] = {
    0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,
    29,30,31,32,32,33,34,34,35,35,36,36,37,37,37,38,38,38,39,39,39,39
};
static const int g_h264_scale[6][3] = {
    {10,16,13},{11,18,14},{13,20,16},{14,23,18},{16,25,20},{18,29,23}
};
static const UBYTE g_h264_zz4[16] = {0,1,4,8,5,2,3,6,9,12,13,10,7,11,14,15};
static const UBYTE g_h264_scan4_xy[16][2] = {
    {0,0},{4,0},{0,4},{4,4},{8,0},{12,0},{8,4},{12,4},
    {0,8},{4,8},{0,12},{4,12},{8,8},{12,8},{8,12},{12,12}
};
static const UBYTE g_h264_cbp_intra[48] = {
    47,31,15,0,23,27,29,30,7,11,13,14,39,43,45,46,16,3,5,10,12,19,21,26,
    28,35,37,42,44,1,2,4,8,17,18,20,24,6,9,22,25,32,33,34,36,40,38,41
};
static const UBYTE g_h264_cbp_inter[48] = {
    0,16,1,2,4,8,32,3,5,10,12,15,47,7,11,13,14,6,9,31,35,37,42,44,
    33,34,36,40,39,43,45,46,17,18,20,24,19,21,26,28,23,27,29,30,22,25,38,41
};

static int h264_unescape_rbsp(const UBYTE *src, ULONG slen, UBYTE *dst) {
    ULONG o = 0;
    for (ULONG i = 0; i < slen; i++) {
        if (i + 2 < slen && src[i] == 0 && src[i + 1] == 0 && src[i + 2] == 3) {
            dst[o++] = 0; dst[o++] = 0; i += 2;
        } else dst[o++] = src[i];
    }
    return (int)o;
}

typedef struct h264_sps {
    int width, height, mbw, mbh, log2_mfn, poc_type, log2_poc, init_qp, valid;
} h264_sps_t;
typedef struct h264_pps {
    int init_qp, chroma_qp_off, deblock_present, valid;
} h264_pps_t;

static void h264_parse_sps(const UBYTE *nal, ULONG nlen, h264_sps_t *s) {
    UBYTE *rb = (UBYTE *)wb_malloc(nlen + 4); if (!rb) return;
    int rlen = h264_unescape_rbsp(nal, nlen, rb);
    vbr_t br = { rb, (ULONG)rlen, 0 };
    int prof = (int)vbr_bits(&br, 8);
    vbr_bits(&br, 16); /* flags + level */
    vbr_ue(&br); /* sps_id */
    if (prof == 100 || prof == 110 || prof == 122 || prof == 244 || prof == 44 || prof == 83 || prof == 86) {
        int cf = vbr_ue(&br);
        if (cf == 3) vbr_bit(&br);
        vbr_ue(&br); vbr_ue(&br); vbr_bit(&br);
        if (vbr_bit(&br)) { for (int i = 0; i < (cf == 3 ? 12 : 8); i++) if (vbr_bit(&br)) { int n = (i < 6) ? 16 : 64, last = 8, next = 8; for (int j = 0; j < n; j++) { if (next) next = (last + vbr_se(&br) + 256) & 255; last = next ? next : last; } } }
    }
    s->log2_mfn = vbr_ue(&br) + 4;
    s->poc_type = vbr_ue(&br);
    if (s->poc_type == 0) s->log2_poc = vbr_ue(&br) + 4;
    else if (s->poc_type == 1) {
        vbr_bit(&br); vbr_se(&br); vbr_se(&br);
        int nc = vbr_ue(&br); for (int i = 0; i < nc; i++) vbr_se(&br);
    }
    vbr_ue(&br); vbr_bit(&br);
    s->mbw = vbr_ue(&br) + 1;
    int mhu = vbr_ue(&br) + 1;
    int fm = vbr_bit(&br);
    if (!fm) vbr_bit(&br);
    vbr_bit(&br);
    s->mbh = fm ? mhu : (mhu * 2);
    s->width = s->mbw * 16; s->height = s->mbh * 16;
    if (vbr_bit(&br)) {
        int cl = vbr_ue(&br), cr = vbr_ue(&br), ct = vbr_ue(&br), cb = vbr_ue(&br);
        s->width -= (cl + cr) * 2; s->height -= (ct + cb) * 2;
    }
    s->valid = (s->mbw > 0 && s->mbh > 0 && s->mbw <= 64 && s->mbh <= 64);
    wb_free(rb);
}

static void h264_parse_pps(const UBYTE *nal, ULONG nlen, h264_pps_t *p) {
    UBYTE *rb = (UBYTE *)wb_malloc(nlen + 4); if (!rb) return;
    int rlen = h264_unescape_rbsp(nal, nlen, rb);
    vbr_t br = { rb, (ULONG)rlen, 0 };
    vbr_ue(&br); vbr_ue(&br); /* pps_id, sps_id */
    vbr_bit(&br); /* entropy_coding_mode (0=CAVLC) */
    vbr_bit(&br); /* bottom_field_pic_order */
    int nsg = vbr_ue(&br) + 1; (void)nsg;
    vbr_ue(&br); vbr_ue(&br); /* num_ref_idx_l0/l1 */
    vbr_bit(&br); vbr_bits(&br, 2);
    p->init_qp = vbr_se(&br) + 26;
    vbr_se(&br); /* pic_init_qs */
    p->chroma_qp_off = vbr_se(&br);
    p->deblock_present = vbr_bit(&br);
    p->valid = 1;
    wb_free(rb);
}

/* Exact ISO/IEC 14496-10 Table 9-5 coeff_token, Tables 9-7/9-8/9-9 total_zeros, Table 9-10 run_before */
static const vlc_e_t g_h264_ct_0[] = { {1,1,0}, {1,2,5}, {1,3,10}, {3,5,15}, {3,6,19}, {4,6,9}, {5,6,4}, {4,7,23}, {5,7,14}, {4,8,27}, {5,8,18}, {6,8,13}, {7,8,8}, {4,9,31}, {5,9,22}, {6,9,17}, {7,9,12}, {4,10,35}, {5,10,26}, {6,10,21}, {7,10,16}, {4,11,39}, {5,11,30}, {6,11,25}, {7,11,20}, {8,13,32}, {9,13,38}, {10,13,33}, {11,13,28}, {12,13,43}, {13,13,34}, {14,13,29}, {15,13,24}, {8,14,51}, {9,14,46}, {10,14,41}, {11,14,40}, {12,14,47}, {13,14,42}, {14,14,37}, {15,14,36}, {1,15,53}, {8,15,59}, {9,15,54}, {10,15,49}, {11,15,48}, {12,15,55}, {13,15,50}, {14,15,45}, {15,15,44}, {4,16,64}, {5,16,66}, {6,16,65}, {7,16,60}, {8,16,67}, {9,16,62}, {10,16,61}, {11,16,56}, {12,16,63}, {13,16,58}, {14,16,57}, {15,16,52} };
static const vlc_e_t g_h264_ct_1[] = { {2,2,5}, {3,2,0}, {3,3,10}, {4,4,19}, {5,4,15}, {6,5,23}, {7,5,9}, {4,6,31}, {5,6,18}, {6,6,17}, {7,6,8}, {8,6,27}, {9,6,14}, {10,6,13}, {11,6,4}, {4,7,35}, {5,7,22}, {6,7,21}, {7,7,12}, {4,8,20}, {5,8,26}, {6,8,25}, {7,8,16}, {4,9,39}, {5,9,30}, {6,9,29}, {7,9,24}, {8,11,47}, {9,11,38}, {10,11,37}, {11,11,32}, {12,11,43}, {13,11,34}, {14,11,33}, {15,11,28}, {8,12,44}, {9,12,46}, {10,12,45}, {11,12,40}, {12,12,51}, {13,12,42}, {14,12,41}, {15,12,36}, {1,13,63}, {6,13,58}, {7,13,56}, {8,13,59}, {9,13,54}, {10,13,53}, {11,13,52}, {12,13,55}, {13,13,50}, {14,13,49}, {15,13,48}, {4,14,67}, {5,14,66}, {6,14,65}, {7,14,64}, {8,14,61}, {9,14,60}, {10,14,62}, {11,14,57} };
static const vlc_e_t g_h264_ct_2[] = { {8,4,31}, {9,4,27}, {10,4,23}, {11,4,19}, {12,4,15}, {13,4,10}, {14,4,5}, {15,4,0}, {8,5,21}, {9,5,22}, {10,5,17}, {11,5,18}, {12,5,13}, {13,5,35}, {14,5,14}, {15,5,9}, {8,6,12}, {9,6,30}, {10,6,29}, {11,6,8}, {12,6,39}, {13,6,26}, {14,6,25}, {15,6,4}, {8,7,28}, {9,7,24}, {10,7,38}, {11,7,20}, {12,7,43}, {13,7,34}, {14,7,33}, {15,7,16}, {8,8,51}, {9,8,46}, {10,8,41}, {11,8,36}, {12,8,47}, {13,8,42}, {14,8,37}, {15,8,32}, {7,9,53}, {8,9,48}, {9,9,54}, {10,9,49}, {11,9,44}, {12,9,55}, {13,9,50}, {14,9,45}, {15,9,40}, {1,10,64}, {2,10,67}, {3,10,66}, {4,10,65}, {5,10,60}, {6,10,63}, {7,10,62}, {8,10,61}, {9,10,56}, {10,10,59}, {11,10,58}, {12,10,57}, {13,10,52} };
static const vlc_e_t g_h264_ct_m1[] = { {1,1,5}, {1,2,0}, {1,3,10}, {2,6,16}, {3,6,12}, {4,6,8}, {5,6,15}, {6,6,9}, {7,6,4}, {0,7,19}, {2,7,14}, {3,7,13}, {2,8,18}, {3,8,17} };
static const vlc_e_t g_h264_tz_1[] = { {1,1,0}, {2,3,2}, {3,3,1}, {2,4,4}, {3,4,3}, {2,5,6}, {3,5,5}, {2,6,8}, {3,6,7}, {2,7,10}, {3,7,9}, {2,8,12}, {3,8,11}, {1,9,15}, {2,9,14}, {3,9,13} };
static const vlc_e_t g_h264_tz_2[] = { {3,3,4}, {4,3,3}, {5,3,2}, {6,3,1}, {7,3,0}, {2,4,8}, {3,4,7}, {4,4,6}, {5,4,5}, {2,5,10}, {3,5,9}, {0,6,14}, {1,6,13}, {2,6,12}, {3,6,11} };
static const vlc_e_t g_h264_tz_3[] = { {3,3,7}, {4,3,6}, {5,3,3}, {6,3,2}, {7,3,1}, {2,4,8}, {3,4,5}, {4,4,4}, {5,4,0}, {1,5,12}, {2,5,10}, {3,5,9}, {0,6,13}, {1,6,11} };
static const vlc_e_t g_h264_tz_4[] = { {3,3,8}, {4,3,6}, {5,3,5}, {6,3,4}, {7,3,1}, {2,4,9}, {3,4,7}, {4,4,3}, {5,4,2}, {0,5,12}, {1,5,11}, {2,5,10}, {3,5,0} };
static const vlc_e_t g_h264_tz_5[] = { {3,3,7}, {4,3,6}, {5,3,5}, {6,3,4}, {7,3,3}, {1,4,10}, {2,4,8}, {3,4,2}, {4,4,1}, {5,4,0}, {0,5,11}, {1,5,9} };
static const vlc_e_t g_h264_tz_6[] = { {1,3,9}, {2,3,7}, {3,3,6}, {4,3,5}, {5,3,4}, {6,3,3}, {7,3,2}, {1,4,8}, {1,5,1}, {0,6,10}, {1,6,0} };
static const vlc_e_t g_h264_tz_7[] = { {3,2,5}, {1,3,8}, {2,3,6}, {3,3,4}, {4,3,3}, {5,3,2}, {1,4,7}, {1,5,1}, {0,6,9}, {1,6,0} };
static const vlc_e_t g_h264_tz_8[] = { {2,2,5}, {3,2,4}, {1,3,7}, {2,3,6}, {3,3,3}, {1,4,1}, {1,5,2}, {0,6,8}, {1,6,0} };
static const vlc_e_t g_h264_tz_9[] = { {1,2,6}, {2,2,4}, {3,2,3}, {1,3,5}, {1,4,2}, {1,5,7}, {0,6,1}, {1,6,0} };
static const vlc_e_t g_h264_tz_10[] = { {1,2,5}, {2,2,4}, {3,2,3}, {1,3,2}, {1,4,6}, {0,5,1}, {1,5,0} };
static const vlc_e_t g_h264_tz_11[] = { {1,1,4}, {1,3,2}, {2,3,3}, {3,3,5}, {0,4,0}, {1,4,1} };
static const vlc_e_t g_h264_tz_12[] = { {1,1,3}, {1,2,2}, {1,3,4}, {0,4,0}, {1,4,1} };
static const vlc_e_t g_h264_tz_13[] = { {1,1,2}, {1,2,3}, {0,3,0}, {1,3,1} };
static const vlc_e_t g_h264_tz_14[] = { {1,1,2}, {0,2,0}, {1,2,1} };
static const vlc_e_t g_h264_tz_15[] = { {0,1,0}, {1,1,1} };

static void h264_dec_coeff_token(vbr_t *r, int nC, int *tc, int *t1) {
    int v = 0;
    if (nC >= 8) {
        ULONG c = vbr_bits(r, 6);
        if (c == 3) { *tc = 0; *t1 = 0; return; }
        *tc = (int)(c >> 2) + 1;
        *t1 = (int)(c & 3);
        return;
    }
    const vlc_e_t *tab; int n;
    if (nC == -1) { tab = g_h264_ct_m1; n = (int)(sizeof(g_h264_ct_m1)/sizeof(g_h264_ct_m1[0])); }
    else if (nC < 2) { tab = g_h264_ct_0; n = (int)(sizeof(g_h264_ct_0)/sizeof(g_h264_ct_0[0])); }
    else if (nC < 4) { tab = g_h264_ct_1; n = (int)(sizeof(g_h264_ct_1)/sizeof(g_h264_ct_1[0])); }
    else { tab = g_h264_ct_2; n = (int)(sizeof(g_h264_ct_2)/sizeof(g_h264_ct_2[0])); }
    if (vlc_match(r, tab, n, &v) == 0) {
        *tc = v >> 2;
        *t1 = v & 3;
    } else {
        vbr_bit(r);
        *tc = 0; *t1 = 0;
    }
}

static int h264_dec_total_zeros(vbr_t *r, int tc, int max_n) {
    int v = 0;
    if (tc <= 0 || tc >= max_n) return 0;
    if (max_n == 4) {
        if (tc == 1) {
            static const vlc_e_t t[] = { {1,1,0},{1,2,1},{1,3,2},{0,3,3} };
            vlc_match(r, t, 4, &v); return v;
        } else if (tc == 2) {
            static const vlc_e_t t[] = { {1,1,0},{1,2,1},{0,2,2} };
            vlc_match(r, t, 3, &v); return v;
        } else {
            return vbr_bit(r) ? 0 : 1;
        }
    }
    static const vlc_e_t *const tzs[15] = {
        g_h264_tz_1, g_h264_tz_2, g_h264_tz_3, g_h264_tz_4, g_h264_tz_5,
        g_h264_tz_6, g_h264_tz_7, g_h264_tz_8, g_h264_tz_9, g_h264_tz_10,
        g_h264_tz_11, g_h264_tz_12, g_h264_tz_13, g_h264_tz_14, g_h264_tz_15
    };
    static const UBYTE tzn[15] = { 16,15,14,13,12,11,10,9,8,7,6,5,4,3,2 };
    if (tc >= 1 && tc <= 15) {
        if (vlc_match(r, tzs[tc - 1], (int)tzn[tc - 1], &v) == 0) return v;
    }
    return 0;
}

static int h264_dec_run_before(vbr_t *r, int zl) {
    int v = 0;
    if (zl <= 0) return 0;
    if (zl == 1) return vbr_bit(r) ? 0 : 1;
    if (zl == 2) { static const vlc_e_t t[] = { {1,1,0},{1,2,1},{0,2,2} }; vlc_match(r, t, 3, &v); return v; }
    if (zl == 3) { static const vlc_e_t t[] = { {3,2,0},{2,2,1},{1,2,2},{0,2,3} }; vlc_match(r, t, 4, &v); return v; }
    if (zl == 4) { static const vlc_e_t t[] = { {3,2,0},{2,2,1},{1,2,2},{1,3,3},{0,3,4} }; vlc_match(r, t, 5, &v); return v; }
    if (zl == 5) { static const vlc_e_t t[] = { {3,2,0},{2,2,1},{3,3,2},{2,3,3},{1,3,4},{0,3,5} }; vlc_match(r, t, 6, &v); return v; }
    if (zl == 6) { static const vlc_e_t t[] = { {3,2,0},{0,3,1},{1,3,2},{3,3,3},{2,3,4},{5,3,5},{4,3,6} }; vlc_match(r, t, 7, &v); return v; }
    int p3 = (int)vbr_bits(r, 3);
    if (p3 != 0) return 7 - p3;
    int lz = 0;
    while (lz < 14 && vbr_bit(r) == 0) lz++;
    int res = 7 + lz;
    return (res > zl) ? zl : res;
}

static int h264_dec_cavlc_blk(vbr_t *r, int nC, int max_n, int16_t *out, int *out_tc) {
    wb_memset(out, 0, (size_t)max_n * sizeof(int16_t));
    int tc = 0, t1 = 0;
    h264_dec_coeff_token(r, nC, &tc, &t1);
    *out_tc = tc;
    if (tc == 0) return 0;
    int16_t lvl[16]; wb_memset(lvl, 0, sizeof(lvl));
    for (int i = 0; i < t1; i++) lvl[i] = vbr_bit(r) ? -1 : 1;
    int suffix = (tc > 10 && t1 < 3) ? 1 : 0;
    for (int i = t1; i < tc; i++) {
        int lp = 0;
        while (lp < 24 && vbr_bit(r) == 0) lp++;
        int ls = suffix;
        if (lp == 14 && suffix == 0) ls = 4;
        else if (lp >= 15) ls = lp - 3;
        int suf = (ls > 0) ? (int)vbr_bits(r, ls) : 0;
        int code = (lp << suffix) + suf;
        if (lp >= 15 && suffix == 0) code += 15;
        if (lp >= 16) code += (1 << (lp - 3)) - 4096;
        if (i == t1 && t1 < 3) code += 2;
        int val = (code & 1) ? -((code + 1) >> 1) : ((code + 2) >> 1);
        lvl[i] = (int16_t)val;
        if (suffix == 0) suffix = 1;
        int aval = (val < 0) ? -val : val;
        if (aval > (3 << (suffix - 1)) && suffix < 6) suffix++;
    }
    int tz = (tc < max_n) ? h264_dec_total_zeros(r, tc, max_n) : 0;
    int run[16]; wb_memset(run, 0, sizeof(run));
    int zl = tz;
    for (int i = 0; i < tc - 1 && zl > 0; i++) {
        run[i] = h264_dec_run_before(r, zl);
        zl -= run[i];
    }
    if (tc > 0) run[tc - 1] = zl;
    int pos = tc + tz - 1;
    for (int i = 0; i < tc; i++) {
        if (pos >= 0 && pos < max_n) out[pos] = lvl[i];
        pos -= run[i] + 1;
    }
    return tc;
}

static void h264_idct4x4_add(UBYTE *dst, int stride, const int16_t zz[16], int qp, BOOL has_dc_override, int16_t dc_val) {
    int qm = qp % 6, qe = qp / 6;
    int b[4][4];
    for (int i = 0; i < 16; i++) {
        int pos = g_h264_zz4[i];
        int r = pos >> 2, c = pos & 3;
        int ls = ((r & 1) && (c & 1)) ? g_h264_scale[qm][1] : (((r & 1) || (c & 1)) ? g_h264_scale[qm][2] : g_h264_scale[qm][0]);
        b[r][c] = (int)zz[i] * ls << qe;
    }
    if (has_dc_override) b[0][0] = dc_val;
    int t[4][4];
    for (int r = 0; r < 4; r++) {
        int e0 = b[r][0] + b[r][2], e1 = b[r][0] - b[r][2];
        int o0 = (b[r][1] >> 1) - b[r][3], o1 = b[r][1] + (b[r][3] >> 1);
        t[r][0] = e0 + o1; t[r][1] = e1 + o0; t[r][2] = e1 - o0; t[r][3] = e0 - o1;
    }
    for (int c = 0; c < 4; c++) {
        int e0 = t[0][c] + t[2][c], e1 = t[0][c] - t[2][c];
        int o0 = (t[1][c] >> 1) - t[3][c], o1 = t[1][c] + (t[3][c] >> 1);
        dst[0 * stride + c] = vclamp_u8((int)dst[0 * stride + c] + ((e0 + o1 + 32) >> 6));
        dst[1 * stride + c] = vclamp_u8((int)dst[1 * stride + c] + ((e1 + o0 + 32) >> 6));
        dst[2 * stride + c] = vclamp_u8((int)dst[2 * stride + c] + ((e1 - o0 + 32) >> 6));
        dst[3 * stride + c] = vclamp_u8((int)dst[3 * stride + c] + ((e0 - o1 + 32) >> 6));
    }
}

static void h264_intra16_pred(UBYTE *dst, int stride, int mode, int mx, int my) {
    UBYTE top[16], left[16];
    for (int i = 0; i < 16; i++) {
        top[i]  = (my > 0) ? dst[-stride + i] : 128;
        left[i] = (mx > 0) ? dst[i * stride - 1] : 128;
    }
    if (mode == 0) { /* Vertical */
        for (int y = 0; y < 16; y++) wb_memcpy(dst + y * stride, top, 16);
    } else if (mode == 1) { /* Horizontal */
        for (int y = 0; y < 16; y++) wb_memset(dst + y * stride, left[y], 16);
    } else if (mode == 2) { /* DC */
        int s = 0, c = 0;
        if (my > 0) { for (int i = 0; i < 16; i++) s += top[i]; c += 16; }
        if (mx > 0) { for (int i = 0; i < 16; i++) s += left[i]; c += 16; }
        UBYTE dc = c ? (UBYTE)((s + c / 2) / c) : 128;
        for (int y = 0; y < 16; y++) wb_memset(dst + y * stride, dc, 16);
    } else { /* Plane */
        int tl = (mx > 0 && my > 0) ? dst[-stride - 1] : 128;
        int H = 0, V = 0;
        for (int i = 0; i < 7; i++) {
            H += (i + 1) * ((int)top[8 + i] - (int)top[6 - i]);
            V += (i + 1) * ((int)left[8 + i] - (int)left[6 - i]);
        }
        H += 8 * ((int)top[15] - tl); V += 8 * ((int)left[15] - tl);
        int a = 16 * ((int)top[15] + (int)left[15]);
        int b = (5 * H + 32) >> 6, cc = (5 * V + 32) >> 6;
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++)
                dst[y * stride + x] = vclamp_u8((a + b * (x - 7) + cc * (y - 7) + 16) >> 5);
    }
}

static void h264_chroma_pred(UBYTE *dst, int stride, int mode, int mx, int my) {
    UBYTE top[8], left[8];
    for (int i = 0; i < 8; i++) {
        top[i]  = (my > 0) ? dst[-stride + i] : 128;
        left[i] = (mx > 0) ? dst[i * stride - 1] : 128;
    }
    if (mode == 2) {
        for (int y = 0; y < 8; y++) wb_memcpy(dst + y * stride, top, 8);
    } else if (mode == 1) {
        for (int y = 0; y < 8; y++) wb_memset(dst + y * stride, left[y], 8);
    } else if (mode == 3) {
        int tl = (mx > 0 && my > 0) ? dst[-stride - 1] : 128;
        int H = 0, V = 0;
        for (int i = 0; i < 3; i++) {
            H += (i + 1) * ((int)top[4 + i] - (int)top[2 - i]);
            V += (i + 1) * ((int)left[4 + i] - (int)left[2 - i]);
        }
        H += 4 * ((int)top[7] - tl);
        V += 4 * ((int)left[7] - tl);
        int a = 16 * ((int)top[7] + (int)left[7]);
        int b = (17 * H + 16) >> 5;
        int cc = (17 * V + 16) >> 5;
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 8; x++) {
                dst[y * stride + x] = vclamp_u8((a + b * (x - 3) + cc * (y - 3) + 16) >> 5);
            }
        }
    } else {
        /* Exact ISO 14496-10 8.3.4.1 per-4x4-block Chroma DC prediction */
        for (int qb = 0; qb < 4; qb++) {
            int qx = (qb & 1) * 4, qy = (qb >> 1) * 4;
            int s = 0, c = 0;
            BOOL ut = (my > 0), ul = (mx > 0);
            if (qb == 1 && ut) ul = FALSE;
            if (qb == 2 && ul) ut = FALSE;
            if (ut) { for (int i = 0; i < 4; i++) s += top[qx + i]; c += 4; }
            if (ul) { for (int i = 0; i < 4; i++) s += left[qy + i]; c += 4; }
            UBYTE dc = c ? (UBYTE)((s + c / 2) / c) : 128;
            for (int y = 0; y < 4; y++) wb_memset(dst + (qy + y) * stride + qx, dc, 4);
        }
    }
}

static void h264_intra4_pred(UBYTE *dst, int stride, int mode, BOOL has_t, BOOL has_l, BOOL has_tr) {
    int t[8], l[4];
    int tl = (has_t && has_l) ? dst[-stride - 1] : (has_t ? dst[-stride] : (has_l ? dst[-1] : 128));
    for (int i = 0; i < 4; i++) {
        t[i] = has_t ? dst[-stride + i] : 128;
        l[i] = has_l ? dst[i * stride - 1] : 128;
    }
    for (int i = 4; i < 8; i++) {
        t[i] = (has_t && has_tr) ? dst[-stride + i] : t[3];
    }
    int p[4][4];
    if (mode == 0) {
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) p[y][x] = t[x];
    } else if (mode == 1) {
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) p[y][x] = l[y];
    } else if (mode == 2) {
        int s = 0, c = 0;
        if (has_t) { for (int i = 0; i < 4; i++) s += t[i]; c += 4; }
        if (has_l) { for (int i = 0; i < 4; i++) s += l[i]; c += 4; }
        int dc = c ? ((s + c / 2) / c) : 128;
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) p[y][x] = dc;
    } else if (mode == 3) { /* Diagonal Down-Left */
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
            if (x == 3 && y == 3) p[y][x] = (t[6] + 3 * t[7] + 2) >> 2;
            else p[y][x] = (t[x+y] + 2 * t[x+y+1] + t[x+y+2] + 2) >> 2;
        }
    } else if (mode == 4) { /* Diagonal Down-Right */
        int a[9];
        a[0]=l[3]; a[1]=l[2]; a[2]=l[1]; a[3]=l[0]; a[4]=tl;
        a[5]=t[0]; a[6]=t[1]; a[7]=t[2]; a[8]=t[3];
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
            int idx = x - y + 4;
            p[y][x] = (a[idx - 1] + 2 * a[idx] + a[idx + 1] + 2) >> 2;
        }
    } else if (mode == 5) { /* Vertical-Right */
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
            int zVR = 2 * x - y;
            if (zVR == 0 || zVR == 2 || zVR == 4 || zVR == 6) {
                int i = x - (y >> 1);
                int r0 = (i == 0) ? tl : t[i - 1];
                p[y][x] = (r0 + t[i] + 1) >> 1;
            } else if (zVR == 1 || zVR == 3 || zVR == 5) {
                int i = x - (y >> 1);
                int r0 = (i <= 1) ? (i == 1 ? tl : l[0]) : t[i - 2];
                int r1 = (i == 0) ? tl : t[i - 1];
                p[y][x] = (r0 + 2 * r1 + t[i] + 2) >> 2;
            } else if (zVR == -1) {
                p[y][x] = (l[0] + 2 * tl + t[0] + 2) >> 2;
            } else {
                int k = y - 1;
                int r0 = (k >= 2) ? l[k - 2] : tl;
                int r1 = (k >= 1) ? l[k - 1] : tl;
                p[y][x] = (l[k] + 2 * r1 + r0 + 2) >> 2;
            }
        }
    } else if (mode == 6) { /* Horizontal-Down */
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
            int zHD = 2 * y - x;
            if (zHD == 0 || zHD == 2 || zHD == 4 || zHD == 6) {
                int i = y - (x >> 1);
                int r0 = (i == 0) ? tl : l[i - 1];
                p[y][x] = (r0 + l[i] + 1) >> 1;
            } else if (zHD == 1 || zHD == 3 || zHD == 5) {
                int i = y - (x >> 1);
                int r0 = (i <= 1) ? (i == 1 ? tl : t[0]) : l[i - 2];
                int r1 = (i == 0) ? tl : l[i - 1];
                p[y][x] = (r0 + 2 * r1 + l[i] + 2) >> 2;
            } else if (zHD == -1) {
                p[y][x] = (l[0] + 2 * tl + t[0] + 2) >> 2;
            } else {
                int k = x - 1;
                int r0 = (k >= 2) ? t[k - 2] : tl;
                int r1 = (k >= 1) ? t[k - 1] : tl;
                p[y][x] = (t[k] + 2 * r1 + r0 + 2) >> 2;
            }
        }
    } else if (mode == 7) { /* Vertical-Left */
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
            if ((y & 1) == 0) p[y][x] = (t[x + (y >> 1)] + t[x + (y >> 1) + 1] + 1) >> 1;
            else p[y][x] = (t[x + (y >> 1)] + 2 * t[x + (y >> 1) + 1] + t[x + (y >> 1) + 2] + 2) >> 2;
        }
    } else { /* mode 8: Horizontal-Up */
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
            int zHU = x + 2 * y;
            if (zHU == 0 || zHU == 2 || zHU == 4) p[y][x] = (l[y + (x >> 1)] + l[y + (x >> 1) + 1] + 1) >> 1;
            else if (zHU == 1 || zHU == 3) p[y][x] = (l[y + (x >> 1)] + 2 * l[y + (x >> 1) + 1] + l[y + (x >> 1) + 2] + 2) >> 2;
            else if (zHU == 5) p[y][x] = (l[2] + 3 * l[3] + 2) >> 2;
            else p[y][x] = l[3];
        }
    }
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) dst[y * stride + x] = (UBYTE)p[y][x];
    }
}

static void h264_mc_luma(UBYTE *dst, int dstride, const UBYTE *ref, int rw, int rh,
                         int x, int y, int w, int h, int mx_q, int my_q) {
    int fx = x + (mx_q >> 2), fy = y + (my_q >> 2);
    int dx = mx_q & 3, dy = my_q & 3;
    for (int py = 0; py < h; py++) {
        for (int px = 0; px < w; px++) {
            int cx = fx + px, cy = fy + py;
            if (cx < 0) cx = 0;
            if (cx >= rw) cx = rw - 1;
            if (cy < 0) cy = 0;
            if (cy >= rh) cy = rh - 1;
            int p0 = ref[cy * rw + cx];
            if (dx == 0 && dy == 0) {
                dst[py * dstride + px] = (UBYTE)p0;
                continue;
            }
            int cx1 = (cx + 1 < rw) ? cx + 1 : rw - 1;
            int cy1 = (cy + 1 < rh) ? cy + 1 : rh - 1;
            int v = ((4 - dx) * (4 - dy) * p0 + dx * (4 - dy) * ref[cy * rw + cx1] +
                     (4 - dx) * dy * ref[cy1 * rw + cx] + dx * dy * ref[cy1 * rw + cx1] + 8) >> 4;
            dst[py * dstride + px] = vclamp_u8(v);
        }
    }
}

static void h264_mc_chroma(UBYTE *dst, int dstride, const UBYTE *ref, int rw, int rh,
                           int x, int y, int w, int h, int mx_q, int my_q) {
    int fx = x + (mx_q >> 3), fy = y + (my_q >> 3);
    int dx = mx_q & 7, dy = my_q & 7;
    for (int py = 0; py < h; py++) {
        for (int px = 0; px < w; px++) {
            int cx = fx + px, cy = fy + py;
            if (cx < 0) cx = 0;
            if (cx >= rw) cx = rw - 1;
            if (cy < 0) cy = 0;
            if (cy >= rh) cy = rh - 1;
            int cx1 = (cx + 1 < rw) ? cx + 1 : rw - 1;
            int cy1 = (cy + 1 < rh) ? cy + 1 : rh - 1;
            int v = ((8 - dx) * (8 - dy) * ref[cy * rw + cx] + dx * (8 - dy) * ref[cy * rw + cx1] +
                     (8 - dx) * dy * ref[cy1 * rw + cx] + dx * dy * ref[cy1 * rw + cx1] + 32) >> 6;
            dst[py * dstride + px] = vclamp_u8(v);
        }
    }
}

static int h264_get_nc(const UBYTE *nz, int w4, int x4, int y4) {
    BOOL has_l = (x4 > 0), has_t = (y4 > 0);
    if (has_l && has_t) return ((int)nz[y4 * w4 + (x4 - 1)] + (int)nz[(y4 - 1) * w4 + x4] + 1) >> 1;
    if (has_l) return (int)nz[y4 * w4 + (x4 - 1)];
    if (has_t) return (int)nz[(y4 - 1) * w4 + x4];
    return 0;
}

static void h264_decode_chroma_res(vbr_t *br, UBYTE *cur_u, UBYTE *cur_v, int sc,
                                   int cx, int cy, int qpc, int chroma_cbp,
                                   UBYTE *nz_u, UBYTE *nz_v, int w2, int mx, int my) {
    if (chroma_cbp < 1) return;
    int16_t cdc[2][4]; int tcd = 0;
    h264_dec_cavlc_blk(br, -1, 4, cdc[0], &tcd);
    h264_dec_cavlc_blk(br, -1, 4, cdc[1], &tcd);
    int qm = qpc % 6, qe = qpc / 6;
    int s0 = g_h264_scale[qm][0];
    int16_t dc_out[2][4];
    for (int pl = 0; pl < 2; pl++) {
        int d0 = cdc[pl][0], d1 = cdc[pl][1], d2 = cdc[pl][2], d3 = cdc[pl][3];
        int h0 = d0 + d1 + d2 + d3;
        int h1 = d0 - d1 + d2 - d3;
        int h2 = d0 + d1 - d2 - d3;
        int h3 = d0 - d1 - d2 + d3;
        int hv[4]; hv[0] = h0; hv[1] = h1; hv[2] = h2; hv[3] = h3;
        for (int bi = 0; bi < 4; bi++) {
            dc_out[pl][bi] = (int16_t)((hv[bi] * s0) << qe >> 1);
        }
    }
    for (int pl = 0; pl < 2; pl++) {
        UBYTE *cp = (pl == 0) ? cur_u : cur_v;
        UBYTE *nz = (pl == 0) ? nz_u : nz_v;
        for (int bi = 0; bi < 4; bi++) {
            int x2 = mx * 2 + (bi & 1), y2 = my * 2 + (bi >> 1);
            int16_t zz[16]; wb_memset(zz, 0, sizeof(zz));
            if (chroma_cbp >= 2) {
                int tc = 0;
                int nC = h264_get_nc(nz, w2, x2, y2);
                h264_dec_cavlc_blk(br, nC, 15, zz + 1, &tc);
                nz[y2 * w2 + x2] = (UBYTE)tc;
            }
            h264_idct4x4_add(cp + (cy + (bi >> 1) * 4) * sc + cx + (bi & 1) * 4, sc, zz, qpc, TRUE, dc_out[pl][bi]);
        }
    }
}

static void h264_decode_slice_nal(const UBYTE *nal, ULONG nlen, const h264_sps_t *sps, const h264_pps_t *pps,
                                  int nal_ref_idc, BOOL is_idr, UBYTE *cur_y, UBYTE *cur_u, UBYTE *cur_v,
                                  const UBYTE *ref_y, const UBYTE *ref_u, const UBYTE *ref_v) {
    UBYTE *rb = (UBYTE *)wb_malloc(nlen + 4);
    if (!rb) return;
    int rlen = h264_unescape_rbsp(nal, nlen, rb);
    vbr_t br = { rb, (ULONG)rlen, 0 };
    int first_mb = vbr_ue(&br);
    int stype = vbr_ue(&br) % 5; /* 0=P, 2=I */
    vbr_ue(&br); /* pps_id */
    vbr_bits(&br, sps->log2_mfn);
    if (is_idr) vbr_ue(&br); /* idr_pic_id */
    if (sps->poc_type == 0) vbr_bits(&br, sps->log2_poc);
    if (stype == 0) {
        if (vbr_bit(&br)) { vbr_ue(&br); }
        if (vbr_bit(&br)) {
            int op;
            while ((op = vbr_ue(&br)) != 3) {
                if (op == 0 || op == 1 || op == 2) vbr_ue(&br);
            }
        }
    }
    if (nal_ref_idc != 0) { /* ISO 14496-10 7.3.3: gated on nal_ref_idc != 0! */
        if (is_idr) {
            vbr_bit(&br); /* no_output_of_prior_pics_flag */
            vbr_bit(&br); /* long_term_reference_flag */
        } else if (vbr_bit(&br)) {
            int mm;
            while ((mm = vbr_ue(&br)) != 0) {
                if (mm == 1 || mm == 3) vbr_ue(&br);
                if (mm == 2) vbr_ue(&br);
                if (mm == 3 || mm == 6) vbr_ue(&br);
                if (mm == 4) vbr_ue(&br);
            }
        }
    }
    int qp = pps->init_qp + vbr_se(&br);
    if (qp < 0) qp = 0;
    if (qp > 51) qp = 51;
    if (pps->deblock_present) {
        int df = vbr_ue(&br);
        if (df != 1) { vbr_se(&br); vbr_se(&br); }
    }
    int sy = sps->mbw * 16, sc = sps->mbw * 8;
    int w4 = sps->mbw * 4, h4 = sps->mbh * 4;
    int w2 = sps->mbw * 2, h2 = sps->mbh * 2;
    int total_mb = sps->mbw * sps->mbh;
    UBYTE *nz_y = (UBYTE *)wb_zalloc((size_t)w4 * (size_t)h4);
    UBYTE *nz_u = (UBYTE *)wb_zalloc((size_t)w2 * (size_t)h2);
    UBYTE *nz_v = (UBYTE *)wb_zalloc((size_t)w2 * (size_t)h2);
    UBYTE *ipred = (UBYTE *)wb_malloc((size_t)w4 * (size_t)h4);
    int16_t *mvx_a = (int16_t *)wb_zalloc((size_t)total_mb * sizeof(int16_t));
    int16_t *mvy_a = (int16_t *)wb_zalloc((size_t)total_mb * sizeof(int16_t));
    if (!nz_y || !nz_u || !nz_v || !ipred || !mvx_a || !mvy_a) {
        if (nz_y) wb_free(nz_y);
        if (nz_u) wb_free(nz_u);
        if (nz_v) wb_free(nz_v);
        if (ipred) wb_free(ipred);
        if (mvx_a) wb_free(mvx_a);
        if (mvy_a) wb_free(mvy_a);
        wb_free(rb);
        return;
    }
    wb_memset(ipred, 2, (size_t)w4 * (size_t)h4);

    for (int mb = first_mb; mb < total_mb && !vbr_eof(&br); mb++) {
        int mx = mb % sps->mbw, my = mb / sps->mbw;
        int ox = mx * 16, oy = my * 16, cx = mx * 8, cy = my * 8;
        if (stype == 0) {
            int skip = vbr_ue(&br);
            for (int sk = 0; sk < skip && mb < total_mb; sk++, mb++) {
                int sx = (mb % sps->mbw) * 16, sy0 = (mb / sps->mbw) * 16;
                int pmx = (mb % sps->mbw > 0) ? mvx_a[mb - 1] : 0;
                int pmy = (mb % sps->mbw > 0) ? mvy_a[mb - 1] : 0;
                h264_mc_luma(cur_y + sy0 * sy + sx, sy, ref_y, sy, sps->mbh * 16, sx, sy0, 16, 16, pmx, pmy);
                h264_mc_chroma(cur_u + (sy0 / 2) * sc + sx / 2, sc, ref_u, sc, sps->mbh * 8, sx / 2, sy0 / 2, 8, 8, pmx, pmy);
                h264_mc_chroma(cur_v + (sy0 / 2) * sc + sx / 2, sc, ref_v, sc, sps->mbh * 8, sx / 2, sy0 / 2, 8, 8, pmx, pmy);
                mvx_a[mb] = (int16_t)pmx;
                mvy_a[mb] = (int16_t)pmy;
            }
            if (mb >= total_mb || vbr_eof(&br)) break;
            mx = mb % sps->mbw; my = mb / sps->mbw;
            ox = mx * 16; oy = my * 16; cx = mx * 8; cy = my * 8;
        }
        int mbt = vbr_ue(&br);
        int eff_i = (stype == 2) ? mbt : (mbt - 5);
        int qpc_idx = qp + pps->chroma_qp_off;
        if (qpc_idx < 0) qpc_idx = 0;
        if (qpc_idx > 51) qpc_idx = 51;
        int qpc = g_h264_qpc[qpc_idx];

        if (stype == 0 && mbt < 5) { /* P MB */
            int pmx = (mx > 0) ? mvx_a[mb - 1] : 0, pmy = (mx > 0) ? mvy_a[mb - 1] : 0;
            if (mbt == 0) { pmx += vbr_se(&br); pmy += vbr_se(&br); }
            else if (mbt == 1 || mbt == 2) { pmx += vbr_se(&br); pmy += vbr_se(&br); vbr_se(&br); vbr_se(&br); }
            else { for (int s = 0; s < 4; s++) { vbr_ue(&br); vbr_se(&br); vbr_se(&br); } }
            mvx_a[mb] = (int16_t)pmx; mvy_a[mb] = (int16_t)pmy;
            h264_mc_luma(cur_y + oy * sy + ox, sy, ref_y, sy, sps->mbh * 16, ox, oy, 16, 16, pmx, pmy);
            h264_mc_chroma(cur_u + cy * sc + cx, sc, ref_u, sc, sps->mbh * 8, cx, cy, 8, 8, pmx, pmy);
            h264_mc_chroma(cur_v + cy * sc + cx, sc, ref_v, sc, sps->mbh * 8, cx, cy, 8, 8, pmx, pmy);
            int cbp_i = vbr_ue(&br);
            int cbp = (cbp_i < 48) ? g_h264_cbp_inter[cbp_i] : 0;
            int luma_cbp = cbp & 15, chroma_cbp = cbp >> 4;
            if (cbp) qp = (qp + vbr_se(&br) + 52) % 52;
            qpc_idx = qp + pps->chroma_qp_off;
            if (qpc_idx < 0) qpc_idx = 0;
            if (qpc_idx > 51) qpc_idx = 51;
            qpc = g_h264_qpc[qpc_idx];
            for (int b8 = 0; b8 < 4; b8++) {
                if (!((luma_cbp >> b8) & 1)) continue;
                for (int s4 = 0; s4 < 4; s4++) {
                    int bi = b8 * 4 + s4;
                    int x4 = mx * 4 + (g_h264_scan4_xy[bi][0] >> 2);
                    int y4 = my * 4 + (g_h264_scan4_xy[bi][1] >> 2);
                    int16_t zz[16]; int tc = 0;
                    int nC = h264_get_nc(nz_y, w4, x4, y4);
                    h264_dec_cavlc_blk(&br, nC, 16, zz, &tc);
                    nz_y[y4 * w4 + x4] = (UBYTE)tc;
                    h264_idct4x4_add(cur_y + y4 * 4 * sy + x4 * 4, sy, zz, qp, FALSE, 0);
                }
            }
            h264_decode_chroma_res(&br, cur_u, cur_v, sc, cx, cy, qpc, chroma_cbp, nz_u, nz_v, w2, mx, my);
        } else if (eff_i == 25) { /* I_PCM */
            vbr_align(&br);
            for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) cur_y[(oy + y) * sy + ox + x] = (UBYTE)vbr_bits(&br, 8);
            for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) cur_u[(cy + y) * sc + cx + x] = (UBYTE)vbr_bits(&br, 8);
            for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) cur_v[(cy + y) * sc + cx + x] = (UBYTE)vbr_bits(&br, 8);
            for (int dy = 0; dy < 4; dy++) for (int dx = 0; dx < 4; dx++) nz_y[(my * 4 + dy) * w4 + mx * 4 + dx] = 16;
        } else if (eff_i == 0) { /* I_4x4 */
            int modes[16];
            for (int bi = 0; bi < 16; bi++) {
                int x4 = mx * 4 + (g_h264_scan4_xy[bi][0] >> 2);
                int y4 = my * 4 + (g_h264_scan4_xy[bi][1] >> 2);
                int pred = 2;
                if (x4 > 0 && y4 > 0) {
                    int mA = ipred[y4 * w4 + (x4 - 1)];
                    int mB = ipred[(y4 - 1) * w4 + x4];
                    pred = (mA < mB) ? mA : mB;
                }
                if (vbr_bit(&br)) modes[bi] = pred;
                else {
                    int rem = (int)vbr_bits(&br, 3);
                    modes[bi] = (rem < pred) ? rem : (rem + 1);
                }
                ipred[y4 * w4 + x4] = (UBYTE)modes[bi];
            }
            int cmode = vbr_ue(&br);
            int cbp_i = vbr_ue(&br);
            int cbp = (cbp_i < 48) ? g_h264_cbp_intra[cbp_i] : 0;
            int luma_cbp = cbp & 15, chroma_cbp = cbp >> 4;
            if (cbp) qp = (qp + vbr_se(&br) + 52) % 52;
            qpc_idx = qp + pps->chroma_qp_off;
            if (qpc_idx < 0) qpc_idx = 0;
            if (qpc_idx > 51) qpc_idx = 51;
            qpc = g_h264_qpc[qpc_idx];
            for (int bi = 0; bi < 16; bi++) {
                int x4 = mx * 4 + (g_h264_scan4_xy[bi][0] >> 2);
                int y4 = my * 4 + (g_h264_scan4_xy[bi][1] >> 2);
                int bx = x4 * 4, by = y4 * 4;
                BOOL has_tr = (x4 + 1 < w4) && (bi != 3 && bi != 7 && bi != 11 && bi != 13 && bi != 15);
                if (bi == 5 && !has_tr) has_tr = FALSE;
                h264_intra4_pred(cur_y + by * sy + bx, sy, modes[bi], by > 0, bx > 0, has_tr);
                if ((luma_cbp >> (bi >> 2)) & 1) {
                    int16_t zz[16]; int tc = 0;
                    int nC = h264_get_nc(nz_y, w4, x4, y4);
                    h264_dec_cavlc_blk(&br, nC, 16, zz, &tc);
                    nz_y[y4 * w4 + x4] = (UBYTE)tc;
                    h264_idct4x4_add(cur_y + by * sy + bx, sy, zz, qp, FALSE, 0);
                }
            }
            h264_chroma_pred(cur_u + cy * sc + cx, sc, cmode, cx, cy);
            h264_chroma_pred(cur_v + cy * sc + cx, sc, cmode, cx, cy);
            h264_decode_chroma_res(&br, cur_u, cur_v, sc, cx, cy, qpc, chroma_cbp, nz_u, nz_v, w2, mx, my);
        } else if (eff_i >= 1 && eff_i <= 24) { /* I_16x16 */
            int im = eff_i - 1;
            int pred_mode = im & 3;
            int chroma_cbp = (im >> 2) % 3;
            int luma_cbp = (im >= 12) ? 15 : 0;
            int cmode = vbr_ue(&br);
            qp = (qp + vbr_se(&br) + 52) % 52;
            qpc_idx = qp + pps->chroma_qp_off;
            if (qpc_idx < 0) qpc_idx = 0;
            if (qpc_idx > 51) qpc_idx = 51;
            qpc = g_h264_qpc[qpc_idx];
            h264_intra16_pred(cur_y + oy * sy + ox, sy, pred_mode, ox, oy);
            int16_t dc16[16]; int tcd = 0;
            int nC_dc = h264_get_nc(nz_y, w4, mx * 4, my * 4);
            h264_dec_cavlc_blk(&br, nC_dc, 16, dc16, &tcd);
            /* Full 2D 4x4 Hadamard inverse transform (ISO 14496-10 8.5.10) */
            int dm[4][4], tmp[4][4], hdc[4][4];
            for (int i = 0; i < 16; i++) {
                int pos = g_h264_zz4[i];
                dm[pos >> 2][pos & 3] = dc16[i];
            }
            for (int r = 0; r < 4; r++) {
                int e0 = dm[r][0] + dm[r][2], e1 = dm[r][0] - dm[r][2];
                int o0 = dm[r][1] + dm[r][3], o1 = dm[r][1] - dm[r][3];
                tmp[r][0] = e0 + o0; tmp[r][1] = e1 + o1; tmp[r][2] = e1 - o1; tmp[r][3] = e0 - o0;
            }
            for (int c = 0; c < 4; c++) {
                int e0 = tmp[0][c] + tmp[2][c], e1 = tmp[0][c] - tmp[2][c];
                int o0 = tmp[1][c] + tmp[3][c], o1 = tmp[1][c] - tmp[3][c];
                hdc[0][c] = e0 + o0; hdc[1][c] = e1 + o1; hdc[2][c] = e1 - o1; hdc[3][c] = e0 - o0;
            }
            int qm = qp % 6, qe = qp / 6;
            int s0 = g_h264_scale[qm][0];
            for (int bi = 0; bi < 16; bi++) {
                int r4 = g_h264_scan4_xy[bi][1] >> 2;
                int c4 = g_h264_scan4_xy[bi][0] >> 2;
                int x4 = mx * 4 + c4, y4 = my * 4 + r4;
                int16_t zz[16]; wb_memset(zz, 0, sizeof(zz));
                if (luma_cbp) {
                    int tc = 0;
                    int nC = h264_get_nc(nz_y, w4, x4, y4);
                    h264_dec_cavlc_blk(&br, nC, 15, zz + 1, &tc);
                    nz_y[y4 * w4 + x4] = (UBYTE)tc;
                }
                int dc = (qe >= 2) ? ((hdc[r4][c4] * s0) << (qe - 2))
                                   : ((hdc[r4][c4] * s0 + (1 << (1 - qe))) >> (2 - qe));
                h264_idct4x4_add(cur_y + y4 * 4 * sy + x4 * 4, sy, zz, qp, TRUE, (int16_t)dc);
            }
            h264_chroma_pred(cur_u + cy * sc + cx, sc, cmode, cx, cy);
            h264_chroma_pred(cur_v + cy * sc + cx, sc, cmode, cx, cy);
            h264_decode_chroma_res(&br, cur_u, cur_v, sc, cx, cy, qpc, chroma_cbp, nz_u, nz_v, w2, mx, my);
        }
    }
    wb_free(nz_y); wb_free(nz_u); wb_free(nz_v); wb_free(ipred);
    wb_free(mvx_a); wb_free(mvy_a); wb_free(rb);
}

static int h264_decode_annexb_or_avcc(const UBYTE *sps_in, ULONG sps_len,
                                      const UBYTE *pps_in, ULONG pps_len,
                                      const UBYTE *stream, ULONG slen,
                                      int nal_len_sz, int max_frames,
                                      dt_object_t *out, ULONG *used_bytes) {
    h264_sps_t sps; h264_pps_t pps;
    wb_memset(&sps, 0, sizeof(sps)); wb_memset(&pps, 0, sizeof(pps));
    if (sps_in && sps_len > 1) h264_parse_sps(sps_in + 1, sps_len - 1, &sps);
    if (pps_in && pps_len > 1) h264_parse_pps(pps_in + 1, pps_len - 1, &pps);

    UBYTE *cur_y = NULL, *ref_y = NULL;
    ULONG lsz = 0, csz = 0;
    if (sps.valid) {
        lsz = (ULONG)(sps.mbw * 16) * (ULONG)(sps.mbh * 16); csz = lsz >> 2;
        cur_y = (UBYTE *)wb_zalloc(lsz + csz * 2);
        ref_y = (UBYTE *)wb_zalloc(lsz + csz * 2);
        if (!cur_y || !ref_y) { if (cur_y) wb_free(cur_y); if (ref_y) wb_free(ref_y); return -1; }
        wb_memset(cur_y + lsz, 128, csz * 2); wb_memset(ref_y + lsz, 128, csz * 2);
    }

    ULONG p = 0;
    while (p < slen && out->anim_count < max_frames) {
        const UBYTE *nal = NULL; ULONG nlen = 0;
        if (nal_len_sz > 0) {
            if (p + (ULONG)nal_len_sz > slen) break;
            for (int i = 0; i < nal_len_sz; i++) nlen = (nlen << 8) | stream[p + i];
            p += (ULONG)nal_len_sz;
            if (nlen == 0 || p + nlen > slen) break;
            nal = stream + p; p += nlen;
        } else {
            while (p + 3 < slen && !(stream[p] == 0 && stream[p + 1] == 0 && (stream[p + 2] == 1 || (stream[p + 2] == 0 && p + 4 <= slen && stream[p + 3] == 1)))) p++;
            if (p + 3 >= slen) break;
            p += (stream[p + 2] == 1) ? 3 : 4;
            ULONG e = p;
            while (e + 3 < slen && !(stream[e] == 0 && stream[e + 1] == 0 && (stream[e + 2] == 1 || (stream[e + 2] == 0 && stream[e + 3] == 1)))) e++;
            nal = stream + p; nlen = e - p; p = e;
        }
        if (!nal || nlen < 2) continue;
        int ntype = nal[0] & 31;
        if (ntype == 7) {
            h264_parse_sps(nal + 1, nlen - 1, &sps);
            if (sps.valid && !cur_y) {
                lsz = (ULONG)(sps.mbw * 16) * (ULONG)(sps.mbh * 16); csz = lsz >> 2;
                cur_y = (UBYTE *)wb_zalloc(lsz + csz * 2);
                ref_y = (UBYTE *)wb_zalloc(lsz + csz * 2);
                if (cur_y && ref_y) { wb_memset(cur_y + lsz, 128, csz * 2); wb_memset(ref_y + lsz, 128, csz * 2); }
            }
        } else if (ntype == 8) {
            h264_parse_pps(nal + 1, nlen - 1, &pps);
        } else if ((ntype == 5 || ntype == 1) && sps.valid && pps.valid && cur_y && ref_y) {
            h264_decode_slice_nal(nal + 1, nlen - 1, &sps, &pps, (nal[0] >> 5) & 3, ntype == 5,
                                  cur_y, cur_y + lsz, cur_y + lsz + csz,
                                  ref_y, ref_y + lsz, ref_y + lsz + csz);
            ULONG *argb = NULL, ow = 0, oh = 0;
            dt_ycbcr_to_argb_fit(cur_y, (ULONG)(sps.mbw * 16), cur_y + lsz, cur_y + lsz + csz, (ULONG)(sps.mbw * 8),
                                 (ULONG)sps.width, (ULONG)sps.height, TRUE, &argb, &ow, &oh);
            if (argb) dt_push_video_frame(out, argb, ow, oh, used_bytes);
            UBYTE *tmp = ref_y; ref_y = cur_y; cur_y = tmp;
        }
    }
    if (cur_y) wb_free(cur_y);
    if (ref_y) wb_free(ref_y);
    if (out->anim_count == 0) return -1;
    out->orig_w = (ULONG)sps.width; out->orig_h = (ULONG)sps.height;
    wb_strcpy(out->video_codec, "H264");
    return 0;
}

/* ==================== 3. RIFF AVI Container Decoder ==================== */
static void avi_decode_raw_frame(const UBYTE *d, ULONG len, ULONG fcc, ULONG w, ULONG h, UWORD bpp,
                                 dt_object_t *out, ULONG *used) {
    if (fcc == MAKE_ID('M','J','P','G') || fcc == MAKE_ID('m','j','p','g') ||
        fcc == MAKE_ID('J','P','E','G') || (len >= 4 && d[0] == 0xFF && d[1] == 0xD8)) {
        dt_object_t tmp; wb_memset(&tmp, 0, sizeof(tmp));
        if (dt_decode_jpeg_opts(d, len, &tmp, TRUE) == 0 && tmp.pic_argb) {
            ULONG *fit = tmp.pic_argb, fw = tmp.pic_w, fh = tmp.pic_h;
            if (fw > 320U || fh > 240U) {
                dt_scale_argb_fit(tmp.pic_argb, fw, fh, 320U, 240U, &fit, &fw, &fh);
                wb_free(tmp.pic_argb);
            }
            if (fit) dt_push_video_frame(out, fit, fw, fh, used);
        }
    } else if (fcc == 0 && w > 0 && h > 0 && w <= 1024 && h <= 1024) {
        ULONG row = ((w * (ULONG)(bpp ? bpp : 24) + 31U) / 32U) * 4U;
        if (row * h > len) return;
        ULONG *px = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
        if (!px) return;
        for (ULONG y = 0; y < h; y++) {
            const UBYTE *sr = d + (h - 1U - y) * row;
            for (ULONG x = 0; x < w; x++) {
                if (bpp == 32) px[y*w+x] = 0xFF000000U|((ULONG)sr[x*4+2]<<16)|((ULONG)sr[x*4+1]<<8)|sr[x*4];
                else px[y*w+x] = 0xFF000000U|((ULONG)sr[x*3+2]<<16)|((ULONG)sr[x*3+1]<<8)|sr[x*3];
            }
        }
        ULONG *fit = px, fw = w, fh = h;
        if (w > 320U || h > 240U) { dt_scale_argb_fit(px, w, h, 320U, 240U, &fit, &fw, &fh); wb_free(px); }
        if (fit) dt_push_video_frame(out, fit, fw, fh, used);
    } else if ((fcc == MAKE_ID('Y','U','Y','2') || fcc == MAKE_ID('U','Y','V','Y')) && w && h && len >= w * h * 2U) {
        ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
        if (!px) return;
        for (ULONG i = 0; i < w * h; i += 2) {
            const UBYTE *q = d + i * 2;
            int y0 = fcc == MAKE_ID('Y','U','Y','2') ? q[0] : q[1];
            int u  = fcc == MAKE_ID('Y','U','Y','2') ? q[1] : q[0];
            int y1 = fcc == MAKE_ID('Y','U','Y','2') ? q[2] : q[3];
            int v  = fcc == MAKE_ID('Y','U','Y','2') ? q[3] : q[2];
            int cb = u - 128, cr = v - 128;
            for (int k = 0; k < 2; k++) {
                int c = 298 * ((k ? y1 : y0) - 16);
                px[i + k] = 0xFF000000U | ((ULONG)vclamp_u8((c + 409 * cr + 128) >> 8) << 16) |
                            ((ULONG)vclamp_u8((c - 100 * cb - 208 * cr + 128) >> 8) << 8) |
                            vclamp_u8((c + 516 * cb + 128) >> 8);
            }
        }
        ULONG *fit = px, fw = w, fh = h;
        if (w > 320U || h > 240U) { dt_scale_argb_fit(px, w, h, 320U, 240U, &fit, &fw, &fh); wb_free(px); }
        if (fit) dt_push_video_frame(out, fit, fw, fh, used);
    } else if ((fcc == MAKE_ID('I','4','2','0') || fcc == MAKE_ID('Y','V','1','2')) && w && h && len >= w * h * 3U / 2U) {
        ULONG lsz = w * h, csz = lsz >> 2;
        const UBYTE *up = (fcc == MAKE_ID('Y','V','1','2')) ? (d + lsz + csz) : (d + lsz);
        const UBYTE *vp = (fcc == MAKE_ID('Y','V','1','2')) ? (d + lsz) : (d + lsz + csz);
        ULONG *fit = NULL, fw = 0, fh = 0;
        dt_ycbcr_to_argb_fit(d, w, up, vp, w >> 1, w, h, TRUE, &fit, &fw, &fh);
        if (fit) dt_push_video_frame(out, fit, fw, fh, used);
    }
}

static void avi_scan_list(const UBYTE *d, ULONG start, ULONG end, ULONG v_fcc, ULONG vw, ULONG vh, UWORD vbpp,
                          UBYTE **abuf, ULONG *alen, ULONG *acap, dt_object_t *out, ULONG *used) {
    ULONG p = start;
    while (p + 8 <= end) {
        ULONG cid = wb_be32(d + p), csz = wb_le32(d + p + 4); p += 8;
        if (p + csz > end) csz = end - p;
        if (cid == MAKE_ID('L','I','S','T') && csz >= 4) {
            avi_scan_list(d, p + 4, p + csz, v_fcc, vw, vh, vbpp, abuf, alen, acap, out, used);
        } else if ((cid & 0xFFFFU) == MAKE_ID(0,0,'d','c') || (cid & 0xFFFFU) == MAKE_ID(0,0,'d','b')) {
            if (out->anim_count < DT_ANIM_MAX_FRAMES)
                avi_decode_raw_frame(d + p, csz, v_fcc, vw, vh, vbpp, out, used);
        } else if ((cid & 0xFFFFU) == MAKE_ID(0,0,'w','b')) {
            buf_push(abuf, alen, acap, d + p, csz);
        }
        p += csz + (csz & 1);
    }
}

int dt_decode_avi(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 32 || wb_memcmp(d, "RIFF", 4) != 0 || wb_memcmp(d + 8, "AVI ", 4) != 0) return -1;
    ULONG vw = 0, vh = 0, vfcc = 0, fps = 15, afmt = 0, arate = 22050, ablk = 1;
    UWORD vbpp = 24, ach = 1, abits = 16;
    BOOL in_vid = FALSE, in_aud = FALSE;
    UBYTE *abuf = NULL; ULONG alen = 0, acap = 0, used = 0;

    ULONG p = 12;
    while (p + 8 <= len) {
        ULONG cid = wb_be32(d + p), csz = wb_le32(d + p + 4); p += 8;
        if (p + csz > len) csz = len - p;
        if (cid == MAKE_ID('L','I','S','T') && csz >= 4) {
            ULONG ltype = wb_be32(d + p);
            if (ltype == MAKE_ID('h','d','r','l')) {
                ULONG q = p + 4, qend = p + csz;
                while (q + 8 <= qend) {
                    ULONG sc = wb_be32(d + q), ss = wb_le32(d + q + 4); q += 8;
                    if (q + ss > qend) ss = qend - q;
                    if (sc == MAKE_ID('a','v','i','h') && ss >= 36) {
                        ULONG usec = wb_le32(d + q);
                        if (usec > 0) fps = 1000000U / usec;
                        vw = wb_le32(d + q + 32); vh = wb_le32(d + q + 36);
                    } else if (sc == MAKE_ID('L','I','S','T') && ss >= 4 && wb_be32(d + q) == MAKE_ID('s','t','r','l')) {
                        ULONG r = q + 4, rend = q + ss;
                        in_vid = FALSE; in_aud = FALSE;
                        while (r + 8 <= rend) {
                            ULONG tc = wb_be32(d + r), ts = wb_le32(d + r + 4); r += 8;
                            if (r + ts > rend) ts = rend - r;
                            if (tc == MAKE_ID('s','t','r','h') && ts >= 48) {
                                ULONG st = wb_be32(d + r);
                                in_vid = (st == MAKE_ID('v','i','d','s'));
                                in_aud = (st == MAKE_ID('a','u','d','s'));
                                if (in_vid) {
                                    ULONG scv = wb_le32(d + r + 20), rtv = wb_le32(d + r + 24);
                                    if (scv > 0 && rtv > 0) fps = rtv / scv;
                                }
                            } else if (tc == MAKE_ID('s','t','r','f')) {
                                if (in_vid && ts >= 20) {
                                    vw = wb_le32(d + r + 4); vh = wb_le32(d + r + 8);
                                    vbpp = wb_le16(d + r + 14);
                                    vfcc = wb_be32(d + r + 16);
                                } else if (in_aud && ts >= 16) {
                                    afmt = wb_le16(d + r); ach = wb_le16(d + r + 2);
                                    arate = wb_le32(d + r + 4); ablk = wb_le16(d + r + 12);
                                    abits = wb_le16(d + r + 14);
                                }
                            }
                            r += ts + (ts & 1);
                        }
                    }
                    q += ss + (ss & 1);
                }
            } else if (ltype == MAKE_ID('m','o','v','i')) {
                avi_scan_list(d, p + 4, p + csz, vfcc, vw, vh, vbpp, &abuf, &alen, &acap, out, &used);
            }
        }
        p += csz + (csz & 1);
    }
    if (abuf && alen > 0) {
        if (afmt == 1 && ach > 0) {
            ULONG bps = (abits == 16) ? 2U : 1U, fsz = (ULONG)ach * bps;
            ULONG nf = alen / fsz; if (nf > DT_AUDIO_MAX_FRAMES) nf = DT_AUDIO_MAX_FRAMES;
            UBYTE och = ach >= 2 ? 2 : 1;
            int16_t *pcm = (int16_t *)wb_malloc((size_t)nf * (size_t)och * 2U);
            if (pcm) {
                for (ULONG i = 0; i < nf; i++)
                    for (UBYTE c = 0; c < och; c++)
                        pcm[i*och+c] = (abits == 16) ? (int16_t)wb_le16(abuf + i*fsz + c*2) : (int16_t)(((int)abuf[i*fsz+c] - 128) << 8);
                dt_pcm16_set(out, pcm, nf, arate, och, abits >= 16);
                wb_free(pcm);
                wb_strcpy(out->audio_codec, "PCM");
            }
        } else if (afmt == 0x0011) {
            dt_decode_ima_adpcm_wav(abuf, alen, ach, (UWORD)ablk, arate, out);
            wb_strcpy(out->audio_codec, "IMA-ADPCM");
        } else if (afmt == 0x0055) {
            dt_decode_mp3(abuf, alen, out);
        } else if (afmt == 0x0050) {
            dt_decode_mp2(abuf, alen, out);
        }
        wb_free(abuf);
    }
    if (out->anim_count == 0) return -1;
    out->orig_w = vw ? vw : out->pic_w;
    out->orig_h = vh ? vh : out->pic_h;
    out->anim_fps = fps ? fps : 15U;
    out->duration_ms = (ULONG)(((uint64_t)out->anim_count * 1000ULL) / (uint64_t)out->anim_fps);
    if (!out->video_codec[0]) {
        if (vfcc == MAKE_ID('M','J','P','G') || vfcc == MAKE_ID('m','j','p','g')) wb_strcpy(out->video_codec, "MJPG");
        else if (vfcc == 0) wb_strcpy(out->video_codec, "RGB");
        else wb_strcpy(out->video_codec, "AVI");
    }
    out->dt_GroupID = GID_MOVIE;
    return 0;
}

/* ==================== 4. ISO BMFF MP4 / MOV / M4V / M4A Container Decoder ==================== */
typedef struct mp4_trak {
    ULONG handler; /* 'vide' / 'soun' */
    ULONG codec;   /* 'avc1' / 'mp4a' / 'jpeg' / 'png ' / 'sowt' / 'twos' ... */
    ULONG timescale, duration;
    ULONG w, h;
    ULONG arate; UWORD ach, abits;
    int nal_len_sz;
    const UBYTE *sps, *pps; ULONG sps_len, pps_len;
    const UBYTE *stsz, *stco, *stsc, *stts;
    ULONG stsz_const, stsz_cnt, stco_cnt, stsc_cnt, stts_cnt;
    BOOL co64;
    UBYTE esds_oti;
} mp4_trak_t;

static void mp4_parse_stbl(const UBYTE *d, ULONG p, ULONG end, mp4_trak_t *tr) {
    while (p + 8 <= end) {
        ULONG sz = wb_be32(d + p), tp = wb_be32(d + p + 4);
        ULONG hdr = 8;
        if (sz == 1 && p + 16 <= end) { sz = (ULONG)wb_be32(d + p + 12); hdr = 16; }
        if (sz < hdr || p + sz > end) break;
        const UBYTE *b = d + p + hdr; ULONG bl = sz - hdr;
        if (tp == MAKE_ID('s','t','s','d') && bl >= 16) {
            ULONG esz = wb_be32(b + 8);
            tr->codec = wb_be32(b + 12);
            if (tr->handler == MAKE_ID('v','i','d','e') && esz >= 86 && 8 + esz <= bl) {
                tr->w = wb_be16(b + 40); tr->h = wb_be16(b + 42);
                ULONG sp = 8 + 86;
                while (sp + 8 <= 8 + esz) {
                    ULONG csz = wb_be32(b + sp), ctp = wb_be32(b + sp + 4);
                    if (csz < 8 || sp + csz > 8 + esz) break;
                    if (ctp == MAKE_ID('a','v','c','C') && csz >= 15) {
                        const UBYTE *ac = b + sp + 8;
                        tr->nal_len_sz = (ac[4] & 3) + 1;
                        int nsps = ac[5] & 31; ULONG ap = 6;
                        if (nsps > 0 && ap + 2 <= csz - 8) {
                            tr->sps_len = wb_be16(ac + ap); ap += 2;
                            if (ap + tr->sps_len <= csz - 8) { tr->sps = ac + ap; ap += tr->sps_len; }
                            if (ap < csz - 8) {
                                int npps = ac[ap++];
                                if (npps > 0 && ap + 2 <= csz - 8) {
                                    tr->pps_len = wb_be16(ac + ap); ap += 2;
                                    if (ap + tr->pps_len <= csz - 8) tr->pps = ac + ap;
                                }
                            }
                        }
                    }
                    sp += csz;
                }
            } else if (tr->handler == MAKE_ID('s','o','u','n') && esz >= 36 && 8 + esz <= bl) {
                tr->ach = wb_be16(b + 32); tr->abits = wb_be16(b + 34);
                tr->arate = wb_be32(b + 40) >> 16;
                for (ULONG sp = 44; sp + 12 < 8 + esz; sp++) {
                    if (b[sp] == 'e' && b[sp+1] == 's' && b[sp+2] == 'd' && b[sp+3] == 's') {
                        /* Locate DecoderConfigDescriptor tag 0x04 -> objectTypeIndication */
                        for (ULONG k = sp + 8; k + 4 < 8 + esz && k < sp + 64; k++) {
                            if (b[k] == 0x04) {
                                ULONG kk = k + 1;
                                while (kk < 8 + esz && (b[kk] & 0x80U)) kk++;
                                if (kk + 1 < 8 + esz) tr->esds_oti = b[kk + 1];
                                break;
                            }
                        }
                        break;
                    }
                }
            }
        } else if (tp == MAKE_ID('s','t','s','z') && bl >= 12) {
            tr->stsz_const = wb_be32(b + 4); tr->stsz_cnt = wb_be32(b + 8);
            tr->stsz = b + 12;
        } else if (tp == MAKE_ID('s','t','c','o') && bl >= 8) {
            tr->co64 = FALSE; tr->stco_cnt = wb_be32(b + 4); tr->stco = b + 8;
        } else if (tp == MAKE_ID('c','o','6','4') && bl >= 8) {
            tr->co64 = TRUE; tr->stco_cnt = wb_be32(b + 4); tr->stco = b + 8;
        } else if (tp == MAKE_ID('s','t','s','c') && bl >= 8) {
            tr->stsc_cnt = wb_be32(b + 4); tr->stsc = b + 8;
        } else if (tp == MAKE_ID('s','t','t','s') && bl >= 8) {
            tr->stts_cnt = wb_be32(b + 4); tr->stts = b + 8;
        }
        p += sz;
    }
}

static void mp4_walk(const UBYTE *d, ULONG p, ULONG end, mp4_trak_t *traks, int *ntrak, int cur_t) {
    while (p + 8 <= end) {
        ULONG sz = wb_be32(d + p), tp = wb_be32(d + p + 4);
        ULONG hdr = 8;
        if (sz == 1 && p + 16 <= end) { sz = (ULONG)wb_be32(d + p + 12); hdr = 16; }
        else if (sz == 0) sz = end - p;
        if (sz < hdr || p + sz > end) break;
        const UBYTE *b = d + p + hdr; ULONG bl = sz - hdr;
        if (tp == MAKE_ID('m','o','o','v') || tp == MAKE_ID('m','d','i','a') || tp == MAKE_ID('m','i','n','f')) {
            mp4_walk(d, p + hdr, p + sz, traks, ntrak, cur_t);
        } else if (tp == MAKE_ID('t','r','a','k') && *ntrak < 4) {
            int ti = (*ntrak)++;
            wb_memset(&traks[ti], 0, sizeof(mp4_trak_t));
            mp4_walk(d, p + hdr, p + sz, traks, ntrak, ti);
        } else if (tp == MAKE_ID('m','d','h','d') && cur_t >= 0 && bl >= 20) {
            if (b[0] == 1 && bl >= 28) { traks[cur_t].timescale = wb_be32(b + 20); traks[cur_t].duration = wb_be32(b + 28); }
            else { traks[cur_t].timescale = wb_be32(b + 12); traks[cur_t].duration = wb_be32(b + 16); }
        } else if (tp == MAKE_ID('h','d','l','r') && cur_t >= 0 && bl >= 12) {
            traks[cur_t].handler = wb_be32(b + 8);
        } else if (tp == MAKE_ID('s','t','b','l') && cur_t >= 0) {
            mp4_parse_stbl(d, p + hdr, p + sz, &traks[cur_t]);
        }
        p += sz;
    }
}

static int mp4_read_samples(const UBYTE *d, ULONG len, const mp4_trak_t *tr, int max_s,
                            UBYTE **out_buf, ULONG *out_len, ULONG *s_offs, ULONG *s_lens, int *got_s) {
    ULONG sc_idx = 0, next_chunk = 0, sample_idx = 0, total = tr->stsz_cnt;
    if (max_s > 0 && (ULONG)max_s < total) total = (ULONG)max_s;
    ULONG bcap = 0; *out_len = 0; *got_s = 0;
    for (ULONG ch = 0; ch < tr->stco_cnt && sample_idx < total; ch++) {
        if (tr->stsc && tr->stsc_cnt > 0) {
            while (sc_idx + 1 < tr->stsc_cnt) {
                ULONG fc_next = wb_be32(tr->stsc + (sc_idx + 1) * 12) - 1U;
                if (ch >= fc_next) sc_idx++; else break;
            }
            next_chunk = wb_be32(tr->stsc + sc_idx * 12 + 4);
        } else next_chunk = 1;
        ULONG off = tr->co64 ? wb_be32(tr->stco + ch * 8 + 4) : wb_be32(tr->stco + ch * 4);
        for (ULONG k = 0; k < next_chunk && sample_idx < total; k++, sample_idx++) {
            ULONG ssz = tr->stsz_const ? tr->stsz_const : wb_be32(tr->stsz + sample_idx * 4);
            if (off + ssz > len) return 0;
            if (s_offs) s_offs[*got_s] = *out_len;
            if (s_lens) s_lens[*got_s] = ssz;
            if (buf_push(out_buf, out_len, &bcap, d + off, ssz) != 0) return -1;
            off += ssz;
            (*got_s)++;
        }
    }
    return 0;
}

int dt_decode_mp4(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 16) return -1;
    mp4_trak_t traks[4]; int ntrak = 0;
    mp4_walk(d, 0, len, traks, &ntrak, -1);
    if (ntrak == 0) return -1;
    ULONG used = 0;

    for (int t = 0; t < ntrak; t++) {
        const mp4_trak_t *tr = &traks[t];
        if (tr->handler == MAKE_ID('v','i','d','e') && out->anim_count == 0) {
            if (tr->stts && tr->stts_cnt > 0 && tr->timescale > 0) {
                ULONG sd = wb_be32(tr->stts + 4);
                if (sd > 0) out->anim_fps = tr->timescale / sd;
            }
            if (!out->anim_fps) out->anim_fps = 15U;
            if (tr->codec == MAKE_ID('a','v','c','1') || tr->codec == MAKE_ID('a','v','c','3')) {
                UBYTE *vb = NULL; ULONG vlen = 0; int gs = 0;
                mp4_read_samples(d, len, tr, DT_ANIM_MAX_FRAMES, &vb, &vlen, NULL, NULL, &gs);
                if (vb && vlen > 0) {
                    h264_decode_annexb_or_avcc(tr->sps, tr->sps_len, tr->pps, tr->pps_len,
                                               vb, vlen, tr->nal_len_sz ? tr->nal_len_sz : 4,
                                               DT_ANIM_MAX_FRAMES, out, &used);
                }
                if (vb) wb_free(vb);
            } else if (tr->codec == MAKE_ID('j','p','e','g') || tr->codec == MAKE_ID('m','j','p','a') ||
                       tr->codec == MAKE_ID('p','n','g',' ')) {
                ULONG offs[DT_ANIM_MAX_FRAMES], lens[DT_ANIM_MAX_FRAMES];
                UBYTE *vb = NULL; ULONG vlen = 0; int gs = 0;
                mp4_read_samples(d, len, tr, DT_ANIM_MAX_FRAMES, &vb, &vlen, offs, lens, &gs);
                if (vb) {
                    for (int i = 0; i < gs; i++) {
                        dt_object_t tmp; wb_memset(&tmp, 0, sizeof(tmp));
                        int rc = (tr->codec == MAKE_ID('p','n','g',' '))
                                 ? dt_decode_png(vb + offs[i], lens[i], &tmp)
                                 : dt_decode_jpeg_opts(vb + offs[i], lens[i], &tmp, TRUE);
                        if (rc == 0 && tmp.pic_argb) {
                            ULONG *fit = tmp.pic_argb, fw = tmp.pic_w, fh = tmp.pic_h;
                            if (fw > 320U || fh > 240U) {
                                dt_scale_argb_fit(tmp.pic_argb, fw, fh, 320U, 240U, &fit, &fw, &fh);
                                wb_free(tmp.pic_argb);
                            }
                            if (fit) dt_push_video_frame(out, fit, fw, fh, &used);
                        }
                    }
                    wb_free(vb);
                    wb_strcpy(out->video_codec, (tr->codec == MAKE_ID('p','n','g',' ')) ? "PNG" : "MJPG");
                    out->orig_w = tr->w ? tr->w : out->pic_w;
                    out->orig_h = tr->h ? tr->h : out->pic_h;
                }
            }
            if (tr->timescale > 0 && tr->duration > 0)
                out->duration_ms = (ULONG)(((uint64_t)tr->duration * 1000ULL) / (uint64_t)tr->timescale);
        } else if (tr->handler == MAKE_ID('s','o','u','n') && !out->pcm_samples) {
            UBYTE *ab = NULL; ULONG alen = 0; int gs = 0;
            mp4_read_samples(d, len, tr, 0, &ab, &alen, NULL, NULL, &gs);
            if (ab && alen > 0) {
                if (tr->codec == MAKE_ID('m','p','4','a') || tr->codec == MAKE_ID('.','m','p','3') ||
                    tr->esds_oti == 0x6B || tr->esds_oti == 0x69) {
                    if (dt_decode_mp3(ab, alen, out) != 0) dt_decode_mp2(ab, alen, out);
                } else if (tr->codec == MAKE_ID('s','o','w','t') || tr->codec == MAKE_ID('t','w','o','s')) {
                    UBYTE och = tr->ach >= 2 ? 2 : 1;
                    ULONG fsz = (ULONG)och * 2U, nf = alen / fsz;
                    if (nf > DT_AUDIO_MAX_FRAMES) nf = DT_AUDIO_MAX_FRAMES;
                    int16_t *pcm = (int16_t *)wb_malloc((size_t)nf * (size_t)och * 2U);
                    if (pcm) {
                        for (ULONG i = 0; i < nf * och; i++)
                            pcm[i] = (tr->codec == MAKE_ID('s','o','w','t')) ? (int16_t)wb_le16(ab + i * 2) : (int16_t)wb_be16(ab + i * 2);
                        dt_pcm16_set(out, pcm, nf, tr->arate ? tr->arate : 44100U, och, TRUE);
                        wb_free(pcm);
                        wb_strcpy(out->audio_codec, "PCM");
                    }
                }
                wb_free(ab);
            }
        }
    }
    if (out->anim_count == 0 && !out->pcm_samples) return -1;
    out->dt_GroupID = (out->anim_count > 0) ? GID_MOVIE : GID_SOUND;
    return 0;
}
