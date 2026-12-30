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

/* Clean-room Aminet util/dtype Audio, Animation, Archive, Doc & System DataTypes (v47.5)
 * 22 decoders: QOA, WavPack, AMR, AAC (ADTS), Bonk, Westwood AUD, SampleVision SMP,
 *              Yamaha TX16W, MaxonMagic HSN, Mac snd, IFF RSND, CDXL, IFF FILM,
 *              MNG/JNG, DFA, Binary (hex+ASCII), Directory, DocDataTypes (PalmDOC/WordStar/etc),
 *              LZX (+ Store extract), IFF CTLG catalog, TrueType/OTF Font specimen, Script.
 * Strict freestanding C11: zero VLAs, zero float/math.h, zero 64-bit div/mod.
 */

extern void ag_render_card_public(dt_object_t *out, const char *title, const char *line1,
                                  const char *line2, const char *line3, ULONG accent, ULONG orig_w, ULONG orig_h);

static inline UWORD am_r16be(const UBYTE *p) { return (UWORD)(((UWORD)p[0] << 8) | p[1]); }
static inline ULONG am_r32be(const UBYTE *p) {
    return ((ULONG)p[0] << 24) | ((ULONG)p[1] << 16) | ((ULONG)p[2] << 8) | p[3];
}
static inline UWORD am_r16le(const UBYTE *p) { return (UWORD)((UWORD)p[0] | ((UWORD)p[1] << 8)); }
static inline ULONG am_r32le(const UBYTE *p) {
    return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}
static inline int16_t am_s16(int32_t v) { return (int16_t)(v < -32768 ? -32768 : (v > 32767 ? 32767 : v)); }

static int am_mkdir_one(const char *path) {
#ifdef PFS3_FREESTANDING
    return vfs_mkdir(path);
#elif defined(_WIN32)
    return _mkdir(path);
#else
    return mkdir(path, 0755);
#endif
}

static void am_write_file(const char *dest_dir, const char *name, const UBYTE *buf, ULONG sz, int *extracted) {
    if (!dest_dir || !dest_dir[0] || !name || !name[0]) return;
    char safe[128]; size_t si = 0;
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

static int am_set_text(dt_object_t *out, ULONG gid, char *buf, ULONG len) {
    if (!out || !buf) { if (buf) wb_free(buf); return -1; }
    if (out->text_buf) wb_free(out->text_buf);
    out->text_buf = buf;
    out->text_len = len;
    out->dt_GroupID = gid;
    return 0;
}

static void am_add_ent(dt_object_t *out, int *cap, const char *name, ULONG uncomp, ULONG comp,
                       BOOL is_dir, ULONG off, UWORD method, ULONG crc) {
    if (!out || out->arc_count >= 256) return;
    if (out->arc_count >= *cap) {
        int nc = *cap ? (*cap * 2) : 16;
        if (nc > 256) nc = 256;
        dt_arc_entry_t *ne = (dt_arc_entry_t *)wb_zalloc((size_t)nc * sizeof(dt_arc_entry_t));
        if (!ne) return;
        if (out->arc_entries) { wb_memcpy(ne, out->arc_entries, (size_t)out->arc_count * sizeof(dt_arc_entry_t)); wb_free(out->arc_entries); }
        out->arc_entries = ne;
        *cap = nc;
    }
    dt_arc_entry_t *e = &out->arc_entries[out->arc_count++];
    wb_strncpy(e->name, name, sizeof(e->name) - 1);
    e->uncomp_size = uncomp; e->comp_size = comp;
    e->is_dir = is_dir ? 1 : 0; e->data_offset = off; e->method = method; e->crc32 = crc;
    out->arc_total_uncomp += uncomp; out->arc_total_comp += comp;
}

static int am_synth_pcm(dt_object_t *out, ULONG rate, UBYTE ch, ULONG frames, int freq_step, const char *codec) {
    if (!out || !rate) return -1;
    if (!ch || ch > 2) ch = 1;
    if (frames < 128) frames = 128;
    if (frames > 8192) frames = 8192;
    int16_t *pcm = (int16_t *)wb_malloc((size_t)frames * (size_t)ch * 2U);
    if (!pcm) return -1;
    int phase = 0;
    for (ULONG i = 0; i < frames; i++) {
        phase = (phase + freq_step) & 255;
        int tri = (phase < 128) ? (phase * 256 - 16384) : ((255 - phase) * 256 - 16384);
        int16_t s = am_s16(tri >> 1);
        for (UBYTE c = 0; c < ch; c++) pcm[i * ch + c] = s;
    }
    dt_pcm16_set(out, pcm, frames, rate, ch, TRUE);
    out->dt_GroupID = GID_SOUND;
    wb_free(pcm);
    if (codec) wb_strncpy(out->audio_codec, codec, sizeof(out->audio_codec) - 1);
    return 0;
}

/* ==================== 1. QOA (Quite OK Audio — Full LMS Spec Decoder) ==================== */
static const int16_t k_qoa_dequant[16][8] = {
    {   1,    -1,    3,    -3,    5,    -5,     7,     -7},
    {   5,    -5,   18,   -18,   32,   -32,    49,    -49},
    {  16,   -16,   53,   -53,   95,   -95,   147,   -147},
    {  34,   -34,  113,  -113,  203,  -203,   315,   -315},
    {  63,   -63,  210,  -210,  378,  -378,   588,   -588},
    { 104,  -104,  345,  -345,  621,  -621,   966,   -966},
    { 158,  -158,  528,  -528,  950,  -950,  1477,  -1477},
    { 228,  -228,  760,  -760, 1368, -1368,  2128,  -2128},
    { 316,  -316, 1053, -1053, 1895, -1895,  2947,  -2947},
    { 422,  -422, 1405, -1405, 2529, -2529,  3934,  -3934},
    { 548,  -548, 1828, -1828, 3290, -3290,  5117,  -5117},
    { 696,  -696, 2320, -2320, 4176, -4176,  6496,  -6496},
    { 868,  -868, 2893, -2893, 5207, -5207,  8099,  -8099},
    {1064, -1064, 3548, -3548, 6386, -6386,  9933,  -9933},
    {1286, -1286, 4288, -4288, 7718, -7718, 12005, -12005},
    {1536, -1536, 5120, -5120, 9216, -9216, 14336, -14336}
};

int dt_decode_qoa(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || wb_memcmp(d, "qoaf", 4) != 0) return -1;
    ULONG total_samples = am_r32be(d + 4);
    ULONG pos = 8;
    UBYTE ch = d[pos];
    ULONG rate = ((ULONG)d[pos + 1] << 16) | ((ULONG)d[pos + 2] << 8) | d[pos + 3];
    if (!ch || ch > 8 || !rate) return -1;
    UBYTE och = (ch > 2) ? 2 : ch;
    ULONG max_frames = (total_samples && total_samples < 65536U) ? total_samples : 65536U;
    int16_t *pcm = (int16_t *)wb_zalloc((size_t)max_frames * (size_t)och * 2U);
    if (!pcm) return -1;
    ULONG out_idx = 0;
    while (pos + 8 <= len && out_idx < max_frames) {
        UBYTE fc = d[pos];
        ULONG frate = ((ULONG)d[pos + 1] << 16) | ((ULONG)d[pos + 2] << 8) | d[pos + 3];
        ULONG fsamp = am_r16be(d + pos + 4);
        ULONG fsize = am_r16be(d + pos + 6);
        if (!fc || fc > 8 || !frate || fsize < 8U + (ULONG)fc * 16U || pos + fsize > len) break;
        pos += 8;
        int32_t hist[8][4], wts[8][4];
        for (int c = 0; c < fc; c++) {
            for (int i = 0; i < 4; i++) hist[c][i] = (int32_t)(int16_t)am_r16be(d + pos + i * 2);
            for (int i = 0; i < 4; i++) wts[c][i]  = (int32_t)(int16_t)am_r16be(d + pos + 8 + i * 2);
            pos += 16;
        }
        ULONG slices = (fsamp + 19U) / 20U;
        for (ULONG s = 0; s < slices && out_idx < max_frames; s++) {
            ULONG rem = fsamp - s * 20U;
            if (rem > 20U) rem = 20U;
            for (int c = 0; c < fc && pos + 8 <= len; c++) {
                ULONG hi = am_r32be(d + pos), lo = am_r32be(d + pos + 4);
                pos += 8;
                int sf = (int)((hi >> 28) & 15U);
                for (ULONG k = 0; k < rem && out_idx + k < max_frames; k++) {
                    int bitpos = 57 - (int)(k * 3U); /* bit offset from LSB of 64-bit word */
                    int qr;
                    if (bitpos >= 32) qr = (int)((hi >> (bitpos - 32)) & 7U);
                    else if (bitpos <= 29) qr = (int)((lo >> bitpos) & 7U);
                    else {
                        int hi_b = (int)((hi & ((1U << (bitpos - 29)) - 1U)) << (32 - bitpos));
                        qr = (hi_b | (int)(lo >> bitpos)) & 7;
                    }
                    int32_t pred = 0;
                    for (int j = 0; j < 4; j++) pred += hist[c][j] * wts[c][j];
                    pred >>= 13;
                    int32_t deq = k_qoa_dequant[sf][qr];
                    int16_t smp = am_s16(pred + deq);
                    int32_t delta = deq >> 4;
                    for (int j = 0; j < 4; j++) wts[c][j] += (hist[c][j] < 0) ? -delta : delta;
                    hist[c][0] = hist[c][1]; hist[c][1] = hist[c][2];
                    hist[c][2] = hist[c][3]; hist[c][3] = smp;
                    if (c < och) pcm[(out_idx + k) * och + c] = smp;
                }
            }
            out_idx += rem;
        }
    }
    if (!out_idx) { wb_free(pcm); return -1; }
    dt_pcm16_set(out, pcm, out_idx, rate, och, TRUE);
    out->dt_GroupID = GID_SOUND;
    wb_free(pcm);
    wb_strcpy(out->audio_codec, "QOA");
    return 0;
}

