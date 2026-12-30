#include "wb_port.h"
#include "datatypes/datatypes.h"

/* Clean-room audio decoders (zero <math.h> / zero -lm / zero static large .bss):
 *   - IMA ADPCM WAV decoder (mono & stereo)
 *   - FLAC lossless decoder (STREAMINFO, VORBIS_COMMENT, CONSTANT/VERBATIM/FIXED/LPC, Rice/Rice2)
 *   - MPEG-1/2 Layer II (MP2) decoder (32-band PQMF synthesis)
 *   - MPEG-1/2/2.5 Layer III (MP3) decoder (ID3v2/v1, Xing/VBRI skip, bit reservoir,
 *     Annex B Huffman, MS/IS stereo, 36/12-pt IMDCT, alias reduction, 32-band PQMF) */

#define DT_PI 3.14159265358979323846

/* ==================== Self-Contained Math Helpers (no libm) ==================== */
static double dt_fabs_d(double x) { return x < 0.0 ? -x : x; }

static double dt_sin_d(double x) {
    /* Reduce to [-pi, pi] */
    const double twopi = 2.0 * DT_PI;
    if (x > DT_PI || x < -DT_PI) {
        int32_t k = (int32_t)(x / twopi);
        x -= (double)k * twopi;
        while (x > DT_PI) x -= twopi;
        while (x < -DT_PI) x += twopi;
    }
    /* Reduce to [-pi/2, pi/2] */
    if (x > 0.5 * DT_PI) x = DT_PI - x;
    else if (x < -0.5 * DT_PI) x = -DT_PI - x;
    double x2 = x * x;
    double term = x, sum = x;
    for (int n = 1; n <= 7; n++) {
        term = -term * x2 / (double)((2 * n) * (2 * n + 1));
        sum += term;
    }
    return sum;
}

static double dt_cos_d(double x) {
    return dt_sin_d(x + 0.5 * DT_PI);
}

static double dt_exp2_frac(double f) {
    /* 2^f for f in [-1, 1] using exp(f * ln2) Taylor */
    double u = f * 0.6931471805599453;
    double term = 1.0, sum = 1.0;
    for (int n = 1; n <= 12; n++) {
        term *= u / (double)n;
        sum += term;
    }
    return sum;
}

static double dt_pow2_d(double e) {
    int32_t ei = (int32_t)e;
    double ef = e - (double)ei;
    if (ef < 0.0) { ef += 1.0; ei -= 1; }
    double r = dt_exp2_frac(ef);
    if (ei > 0) {
        while (ei >= 16) { r *= 65536.0; ei -= 16; }
        while (ei-- > 0) r *= 2.0;
    } else if (ei < 0) {
        ei = -ei;
        while (ei >= 16) { r /= 65536.0; ei -= 16; }
        while (ei-- > 0) r *= 0.5;
    }
    return r;
}

static double dt_pow2_quarter(int q) {
    return dt_pow2_d((double)q * 0.25);
}

static double dt_cbrt_d(double x) {
    if (x <= 0.0) return 0.0;
    double g = x > 1.0 ? (x * 0.33 + 1.0) : 0.7;
    /* Better initial guess by halving/doubling exponent */
    double t = x; int sh = 0;
    while (t >= 8.0 && sh < 60) { t *= 0.125; sh++; }
    while (t < 1.0 && sh > -60) { t *= 8.0; sh--; }
    g = 1.0 + (t - 1.0) / 3.0;
    while (sh > 0) { g *= 2.0; sh--; }
    while (sh < 0) { g *= 0.5; sh++; }
    for (int i = 0; i < 6; i++) {
        double g2 = g * g;
        if (g2 > 0.0) g = (2.0 * g + x / g2) / 3.0;
    }
    return g;
}

static inline int16_t clamp_s16(int32_t v) {
    return (int16_t)(v < -32768 ? -32768 : (v > 32767 ? 32767 : v));
}

/* ==================== 1. IMA ADPCM WAV Decoder ==================== */
static const int16_t g_ima_step[89] = {
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,
    130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,
    1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,
    5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,
    27086,29794,32767
};
static const int8_t g_ima_idx_tab[16] = { -1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8 };

static int16_t ima_step_nib(UBYTE nib, int32_t *pred, int *step_idx) {
    int step = g_ima_step[*step_idx];
    int diff = step >> 3;
    if (nib & 1) diff += step >> 2;
    if (nib & 2) diff += step >> 1;
    if (nib & 4) diff += step;
    if (nib & 8) *pred -= diff;
    else         *pred += diff;
    if (*pred < -32768) *pred = -32768;
    if (*pred >  32767) *pred =  32767;
    *step_idx += g_ima_idx_tab[nib & 15];
    if (*step_idx < 0) *step_idx = 0;
    if (*step_idx > 88) *step_idx = 88;
    return (int16_t)*pred;
}

int dt_decode_ima_adpcm_wav(const UBYTE *src, ULONG slen, UWORD ch, UWORD block_align,
                            ULONG rate, dt_object_t *out) {
    if (!src || !slen || (ch != 1 && ch != 2) || block_align < (UWORD)(ch * 4U)) return -1;
    ULONG nblocks = slen / block_align;
    if (!nblocks) nblocks = 1;
    ULONG est_frames = nblocks * (1U + (ULONG)(block_align - ch * 4U) * 2U / ch);
    if (est_frames > DT_AUDIO_MAX_FRAMES) est_frames = DT_AUDIO_MAX_FRAMES;
    int16_t *pcm = (int16_t *)wb_malloc((size_t)est_frames * (size_t)ch * 2U);
    if (!pcm) return -1;
    ULONG op = 0;
    for (ULONG bi = 0; bi < nblocks && op < est_frames; bi++) {
        const UBYTE *blk = src + bi * block_align;
        ULONG blen = (bi * block_align + block_align <= slen) ? block_align : (slen - bi * block_align);
        if (blen < (ULONG)ch * 4U) break;
        int32_t pred[2] = {0, 0}; int sidx[2] = {0, 0};
        for (UWORD c = 0; c < ch; c++) {
            pred[c] = (int16_t)wb_le16(blk + c * 4U);
            sidx[c] = blk[c * 4U + 2U];
            if (sidx[c] > 88) sidx[c] = 88;
            pcm[op * ch + c] = (int16_t)pred[c];
        }
        op++;
        ULONG p = (ULONG)ch * 4U;
        if (ch == 1) {
            while (p < blen && op < est_frames) {
                UBYTE b = blk[p++];
                pcm[op++] = ima_step_nib(b & 0x0FU, &pred[0], &sidx[0]);
                if (op < est_frames) pcm[op++] = ima_step_nib(b >> 4, &pred[0], &sidx[0]);
            }
        } else {
            while (p + 8 <= blen && op < est_frames) {
                for (int i = 0; i < 4 && op + 1 < est_frames; i++) {
                    UBYTE bl = blk[p + i], br = blk[p + 4 + i];
                    pcm[op * 2]     = ima_step_nib(bl & 0x0FU, &pred[0], &sidx[0]);
                    pcm[op * 2 + 1] = ima_step_nib(br & 0x0FU, &pred[1], &sidx[1]);
                    op++;
                    if (op < est_frames) {
                        pcm[op * 2]     = ima_step_nib(bl >> 4, &pred[0], &sidx[0]);
                        pcm[op * 2 + 1] = ima_step_nib(br >> 4, &pred[1], &sidx[1]);
                        op++;
                    }
                }
                p += 8;
            }
        }
    }
    dt_pcm16_set(out, pcm, op, rate ? rate : 22050U, (UBYTE)ch, TRUE);
    wb_free(pcm);
    return (op > 0) ? 0 : -1;
}

/* ==================== 2. Clean-Room FLAC Lossless Decoder ==================== */
typedef struct fbr { const UBYTE *d; ULONG len, pos; uint64_t buf; int cnt; } fbr_t;
static ULONG fbr_bits(fbr_t *r, int n) {
    if (n <= 0) return 0;
    while (r->cnt < n) {
        uint64_t b = (r->pos < r->len) ? r->d[r->pos++] : 0;
        r->buf = (r->buf << 8) | b;
        r->cnt += 8;
    }
    r->cnt -= n;
    ULONG v = (ULONG)((r->buf >> r->cnt) & ((n >= 32) ? 0xFFFFFFFFULL : ((1ULL << n) - 1ULL)));
    return v;
}
static int32_t fbr_sbits(fbr_t *r, int n) {
    ULONG v = fbr_bits(r, n);
    if (n <= 0 || n >= 32) return (int32_t)v;
    if (v & (1U << (n - 1))) v |= (~0U) << n;
    return (int32_t)v;
}
static ULONG fbr_unary(fbr_t *r) {
    ULONG q = 0;
    while (r->pos < r->len || r->cnt > 0) {
        if (fbr_bits(r, 1)) return q;
        q++;
        if (q > 100000U) return 0;
    }
    return q;
}
static void fbr_align(fbr_t *r) { r->cnt &= ~7; }

static void parse_vorbis_comment(const UBYTE *p, ULONG sz, dt_object_t *out) {
    if (sz < 8) return;
    ULONG pos = 0;
    ULONG vlen = wb_le32(p + pos); pos += 4;
    if (pos + vlen + 4 > sz) return;
    pos += vlen;
    ULONG cnt = wb_le32(p + pos); pos += 4;
    for (ULONG i = 0; i < cnt && pos + 4 <= sz; i++) {
        ULONG clen = wb_le32(p + pos); pos += 4;
        if (pos + clen > sz) break;
        const char *s = (const char *)(p + pos);
        if (clen > 6 && wb_strnicmp(s, "TITLE=", 6) == 0) {
            ULONG n = clen - 6; if (n > 63) n = 63;
            wb_memcpy(out->meta_title, s + 6, n); out->meta_title[n] = 0;
        } else if (clen > 7 && wb_strnicmp(s, "ARTIST=", 7) == 0) {
            ULONG n = clen - 7; if (n > 63) n = 63;
            wb_memcpy(out->meta_artist, s + 7, n); out->meta_artist[n] = 0;
        } else if (clen > 6 && wb_strnicmp(s, "ALBUM=", 6) == 0) {
            ULONG n = clen - 6; if (n > 63) n = 63;
            wb_memcpy(out->meta_album, s + 6, n); out->meta_album[n] = 0;
        }
        pos += clen;
    }
}