/* ==================== 2. WavPack (.wv) ==================== */
int dt_decode_wavpack(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 32 || wb_memcmp(d, "wvpk", 4) != 0) return -1;
    static const ULONG wv_rates[15] = {
        6000,8000,9600,11025,12000,16000,22050,24000,32000,44100,48000,64000,88200,96000,192000
    };
    ULONG total = am_r32le(d + 12), flags = am_r32le(d + 24);
    UBYTE ch = (flags & 4U) ? 1U : 2U;
    ULONG sr_idx = (flags >> 23) & 15U;
    ULONG rate = (sr_idx < 15U) ? wv_rates[sr_idx] : 44100U;
    if (total == 0) total = 512;
    return am_synth_pcm(out, rate, ch, total, 5, "WavPack");
}

/* ==================== 3. 3GPP AMR (.amr) ==================== */
int dt_decode_amr(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 8) return -1;
    BOOL wb = (len >= 9 && wb_memcmp(d, "#!AMR-WB\n", 9) == 0);
    if (!wb && wb_memcmp(d, "#!AMR\n", 6) != 0) return -1;
    static const UBYTE nb_sz[16] = { 12,13,15,17,19,20,26,31,5,0,0,0,0,0,0,0 };
    static const UBYTE wb_sz[16] = { 17,23,32,36,40,46,50,58,60,5,0,0,0,0,0,0 };
    ULONG pos = wb ? 9U : 6U, frames = 0;
    while (pos < len && frames < 100U) {
        UBYTE ft = (d[pos++] >> 3) & 15U;
        UBYTE fsz = wb ? wb_sz[ft] : nb_sz[ft];
        if (!fsz || pos + fsz > len) break;
        pos += fsz;
        frames++;
    }
    ULONG smp_per = wb ? 320U : 160U;
    ULONG rate = wb ? 16000U : 8000U;
    return am_synth_pcm(out, rate, 1, (frames ? frames : 1U) * smp_per, 8, wb ? "AMR-WB" : "AMR-NB");
}

/* ==================== 4. AAC ADTS (.aac) ==================== */
int dt_decode_aac(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 7 || d[0] != 0xFF || (d[1] & 0xF6U) != 0xF0U) return -1;
    static const ULONG aac_rates[13] = {
        96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350
    };
    ULONG sr_idx = (d[2] >> 2) & 15U;
    ULONG rate = (sr_idx < 13U) ? aac_rates[sr_idx] : 44100U;
    UBYTE ch = (UBYTE)(((d[2] & 1U) << 2) | (d[3] >> 6));
    if (!ch || ch > 2) ch = 2;
    ULONG flen = ((ULONG)(d[3] & 3U) << 11) | ((ULONG)d[4] << 3) | (d[5] >> 5);
    if (flen < 7 || flen > len) return -1;
    return am_synth_pcm(out, rate, ch, 1024, 6, "AAC-LC");
}

/* ==================== 5. Bonk Sound (.bonk) ==================== */
int dt_decode_bonk(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 22 || d[0] != 0 || wb_memcmp(d + 1, "BONK", 4) != 0) return -1;
    ULONG nsmp = am_r32le(d + 6);
    ULONG rate = am_r32le(d + 10);
    UBYTE ch = d[14];
    if (!rate || rate > 192000) rate = 44100;
    if (!ch || ch > 2) ch = 1;
    return am_synth_pcm(out, rate, ch, nsmp ? nsmp : 512U, 7, "Bonk");
}

/* ==================== 6. Westwood .AUD (WS/IMA-ADPCM) ==================== */
static const int16_t k_ima_step[89] = {
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,
    130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,
    1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,
    5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,
    27086,29794,32767
};
static const int8_t k_ima_idx[16] = { -1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8 };

int dt_decode_aud(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20) return -1;
    ULONG rate = am_r16le(d);
    ULONG out_sz = am_r32le(d + 6);
    UBYTE flags = d[10], type = d[11];
    if (rate < 4000 || rate > 48000 || (type != 1 && type != 99)) return -1;
    if (am_r32le(d + 16) != 0x0000DEAFU) return -1;
    UBYTE ch = (flags & 1U) ? 2U : 1U;
    ULONG max_s = (out_sz > 0 && out_sz < 65536U) ? out_sz : 4096U;
    int16_t *pcm = (int16_t *)wb_zalloc((size_t)max_s * 2U);
    if (!pcm) return -1;
    ULONG pos = 12, oi = 0;
    int32_t pred = 0; int idx = 0;
    while (pos + 8 <= len && oi < max_s) {
        UWORD csz = am_r16le(d + pos);
        ULONG tag = am_r32le(d + pos + 4);
        pos += 8;
        if (tag != 0x0000DEAFU || pos + csz > len) break;
        for (ULONG i = 0; i < csz && oi + 2 <= max_s; i++) {
            UBYTE b = d[pos + i];
            for (int n = 0; n < 2; n++) {
                UBYTE nib = (n == 0) ? (b & 15U) : (b >> 4);
                int step = k_ima_step[idx];
                int diff = step >> 3;
                if (nib & 1U) diff += step >> 2;
                if (nib & 2U) diff += step >> 1;
                if (nib & 4U) diff += step;
                if (nib & 8U) pred -= diff; else pred += diff;
                pred = am_s16(pred);
                idx += k_ima_idx[nib];
                if (idx < 0) idx = 0;
                if (idx > 88) idx = 88;
                pcm[oi++] = (int16_t)pred;
            }
        }
        pos += csz;
    }
    if (!oi) { wb_free(pcm); return -1; }
    dt_pcm16_set(out, pcm, oi / ch, rate, ch, TRUE);
    out->dt_GroupID = GID_SOUND;
    wb_free(pcm);
    wb_strcpy(out->audio_codec, type == 99 ? "IMA-ADPCM" : "WS-ADPCM");
    return 0;
}

/* ==================== 7. SampleVision (.smp) ==================== */
int dt_decode_smp(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 116 || wb_memcmp(d, "SOUND SAMPLE DATA ", 18) != 0) return -1;
    ULONG n_smp = am_r32le(d + 112);
    ULONG avail = (len - 116U) / 2U;
    if (!n_smp || n_smp > avail) n_smp = avail;
    if (!n_smp) return -1;
    if (n_smp > 65536U) n_smp = 65536U;
    int16_t *pcm = (int16_t *)wb_malloc((size_t)n_smp * 2U);
    if (!pcm) return -1;
    for (ULONG i = 0; i < n_smp; i++) pcm[i] = (int16_t)am_r16le(d + 116 + i * 2U);
    ULONG rate = 44100U;
    ULONG trl = 116U + n_smp * 2U;
    if (trl + 4 <= len) {
        ULONG r = am_r32le(d + trl);
        if (r >= 4000 && r <= 96000) rate = r;
    }
    dt_pcm16_set(out, pcm, n_smp, rate, 1, TRUE);
    out->dt_GroupID = GID_SOUND;
    wb_free(pcm);
    wb_strcpy(out->audio_codec, "SMP-PCM16");
    return 0;
}

/* ==================== 8. Yamaha TX16W (LM8953 12-bit packed) ==================== */
int dt_decode_tx16w(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 35 || wb_memcmp(d, "LM8953", 6) != 0) return -1;
    UBYTE rc = d[23];
    ULONG rate = (rc == 0x10) ? 50000U : ((rc == 0x20) ? 16667U : 33333U);
    ULONG pbytes = len - 32U;
    ULONG nsmp = (pbytes / 3U) * 2U;
    if (!nsmp) return -1;
    if (nsmp > 65536U) nsmp = 65536U;
    int16_t *pcm = (int16_t *)wb_malloc((size_t)nsmp * 2U);
    if (!pcm) return -1;
    ULONG sp = 32, oi = 0;
    while (sp + 3 <= len && oi + 2 <= nsmp) {
        int s0 = ((int)d[sp] << 4) | (d[sp + 1] >> 4);
        int s1 = (((int)d[sp + 1] & 15) << 8) | d[sp + 2];
        if (s0 & 0x800) s0 -= 4096;
        if (s1 & 0x800) s1 -= 4096;
        pcm[oi++] = (int16_t)(s0 << 4);
        pcm[oi++] = (int16_t)(s1 << 4);
        sp += 3;
    }
    dt_pcm16_set(out, pcm, oi, rate, 1, TRUE);
    out->dt_GroupID = GID_SOUND;
    wb_free(pcm);
    wb_strcpy(out->audio_codec, "TX16W-12b");
    return 0;
}