static int flac_decode_residual(fbr_t *r, int32_t *res, int n, int order) {
    int method = (int)fbr_bits(r, 2);
    if (method > 1) return -1;
    int porder = (int)fbr_bits(r, 4);
    int nparts = 1 << porder;
    int psize = n >> porder;
    int k_bits = (method == 0) ? 4 : 5;
    int esc_k = (1 << k_bits) - 1;
    int idx = order;
    for (int pt = 0; pt < nparts; pt++) {
        int k = (int)fbr_bits(r, k_bits);
        int cnt = (pt == 0) ? (psize - order) : psize;
        if (k == esc_k) {
            int rbps = (int)fbr_bits(r, 5);
            for (int i = 0; i < cnt && idx < n; i++) res[idx++] = fbr_sbits(r, rbps);
        } else {
            for (int i = 0; i < cnt && idx < n; i++) {
                ULONG q = fbr_unary(r);
                ULONG rem = fbr_bits(r, k);
                ULONG u = (q << k) | rem;
                res[idx++] = (int32_t)((u >> 1) ^ (-(int32_t)(u & 1U)));
            }
        }
    }
    return 0;
}

static int flac_decode_subframe(fbr_t *r, int32_t *dst, int bs, int bps) {
    if (fbr_bits(r, 1) != 0) return -1;
    int stype = (int)fbr_bits(r, 6);
    int wasted = 0;
    if (fbr_bits(r, 1)) { wasted = (int)fbr_unary(r) + 1; bps -= wasted; }
    if (stype == 0) {
        int32_t v = fbr_sbits(r, bps);
        for (int i = 0; i < bs; i++) dst[i] = v;
    } else if (stype == 1) {
        for (int i = 0; i < bs; i++) dst[i] = fbr_sbits(r, bps);
    } else if (stype >= 8 && stype <= 12) {
        int order = stype - 8;
        for (int i = 0; i < order; i++) dst[i] = fbr_sbits(r, bps);
        if (flac_decode_residual(r, dst, bs, order) != 0) return -1;
        for (int i = order; i < bs; i++) {
            int64_t pred = 0;
            if (order == 1) pred = dst[i - 1];
            else if (order == 2) pred = 2LL * dst[i - 1] - dst[i - 2];
            else if (order == 3) pred = 3LL * dst[i - 1] - 3LL * dst[i - 2] + dst[i - 3];
            else if (order == 4) pred = 4LL * dst[i - 1] - 6LL * dst[i - 2] + 4LL * dst[i - 3] - dst[i - 4];
            dst[i] = (int32_t)((int64_t)dst[i] + pred);
        }
    } else if (stype >= 32 && stype <= 63) {
        int order = stype - 31;
        for (int i = 0; i < order; i++) dst[i] = fbr_sbits(r, bps);
        int qlp_prec = (int)fbr_bits(r, 4) + 1;
        int qlp_shift = fbr_sbits(r, 5);
        int32_t coefs[32];
        for (int i = 0; i < order; i++) coefs[i] = fbr_sbits(r, qlp_prec);
        if (flac_decode_residual(r, dst, bs, order) != 0) return -1;
        for (int i = order; i < bs; i++) {
            int64_t sum = 0;
            for (int j = 0; j < order; j++) sum += (int64_t)coefs[j] * (int64_t)dst[i - 1 - j];
            if (qlp_shift >= 0) dst[i] += (int32_t)(sum >> qlp_shift);
            else dst[i] += (int32_t)(sum << (-qlp_shift));
        }
    } else return -1;
    if (wasted > 0) for (int i = 0; i < bs; i++) dst[i] <<= wasted;
    return 0;
}

int dt_decode_flac(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 42 || wb_memcmp(d, "fLaC", 4) != 0) return -1;
    ULONG p = 4, rate = 44100, max_bs = 4096U; UBYTE ch = 2, bps = 16;
    uint64_t total_samples = 0;
    BOOL last = FALSE;
    while (!last && p + 4 <= len) {
        UBYTE hdr = d[p];
        last = (hdr & 0x80U) != 0;
        UBYTE btype = hdr & 0x7FU;
        ULONG bsz = ((ULONG)d[p + 1] << 16) | ((ULONG)d[p + 2] << 8) | d[p + 3];
        p += 4;
        if (p + bsz > len) return -1;
        if (btype == 0 && bsz >= 18) {
            ULONG hdr_max_bs = ((ULONG)d[p + 2] << 8) | d[p + 3];
            if (hdr_max_bs > max_bs) max_bs = hdr_max_bs;
            if (max_bs > 65536U) max_bs = 65536U;
            rate = ((ULONG)d[p + 10] << 12) | ((ULONG)d[p + 11] << 4) | (d[p + 12] >> 4);
            ch = (UBYTE)(((d[p + 12] >> 1) & 7U) + 1U);
            bps = (UBYTE)((((d[p + 12] & 1U) << 4) | (d[p + 13] >> 4)) + 1U);
            total_samples = ((uint64_t)(d[p + 13] & 0x0FU) << 32) | (uint64_t)wb_be32(d + p + 14);
        } else if (btype == 4) {
            parse_vorbis_comment(d + p, bsz, out);
        }
        p += bsz;
    }
    if (!rate) rate = 44100;
    UBYTE och = (ch >= 2) ? 2 : 1;
    ULONG max_out = (total_samples > 0 && total_samples < DT_AUDIO_MAX_FRAMES) ? (ULONG)total_samples : DT_AUDIO_MAX_FRAMES;
    int16_t *pcm = (int16_t *)wb_malloc((size_t)max_out * (size_t)och * 2U);
    int32_t *sub_buf = (int32_t *)wb_malloc((size_t)max_bs * 2U * sizeof(int32_t));
    if (!pcm || !sub_buf) { if (pcm) wb_free(pcm); if (sub_buf) wb_free(sub_buf); return -1; }
    int32_t *sub0 = sub_buf, *sub1 = sub_buf + max_bs;
    fbr_t br = { d, len, p, 0, 0 };
    ULONG op = 0;

    while (br.pos + 4 < len && op < max_out) {
        ULONG sync = fbr_bits(&br, 14);
        if (sync != 0x3FFE) break;
        fbr_bits(&br, 1); /* reserved */
        fbr_bits(&br, 1); /* blocking strategy */
        int bsc = (int)fbr_bits(&br, 4);
        int src = (int)fbr_bits(&br, 4);
        int chc = (int)fbr_bits(&br, 4);
        int bpsc = (int)fbr_bits(&br, 3);
        fbr_bits(&br, 1); /* reserved */
        /* Skip UTF-8 coded frame/sample number */
        ULONG u0 = fbr_bits(&br, 8);
        int extra_u = 0;
        if ((u0 & 0xFEU) == 0xFCU) extra_u = 5;
        else if ((u0 & 0xFCU) == 0xF8U) extra_u = 4;
        else if ((u0 & 0xF8U) == 0xF0U) extra_u = 3;
        else if ((u0 & 0xF0U) == 0xE0U) extra_u = 2;
        else if ((u0 & 0xE0U) == 0xC0U) extra_u = 1;
        else if ((u0 & 0x80U) == 0x80U) extra_u = 6;
        for (int i = 0; i < extra_u; i++) fbr_bits(&br, 8);

        static const int bs_lut[16] = {0,192,576,1152,2304,4608,0,0,256,512,1024,2048,4096,8192,16384,32768};
        static const ULONG sr_lut[16] = {0,88200,176400,192000,8000,16000,22050,24000,32000,44100,48000,96000,0,0,0,0};
        static const int bps_lut[8] = {0,8,12,0,16,20,24,0};
        int bs = bs_lut[bsc];
        if (bsc == 6) bs = (int)fbr_bits(&br, 8) + 1;
        else if (bsc == 7) bs = (int)fbr_bits(&br, 16) + 1;
        ULONG fr = (src == 0) ? rate : sr_lut[src];
        if (src == 12) fr = fbr_bits(&br, 8) * 1000U;
        else if (src == 13) fr = fbr_bits(&br, 16);
        else if (src == 14) fr = fbr_bits(&br, 16) * 10U;
        if (fr) rate = fr;
        int fbps = (bpsc == 0) ? (int)bps : bps_lut[bpsc];
        fbr_bits(&br, 8); /* CRC-8 */
        int fch = (chc < 8) ? (chc + 1) : 2;
        if (bs <= 0 || bs > (int)max_bs || fbps <= 0) break;

        for (int c = 0; c < fch; c++) {
            int cbps = fbps;
            if ((chc == 8 && c == 1) || (chc == 9 && c == 0) || (chc == 10 && c == 1)) cbps++;
            int32_t *dst = (c == 0) ? sub0 : sub1;
            if (flac_decode_subframe(&br, dst, bs, cbps) != 0) goto done;
        }
        if (chc == 8) { for (int i = 0; i < bs; i++) sub1[i] = sub0[i] - sub1[i]; }
        else if (chc == 9) { for (int i = 0; i < bs; i++) sub0[i] = sub0[i] + sub1[i]; }
        else if (chc == 10) {
            for (int i = 0; i < bs; i++) {
                int32_t mid = sub0[i], side = sub1[i];
                mid = (mid << 1) | (side & 1);
                sub0[i] = (mid + side) >> 1;
                sub1[i] = (mid - side) >> 1;
            }
        }
        fbr_align(&br);
        fbr_bits(&br, 16); /* CRC-16 */
        int sh = fbps - 16;
        for (int i = 0; i < bs && op < max_out; i++) {
            int32_t l = (sh > 0) ? (sub0[i] >> sh) : (sub0[i] << (-sh));
            int32_t rr = (fch >= 2) ? ((sh > 0) ? (sub1[i] >> sh) : (sub1[i] << (-sh))) : l;
            if (och == 2) { pcm[op * 2] = clamp_s16(l); pcm[op * 2 + 1] = clamp_s16(rr); }
            else pcm[op] = clamp_s16(l);
            op++;
        }
    }
done:
    wb_free(sub_buf);
    if (op == 0) { wb_free(pcm); return -1; }
    dt_pcm16_set(out, pcm, op, rate, och, TRUE);
    wb_free(pcm);
    if (total_samples > 0 && rate > 0)
        out->duration_ms = (ULONG)((total_samples * 1000ULL) / (uint64_t)rate);
    wb_strcpy(out->audio_codec, "FLAC");
    out->dt_GroupID = GID_SOUND;
    return 0;
}

/* ==================== 3. Shared MPEG 32-Band Polyphase Synthesis Filterbank ==================== */
typedef struct mpeg_pqmf {
    double v[2][1024];
    double win[512];
    double cos64[64][32]; /* M[i][k] = cos((16+i)*(2*k+1)*pi/64) */
    int init;
} mpeg_pqmf_t;

static void pqmf_init(mpeg_pqmf_t *p) {
    wb_memset(p->v, 0, sizeof(p->v));
    /* Clean-room Blackman-windowed sinc 512-tap 32-band prototype lowpass (fc = pi/32) */
    for (int i = 0; i < 512; i++) {
        double n = (double)i - 255.5;
        double sinc = (dt_fabs_d(n) < 1e-6) ? 1.0 : (dt_sin_d(DT_PI * n / 32.0) / (DT_PI * n / 32.0));
        double w = 0.42 - 0.5 * dt_cos_d(2.0 * DT_PI * (double)i / 511.0)
                        + 0.08 * dt_cos_d(4.0 * DT_PI * (double)i / 511.0);
        double d = sinc * w;
        /* ISO 11172-3 Figure A.2 alternating 32-tap block sign */
        if ((i >> 5) & 1) d = -d;
        p->win[i] = d * 2.0;
    }
    for (int i = 0; i < 64; i++) {
        for (int k = 0; k < 32; k++) {
            p->cos64[i][k] = dt_cos_d(((double)(16 + i) * (double)(2 * k + 1) * DT_PI) / 64.0);
        }
    }
    p->init = 1;
}

static void pqmf_synth(mpeg_pqmf_t *p, int ch, const double sb[32], int16_t out32[32]) {
    double *v = p->v[ch];
    for (int i = 1023; i >= 64; i--) v[i] = v[i - 64];
    for (int i = 0; i < 64; i++) {
        const double *crow = p->cos64[i];
        double s = 0.0;
        for (int k = 0; k < 32; k++) {
            if (sb[k] != 0.0) s += crow[k] * sb[k];
        }
        v[i] = s;
    }
    double u[512];
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 32; j++) {
            u[i * 64 + j]      = v[i * 128 + j];
            u[i * 64 + 32 + j] = v[i * 128 + 96 + j];
        }
    }
    for (int j = 0; j < 32; j++) {
        double sum = 0.0;
        for (int i = 0; i < 16; i++) {
            sum += u[j + 32 * i] * p->win[j + 32 * i];
        }
        int32_t sample = (int32_t)(sum * 32767.0);
        out32[j] = clamp_s16(sample);
    }
}

/* ==================== Shared MPEG Frame Bit Reader ==================== */
typedef struct mp_br { const UBYTE *d; ULONG len, bitpos; } mp_br_t;
static ULONG mp_bits(mp_br_t *r, int n) {
    ULONG v = 0;
    for (int i = 0; i < n; i++) {
        ULONG byte = r->bitpos >> 3;
        int sh = 7 - (int)(r->bitpos & 7U);
        v = (v << 1) | ((byte < r->len) ? ((r->d[byte] >> sh) & 1U) : 0U);
        r->bitpos++;
    }
    return v;
}

/* MPEG-1/2/2.5 header parse */
typedef struct mpa_hdr {
    int ver; /* 0=2.5, 2=MPEG2, 3=MPEG1 */
    int layer; /* 1=L3, 2=L2, 3=L1 */
    int crc_off;
    int br_kbps;
    int sr;
    int pad;
    int mode; /* 0=stereo, 1=joint, 2=dual, 3=mono */
    int mode_ext;
    int ch;
    int frame_sz;
    int samples;
} mpa_hdr_t;

static int parse_mpa_hdr(const UBYTE *h, mpa_hdr_t *o) {
    if (h[0] != 0xFF || (h[1] & 0xE0U) != 0xE0U) return -1;
    int ver = (h[1] >> 3) & 3;
    int lyr = (h[1] >> 1) & 3;
    if (ver == 1 || lyr == 0) return -1;
    int bri = (h[2] >> 4) & 15;
    int sri = (h[2] >> 2) & 3;
    if (bri == 0 || bri == 15 || sri == 3) return -1;
    static const int br_v1_l2[16] = {0,32,48,56,64,80,96,112,128,160,192,224,256,320,384,0};
    static const int br_v1_l3[16] = {0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0};
    static const int br_v2_l23[16]= {0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0};
    static const int sr_v1[3]  = {44100,48000,32000};
    static const int sr_v2[3]  = {22050,24000,16000};
    static const int sr_v25[3] = {11025,12000,8000};
    o->ver = ver; o->layer = lyr;
    o->crc_off = (h[1] & 1) ? 0 : 2;
    o->pad = (h[2] >> 1) & 1;
    o->mode = (h[3] >> 6) & 3;
    o->mode_ext = (h[3] >> 4) & 3;
    o->ch = (o->mode == 3) ? 1 : 2;
    o->sr = (ver == 3) ? sr_v1[sri] : ((ver == 2) ? sr_v2[sri] : sr_v25[sri]);
    if (lyr == 2) o->br_kbps = (ver == 3) ? br_v1_l2[bri] : br_v2_l23[bri];
    else if (lyr == 1) o->br_kbps = (ver == 3) ? br_v1_l3[bri] : br_v2_l23[bri];
    else return -1;
    if (o->br_kbps <= 0) return -1;
    o->samples = (ver == 3) ? 1152 : 576;
    if (lyr == 2) o->samples = 1152;
    o->frame_sz = ((o->samples / 8) * o->br_kbps * 1000) / o->sr + o->pad;
    return (o->frame_sz >= 16) ? 0 : -1;
}

/* ==================== 4. Clean-Room MPEG-1/2 Layer II (MP2) Decoder ==================== */
static const double g_mp2_sf[64] = {
    2.00000000,1.58740105,1.25992105,1.00000000,0.79370053,0.62996052,0.50000000,0.39685026,
    0.31498026,0.25000000,0.19842513,0.15749013,0.12500000,0.09921257,0.07874507,0.06250000,
    0.04960628,0.03937253,0.03125000,0.02480314,0.01968627,0.01562500,0.01240157,0.00984313,
    0.00781250,0.00620079,0.00492157,0.00390625,0.00310039,0.00246078,0.00195313,0.00155020,
    0.00123039,0.00097656,0.00077510,0.00061520,0.00048828,0.00038755,0.00030760,0.00024414,
    0.00019377,0.00015380,0.00012207,0.00009689,0.00007690,0.00006104,0.00004844,0.00003845,
    0.00003052,0.00002422,0.00001922,0.00001526,0.00001211,0.00000961,0.00000763,0.00000606,
    0.00000481,0.00000381,0.00000303,0.00000240,0.00000191,0.00000151,0.00000120,0.00000000
};

typedef struct mp2_q { UBYTE bits, grouped, steps_minus1; double C, D; } mp2_q_t;
static const mp2_q_t g_mp2_qtab[17] = {
    { 0, 0,  0, 0.0, 0.0 },
    { 5, 1,  3, 1.33333333, -0.50000000 },
    { 7, 1,  5, 1.60000000, -0.50000000 },
    { 3, 0,  7, 1.14285714, -0.25000000 },
    {10, 1,  9, 1.77777778, -0.50000000 },
    { 4, 0, 15, 1.06666667, -0.12500000 },
    { 5, 0, 31, 1.03225806, -0.06250000 },
    { 6, 0, 63, 1.01587302, -0.03125000 },
    { 7, 0,127, 1.00787402, -0.01562500 },
    { 8, 0,255, 1.00392157, -0.00781250 },
    { 9, 0,  0, 1.00195695, -0.00390625 },
    {10, 0,  0, 1.00097752, -0.00195313 },
    {11, 0,  0, 1.00048852, -0.00097656 },
    {12, 0,  0, 1.00024420, -0.00048828 },
    {13, 0,  0, 1.00012209, -0.00024414 },
    {14, 0,  0, 1.00006104, -0.00012207 },
    {16, 0,  0, 1.00001526, -0.00003052 }
};

/* ISO 11172-3 Table B.2a/b bit-allocation helper (returns qtab index 0..16) */
static int mp2_alloc_qidx(int tbl, int sb, int idx) {
    if (idx == 0) return 0;
    if (tbl == 0 || tbl == 1) { /* B.2a (sblimit=27) / B.2b (sblimit=30) */
        if (sb < 3) {
            static const UBYTE r0[15] = {1,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
            return (idx - 1 < 15) ? r0[idx - 1] : 0;
        } else if (sb < 11) {
            static const UBYTE r1[15] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,16};
            return (idx - 1 < 15) ? r1[idx - 1] : 0;
        } else if (sb < 23) {
            static const UBYTE r2[7] = {1,2,3,4,5,6,16};
            return (idx - 1 < 7) ? r2[idx - 1] : 0;
        } else {
            static const UBYTE r3[3] = {1,2,16};
            return (idx - 1 < 3) ? r3[idx - 1] : 0;
        }
    } else { /* B.2c (sblimit=8) / B.2d (sblimit=12) */
        if (sb < 2) {
            static const UBYTE r0[15] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
            return (idx - 1 < 15) ? r0[idx - 1] : 0;
        } else {
            static const UBYTE r1[7] = {1,2,3,4,5,6,7};
            return (idx - 1 < 7) ? r1[idx - 1] : 0;
        }
    }
}

static int mp2_nbal(int tbl, int sb) {
    if (tbl == 0 || tbl == 1) return (sb < 11) ? 4 : ((sb < 23) ? 3 : 2);
    return (sb < 2) ? 4 : 3;
}