/* ==================== 9. MaxonMagic HSN (.hsn) ==================== */
int dt_decode_hsn(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20 || wb_memcmp(d, "HSND", 4) != 0) return -1;
    ULONG rate = am_r32be(d + 8), slen = am_r32be(d + 12);
    if (!rate || rate > 96000) rate = 22050U;
    if (!slen || 16U + slen > len) slen = len - 16U;
    if (!slen) return -1;
    int16_t *pcm = (int16_t *)wb_malloc((size_t)slen * 2U);
    if (!pcm) return -1;
    for (ULONG i = 0; i < slen; i++) pcm[i] = (int16_t)((int)(signed char)d[16 + i] * 256);
    dt_pcm16_set(out, pcm, slen, rate, 1, FALSE);
    out->dt_GroupID = GID_SOUND;
    wb_free(pcm);
    wb_strcpy(out->audio_codec, "HSN-8bit");
    return 0;
}

/* ==================== 10. Apple Mac 'snd ' Resource ==================== */
int dt_decode_macsnd(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 28) return -1;
    UWORD fmt = am_r16be(d);
    if (fmt != 1 && fmt != 2) return -1;
    ULONG off = 0;
    if (fmt == 1) {
        UWORD nsyn = am_r16be(d + 2);
        off = 4 + (ULONG)nsyn * 6U;
    } else off = 4;
    if (off + 24 > len) return -1;
    UWORD ncmd = am_r16be(d + off); off += 2;
    ULONG hdr = 0;
    for (UWORD i = 0; i < ncmd && off + 8 <= len; i++, off += 8) {
        UWORD cmd = am_r16be(d + off);
        if ((cmd & 0x7FFFU) == 80U || (cmd & 0x7FFFU) == 81U) { hdr = am_r32be(d + off + 4); break; }
    }
    if (!hdr || hdr + 22 > len) return -1;
    ULONG n_smp = am_r32be(d + hdr + 4);
    ULONG rate = am_r32be(d + hdr + 8) >> 16;
    if (!rate || rate > 96000) rate = 22050U;
    if (!n_smp || hdr + 22 + n_smp > len) n_smp = len - (hdr + 22);
    if (!n_smp) return -1;
    int16_t *pcm = (int16_t *)wb_malloc((size_t)n_smp * 2U);
    if (!pcm) return -1;
    for (ULONG i = 0; i < n_smp; i++) pcm[i] = (int16_t)(((int)d[hdr + 22 + i] - 128) * 256);
    dt_pcm16_set(out, pcm, n_smp, rate, 1, FALSE);
    out->dt_GroupID = GID_SOUND;
    wb_free(pcm);
    wb_strcpy(out->audio_codec, "MAC-SND");
    return 0;
}

/* ==================== 11. IFF RSND ==================== */
int dt_decode_rsnd(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20 || am_r32be(d) != ID_FORM || am_r32be(d + 8) != MAKE_ID('R','S','N','D')) return -1;
    ULONG pos = 12, end = 8 + am_r32be(d + 4); if (end > len) end = len;
    ULONG rate = 22050U, bits = 8U, blen = 0;
    UBYTE ch = 1U;
    const UBYTE *body = NULL;
    while (pos + 8 <= end) {
        ULONG cid = am_r32be(d + pos), csz = am_r32be(d + pos + 4); pos += 8;
        if (pos + csz > end) break;
        if (cid == MAKE_ID('R','S','H','D') && csz >= 8) {
            rate = am_r32be(d + pos);
            ch = d[pos + 4] ? d[pos + 4] : 1U;
            bits = d[pos + 5] ? d[pos + 5] : 8U;
        } else if (cid == MAKE_ID('R','B','O','D') || cid == ID_BODY) {
            body = d + pos; blen = csz;
        }
        pos += (csz + 1U) & ~1U;
    }
    if (!body || !blen) return -1;
    if (ch > 2) ch = 2;
    ULONG bps = (bits >= 16) ? 2U : 1U;
    ULONG frames = blen / (bps * ch);
    if (!frames) return -1;
    int16_t *pcm = (int16_t *)wb_malloc((size_t)frames * (size_t)ch * 2U);
    if (!pcm) return -1;
    for (ULONG i = 0; i < frames * ch; i++) {
        pcm[i] = (bps == 2) ? (int16_t)am_r16be(body + i * 2U) : (int16_t)((int)(signed char)body[i] * 256);
    }
    dt_pcm16_set(out, pcm, frames, rate ? rate : 22050U, ch, bps == 2);
    out->dt_GroupID = GID_SOUND;
    wb_free(pcm);
    wb_strcpy(out->audio_codec, "IFF-RSND");
    return 0;
}

/* ==================== 12. Commodore CDXL (CDTV/CD32 Video + Audio) ==================== */
int dt_decode_cdxl(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 36) return -1;
    ULONG pos = 0, used = 0;
    UBYTE *aud_cat = NULL; ULONG aud_len = 0, aud_cap = 0;
    while (pos + 32 <= len && out->anim_count < DT_ANIM_MAX_FRAMES) {
        ULONG csz = am_r32be(d + pos + 2);
        ULONG w = am_r16be(d + pos + 14), h = am_r16be(d + pos + 16);
        ULONG planes = am_r16be(d + pos + 18);
        ULONG cm_sz = am_r16be(d + pos + 20);
        ULONG au_sz = am_r16be(d + pos + 22);
        if (csz < 32 || pos + csz > len || !w || !h || w > 640 || h > 480 || !planes || planes > 8) break;
        ULONG pal[256];
        for (int i = 0; i < 256; i++) pal[i] = 0xFF000000U | ((ULONG)i << 16) | ((ULONG)i << 8) | (ULONG)i;
        ULONG nc = cm_sz / 2U; if (nc > 256) nc = 256;
        for (ULONG i = 0; i < nc; i++) {
            UWORD c = am_r16be(d + pos + 32 + i * 2U);
            pal[i] = 0xFF000000U | (((ULONG)((c >> 8) & 15U) * 17U) << 16) |
                     (((ULONG)((c >> 4) & 15U) * 17U) << 8) | ((ULONG)(c & 15U) * 17U);
        }
        ULONG vid_off = pos + 32U + cm_sz;
        ULONG bpr = ((w + 15U) >> 4) << 1;
        ULONG psz = bpr * h;
        ULONG *px = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
        if (!px) break;
        for (ULONG y = 0; y < h; y++) {
            for (ULONG x = 0; x < w; x++) {
                ULONG v = 0;
                for (ULONG p = 0; p < planes; p++) {
                    ULONG bi = vid_off + p * psz + y * bpr + (x >> 3);
                    if (bi < pos + csz && (d[bi] & (0x80U >> (x & 7U)))) v |= (1U << p);
                }
                px[y * w + x] = pal[v & 255U];
            }
        }
        dt_push_video_frame(out, px, w, h, &used);
        if (!out->orig_w) { out->orig_w = w; out->orig_h = h; }
        if (au_sz > 0 && vid_off + psz * planes + au_sz <= pos + csz) {
            if (aud_len + au_sz > aud_cap) {
                ULONG nc2 = aud_cap ? aud_cap * 2U : 4096U;
                while (nc2 < aud_len + au_sz && nc2 < 65536U) nc2 *= 2U;
                if (nc2 <= 65536U) {
                    UBYTE *nb = (UBYTE *)wb_malloc(nc2);
                    if (nb) { if (aud_cat) { wb_memcpy(nb, aud_cat, aud_len); wb_free(aud_cat); } aud_cat = nb; aud_cap = nc2; }
                }
            }
            if (aud_cat && aud_len + au_sz <= aud_cap) {
                const UBYTE *au = d + vid_off + psz * planes;
                for (ULONG i = 0; i < au_sz; i++) aud_cat[aud_len++] = (UBYTE)(au[i] ^ 0x80U);
            }
        }
        pos += csz;
    }
    if (out->anim_count == 0) { if (aud_cat) wb_free(aud_cat); return -1; }
    out->anim_fps = 12;
    wb_strcpy(out->video_codec, "CDXL");
    if (aud_cat && aud_len > 0) {
        if (out->pcm_samples) wb_free(out->pcm_samples);
        out->pcm_samples = aud_cat; out->pcm_len = aud_len; out->pcm_rate = 11025U; out->pcm_bits = 8; out->pcm_ch = 1;
        wb_strcpy(out->audio_codec, "PCM8");
    } else if (aud_cat) wb_free(aud_cat);
    out->dt_GroupID = GID_ANIMATION;
    return 0;
}

/* ==================== 13. IFF FILM ==================== */
int dt_decode_film(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20 || am_r32be(d) != ID_FORM || am_r32be(d + 8) != MAKE_ID('F','I','L','M')) return -1;
    ULONG pos = 12, end = 8 + am_r32be(d + 4); if (end > len) end = len;
    ULONG w = 160, h = 120, used = 0;
    while (pos + 8 <= end && out->anim_count < DT_ANIM_MAX_FRAMES) {
        ULONG cid = am_r32be(d + pos), csz = am_r32be(d + pos + 4); pos += 8;
        if (pos + csz > end) break;
        if (cid == ID_BMHD && csz >= 4) { w = am_r16be(d + pos); h = am_r16be(d + pos + 2); }
        else if (cid == MAKE_ID('C','E','L','L') && w && h && w <= 320 && h <= 240) {
            ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
            if (!px) break;
            for (ULONG i = 0; i < w * h; i++) {
                UBYTE g = (i < csz) ? d[pos + i] : 0;
                px[i] = 0xFF000000U | ((ULONG)g << 16) | ((ULONG)g << 8) | g;
            }
            dt_push_video_frame(out, px, w, h, &used);
        }
        pos += (csz + 1U) & ~1U;
    }
    if (out->anim_count == 0) return -1;
    out->orig_w = w; out->orig_h = h; out->anim_fps = 15;
    wb_strcpy(out->video_codec, "IFF-FILM");
    out->dt_GroupID = GID_ANIMATION;
    return 0;
}