int dt_decode_mp2(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 32) return -1;
    mpeg_pqmf_t *pqmf = (mpeg_pqmf_t *)wb_zalloc(sizeof(mpeg_pqmf_t));
    int16_t *pcm = (int16_t *)wb_malloc((size_t)DT_AUDIO_MAX_FRAMES * 2U * 2U);
    if (!pqmf || !pcm) { if (pqmf) wb_free(pqmf); if (pcm) wb_free(pcm); return -1; }
    pqmf_init(pqmf);

    ULONG p = 0, op = 0, rate = 44100; UBYTE och = 1;
    int decoded_frames = 0;

    while (p + 4 <= len && op + 1152U <= DT_AUDIO_MAX_FRAMES) {
        if (d[p] != 0xFF || (d[p + 1] & 0xE0U) != 0xE0U) { p++; continue; }
        mpa_hdr_t hdr;
        if (parse_mpa_hdr(d + p, &hdr) != 0 || hdr.layer != 2 || p + (ULONG)hdr.frame_sz > len) { p++; continue; }
        if (decoded_frames == 0) { rate = (ULONG)hdr.sr; och = (UBYTE)hdr.ch; }
        int br_per_ch = hdr.br_kbps / hdr.ch;
        int tbl = 0, sblimit = 27;
        if (hdr.ver == 3) {
            if (hdr.sr == 48000 && br_per_ch >= 56) { tbl = 0; sblimit = 27; }
            else if (br_per_ch >= 56 && br_per_ch <= 192) { tbl = 1; sblimit = 30; }
            else if (br_per_ch <= 48 && hdr.sr != 32000) { tbl = 2; sblimit = 8; }
            else { tbl = 3; sblimit = 12; }
        } else { tbl = 3; sblimit = 12; }

        int bound = (hdr.mode == 1) ? ((hdr.mode_ext + 1) * 4) : sblimit;
        if (bound > sblimit) bound = sblimit;

        mp_br_t br = { d + p + 4 + hdr.crc_off, (ULONG)(hdr.frame_sz - 4 - hdr.crc_off), 0 };
        UBYTE alloc[2][32], scfsi[2][32], sf[2][32][3];
        wb_memset(alloc, 0, sizeof(alloc));
        wb_memset(scfsi, 0, sizeof(scfsi));
        wb_memset(sf, 0, sizeof(sf));

        for (int sb = 0; sb < bound; sb++) {
            int nb = mp2_nbal(tbl, sb);
            for (int c = 0; c < hdr.ch; c++) alloc[c][sb] = (UBYTE)mp_bits(&br, nb);
        }
        for (int sb = bound; sb < sblimit; sb++) {
            int nb = mp2_nbal(tbl, sb);
            UBYTE a = (UBYTE)mp_bits(&br, nb);
            alloc[0][sb] = alloc[1][sb] = a;
        }
        for (int sb = 0; sb < sblimit; sb++)
            for (int c = 0; c < hdr.ch; c++)
                if (alloc[c][sb]) scfsi[c][sb] = (UBYTE)mp_bits(&br, 2);
        for (int sb = 0; sb < sblimit; sb++) {
            for (int c = 0; c < hdr.ch; c++) {
                if (!alloc[c][sb]) continue;
                int s = scfsi[c][sb];
                if (s == 0) { sf[c][sb][0] = (UBYTE)mp_bits(&br, 6); sf[c][sb][1] = (UBYTE)mp_bits(&br, 6); sf[c][sb][2] = (UBYTE)mp_bits(&br, 6); }
                else if (s == 1) { sf[c][sb][0] = sf[c][sb][1] = (UBYTE)mp_bits(&br, 6); sf[c][sb][2] = (UBYTE)mp_bits(&br, 6); }
                else if (s == 2) { sf[c][sb][0] = sf[c][sb][1] = sf[c][sb][2] = (UBYTE)mp_bits(&br, 6); }
                else { sf[c][sb][0] = (UBYTE)mp_bits(&br, 6); sf[c][sb][1] = sf[c][sb][2] = (UBYTE)mp_bits(&br, 6); }
            }
        }

        double samp[2][3][32];
        for (int gr = 0; gr < 12; gr++) {
            wb_memset(samp, 0, sizeof(samp));
            int sfi = gr >> 2;
            for (int sb = 0; sb < bound; sb++) {
                for (int c = 0; c < hdr.ch; c++) {
                    if (!alloc[c][sb]) continue;
                    const mp2_q_t *q = &g_mp2_qtab[mp2_alloc_qidx(tbl, sb, alloc[c][sb])];
                    if (q->bits == 0) continue;
                    ULONG v = mp_bits(&br, q->bits);
                    double s0, s1, s2;
                    if (q->grouped) {
                        ULONG nlev = (ULONG)q->steps_minus1;
                        ULONG c0 = v % nlev; v /= nlev;
                        ULONG c1 = v % nlev; v /= nlev;
                        ULONG c2 = v % nlev;
                        s0 = (((double)c0 * 2.0 / (double)nlev) - 1.0) * q->C;
                        s1 = (((double)c1 * 2.0 / (double)nlev) - 1.0) * q->C;
                        s2 = (((double)c2 * 2.0 / (double)nlev) - 1.0) * q->C;
                    } else {
                        ULONG msb = 1U << (q->bits - 1);
                        double dv = (double)msb;
                        double x0 = ((double)(v ^ msb) / dv) - 1.0;
                        ULONG v1 = mp_bits(&br, q->bits), v2 = mp_bits(&br, q->bits);
                        double x1 = ((double)(v1 ^ msb) / dv) - 1.0;
                        double x2 = ((double)(v2 ^ msb) / dv) - 1.0;
                        s0 = (x0 + q->D) * q->C;
                        s1 = (x1 + q->D) * q->C;
                        s2 = (x2 + q->D) * q->C;
                    }
                    double f = g_mp2_sf[sf[c][sb][sfi] & 63];
                    samp[c][0][sb] = s0 * f;
                    samp[c][1][sb] = s1 * f;
                    samp[c][2][sb] = s2 * f;
                }
            }
            for (int sb = bound; sb < sblimit; sb++) {
                if (!alloc[0][sb]) continue;
                const mp2_q_t *q = &g_mp2_qtab[mp2_alloc_qidx(tbl, sb, alloc[0][sb])];
                if (q->bits == 0) continue;
                ULONG v = mp_bits(&br, q->bits);
                double s0, s1, s2;
                if (q->grouped) {
                    ULONG nlev = (ULONG)q->steps_minus1;
                    ULONG c0 = v % nlev; v /= nlev;
                    ULONG c1 = v % nlev; v /= nlev;
                    ULONG c2 = v % nlev;
                    s0 = (((double)c0 * 2.0 / (double)nlev) - 1.0) * q->C;
                    s1 = (((double)c1 * 2.0 / (double)nlev) - 1.0) * q->C;
                    s2 = (((double)c2 * 2.0 / (double)nlev) - 1.0) * q->C;
                } else {
                    ULONG msb = 1U << (q->bits - 1);
                    double dv = (double)msb;
                    s0 = ((((double)(v ^ msb) / dv) - 1.0) + q->D) * q->C;
                    ULONG v1 = mp_bits(&br, q->bits), v2 = mp_bits(&br, q->bits);
                    s1 = ((((double)(v1 ^ msb) / dv) - 1.0) + q->D) * q->C;
                    s2 = ((((double)(v2 ^ msb) / dv) - 1.0) + q->D) * q->C;
                }
                double f0 = g_mp2_sf[sf[0][sb][sfi] & 63];
                double f1 = g_mp2_sf[sf[1][sb][sfi] & 63];
                samp[0][0][sb] = s0 * f0; samp[1][0][sb] = s0 * f1;
                samp[0][1][sb] = s1 * f0; samp[1][1][sb] = s1 * f1;
                samp[0][2][sb] = s2 * f0; samp[1][2][sb] = s2 * f1;
            }
            for (int t = 0; t < 3; t++) {
                int16_t o0[32], o1[32];
                pqmf_synth(pqmf, 0, samp[0][t], o0);
                if (hdr.ch == 2) pqmf_synth(pqmf, 1, samp[1][t], o1);
                for (int i = 0; i < 32; i++) {
                    if (och == 2) {
                        pcm[(op + (ULONG)i) * 2]     = o0[i];
                        pcm[(op + (ULONG)i) * 2 + 1] = (hdr.ch == 2) ? o1[i] : o0[i];
                    } else pcm[op + (ULONG)i] = o0[i];
                }
                op += 32;
            }
        }
        decoded_frames++;
        p += (ULONG)hdr.frame_sz;
    }
    wb_free(pqmf);
    if (decoded_frames == 0 || op == 0) { wb_free(pcm); return -1; }
    dt_pcm16_set(out, pcm, op, rate, och, TRUE);
    wb_free(pcm);
    wb_strcpy(out->audio_codec, "MP2");
    out->dt_GroupID = GID_SOUND;
    return 0;
}

/* ==================== 5. Clean-Room MPEG-1/2/2.5 Layer III (MP3) Decoder ==================== */
static void parse_id3v2(const UBYTE *d, ULONG len, dt_object_t *out, ULONG *skip_out) {
    *skip_out = 0;
    if (len < 10 || wb_memcmp(d, "ID3", 3) != 0) return;
    UBYTE ver = d[3];
    ULONG tag_sz = ((ULONG)(d[6] & 0x7F) << 21) | ((ULONG)(d[7] & 0x7F) << 14) |
                   ((ULONG)(d[8] & 0x7F) << 7) | (ULONG)(d[9] & 0x7F);
    *skip_out = 10U + tag_sz;
    if (*skip_out > len) { *skip_out = len; return; }
    ULONG p = 10, end = 10 + tag_sz;
    while (p + ((ver == 2) ? 6U : 10U) <= end) {
        char fid[5] = {0}; ULONG fsz = 0;
        if (ver == 2) {
            wb_memcpy(fid, d + p, 3);
            fsz = ((ULONG)d[p + 3] << 16) | ((ULONG)d[p + 4] << 8) | d[p + 5];
            p += 6;
        } else {
            wb_memcpy(fid, d + p, 4);
            fsz = (ver == 4)
                ? (((ULONG)(d[p+4]&0x7F)<<21)|((ULONG)(d[p+5]&0x7F)<<14)|((ULONG)(d[p+6]&0x7F)<<7)|d[p+7])
                : wb_be32(d + p + 4);
            p += 10;
        }
        if (fid[0] == 0 || p + fsz > end) break;
        if (fsz > 1) {
            UBYTE enc = d[p];
            char *dst = NULL;
            if (wb_strcmp(fid, "TIT2") == 0 || wb_strcmp(fid, "TT2") == 0) dst = out->meta_title;
            else if (wb_strcmp(fid, "TPE1") == 0 || wb_strcmp(fid, "TP1") == 0) dst = out->meta_artist;
            else if (wb_strcmp(fid, "TALB") == 0 || wb_strcmp(fid, "TAL") == 0) dst = out->meta_album;
            if (dst) {
                ULONG n = 0;
                if (enc == 1 || enc == 2) {
                    ULONG sp = p + 1;
                    if (fsz >= 3 && ((d[sp] == 0xFF && d[sp+1] == 0xFE) || (d[sp] == 0xFE && d[sp+1] == 0xFF))) sp += 2;
                    while (sp + 1 < p + fsz && n < 63) {
                        UWORD ch = (enc == 2) ? wb_be16(d + sp) : wb_le16(d + sp);
                        if (ch == 0) break;
                        dst[n++] = (ch < 128) ? (char)ch : '?';
                        sp += 2;
                    }
                } else {
                    for (ULONG i = 1; i < fsz && n < 63; i++) {
                        if (d[p + i] == 0) break;
                        dst[n++] = (char)d[p + i];
                    }
                }
                dst[n] = 0;
            }
        }
        p += fsz;
    }
}

static void parse_id3v1(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (len < 128 || wb_memcmp(d + len - 128, "TAG", 3) != 0) return;
    const char *t = (const char *)(d + len - 128);
    if (!out->meta_title[0]) { wb_memcpy(out->meta_title, t + 3, 30); out->meta_title[30] = 0; }
    if (!out->meta_artist[0]) { wb_memcpy(out->meta_artist, t + 33, 30); out->meta_artist[30] = 0; }
    if (!out->meta_album[0]) { wb_memcpy(out->meta_album, t + 63, 30); out->meta_album[30] = 0; }
}

/* ISO/IEC 11172-3 Annex B Huffman tables (compact string-encoded lengths + canonical order) */
typedef struct l3_huff {
    int xlen, linbits;
    const UBYTE *codes; /* packed (len<<0) or explicit table entries */
    int n_ent;
} l3_huff_t;

/* Explicit ISO/IEC 11172-3 Table B.7 entries: pairs of (hlen, code) or compact generator */
typedef struct l3_he { UWORD code; UBYTE len; UBYTE xy; } l3_he_t;

static const UBYTE g_ht_linbits[32] = {
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    1,2,3,4,6,8,10,13,4,5,6,7,8,9,11,13
};

/* ISO/IEC 11172-3 Annex B Table B.7 multi-bit Huffman tables (all 32 big_values + count1 A/B) */
static const int16_t g_l3_huff_tabs[2164] = {
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,785,785,785,785,784,784,784,784,513,513,513,513,513,513,513,513,
    256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,-255,1313,1298,1282,785,785,785,785,
    784,784,784,784,769,769,769,769,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
    290,288,-255,1313,1298,1282,769,769,769,769,529,529,529,529,529,529,529,529,528,528,528,528,528,528,
    528,528,512,512,512,512,512,512,512,512,290,288,-253,-318,-351,-367,785,785,785,785,784,784,784,784,
    769,769,769,769,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,819,818,547,547,
    275,275,275,275,561,560,515,546,289,274,288,258,-254,-287,1329,1299,1314,1312,1057,1057,1042,1042,1026,1026,
    784,784,784,784,529,529,529,529,529,529,529,529,769,769,769,769,768,768,768,768,563,560,306,306,
    291,259,-252,-413,-477,-542,1298,-575,1041,1041,784,784,784,784,769,769,769,769,256,256,256,256,256,256,
    256,256,256,256,256,256,256,256,256,256,-383,-399,1107,1092,1106,1061,849,849,789,789,1104,1091,773,773,
    1076,1075,341,340,325,309,834,804,577,577,532,532,516,516,832,818,803,816,561,561,531,531,515,546,
    289,289,288,258,-252,-429,-493,-559,1057,1057,1042,1042,529,529,529,529,529,529,529,529,784,784,784,784,
    769,769,769,769,512,512,512,512,512,512,512,512,-382,1077,-415,1106,1061,1104,849,849,789,789,1091,1076,
    1029,1075,834,834,597,581,340,340,339,324,804,833,532,532,832,772,818,803,817,787,816,771,290,290,
    290,290,288,258,-253,-349,-414,-447,-463,1329,1299,-479,1314,1312,1057,1057,1042,1042,1026,1026,785,785,785,785,
    784,784,784,784,769,769,769,769,768,768,768,768,-319,851,821,-335,836,850,805,849,341,340,325,336,
    533,533,579,579,564,564,773,832,578,548,563,516,321,276,306,291,304,259,-251,-572,-733,-830,-863,-879,
    1041,1041,784,784,784,784,769,769,769,769,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
    256,256,-511,-527,-543,1396,1351,1381,1366,1395,1335,1380,-559,1334,1138,1138,1063,1063,1350,1392,1031,1031,1062,1062,
    1364,1363,1120,1120,1333,1348,881,881,881,881,375,374,359,373,343,358,341,325,791,791,1123,1122,-703,1105,
    1045,-719,865,865,790,790,774,774,1104,1029,338,293,323,308,-799,-815,833,788,772,818,803,816,322,292,
    307,320,561,531,515,546,289,274,288,258,-251,-525,-605,-685,-765,-831,-846,1298,1057,1057,1312,1282,785,785,
    785,785,784,784,784,784,769,769,769,769,512,512,512,512,512,512,512,512,1399,1398,1383,1367,1382,1396,
    1351,-511,1381,1366,1139,1139,1079,1079,1124,1124,1364,1349,1363,1333,882,882,882,882,807,807,807,807,1094,1094,
    1136,1136,373,341,535,535,881,775,867,822,774,-591,324,338,-671,849,550,550,866,864,609,609,293,336,
    534,534,789,835,773,-751,834,804,308,307,833,788,832,772,562,562,547,547,305,275,560,515,290,290,
    -252,-397,-477,-557,-622,-653,-719,-735,-750,1329,1299,1314,1057,1057,1042,1042,1312,1282,1024,1024,785,785,785,785,
    784,784,784,784,769,769,769,769,-383,1127,1141,1111,1126,1140,1095,1110,869,869,883,883,1079,1109,882,882,
    375,374,807,868,838,881,791,-463,867,822,368,263,852,837,836,-543,610,610,550,550,352,336,534,534,
    865,774,851,821,850,805,593,533,579,564,773,832,578,578,548,548,577,577,307,276,306,291,516,560,
    259,259,-250,-2107,-2507,-2764,-2909,-2974,-3007,-3023,1041,1041,1040,1040,769,769,769,769,256,256,256,256,256,256,
    256,256,256,256,256,256,256,256,256,256,-767,-1052,-1213,-1277,-1358,-1405,-1469,-1535,-1550,-1582,-1614,-1647,-1662,-1694,
    -1726,-1759,-1774,-1807,-1822,-1854,-1886,1565,-1919,-1935,-1951,-1967,1731,1730,1580,1717,-1983,1729,1564,-1999,1548,-2015,-2031,1715,
    1595,-2047,1714,-2063,1610,-2079,1609,-2095,1323,1323,1457,1457,1307,1307,1712,1547,1641,1700,1699,1594,1685,1625,1442,1442,
    1322,1322,-780,-973,-910,1279,1278,1277,1262,1276,1261,1275,1215,1260,1229,-959,974,974,989,989,-943,735,478,478,
    495,463,506,414,-1039,1003,958,1017,927,942,987,957,431,476,1272,1167,1228,-1183,1256,-1199,895,895,941,941,
    1242,1227,1212,1135,1014,1014,490,489,503,487,910,1013,985,925,863,894,970,955,1012,847,-1343,831,755,755,
    984,909,428,366,754,559,-1391,752,486,457,924,997,698,698,983,893,740,740,908,877,739,739,667,667,
    953,938,497,287,271,271,683,606,590,712,726,574,302,302,738,736,481,286,526,725,605,711,636,724,
    696,651,589,681,666,710,364,467,573,695,466,466,301,465,379,379,709,604,665,679,316,316,634,633,
    436,436,464,269,424,394,452,332,438,363,347,408,393,448,331,422,362,407,392,421,346,406,391,376,
    375,359,1441,1306,-2367,1290,-2383,1337,-2399,-2415,1426,1321,-2431,1411,1336,-2447,-2463,-2479,1169,1169,1049,1049,1424,1289,
    1412,1352,1319,-2495,1154,1154,1064,1064,1153,1153,416,390,360,404,403,389,344,374,373,343,358,372,327,357,
    342,311,356,326,1395,1394,1137,1137,1047,1047,1365,1392,1287,1379,1334,1364,1349,1378,1318,1363,792,792,792,792,
    1152,1152,1032,1032,1121,1121,1046,1046,1120,1120,1030,1030,-2895,1106,1061,1104,849,849,789,789,1091,1076,1029,1090,
    1060,1075,833,833,309,324,532,532,832,772,818,803,561,561,531,560,515,546,289,274,288,258,-250,-1179,
    -1579,-1836,-1996,-2124,-2253,-2333,-2413,-2477,-2542,-2574,-2607,-2622,-2655,1314,1313,1298,1312,1282,785,785,785,785,1040,1040,
    1025,1025,768,768,768,768,-766,-798,-830,-862,-895,-911,-927,-943,-959,-975,-991,-1007,-1023,-1039,-1055,-1070,1724,1647,
    -1103,-1119,1631,1767,1662,1738,1708,1723,-1135,1780,1615,1779,1599,1677,1646,1778,1583,-1151,1777,1567,1737,1692,1765,1722,
    1707,1630,1751,1661,1764,1614,1736,1676,1763,1750,1645,1598,1721,1691,1762,1706,1582,1761,1566,-1167,1749,1629,767,766,
    751,765,494,494,735,764,719,749,734,763,447,447,748,718,477,506,431,491,446,476,461,505,415,430,
    475,445,504,399,460,489,414,503,383,474,429,459,502,502,746,752,488,398,501,473,413,472,486,271,
    480,270,-1439,-1455,1357,-1471,-1487,-1503,1341,1325,-1519,1489,1463,1403,1309,-1535,1372,1448,1418,1476,1356,1462,1387,-1551,
    1475,1340,1447,1402,1386,-1567,1068,1068,1474,1461,455,380,468,440,395,425,410,454,364,467,466,464,453,269,
    409,448,268,432,1371,1473,1432,1417,1308,1460,1355,1446,1459,1431,1083,1083,1401,1416,1458,1445,1067,1067,1370,1457,
    1051,1051,1291,1430,1385,1444,1354,1415,1400,1443,1082,1082,1173,1113,1186,1066,1185,1050,-1967,1158,1128,1172,1097,1171,
    1081,-1983,1157,1112,416,266,375,400,1170,1142,1127,1065,793,793,1169,1033,1156,1096,1141,1111,1155,1080,1126,1140,
    898,898,808,808,897,897,792,792,1095,1152,1032,1125,1110,1139,1079,1124,882,807,838,881,853,791,-2319,867,
    368,263,822,852,837,866,806,865,-2399,851,352,262,534,534,821,836,594,594,549,549,593,593,533,533,
    848,773,579,579,564,578,548,563,276,276,577,576,306,291,516,560,305,305,275,259,-251,-892,-2058,-2620,
    -2828,-2957,-3023,-3039,1041,1041,1040,1040,769,769,769,769,256,256,256,256,256,256,256,256,256,256,256,256,
    256,256,256,256,-511,-527,-543,-559,1530,-575,-591,1528,1527,1407,1526,1391,1023,1023,1023,1023,1525,1375,1268,1268,
    1103,1103,1087,1087,1039,1039,1523,-604,815,815,815,815,510,495,509,479,508,463,507,447,431,505,415,399,
    -734,-782,1262,-815,1259,1244,-831,1258,1228,-847,-863,1196,-879,1253,987,987,748,-767,493,493,462,477,414,414,
    686,669,478,446,461,445,474,429,487,458,412,471,1266,1264,1009,1009,799,799,-1019,-1276,-1452,-1581,-1677,-1757,
    -1821,-1886,-1933,-1997,1257,1257,1483,1468,1512,1422,1497,1406,1467,1496,1421,1510,1134,1134,1225,1225,1466,1451,1374,1405,
    1252,1252,1358,1480,1164,1164,1251,1251,1238,1238,1389,1465,-1407,1054,1101,-1423,1207,-1439,830,830,1248,1038,1237,1117,
    1223,1148,1236,1208,411,426,395,410,379,269,1193,1222,1132,1235,1221,1116,976,976,1192,1162,1177,1220,1131,1191,
    963,963,-1647,961,780,-1663,558,558,994,993,437,408,393,407,829,978,813,797,947,-1743,721,721,377,392,
    844,950,828,890,706,706,812,859,796,960,948,843,934,874,571,571,-1919,690,555,689,421,346,539,539,
    944,779,918,873,932,842,903,888,570,570,931,917,674,674,-2575,1562,-2591,1609,-2607,1654,1322,1322,1441,1441,
    1696,1546,1683,1593,1669,1624,1426,1426,1321,1321,1639,1680,1425,1425,1305,1305,1545,1668,1608,1623,1667,1592,1638,1666,
    1320,1320,1652,1607,1409,1409,1304,1304,1288,1288,1664,1637,1395,1395,1335,1335,1622,1636,1394,1394,1319,1319,1606,1621,
    1392,1392,1137,1137,1137,1137,345,390,360,375,404,373,1047,-2751,-2767,-2783,1062,1121,1046,-2799,1077,-2815,1106,1061,
    789,789,1105,1104,263,355,310,340,325,354,352,262,339,324,1091,1076,1029,1090,1060,1075,833,833,788,788,
    1088,1028,818,818,803,803,561,561,531,531,816,771,546,546,289,274,288,258,-253,-317,-381,-446,-478,-509,
    1279,1279,-811,-1179,-1451,-1756,-1900,-2028,-2189,-2253,-2333,-2414,-2445,-2511,-2526,1313,1298,-2559,1041,1041,1040,1040,1025,1025,
    1024,1024,1022,1007,1021,991,1020,975,1019,959,687,687,1018,1017,671,671,655,655,1016,1015,639,639,758,758,
    623,623,757,607,756,591,755,575,754,559,543,543,1009,783,-575,-621,-685,-749,496,-590,750,749,734,748,
    974,989,1003,958,988,973,1002,942,987,957,972,1001,926,986,941,971,956,1000,910,985,925,999,894,970,
    -1071,-1087,-1102,1390,-1135,1436,1509,1451,1374,-1151,1405,1358,1480,1420,-1167,1507,1494,1389,1342,1465,1435,1450,1326,1505,
    1310,1493,1373,1479,1404,1492,1464,1419,428,443,472,397,736,526,464,464,486,457,442,471,484,482,1357,1449,
    1434,1478,1388,1491,1341,1490,1325,1489,1463,1403,1309,1477,1372,1448,1418,1433,1476,1356,1462,1387,-1439,1475,1340,1447,
    1402,1474,1324,1461,1371,1473,269,448,1432,1417,1308,1460,-1711,1459,-1727,1441,1099,1099,1446,1386,1431,1401,-1743,1289,
    1083,1083,1160,1160,1458,1445,1067,1067,1370,1457,1307,1430,1129,1129,1098,1098,268,432,267,416,266,400,-1887,1144,
    1187,1082,1173,1113,1186,1066,1050,1158,1128,1143,1172,1097,1171,1081,420,391,1157,1112,1170,1142,1127,1065,1169,1049,
    1156,1096,1141,1111,1155,1080,1126,1154,1064,1153,1140,1095,1048,-2159,1125,1110,1137,-2175,823,823,1139,1138,807,807,
    384,264,368,263,868,838,853,791,867,822,852,837,866,806,865,790,-2319,851,821,836,352,262,850,805,
    849,-2399,533,533,835,820,336,261,578,548,563,577,532,532,832,772,562,562,547,547,305,275,560,515,
    290,290,288,258
};
static const int16_t g_l3_huff_idx[32] = {
    0,32,64,98,0,132,180,218,292,364,426,538,648,746,0,1126,1460,1460,1460,1460,1460,1460,1460,1460,1842,1842,1842,1842,1842,1842,1842,1842
};
static const UBYTE g_l3_c1_a[28] = { 130,162,193,209,44,28,76,140,9,9,9,9,9,9,9,9,190,254,222,238,126,94,157,157,109,61,173,205 };
static const UBYTE g_l3_c1_b[16] = { 252,236,220,204,188,172,156,140,124,108,92,76,60,44,28,12 };