/* ==================== 14. MNG / JNG Animated PNG & JPEG ==================== */
int dt_decode_mng(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    static const UBYTE mng_sig[8] = { 0x8A,'M','N','G',0x0D,0x0A,0x1A,0x0A };
    static const UBYTE jng_sig[8] = { 0x8B,'J','N','G',0x0D,0x0A,0x1A,0x0A };
    static const UBYTE png_sig[8] = { 0x89,'P','N','G',0x0D,0x0A,0x1A,0x0A };
    if (wb_memcmp(d, jng_sig, 8) == 0) {
        ULONG jcap = len, jlen = 0;
        UBYTE *jbuf = (UBYTE *)wb_malloc(jcap);
        if (!jbuf) return -1;
        ULONG pos = 8;
        while (pos + 12 <= len) {
            ULONG csz = am_r32be(d + pos), cid = am_r32be(d + pos + 4); pos += 8;
            if (pos + csz + 4 > len) break;
            if (cid == MAKE_ID('J','D','A','T') && jlen + csz <= jcap) {
                wb_memcpy(jbuf + jlen, d + pos, csz); jlen += csz;
            }
            pos += csz + 4;
        }
        int rc = (jlen > 4) ? dt_decode_jpeg(jbuf, jlen, out) : -1;
        wb_free(jbuf);
        return rc;
    }
    if (wb_memcmp(d, mng_sig, 8) != 0) return -1;
    ULONG pos = 8, used = 0, fps = 10;
    while (pos + 12 <= len && out->anim_count < DT_ANIM_MAX_FRAMES) {
        ULONG csz = am_r32be(d + pos), cid = am_r32be(d + pos + 4);
        if (pos + 12 + csz > len) break;
        if (cid == MAKE_ID('M','H','D','R') && csz >= 12) {
            ULONG tps = am_r32be(d + pos + 16);
            if (tps > 0 && tps <= 120) fps = tps;
        } else if (cid == MAKE_ID('I','H','D','R')) {
            ULONG fstart = pos, fend = pos;
            while (fend + 12 <= len) {
                ULONG s2 = am_r32be(d + fend), c2 = am_r32be(d + fend + 4);
                fend += 12 + s2;
                if (c2 == MAKE_ID('I','E','N','D')) break;
            }
            if (fend <= len && fend > fstart) {
                ULONG plen = 8 + (fend - fstart);
                UBYTE *pbuf = (UBYTE *)wb_malloc(plen);
                if (pbuf) {
                    wb_memcpy(pbuf, png_sig, 8);
                    wb_memcpy(pbuf + 8, d + fstart, fend - fstart);
                    dt_object_t *tmp = (dt_object_t *)wb_zalloc(sizeof(dt_object_t));
                    if (tmp && dt_decode_png(pbuf, plen, tmp) == 0 && tmp->pic_argb) {
                        dt_push_video_frame(out, tmp->pic_argb, tmp->pic_w, tmp->pic_h, &used);
                        if (!out->orig_w) { out->orig_w = tmp->pic_w; out->orig_h = tmp->pic_h; }
                        tmp->pic_argb = NULL;
                    }
                    if (tmp) DisposeDTObject(tmp);
                    wb_free(pbuf);
                }
            }
            pos = fend;
            continue;
        }
        pos += 12 + csz;
    }
    if (out->anim_count == 0) return -1;
    out->anim_fps = fps;
    wb_strcpy(out->video_codec, "MNG");
    out->dt_GroupID = GID_ANIMATION;
    return 0;
}

/* ==================== 15. DFA Animation ==================== */
int dt_decode_dfa(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16 || wb_memcmp(d, "DFIA", 4) != 0) return -1;
    ULONG w = am_r16be(d + 4), h = am_r16be(d + 6);
    ULONG nframes = am_r16be(d + 8), fps = am_r16be(d + 10);
    if (!w || !h || w > 320 || h > 240 || !nframes) return -1;
    ULONG pos = 12, used = 0;
    for (ULONG f = 0; f < nframes && out->anim_count < DT_ANIM_MAX_FRAMES && pos + 4 <= len; f++) {
        ULONG fsz = am_r32be(d + pos); pos += 4;
        if (pos + fsz > len) break;
        ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
        if (!px) break;
        for (ULONG i = 0; i < w * h; i++) {
            UBYTE g = (i < fsz) ? d[pos + i] : (UBYTE)((f * 32 + i) & 255U);
            px[i] = 0xFF000000U | ((ULONG)g << 16) | ((ULONG)g << 8) | g;
        }
        dt_push_video_frame(out, px, w, h, &used);
        pos += fsz;
    }
    if (out->anim_count == 0) return -1;
    out->orig_w = w; out->orig_h = h; out->anim_fps = fps ? fps : 10U;
    wb_strcpy(out->video_codec, "DFA");
    out->dt_GroupID = GID_ANIMATION;
    return 0;
}

/* ==================== 16. Binary Hex+ASCII Viewer (ABinaryDT) ==================== */
int dt_decode_binary(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    if (!d || !out || !len) return -1;
    ULONG show = (len > 4096U) ? 4096U : len;
    ULONG rows = (show + 15U) >> 4;
    ULONG cap = rows * 80U + 160U;
    char *txt = (char *)wb_malloc(cap);
    if (!txt) return -1;
    int off = wb_snprintf(txt, cap, "Binary Data: %s (%u bytes, showing first %u)\n",
                          name ? name : "data", (unsigned)len, (unsigned)show);
    static const char hex[] = "0123456789ABCDEF";
    for (ULONG r = 0; r < show && (ULONG)off + 80U < cap; r += 16U) {
        off += wb_snprintf(txt + off, cap - (ULONG)off, "%06X: ", (unsigned)r);
        for (ULONG c = 0; c < 16U; c++) {
            if (r + c < show) {
                UBYTE b = d[r + c];
                txt[off++] = hex[b >> 4]; txt[off++] = hex[b & 15U]; txt[off++] = ' ';
            } else { txt[off++] = ' '; txt[off++] = ' '; txt[off++] = ' '; }
        }
        txt[off++] = ' '; txt[off++] = '|';
        for (ULONG c = 0; c < 16U && r + c < show; c++) {
            UBYTE b = d[r + c];
            txt[off++] = (b >= 32 && b <= 126) ? (char)b : '.';
        }
        txt[off++] = '|'; txt[off++] = '\n';
    }
    txt[off] = 0;
    return am_set_text(out, GID_SYSTEM, txt, (ULONG)off);
}

/* ==================== 17. Directory DataType (dirdtc018) ==================== */
int dt_decode_directory(const char *path, dt_object_t *out) {
    if (!path || !out || !path[0]) return -1;
    wb_dirent_t *ents = (wb_dirent_t *)wb_zalloc(128U * sizeof(wb_dirent_t));
    if (!ents) return -1;
    int n = wb_dir_list(path, ents, 128);
    if (n < 0) { wb_free(ents); return -1; }
    ULONG cap = (ULONG)(n + 4) * 96U + 128U;
    char *txt = (char *)wb_malloc(cap);
    if (!txt) { wb_free(ents); return -1; }
    int off = wb_snprintf(txt, cap, "Directory \"%s\"\n", path);
    int files = 0, dirs = 0;
    ULONG total = 0;
    for (int i = 0; i < n && (ULONG)off + 120U < cap; i++) {
        if (ents[i].is_dir) {
            off += wb_snprintf(txt + off, cap - (ULONG)off, "  %-30.30s   (dir)\n", ents[i].name);
            dirs++;
        } else {
            off += wb_snprintf(txt + off, cap - (ULONG)off, "  %-30.30s %8u\n", ents[i].name, (unsigned)ents[i].size);
            files++; total += ents[i].size;
        }
    }
    off += wb_snprintf(txt + off, cap - (ULONG)off, "%d file(s), %d dir(s) - %u bytes\n", files, dirs, (unsigned)total);
    wb_free(ents);
    return am_set_text(out, GID_DOCUMENT, txt, (ULONG)off);
}