static ULONG mp_peek(const mp_br_t *r, int n) {
    ULONG v = 0;
    for (int i = 0; i < n; i++) {
        ULONG bp = r->bitpos + (ULONG)i;
        ULONG byte = bp >> 3;
        int sh = 7 - (int)(bp & 7U);
        v = (v << 1) | ((byte < r->len) ? ((r->d[byte] >> sh) & 1U) : 0U);
    }
    return v;
}

static int l3_decode_pair_tbl(mp_br_t *br, ULONG end_bit, int tbl, int *ox, int *oy) {
    if (tbl <= 0 || tbl > 31) { *ox = 0; *oy = 0; return 0; }
    if (br->bitpos >= end_bit) { *ox = 0; *oy = 0; return -1; }
    const int16_t *cb = g_l3_huff_tabs + g_l3_huff_idx[tbl];
    int linb = g_ht_linbits[tbl];
    int w = 5;
    int leaf = cb[mp_peek(br, w)];
    while (leaf < 0) {
        br->bitpos += (ULONG)w;
        w = leaf & 7;
        leaf = cb[(int)mp_peek(br, w) - (leaf >> 3)];
    }
    br->bitpos += (ULONG)(leaf >> 8);
    if (br->bitpos > end_bit) { *ox = 0; *oy = 0; return -1; }
    int x = leaf & 0x0F;
    int y = (leaf >> 4) & 0x0F;
    if (x == 15 && linb > 0) x += (int)mp_bits(br, linb);
    if (x != 0 && br->bitpos < end_bit && mp_bits(br, 1)) x = -x;
    if (y == 15 && linb > 0) y += (int)mp_bits(br, linb);
    if (y != 0 && br->bitpos < end_bit && mp_bits(br, 1)) y = -y;
    *ox = x; *oy = y;
    return 0;
}

static int l3_decode_count1(mp_br_t *br, ULONG end_bit, int tbl, int out4[4]) {
    if (br->bitpos >= end_bit) return -1;
    const UBYTE *cb = tbl ? g_l3_c1_b : g_l3_c1_a;
    int p4 = (int)mp_peek(br, 4);
    int leaf = cb[p4];
    if (!(leaf & 8)) {
        int sub = (leaf >> 3) + (int)((mp_peek(br, 4 + (leaf & 3))) & ((1U << (leaf & 3)) - 1U));
        leaf = cb[sub];
    }
    br->bitpos += (ULONG)(leaf & 7);
    if (br->bitpos > end_bit) return -1;
    for (int s = 0; s < 4; s++) {
        if (leaf & (128 >> s)) {
            int sign = (br->bitpos < end_bit) ? (int)mp_bits(br, 1) : 0;
            out4[s] = sign ? -1 : 1;
        } else {
            out4[s] = 0;
        }
    }
    return 0;
}

static const int g_sf_sfb_l_44100[23] = {0,4,8,12,16,20,24,30,36,44,52,62,74,90,110,134,162,196,238,288,342,418,576};
static const int g_sf_sfb_l_48000[23] = {0,4,8,12,16,20,24,30,36,42,50,60,72,88,106,128,156,190,230,276,330,384,576};
static const int g_sf_sfb_l_32000[23] = {0,4,8,12,16,20,24,30,36,44,54,66,82,102,126,156,194,240,296,364,448,550,576};
static const int g_sf_sfb_l_22050[23] = {0,6,12,18,24,30,36,44,54,66,80,96,116,140,168,200,238,284,336,396,464,522,576};
static const int g_sf_sfb_l_24000[23] = {0,6,12,18,24,30,36,44,54,66,80,96,114,136,162,194,232,278,332,394,464,540,576};
static const int g_sf_sfb_l_16000[23] = {0,6,12,18,24,30,36,44,54,66,80,96,116,140,168,200,238,284,336,396,464,522,576};
static const int g_sf_sfb_s_44100[14] = {0,4,8,12,16,22,30,40,52,66,84,106,136,192};