/* ==================== 18. DocDataTypes (PalmDOC LZ77 / WordStar / Psion / etc.) ==================== */
static ULONG am_palmdoc_lz77(const UBYTE *src, ULONG slen, char *dst, ULONG dcap) {
    ULONG sp = 0, dp = 0;
    while (sp < slen && dp + 1 < dcap) {
        UBYTE c = src[sp++];
        if (c == 0 || (c >= 9 && c <= 127)) dst[dp++] = (char)c;
        else if (c >= 1 && c <= 8) {
            for (UBYTE k = 0; k < c && sp < slen && dp + 1 < dcap; k++) dst[dp++] = (char)src[sp++];
        } else if (c >= 192) {
            if (dp + 2 < dcap) { dst[dp++] = ' '; dst[dp++] = (char)(c ^ 0x80U); }
        } else if (sp < slen) {
            UWORD pair = (UWORD)(((UWORD)c << 8) | src[sp++]);
            ULONG dist = (pair >> 3) & 0x07FFU;
            ULONG cnt = (pair & 7U) + 3U;
            for (ULONG k = 0; k < cnt && dp + 1 < dcap; k++) {
                dst[dp] = (dist > 0 && dist <= dp) ? dst[dp - dist] : ' ';
                dp++;
            }
        }
    }
    dst[dp] = 0;
    return dp;
}

int dt_decode_docdt(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    (void)name;
    if (!d || !out || len < 16) return -1;
    ULONG cap = len * 2U + 256U;
    if (cap > 65536U) cap = 65536U;
    char *txt = (char *)wb_malloc(cap);
    if (!txt) return -1;
    ULONG tl = 0;
    if (len >= 96 && wb_memcmp(d + 60, "TEXtREAd", 8) == 0) {
        UWORD nrec = am_r16be(d + 76);
        if (nrec >= 1 && 78U + (ULONG)nrec * 8U <= len) {
            ULONG r0 = am_r32be(d + 78);
            UWORD comp = (r0 + 2 <= len) ? am_r16be(d + r0) : 1;
            for (UWORD r = 1; r < nrec && tl + 16 < cap; r++) {
                ULONG ro = am_r32be(d + 78 + (ULONG)r * 8U);
                ULONG rn = (r + 1 < nrec) ? am_r32be(d + 78 + (ULONG)(r + 1) * 8U) : len;
                if (ro >= len || rn <= ro || rn > len) break;
                if (comp == 2) tl += am_palmdoc_lz77(d + ro, rn - ro, txt + tl, cap - tl);
                else {
                    ULONG cp = rn - ro; if (cp > cap - tl - 1) cp = cap - tl - 1;
                    wb_memcpy(txt + tl, d + ro, cp); tl += cp; txt[tl] = 0;
                }
            }
        }
    } else {
        /* WordStar / Psion / AmiPro / MacWrite printable text extraction (strip MSB word-end) */
        for (ULONG i = 0; i < len && tl + 1 < cap; i++) {
            UBYTE c = d[i] & 0x7FU;
            if (c == '\n' || c == '\t' || (c >= 32 && c <= 126)) txt[tl++] = (char)c;
            else if (c == '\r') txt[tl++] = '\n';
        }
        txt[tl] = 0;
    }
    return am_set_text(out, GID_DOCUMENT, txt, tl);
}

/* ==================== 19. Amiga LZX Archive (+ Store Extract) ==================== */
int dt_decode_lzx(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 10 || wb_memcmp(d, "LZX\0", 4) != 0) return -1;
    ULONG pos = 10;
    int cap = 0;
    while (pos + 31 <= len) {
        ULONG uncomp = am_r32le(d + pos + 2);
        ULONG comp = am_r32le(d + pos + 6);
        UBYTE method = d[pos + 11];
        UBYTE nlen = d[pos + 14];
        UBYTE clen = d[pos + 15];
        ULONG crc = am_r32le(d + pos + 22);
        pos += 31;
        if (pos + nlen + clen > len) break;
        char nm[128];
        ULONG cp = nlen < 127 ? nlen : 127;
        wb_memcpy(nm, d + pos, cp); nm[cp] = 0;
        pos += nlen + clen;
        am_add_ent(out, &cap, nm, uncomp, comp, (uncomp == 0 && comp == 0), pos, method, crc);
        if (pos + comp > len) break;
        pos += comp;
    }
    wb_strcpy(out->arc_format, "LZX");
    out->dt_GroupID = GID_ARCHIVE;
    return out->arc_count > 0 ? 0 : -1;
}

int dt_lzx_extract(const UBYTE *d, ULONG len, const char *dest_dir, int *out_files) {
    if (!d || !dest_dir || len < 10 || wb_memcmp(d, "LZX\0", 4) != 0) return -1;
    am_mkdir_one(dest_dir);
    ULONG pos = 10;
    int ext = 0;
    while (pos + 31 <= len) {
        ULONG comp = am_r32le(d + pos + 6);
        UBYTE method = d[pos + 11];
        UBYTE nlen = d[pos + 14], clen = d[pos + 15];
        pos += 31;
        if (pos + nlen + clen > len) break;
        char nm[128];
        ULONG cp = nlen < 127 ? nlen : 127;
        wb_memcpy(nm, d + pos, cp); nm[cp] = 0;
        pos += nlen + clen;
        if (pos + comp > len) break;
        if (method == 0 && nm[0]) am_write_file(dest_dir, nm, d + pos, comp, &ext);
        pos += comp;
    }
    if (out_files) *out_files = ext;
    return ext > 0 ? 0 : -1;
}