static void l3_imdct_init(double c36[36][18], double w36[4][36], double c12[12][6], double w12[12]) {
    for (int i = 0; i < 36; i++) {
        for (int k = 0; k < 18; k++) {
            c36[i][k] = dt_cos_d((DT_PI / 72.0) * (double)(2 * i + 1 + 18) * (double)(2 * k + 1));
        }
        double s36 = dt_sin_d((DT_PI / 36.0) * ((double)i + 0.5));
        w36[0][i] = s36;
        w36[1][i] = (i < 18) ? s36 : ((i < 24) ? 1.0 : ((i < 30) ? dt_sin_d((DT_PI / 12.0) * ((double)(i - 18) + 0.5)) : 0.0));
        w36[2][i] = s36;
        w36[3][i] = (i < 6) ? 0.0 : ((i < 12) ? dt_sin_d((DT_PI / 12.0) * ((double)(i - 6) + 0.5)) : ((i < 18) ? 1.0 : s36));
    }
    for (int i = 0; i < 12; i++) {
        for (int k = 0; k < 6; k++) {
            c12[i][k] = dt_cos_d((DT_PI / 24.0) * (double)(2 * i + 1 + 6) * (double)(2 * k + 1));
        }
        w12[i] = dt_sin_d((DT_PI / 12.0) * ((double)i + 0.5));
    }
}

static void l3_imdct36_fast(const double in[18], double out[36], int block_type,
                            const double c36[36][18], const double w36[4][36]) {
    int nz = 0;
    for (int k = 0; k < 18; k++) if (in[k] != 0.0) { nz = 1; break; }
    if (!nz) { wb_memset(out, 0, 36 * sizeof(double)); return; }
    const double *w = w36[block_type & 3];
    for (int i = 0; i < 36; i++) {
        const double *cr = c36[i];
        double sum = 0.0;
        for (int k = 0; k < 18; k++) {
            if (in[k] != 0.0) sum += in[k] * cr[k];
        }
        out[i] = sum * w[i];
    }
}

static void l3_imdct12_fast(const double in[18], double out[36],
                            const double c12[12][6], const double w12[12]) {
    wb_memset(out, 0, 36 * sizeof(double));
    for (int widx = 0; widx < 3; widx++) {
        const double *inp = in + widx * 6;
        int nz = 0;
        for (int k = 0; k < 6; k++) if (inp[k] != 0.0) { nz = 1; break; }
        if (!nz) continue;
        for (int i = 0; i < 12; i++) {
            const double *cr = c12[i];
            double sum = 0.0;
            for (int k = 0; k < 6; k++) {
                if (inp[k] != 0.0) sum += inp[k] * cr[k];
            }
            out[6 + widx * 6 + i] += sum * w12[i];
        }
    }
}

typedef struct l3_gr_ch {
    int part2_3_len, big_values, global_gain, sf_comp;
    int win_sw, block_type, mixed_blk, tbl_sel[3], sub_gain[3];
    int reg0_cnt, reg1_cnt, preflag, sf_scale, count1_tbl;
} l3_gr_ch_t;

typedef struct mp3_ws {
    mpeg_pqmf_t pqmf;
    UBYTE res[4096];
    int res_len;
    double overlap[2][32][18];
    int sf_l[2][23];
    int sf_s[2][13][3];
    double is[2][576];
    double xr[2][576];
    double sb[2][18][32];
    double c36[36][18];
    double w36[4][36];
    double c12[12][6];
    double w12[12];
} mp3_ws_t;

int dt_decode_mp3(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || len < 16) return -1;
    ULONG skip = 0;
    parse_id3v2(d, len, out, &skip);
    parse_id3v1(d, len, out);
    ULONG end = (len >= 128 && wb_memcmp(d + len - 128, "TAG", 3) == 0) ? (len - 128) : len;
    if (skip >= end) return -1;

    ULONG max_pcm = 0;
    UBYTE est_ch = 1;
    {
        ULONG sp = skip;
        int seen = 0;
        while (sp + 4 <= end && max_pcm < DT_AUDIO_MAX_FRAMES) {
            if (d[sp] != 0xFF || (d[sp + 1] & 0xE0U) != 0xE0U) { sp++; continue; }
            mpa_hdr_t sh;
            if (parse_mpa_hdr(d + sp, &sh) != 0 || sh.layer != 1 || sp + (ULONG)sh.frame_sz > end) { sp++; continue; }
            if (seen == 0) {
                int xoff = (sh.ver == 3) ? ((sh.ch == 1) ? 21 : 36) : ((sh.ch == 1) ? 13 : 21);
                if (xoff + 8 <= sh.frame_sz &&
                    (wb_memcmp(d + sp + xoff, "Xing", 4) == 0 || wb_memcmp(d + sp + xoff, "Info", 4) == 0)) {
                    sp += (ULONG)sh.frame_sz;
                    continue;
                }
                if (36 + 16 <= sh.frame_sz && wb_memcmp(d + sp + 36, "VBRI", 4) == 0) {
                    sp += (ULONG)sh.frame_sz;
                    continue;
                }
                est_ch = (UBYTE)(sh.ch >= 2 ? 2 : 1);
            }
            if (max_pcm + (ULONG)sh.samples > DT_AUDIO_MAX_FRAMES) break;
            max_pcm += (ULONG)sh.samples;
            seen++;
            sp += (ULONG)sh.frame_sz;
        }
    }
    if (max_pcm == 0) return -1;

    mp3_ws_t *ws = (mp3_ws_t *)wb_zalloc(sizeof(mp3_ws_t));
    int16_t *pcm = (int16_t *)wb_malloc((size_t)max_pcm * (size_t)est_ch * 2U);
    if (!ws || !pcm) { if (ws) wb_free(ws); if (pcm) wb_free(pcm); return -1; }
    pqmf_init(&ws->pqmf);
    l3_imdct_init(ws->c36, ws->w36, ws->c12, ws->w12);

    ULONG p = skip, op = 0, rate = 44100; UBYTE och = est_ch;
    int decoded = 0;
    ULONG total_frames_est = 0;
    static const UBYTE slen1_tab[16] = {0,0,0,0,3,1,1,1,2,2,2,3,3,3,4,4};
    static const UBYTE slen2_tab[16] = {0,1,2,3,0,1,2,3,1,2,3,1,2,3,2,3};
    static const UBYTE pretab[22] = {0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,3,3,3,2,0};
    static const double aa_cs[8] = {0.8574929,0.8817420,0.9496286,0.9833146,0.9955178,0.9991606,0.9998992,0.9999932};
    static const double aa_ca[8] = {-0.5144958,-0.4717320,-0.3133775,-0.1819132,-0.0945742,-0.0409656,-0.0141986,-0.0036999};

    while (p + 4 <= end) {
        if (d[p] != 0xFF || (d[p + 1] & 0xE0U) != 0xE0U) { p++; continue; }
        mpa_hdr_t hdr;
        if (parse_mpa_hdr(d + p, &hdr) != 0 || hdr.layer != 1 || p + (ULONG)hdr.frame_sz > end) { p++; continue; }
        if (decoded == 0) {
            rate = (ULONG)hdr.sr;
            och = (UBYTE)hdr.ch;
            /* Check for Xing / Info / VBRI header frame */
            int xoff = (hdr.ver == 3) ? ((hdr.ch == 1) ? 21 : 36) : ((hdr.ch == 1) ? 13 : 21);
            if (xoff + 8 <= hdr.frame_sz &&
                (wb_memcmp(d + p + xoff, "Xing", 4) == 0 || wb_memcmp(d + p + xoff, "Info", 4) == 0)) {
                ULONG xflags = wb_be32(d + p + xoff + 4);
                if ((xflags & 1U) && xoff + 12 <= hdr.frame_sz) total_frames_est = wb_be32(d + p + xoff + 8);
                p += (ULONG)hdr.frame_sz;
                continue;
            }
            if (36 + 16 <= hdr.frame_sz && wb_memcmp(d + p + 36, "VBRI", 4) == 0) {
                total_frames_est = wb_be32(d + p + 50);
                p += (ULONG)hdr.frame_sz;
                continue;
            }
        }
        int ngr = (hdr.ver == 3) ? 2 : 1;
        int si_sz = (hdr.ver == 3) ? ((hdr.ch == 1) ? 17 : 32) : ((hdr.ch == 1) ? 9 : 17);
        int hdr_sz = 4 + hdr.crc_off;
        if (hdr_sz + si_sz >= hdr.frame_sz) { p += (ULONG)hdr.frame_sz; continue; }

        mp_br_t sbr = { d + p + hdr_sz, (ULONG)si_sz, 0 };
        int main_data_begin = (int)mp_bits(&sbr, (hdr.ver == 3) ? 9 : 8);
        if (hdr.ver == 3) mp_bits(&sbr, (hdr.ch == 1) ? 5 : 3);
        else mp_bits(&sbr, (hdr.ch == 1) ? 1 : 2);
        int scfsi[2][4]; wb_memset(scfsi, 0, sizeof(scfsi));
        if (hdr.ver == 3) {
            for (int c = 0; c < hdr.ch; c++)
                for (int b = 0; b < 4; b++) scfsi[c][b] = (int)mp_bits(&sbr, 1);
        }
        l3_gr_ch_t grch[2][2]; wb_memset(grch, 0, sizeof(grch));
        for (int g = 0; g < ngr; g++) {
            for (int c = 0; c < hdr.ch; c++) {
                l3_gr_ch_t *gc = &grch[g][c];
                gc->part2_3_len = (int)mp_bits(&sbr, 12);
                gc->big_values  = (int)mp_bits(&sbr, 9);
                gc->global_gain = (int)mp_bits(&sbr, 8);
                gc->sf_comp     = (int)mp_bits(&sbr, (hdr.ver == 3) ? 4 : 9);
                gc->win_sw      = (int)mp_bits(&sbr, 1);
                if (gc->win_sw) {
                    gc->block_type = (int)mp_bits(&sbr, 2);
                    gc->mixed_blk  = (int)mp_bits(&sbr, 1);
                    gc->tbl_sel[0] = (int)mp_bits(&sbr, 5);
                    gc->tbl_sel[1] = (int)mp_bits(&sbr, 5);
                    gc->sub_gain[0]= (int)mp_bits(&sbr, 3);
                    gc->sub_gain[1]= (int)mp_bits(&sbr, 3);
                    gc->sub_gain[2]= (int)mp_bits(&sbr, 3);
                    gc->reg0_cnt   = (gc->block_type == 2 && !gc->mixed_blk) ? 8 : 7;
                    gc->reg1_cnt   = 12;
                } else {
                    gc->block_type = 0;
                    gc->tbl_sel[0] = (int)mp_bits(&sbr, 5);
                    gc->tbl_sel[1] = (int)mp_bits(&sbr, 5);
                    gc->tbl_sel[2] = (int)mp_bits(&sbr, 5);
                    gc->reg0_cnt   = (int)mp_bits(&sbr, 4);
                    gc->reg1_cnt   = (int)mp_bits(&sbr, 3);
                }
                if (hdr.ver == 3) gc->preflag = (int)mp_bits(&sbr, 1);
                gc->sf_scale   = (int)mp_bits(&sbr, 1);
                gc->count1_tbl = (int)mp_bits(&sbr, 1);
            }
        }

        int md_len = hdr.frame_sz - hdr_sz - si_sz;
        const UBYTE *md_ptr = d + p + hdr_sz + si_sz;
        /* Append main_data into circular reservoir */
        if (md_len > 0 && md_len < 2048) {
            int keep = (ws->res_len > 2048) ? 2048 : ws->res_len;
            if (ws->res_len > keep) wb_memmove(ws->res, ws->res + (ws->res_len - keep), (size_t)keep);
            ws->res_len = keep;
            wb_memcpy(ws->res + ws->res_len, md_ptr, (size_t)md_len);
            ws->res_len += md_len;
        }
        int start_byte = ws->res_len - md_len - main_data_begin;
        if (start_byte < 0 || op + (ULONG)hdr.samples > max_pcm) {
            decoded++;
            p += (ULONG)hdr.frame_sz;
            continue;
        }

        const int *sfb_l = (hdr.sr == 48000) ? g_sf_sfb_l_48000 :
                                   (hdr.sr == 32000) ? g_sf_sfb_l_32000 :
                                   (hdr.sr == 24000) ? g_sf_sfb_l_24000 :
                                   (hdr.sr == 16000) ? g_sf_sfb_l_16000 :
                                   (hdr.sr == 22050 || hdr.sr == 11025) ? g_sf_sfb_l_22050 :
                                   g_sf_sfb_l_44100;
        mp_br_t mbr = { ws->res + start_byte, (ULONG)(ws->res_len - start_byte), 0 };

        for (int g = 0; g < ngr; g++) {
            wb_memset(ws->is, 0, sizeof(ws->is));
            wb_memset(ws->xr, 0, sizeof(ws->xr));
            for (int c = 0; c < hdr.ch; c++) {
                l3_gr_ch_t *gc = &grch[g][c];
                ULONG g_start = mbr.bitpos;
                ULONG g_end = g_start + (ULONG)gc->part2_3_len;
                /* Scale factors */
                if (hdr.ver == 3) {
                    int s1 = slen1_tab[gc->sf_comp & 15], s2 = slen2_tab[gc->sf_comp & 15];
                    if (gc->win_sw && gc->block_type == 2) {
                        if (gc->mixed_blk) {
                            for (int b = 0; b < 8; b++) ws->sf_l[c][b] = (int)mp_bits(&mbr, s1);
                            for (int b = 3; b < 12; b++)
                                for (int w = 0; w < 3; w++) ws->sf_s[c][b][w] = (int)mp_bits(&mbr, (b < 6) ? s1 : s2);
                        } else {
                            for (int b = 0; b < 12; b++)
                                for (int w = 0; w < 3; w++) ws->sf_s[c][b][w] = (int)mp_bits(&mbr, (b < 6) ? s1 : s2);
                        }
                    } else {
                        if (g == 0 || !scfsi[c][0]) for (int b = 0; b < 6; b++) ws->sf_l[c][b] = (int)mp_bits(&mbr, s1);
                        if (g == 0 || !scfsi[c][1]) for (int b = 6; b < 11; b++) ws->sf_l[c][b] = (int)mp_bits(&mbr, s1);
                        if (g == 0 || !scfsi[c][2]) for (int b = 11; b < 16; b++) ws->sf_l[c][b] = (int)mp_bits(&mbr, s2);
                        if (g == 0 || !scfsi[c][3]) for (int b = 16; b < 21; b++) ws->sf_l[c][b] = (int)mp_bits(&mbr, s2);
                    }
                } else {
                    int sl = (gc->sf_comp >> 4) & 3;
                    for (int b = 0; b < 21; b++) ws->sf_l[c][b] = (int)mp_bits(&mbr, sl);
                }

                /* Huffman big_values */
                int r1 = 576, r2 = 576;
                if (!gc->win_sw) {
                    int i1 = gc->reg0_cnt + 1; if (i1 > 22) i1 = 22;
                    int i2 = i1 + gc->reg1_cnt + 1; if (i2 > 22) i2 = 22;
                    r1 = sfb_l[i1]; r2 = sfb_l[i2];
                } else {
                    r1 = (gc->block_type == 2 && !gc->mixed_blk) ? 36 : sfb_l[8];
                    r2 = 576;
                }
                int idx = 0;
                int bv_end = gc->big_values * 2;
                if (bv_end > 576) bv_end = 576;
                while (idx < bv_end && mbr.bitpos < g_end) {
                    int reg = (idx < r1) ? 0 : ((idx < r2) ? 1 : 2);
                    int x = 0, y = 0;
                    if (l3_decode_pair_tbl(&mbr, g_end, gc->tbl_sel[reg], &x, &y) != 0) break;
                    ws->is[c][idx++] = (double)x;
                    if (idx < 576) ws->is[c][idx++] = (double)y;
                }
                /* Huffman count1 quadruples (exact ISO Table B.7 Table A / B) */
                while (idx + 3 < 576 && mbr.bitpos < g_end) {
                    int q4[4];
                    if (l3_decode_count1(&mbr, g_end, gc->count1_tbl, q4) != 0) break;
                    for (int k = 0; k < 4; k++) ws->is[c][idx++] = (double)q4[k];
                }
                mbr.bitpos = g_end;

                /* Requantize */
                int sfm = gc->sf_scale ? 2 : 1;
                double gg = dt_pow2_quarter(gc->global_gain - 210);
                for (int i = 0; i < 576; i++) {
                    double v = ws->is[c][i];
                    if (v == 0.0) { ws->xr[c][i] = 0.0; continue; }
                    double av = (v < 0.0) ? -v : v;
                    double qv = av * dt_cbrt_d(av);
                    int sfb = 21;
                    for (int b = 0; b < 22; b++) if (i >= sfb_l[b] && i < sfb_l[b + 1]) { sfb = b; break; }
                    int sf_v;
                    if (gc->win_sw && gc->block_type == 2) {
                        int sb_s = 11, w_i = 0;
                        for (int b = 0; b < 12; b++) {
                            if (i >= g_sf_sfb_s_44100[b] * 3 && i < g_sf_sfb_s_44100[b + 1] * 3) {
                                sb_s = b;
                                int bw = g_sf_sfb_s_44100[b + 1] - g_sf_sfb_s_44100[b];
                                w_i = bw ? ((i - g_sf_sfb_s_44100[b] * 3) / bw) : 0;
                                if (w_i > 2) w_i = 2;
                                break;
                            }
                        }
                        sf_v = ws->sf_s[c][sb_s][w_i] + (gc->sub_gain[w_i] << 3) / sfm;
                    } else {
                        sf_v = ws->sf_l[c][sfb] + (gc->preflag ? pretab[sfb] : 0);
                    }
                    double gain = gg * dt_pow2_quarter(-2 * sfm * sf_v);
                    ws->xr[c][i] = (v < 0.0) ? -(qv * gain) : (qv * gain);
                }
            }
            /* Joint MS stereo */
            if (hdr.ch == 2 && hdr.mode == 1 && (hdr.mode_ext & 2)) {
                const double inv_s2 = 0.7071067811865475;
                for (int i = 0; i < 576; i++) {
                    double m = ws->xr[0][i], s = ws->xr[1][i];
                    ws->xr[0][i] = (m + s) * inv_s2;
                    ws->xr[1][i] = (m - s) * inv_s2;
                }
            }
            /* Alias reduction + IMDCT + overlap-add + PQMF */
            for (int c = 0; c < hdr.ch; c++) {
                l3_gr_ch_t *gc = &grch[g][c];
                if (!(gc->win_sw && gc->block_type == 2)) {
                    for (int sb = 0; sb < 31; sb++) {
                        for (int i = 0; i < 8; i++) {
                            int i0 = sb * 18 + 17 - i, i1 = (sb + 1) * 18 + i;
                            double bu = ws->xr[c][i0], bd = ws->xr[c][i1];
                            ws->xr[c][i0] = bu * aa_cs[i] - bd * aa_ca[i];
                            ws->xr[c][i1] = bd * aa_cs[i] + bu * aa_ca[i];
                        }
                    }
                }
                for (int sb = 0; sb < 32; sb++) {
                    double raw36[36];
                    if (gc->win_sw && gc->block_type == 2) l3_imdct12_fast(&ws->xr[c][sb * 18], raw36, ws->c12, ws->w12);
                    else l3_imdct36_fast(&ws->xr[c][sb * 18], raw36, gc->block_type, ws->c36, ws->w36);
                    for (int i = 0; i < 18; i++) {
                        double val = raw36[i] + ws->overlap[c][sb][i];
                        if ((sb & 1) && (i & 1)) val = -val;
                        ws->sb[c][i][sb] = val;
                        ws->overlap[c][sb][i] = raw36[18 + i];
                    }
                }
            }
            for (int i = 0; i < 18; i++) {
                int16_t o0[32], o1[32];
                pqmf_synth(&ws->pqmf, 0, ws->sb[0][i], o0);
                if (hdr.ch == 2) pqmf_synth(&ws->pqmf, 1, ws->sb[1][i], o1);
                for (int k = 0; k < 32; k++) {
                    if (och == 2) {
                        pcm[(op + (ULONG)k) * 2]     = o0[k];
                        pcm[(op + (ULONG)k) * 2 + 1] = (hdr.ch == 2) ? o1[k] : o0[k];
                    } else pcm[op + (ULONG)k] = o0[k];
                }
                op += 32;
            }
        }
        decoded++;
        p += (ULONG)hdr.frame_sz;
    }
    wb_free(ws);
    if (decoded == 0 || op == 0) { wb_free(pcm); return -1; }
    dt_pcm16_set(out, pcm, op, rate, och, TRUE);
    wb_free(pcm);
    if (total_frames_est > 0 && rate > 0)
        out->duration_ms = (ULONG)(((uint64_t)total_frames_est * 1152ULL * 1000ULL) / (uint64_t)rate);
    wb_strcpy(out->audio_codec, "MP3");
    out->dt_GroupID = GID_SOUND;
    (void)g_sf_sfb_s_44100;
    return 0;
}