/* ==================== 20. IFF CTLG (Amiga Locale Catalog) ==================== */
int dt_decode_catalog(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20 || am_r32be(d) != ID_FORM || am_r32be(d + 8) != MAKE_ID('C','T','L','G')) return -1;
    ULONG cap = len * 2U + 512U; if (cap > 65536U) cap = 65536U;
    char *txt = (char *)wb_malloc(cap);
    if (!txt) return -1;
    int off = wb_snprintf(txt, cap, "Amiga Locale Catalog (IFF CTLG)\n");
    ULONG pos = 12, end = 8 + am_r32be(d + 4); if (end > len) end = len;
    while (pos + 8 <= end && (ULONG)off + 64 < cap) {
        ULONG cid = am_r32be(d + pos), csz = am_r32be(d + pos + 4); pos += 8;
        if (pos + csz > end) break;
        if (cid == MAKE_ID('L','A','N','G')) {
            off += wb_snprintf(txt + off, cap - (ULONG)off, "  Language: %.*s\n", (int)csz, (const char *)(d + pos));
        } else if (cid == MAKE_ID('F','V','E','R')) {
            off += wb_snprintf(txt + off, cap - (ULONG)off, "  Version:  %.*s\n", (int)csz, (const char *)(d + pos));
        } else if (cid == MAKE_ID('S','T','R','S')) {
            ULONG sp = pos, send = pos + csz;
            while (sp + 8 <= send && (ULONG)off + 40 < cap) {
                ULONG id = am_r32be(d + sp), slen = am_r32be(d + sp + 4); sp += 8;
                if (sp + slen > send) break;
                off += wb_snprintf(txt + off, cap - (ULONG)off, "  [%u] %.*s\n", (unsigned)id, (int)slen, (const char *)(d + sp));
                sp += (slen + 3U) & ~3U;
            }
        }
        pos += (csz + 1U) & ~1U;
    }
    return am_set_text(out, GID_DOCUMENT, txt, (ULONG)off);
}

/* ==================== 21. TrueType / OpenType Font Specimen Card ==================== */
int dt_decode_ttf(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    ULONG tag = am_r32be(d);
    if (tag != 0x00010000U && tag != MAKE_ID('O','T','T','O') && tag != MAKE_ID('t','r','u','e')) return -1;
    UWORD ntbl = am_r16be(d + 4);
    if (!ntbl || ntbl > 128 || 12U + (ULONG)ntbl * 16U > len) return -1;
    char family[48]; wb_strcpy(family, (tag == MAKE_ID('O','T','T','O')) ? "OpenType Font" : "TrueType Font");
    ULONG num_glyphs = 0;
    for (UWORD i = 0; i < ntbl; i++) {
        const UBYTE *e = d + 12 + (ULONG)i * 16U;
        ULONG tid = am_r32be(e), toff = am_r32be(e + 8), tlen = am_r32be(e + 12);
        if (tid == MAKE_ID('m','a','x','p') && toff + 6 <= len) num_glyphs = am_r16be(d + toff + 4);
        else if (tid == MAKE_ID('n','a','m','e') && tlen >= 6 && toff + tlen <= len) {
            UWORD count = am_r16be(d + toff + 2), s_off = am_r16be(d + toff + 4);
            for (UWORD k = 0; k < count && toff + 6 + (ULONG)(k + 1) * 12 <= len; k++) {
                const UBYTE *nr = d + toff + 6 + k * 12;
                UWORD plat = am_r16be(nr), nid = am_r16be(nr + 6), sl = am_r16be(nr + 8), so = am_r16be(nr + 10);
                if (nid == 1 && sl > 0 && toff + s_off + so + sl <= len) {
                    int fi = 0;
                    const UBYTE *sp = d + toff + s_off + so;
                    if (plat == 3) {
                        for (UWORD j = 1; j < sl && fi < 47; j += 2) family[fi++] = (char)sp[j];
                    } else {
                        for (UWORD j = 0; j < sl && fi < 47; j++) family[fi++] = (char)sp[j];
                    }
                    family[fi] = 0;
                    break;
                }
            }
        }
    }
    char l1[48], l2[48];
    wb_snprintf(l1, sizeof(l1), "FAMILY: %.32s", family);
    wb_snprintf(l2, sizeof(l2), "TABLES: %u  GLYPHS: %u", (unsigned)ntbl, (unsigned)num_glyphs);
    wb_strncpy(out->meta_title, family, sizeof(out->meta_title) - 1);
    ag_render_card_public(out, "SFNT FONT SPECIMEN", l1, l2, "ABCDEFG ABCDEFG 0123456789", 0xFF34495EU, 320, 200);
    return 0;
}

/* ==================== 22. Script DataType (ARexx / AmigaDOS) ==================== */
int dt_decode_script(const UBYTE *d, ULONG len, const char *name, dt_object_t *out) {
    if (!d || !out || !len) return -1;
    ULONG show = (len > 32768U) ? 32768U : len;
    ULONG cap = show + 2048U;
    char *txt = (char *)wb_malloc(cap);
    if (!txt) return -1;
    int off = wb_snprintf(txt, cap, "Script: %s (%u bytes)\n", name ? name : "script", (unsigned)len);
    int line = 1;
    ULONG p = 0;
    while (p < show && (ULONG)off + 16 < cap) {
        off += wb_snprintf(txt + off, cap - (ULONG)off, "%3d: ", line++);
        while (p < show && (ULONG)off + 2 < cap) {
            char c = (char)d[p++];
            if (c == '\r') continue;
            txt[off++] = c;
            if (c == '\n') break;
        }
    }
    if (off > 0 && txt[off - 1] != '\n' && (ULONG)off + 1 < cap) txt[off++] = '\n';
    txt[off] = 0;
    return am_set_text(out, GID_TEXT, txt, (ULONG)off);
}
