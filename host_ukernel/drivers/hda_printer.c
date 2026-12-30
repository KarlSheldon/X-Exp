#include "ukernel.h"

/* Clean-room Intel HDA Audio + USB/Spooler Printer drivers */
static uint8_t g_prn_spool[16384];
static uint32_t g_prn_spool_len = 0;
static uint32_t g_prn_spool_rpos = 0;
static uint32_t g_prn_total = 0;
static uint32_t g_prn_jobs = 0;

static int spool_write(const void *data, uint32_t len) {
    const uint8_t *p = (const uint8_t *)data;
    for (uint32_t i = 0; i < len; i++) {
        if (g_prn_spool_len < sizeof(g_prn_spool)) {
            g_prn_spool[g_prn_spool_len++] = p[i];
        }
    }
    g_prn_total += len;
    kprintf("[PRN] Spooled %u byte(s) (total %u)\n", len, g_prn_total);
    return (int)len;
}
static int spool_read(void *buf, uint32_t max_len) {
    if (!buf || max_len == 0U || g_prn_spool_rpos >= g_prn_spool_len) return 0;
    uint32_t avail = g_prn_spool_len - g_prn_spool_rpos;
    uint32_t take = (max_len < avail) ? max_len : avail;
    kmemcpy(buf, g_prn_spool + g_prn_spool_rpos, take);
    g_prn_spool_rpos += take;
    return (int)take;
}
static int spool_status(void) { return 0; /* ready/online */ }
static int spool_reset(void) { g_prn_spool_len = 0; g_prn_spool_rpos = 0; return 0; }
static int spool_flush(void) { g_prn_jobs++; return 0; }
static uint32_t spool_total(void) { return g_prn_total; }
static uint32_t spool_jobs(void) { return g_prn_jobs; }
static int spool_get_info(char *out, uint32_t max_len) {
    if (!out || max_len == 0) return -1;
    ksnprintf(out, max_len,
              "spooler|vid=0000|pid=0000|vendor=Virtual|status=0x18|id=MFG:AmigaOS68k;MDL:PDF-Spooler;CMD:PDF,ESCP2,PCL,BJC;");
    return (int)kstrlen(out);
}

static const uk_printer_ops_t g_default_prn = {
    .name = "spooler_prt",
    .write_bytes = spool_write,
    .get_status = spool_status,
    .reset = spool_reset,
    .flush_job = spool_flush,
    .total_bytes = spool_total,
    .job_count = spool_jobs,
    .read_bytes = spool_read,
    .get_device_info = spool_get_info,
};

#define HDA_PCM_CAP       (1024U * 1024U)
#define HDA_SILENCE_BYTES (128U * 1024U)

static spinlock_t g_hda_lock = {0};
static uint32_t g_hda_samples = 0;
static volatile uint8_t *g_hda_base = NULL;
static uint8_t  g_hda_iss = 0;
static uint8_t  g_hda_oss = 0;
static int      g_hda_codec = -1;
static uint16_t g_hda_afg = 0;
static uint16_t g_hda_dac = 0;
static uint16_t g_hda_pin = 0;
static uint32_t g_aud_rate = 48000;
static uint8_t  g_aud_ch = 2;
static uint8_t  g_aud_bits = 16;
static uint8_t *g_hda_pcm = NULL;
static uint64_t g_hda_pcm_phys = 0;
static uint32_t g_hda_pcm_cap = 0;
static uint8_t *g_hda_silence = NULL;
static uint64_t g_hda_silence_phys = 0;
static uint32_t *g_hda_bdl = NULL;
static uint64_t g_hda_bdl_phys = 0;
static volatile bool g_hda_playing = false;
static bool     g_hda_tail_seen = false;
static uint32_t g_hda_sound_bytes = 0;
static uint32_t g_hda_last_lpib = 0;
static uint64_t g_hda_start_ms = 0;
static uint64_t g_hda_dur_ms = 0;
static uint64_t g_hda_tail_ms = 0;

static inline uint8_t  hda_r8(uint32_t off)  { return *(volatile uint8_t  *)(g_hda_base + off); }
static inline void     hda_w8(uint32_t off, uint8_t v)   { *(volatile uint8_t  *)(g_hda_base + off) = v; }
static inline uint16_t hda_r16(uint32_t off) { return *(volatile uint16_t *)(g_hda_base + off); }
static inline void     hda_w16(uint32_t off, uint16_t v) { *(volatile uint16_t *)(g_hda_base + off) = v; }
static inline uint32_t hda_r32(uint32_t off) { return *(volatile uint32_t *)(g_hda_base + off); }
static inline void     hda_w32(uint32_t off, uint32_t v) { *(volatile uint32_t *)(g_hda_base + off) = v; }

static uint32_t *g_hda_corb = NULL;
static uint64_t  g_hda_corb_phys = 0;
static uint32_t *g_hda_rirb = NULL; /* 2 dwords per entry (response, resp_ex) */
static uint64_t  g_hda_rirb_phys = 0;
static uint16_t  g_hda_corb_wp = 0;
static uint16_t  g_hda_rirb_rp = 0;
static uint16_t  g_hda_corb_entries = 0;
static uint16_t  g_hda_rirb_entries = 0;
static bool      g_hda_use_corb = false;

static void hda_init_corb_rirb(void) {
    g_hda_use_corb = false;
    uint8_t corbsz = hda_r8(0x4E);
    uint8_t rirbsz = hda_r8(0x5E);
    if ((corbsz & 0xF0U) == 0 || (rirbsz & 0xF0U) == 0) return;

    /* Stop CORB and RIRB */
    hda_w8(0x4C, 0x00U);
    hda_w8(0x5C, 0x00U);
    timer_sleep_ms(2);

    uint16_t centries = 256U;
    uint8_t csel = 0x02U;
    if (corbsz & 0x40U) { centries = 256U; csel = 0x02U; }
    else if (corbsz & 0x20U) { centries = 16U; csel = 0x01U; }
    else if (corbsz & 0x10U) { centries = 2U; csel = 0x00U; }

    uint16_t rentries = 256U;
    uint8_t rsel = 0x02U;
    if (rirbsz & 0x40U) { rentries = 256U; rsel = 0x02U; }
    else if (rirbsz & 0x20U) { rentries = 16U; rsel = 0x01U; }
    else if (rirbsz & 0x10U) { rentries = 2U; rsel = 0x00U; }

    g_hda_corb = (uint32_t *)dma_alloc_coherent(4096, &g_hda_corb_phys);
    g_hda_rirb = (uint32_t *)dma_alloc_coherent(4096, &g_hda_rirb_phys);
    if (!g_hda_corb || !g_hda_rirb) return;

    g_hda_corb_entries = centries;
    g_hda_rirb_entries = rentries;

    /* Program CORB base, size, reset read pointer */
    hda_w32(0x40, (uint32_t)g_hda_corb_phys);
    hda_w32(0x44, (uint32_t)(g_hda_corb_phys >> 32));
    hda_w8(0x4E, csel);
    hda_w16(0x4A, 0x8000U); /* CORBRPRST = 1 */
    for (int t = 0; t < 20000 && !(hda_r16(0x4A) & 0x8000U); t++) cpu_pause();
    hda_w16(0x4A, 0x0000U); /* CORBRPRST = 0 */
    for (int t = 0; t < 20000 && (hda_r16(0x4A) & 0x8000U); t++) cpu_pause();
    g_hda_corb_wp = 0;
    hda_w16(0x48, 0x0000U);

    /* Program RIRB base, size, reset write pointer */
    hda_w32(0x50, (uint32_t)g_hda_rirb_phys);
    hda_w32(0x54, (uint32_t)(g_hda_rirb_phys >> 32));
    hda_w8(0x5E, rsel);
    hda_w16(0x58, 0x8000U); /* RIRBWP reset */
    hda_w16(0x5A, 0x00FFU); /* RINTCNT */
    hda_w8(0x5D, 0x05U);    /* clear RIRBSTS */
    g_hda_rirb_rp = 0;

    /* Enable CORB DMA and RIRB DMA (polled, no IRQ needed) */
    __asm__ volatile("mfence" ::: "memory");
    hda_w8(0x4C, 0x02U);
    hda_w8(0x5C, 0x02U);
    timer_sleep_ms(2);
    g_hda_use_corb = true;
}

/* Intel HDA Command Interface: CORB/RIRB (preferred for real laptops) with ICW/IRR fallback */
static uint32_t hda_verb(int cad, uint16_t nid, uint32_t verb) {
    if (!g_hda_base || cad < 0) return 0;
    uint32_t cmd = ((uint32_t)(cad & 0x0F) << 28) | ((uint32_t)(nid & 0xFF) << 20) | (verb & 0xFFFFFU);

    if (g_hda_use_corb && g_hda_corb && g_hda_rirb && g_hda_corb_entries > 0 && g_hda_rirb_entries > 0) {
        uint16_t next_wp = (uint16_t)((g_hda_corb_wp + 1U) % g_hda_corb_entries);
        g_hda_corb[next_wp] = cmd;
        g_hda_corb_wp = next_wp;
        __asm__ volatile("mfence" ::: "memory");
        hda_w16(0x48, next_wp);
        uint64_t t0 = timer_ms();
        for (uint32_t t = 0; t < 200000U; t++) {
            uint16_t rwp = (uint16_t)(hda_r16(0x58) & 0xFFU);
            if (rwp != g_hda_rirb_rp) {
                g_hda_rirb_rp = (uint16_t)((g_hda_rirb_rp + 1U) % g_hda_rirb_entries);
                __asm__ volatile("mfence" ::: "memory");
                uint32_t resp = g_hda_rirb[g_hda_rirb_rp * 2U];
                hda_w8(0x5D, 0x05U);
                return resp;
            }
            if ((t & 0x3FFU) == 0 && (timer_ms() - t0) >= 30ULL) break;
            cpu_pause();
        }
        return 0;
    }

    for (int t = 0; t < 20000 && (hda_r16(0x68) & 1U); t++) cpu_pause();
    hda_w16(0x68, 0x0002U); /* clear IRV */
    hda_w32(0x60, cmd);
    hda_w16(0x68, 0x0001U); /* ICB = 1 */
    uint64_t t0 = timer_ms();
    for (uint32_t t = 0; t < 200000U; t++) {
        uint16_t ics = hda_r16(0x68);
        if (ics & 2U) {
            uint32_t resp = hda_r32(0x64);
            hda_w16(0x68, 0x0002U);
            return resp;
        }
        if ((t & 0x3FFU) == 0 && (timer_ms() - t0) >= 20ULL) break;
        cpu_pause();
    }
    return 0;
}

static void hda_unmute_widget_amps(int cad, uint16_t nid, uint32_t wcap) {
    /* Output amp (bit 2 of wcap) */
    if (wcap & (1U << 2)) {
        uint32_t ampc = (wcap & (1U << 10)) ? hda_verb(cad, nid, 0xF0012U) : 0;
        uint32_t gain = (ampc & 0x7F00U) ? ((ampc >> 8) & 0x7FU) : ((ampc & 0x7FU) ? (ampc & 0x7FU) : 0x57U);
        if (gain > 0x7FU) gain = 0x7FU;
        hda_verb(cad, nid, 0x3B000U | gain); /* Set Output Amp L+R, unmuted */
    }
    /* Input amp (bit 1 of wcap) — unmute all connection indices for mixers/selectors/pins */
    if (wcap & (1U << 1)) {
        uint32_t ampc = (wcap & (1U << 10)) ? hda_verb(cad, nid, 0xF000DU) : 0;
        uint32_t gain = (ampc & 0x7F00U) ? ((ampc >> 8) & 0x7FU) : ((ampc & 0x7FU) ? (ampc & 0x7FU) : 0x00U);
        if (gain > 0x7FU) gain = 0x7FU;
        uint32_t cllen = (wcap & (1U << 8)) ? (hda_verb(cad, nid, 0xF000EU) & 0x7FU) : 1U;
        if (cllen == 0) cllen = 1U;
        if (cllen > 16U) cllen = 16U;
        for (uint32_t idx = 0; idx < cllen; idx++) {
            hda_verb(cad, nid, 0x37000U | (idx << 8) | gain); /* Set Input Amp L+R, index=idx, unmuted */
        }
    }
}

static void hda_setup_codec(int cad) {
    uint32_t vid = hda_verb(cad, 0, 0xF0000U);
    uint32_t root_sub = hda_verb(cad, 0, 0xF0004U);
    uint16_t fg_start = (uint16_t)((root_sub >> 16) & 0xFFU);
    uint16_t fg_cnt   = (uint16_t)(root_sub & 0xFFU);
    uint16_t afg = 0;
    for (uint16_t i = 0; i < fg_cnt; i++) {
        uint16_t nid = (uint16_t)(fg_start + i);
        uint32_t ftype = hda_verb(cad, nid, 0xF0005U) & 0xFFU;
        if (ftype == 0x01) { afg = nid; break; }
    }
    if (!afg) return;
    if (!g_hda_afg) {
        g_hda_codec = cad;
        g_hda_afg = afg;
    }

    /* Power up Audio Function Group and enable GPIOs (used for laptop speaker amp mute!) */
    hda_verb(cad, afg, 0x70500U); /* AFG power D0 */
    timer_sleep_ms(5);
    uint32_t gpio_cap = hda_verb(cad, afg, 0xF0011U);
    uint32_t num_gpio = gpio_cap & 0xFFU;
    if (num_gpio > 0) {
        uint32_t mask = (num_gpio >= 8U) ? 0xFFU : ((1U << num_gpio) - 1U);
        hda_verb(cad, afg, 0x71600U | mask); /* GPIO Enable */
        hda_verb(cad, afg, 0x71700U | mask); /* GPIO Direction = output */
        hda_verb(cad, afg, 0x71500U | mask); /* GPIO Data = 1 (unmute external amp on Lenovo/Realtek) */
    }

    uint32_t wsub = hda_verb(cad, afg, 0xF0004U);
    uint16_t w_start = (uint16_t)((wsub >> 16) & 0xFFU);
    uint16_t w_cnt   = (uint16_t)(wsub & 0xFFU);
    uint32_t ndacs = 0, nmix = 0, npins = 0;

    for (uint16_t i = 0; i < w_cnt; i++) {
        uint16_t nid = (uint16_t)(w_start + i);
        uint32_t wcap = hda_verb(cad, nid, 0xF0009U);
        uint32_t wtype = (wcap >> 20) & 0x0FU;

        if (wtype == 0x0) { /* Audio Output Converter (DAC) — configure ALL DACs for stream 1! */
            if (!g_hda_dac) g_hda_dac = nid;
            ndacs++;
            hda_verb(cad, nid, 0x70500U); /* D0 */
            hda_verb(cad, nid, 0x70610U); /* stream 1, ch 0 */
            hda_verb(cad, nid, 0x20011U); /* 48 kHz, 16-bit, stereo */
            hda_unmute_widget_amps(cad, nid, wcap);
        } else if (wtype == 0x2 || wtype == 0x3) { /* Audio Mixer or Selector */
            nmix++;
            hda_verb(cad, nid, 0x70500U); /* D0 */
            hda_unmute_widget_amps(cad, nid, wcap);
            if (wtype == 0x3) hda_verb(cad, nid, 0x70100U); /* select connection index 0 */
        } else if (wtype == 0x4) { /* Pin Complex */
            uint32_t pcaps = hda_verb(cad, nid, 0xF000CU);
            uint32_t defcfg = hda_verb(cad, nid, 0xF1C00U);
            uint32_t devtype = (defcfg >> 20) & 0x0FU;
            uint32_t conn = (defcfg >> 30) & 0x03U;
            /* Output capable pin (skip unconnected pins unless speaker/HP/line-out) */
            if ((pcaps & 0x10U) && (conn != 1U || devtype == 0x0U || devtype == 0x1U || devtype == 0x2U)) {
                if (!g_hda_pin && (devtype == 0x1U || devtype == 0x2U || devtype == 0x0U || devtype == 0x3U))
                    g_hda_pin = nid;
                if (!g_hda_pin) g_hda_pin = nid;
                npins++;
                hda_verb(cad, nid, 0x70500U); /* D0 */
                uint32_t pctl = 0x40U;        /* OUT enable */
                if (pcaps & (1U << 3)) pctl |= 0x80U; /* HP Drive Enable if supported */
                hda_verb(cad, nid, 0x70700U | pctl);
                hda_verb(cad, nid, 0x70C02U); /* EAPD enable (required for laptop internal speakers!) */
                hda_unmute_widget_amps(cad, nid, wcap);
            }
        }
    }
    kprintf("[HDA] Codec cad=%d ven=%04x:%04x afg=%u dacs=%u mix=%u pins=%u gpio=%u corb=%d\n",
            cad, (vid >> 16) & 0xFFFFU, vid & 0xFFFFU,
            (unsigned)afg, ndacs, nmix, npins, num_gpio, g_hda_use_corb ? 1 : 0);
}

/* Stop and reset Output Stream 0 DMA (caller holds g_hda_lock) */
static void hda_stop_hw(void) {
    uint32_t sd = 0x80U + (uint32_t)g_hda_iss * 0x20U;
    hda_w8(sd + 0x00, 0x00U); /* RUN = 0 */
    for (int t = 0; t < 20000 && (hda_r8(sd + 0x00) & 0x02U); t++) cpu_pause();
    hda_w8(sd + 0x02, 0x00U); /* clear stream tag */
    hda_w8(sd + 0x03, 0x1CU); /* clear SD_STS */
    hda_w8(sd + 0x00, 0x01U); /* SRST = 1 */
    for (int t = 0; t < 20000 && !(hda_r8(sd + 0x00) & 0x01U); t++) cpu_pause();
    hda_w8(sd + 0x00, 0x00U); /* SRST = 0 */
    for (int t = 0; t < 20000 && (hda_r8(sd + 0x00) & 0x01U); t++) cpu_pause();
    hda_w8(sd + 0x03, 0x1CU); /* clear SD_STS */
}

static int hda_open(uint32_t rate, uint8_t ch, uint8_t bits) {
    g_aud_rate = (rate >= 4000U && rate <= 48000U) ? rate : 11025U;
    g_aud_ch   = (ch == 2) ? 2 : 1;
    g_aud_bits = (bits == 16) ? 16 : 8;
    kprintf("[HDA] Audio stream opened: %u Hz, %u ch, %u-bit\n", g_aud_rate, g_aud_ch, g_aud_bits);
    return 0;
}

static int hda_write_pcm(const void *samples, uint32_t bytes) {
    if (!samples || bytes == 0) return 0;
    g_hda_samples += bytes;
    if (!g_hda_base || g_hda_oss == 0 || !g_hda_pcm || !g_hda_silence || !g_hda_bdl || g_hda_pcm_cap < 256U)
        return (int)bytes;

    uint32_t frame_bytes = (uint32_t)g_aud_ch * (uint32_t)(g_aud_bits / 8U);
    if (frame_bytes == 0) frame_bytes = 1;
    uint32_t in_frames = bytes / frame_bytes;
    if (in_frames == 0) return (int)bytes;

    /* Resample to 48 kHz 16-bit signed stereo LE (up to g_hda_pcm_cap) */
    uint32_t max_frames = g_hda_pcm_cap / 4U;
    uint32_t out_frames = (uint32_t)(((uint64_t)in_frames * 48000ULL) / (uint64_t)g_aud_rate);
    if (out_frames > max_frames) out_frames = max_frames;
    if (out_frames < 64U) out_frames = 64U;
    uint32_t sound_cbl = (out_frames * 4U + 127U) & ~127U;
    if (sound_cbl < 256U) sound_cbl = 256U;
    if (sound_cbl > g_hda_pcm_cap) sound_cbl = g_hda_pcm_cap;

    uint64_t fl = spin_lock_irqsave(&g_hda_lock);
    hda_stop_hw();
    g_hda_playing = false;
    g_hda_tail_seen = false;

    const uint8_t *in8 = (const uint8_t *)samples;
    int16_t *out16 = (int16_t *)g_hda_pcm;
    kmemset(g_hda_pcm, 0, sound_cbl);
    for (uint32_t i = 0; i < out_frames; i++) {
        uint64_t pos = ((uint64_t)i * (uint64_t)g_aud_rate * 256ULL) / 48000ULL;
        uint32_t si = (uint32_t)(pos >> 8);
        uint32_t frac = (uint32_t)(pos & 0xFFU);
        if (si >= in_frames) { si = in_frames - 1U; frac = 0; }
        uint32_t si2 = (si + 1U < in_frames) ? (si + 1U) : si;
        const uint8_t *fp0 = in8 + si * frame_bytes;
        const uint8_t *fp1 = in8 + si2 * frame_bytes;
        int32_t l0 = 0, r0 = 0, l1 = 0, r1 = 0;
        if (g_aud_bits == 16) {
            l0 = (int16_t)((uint16_t)fp0[0] | ((uint16_t)fp0[1] << 8));
            r0 = (g_aud_ch == 2) ? (int16_t)((uint16_t)fp0[2] | ((uint16_t)fp0[3] << 8)) : l0;
            l1 = (int16_t)((uint16_t)fp1[0] | ((uint16_t)fp1[1] << 8));
            r1 = (g_aud_ch == 2) ? (int16_t)((uint16_t)fp1[2] | ((uint16_t)fp1[3] << 8)) : l1;
        } else {
            l0 = ((int32_t)fp0[0] - 128) * 256;
            r0 = (g_aud_ch == 2) ? (((int32_t)fp0[1] - 128) * 256) : l0;
            l1 = ((int32_t)fp1[0] - 128) * 256;
            r1 = (g_aud_ch == 2) ? (((int32_t)fp1[1] - 128) * 256) : l1;
        }
        int32_t l = l0 + (((l1 - l0) * (int32_t)frac) >> 8);
        int32_t r = r0 + (((r1 - r0) * (int32_t)frac) >> 8);
        if (l < -32768) l = -32768;
        if (l > 32767) l = 32767;
        if (r < -32768) r = -32768;
        if (r > 32767) r = 32767;
        out16[i * 2]     = (int16_t)l;
        out16[i * 2 + 1] = (int16_t)r;
    }

    /* 3-entry BDL: sound split across entries 0 & 1 (IOC=1 on entry 1), plus 128 KiB silent tail */
    uint32_t half = (sound_cbl / 2U) & ~127U;
    if (half < 128U) half = 128U;
    uint32_t rem = sound_cbl - half;
    g_hda_bdl[0] = (uint32_t)g_hda_pcm_phys;
    g_hda_bdl[1] = (uint32_t)(g_hda_pcm_phys >> 32);
    g_hda_bdl[2] = half;
    g_hda_bdl[3] = 0;
    uint64_t p2 = g_hda_pcm_phys + half;
    g_hda_bdl[4] = (uint32_t)p2;
    g_hda_bdl[5] = (uint32_t)(p2 >> 32);
    g_hda_bdl[6] = rem;
    g_hda_bdl[7] = 1U; /* IOC=1: sets SD_STS.BCIS right when sound ends */
    g_hda_bdl[8] = (uint32_t)g_hda_silence_phys;
    g_hda_bdl[9] = (uint32_t)(g_hda_silence_phys >> 32);
    g_hda_bdl[10] = HDA_SILENCE_BYTES;
    g_hda_bdl[11] = 0;

    uint32_t total_cbl = sound_cbl + HDA_SILENCE_BYTES;
    uint32_t sd = 0x80U + (uint32_t)g_hda_iss * 0x20U;
    hda_w8(sd + 0x03, 0x1CU);      /* clear SD_STS */
    hda_w32(sd + 0x08, total_cbl); /* SD_CBL */
    hda_w16(sd + 0x0C, 2U);        /* SD_LVI = 2 (3 BDL entries) */
    hda_w16(sd + 0x12, 0x0011U);   /* SD_FMT = 48 kHz, 16-bit, stereo */
    hda_w32(sd + 0x18, (uint32_t)g_hda_bdl_phys);
    hda_w32(sd + 0x1C, (uint32_t)(g_hda_bdl_phys >> 32));
    hda_w8(sd + 0x02, 0x10U);      /* Stream tag 1 */
    __asm__ volatile("mfence" ::: "memory");
    hda_w8(sd + 0x00, 0x02U);      /* RUN = 1 */

    uint64_t dur_ms = ((uint64_t)sound_cbl * 1000ULL + 191999ULL) / 192000ULL;
    g_hda_sound_bytes = sound_cbl;
    g_hda_last_lpib = 0;
    g_hda_start_ms = timer_ms();
    g_hda_dur_ms = dur_ms;
    g_hda_tail_seen = false;
    g_hda_tail_ms = 0;
    g_hda_playing = true;
    spin_unlock_irqrestore(&g_hda_lock, fl);

    kprintf("[HDA] DMA playback active: %u B input (%u Hz %uch %u-bit) -> %u B + %u B silence 48kHz S16LE stereo (~%lu ms, dac=%u)\n",
            bytes, g_aud_rate, g_aud_ch, g_aud_bits, sound_cbl, (unsigned)HDA_SILENCE_BYTES,
            (unsigned long)dur_ms, (unsigned)g_hda_dac);
    return (int)bytes;
}

/* Leave Output Stream 0 running on close so non-blocking one-shot sounds finish;
 * hda_poll() halts DMA at end of playback and hda_stop() cancels immediately. */
static void hda_close(void) {}

static void hda_stop(void) {
    uint64_t fl = spin_lock_irqsave(&g_hda_lock);
    bool was = g_hda_playing;
    if (g_hda_pcm && g_hda_sound_bytes > 0) {
        kmemset(g_hda_pcm, 0, g_hda_sound_bytes);
        __asm__ volatile("mfence" ::: "memory");
    }
    if (g_hda_base && g_hda_oss > 0) {
        hda_stop_hw();
    }
    g_hda_playing = false;
    g_hda_tail_seen = false;
    g_hda_sound_bytes = 0;
    g_hda_last_lpib = 0;
    spin_unlock_irqrestore(&g_hda_lock, fl);
    if (was) {
        kprintf("[HDA] DMA playback stopped by caller\n");
    }
}

static void hda_poll(void) {
    if (!g_hda_playing) return;
    uint64_t fl = spin_lock_irqsave(&g_hda_lock);
    if (!g_hda_playing || !g_hda_base || g_hda_oss == 0) {
        spin_unlock_irqrestore(&g_hda_lock, fl);
        return;
    }
    uint32_t sd = 0x80U + (uint32_t)g_hda_iss * 0x20U;
    uint8_t sts = hda_r8(sd + 0x03);
    uint32_t lpib = hda_r32(sd + 0x04);
    uint64_t now = timer_ms();

    if (!g_hda_tail_seen) {
        if ((sts & 0x04U) || (lpib >= g_hda_sound_bytes) ||
            (g_hda_last_lpib >= (g_hda_sound_bytes / 2U) && lpib < g_hda_last_lpib)) {
            hda_w8(sd + 0x03, 0x04U); /* clear BCIS */
            if (g_hda_pcm && g_hda_sound_bytes > 0) {
                kmemset(g_hda_pcm, 0, g_hda_sound_bytes);
                __asm__ volatile("mfence" ::: "memory");
            }
            g_hda_tail_seen = true;
            g_hda_tail_ms = now;
        } else if ((now - g_hda_start_ms) >= (g_hda_dur_ms + 500ULL) &&
                   (lpib == 0 || (now - g_hda_start_ms) >= (g_hda_dur_ms * 2ULL + 500ULL))) {
            if (g_hda_pcm && g_hda_sound_bytes > 0) {
                kmemset(g_hda_pcm, 0, g_hda_sound_bytes);
                __asm__ volatile("mfence" ::: "memory");
            }
            hda_stop_hw();
            g_hda_playing = false;
            g_hda_sound_bytes = 0;
            g_hda_last_lpib = 0;
            spin_unlock_irqrestore(&g_hda_lock, fl);
            kprintf("[HDA] DMA playback finished (timer fallback)\n");
            return;
        }
        g_hda_last_lpib = lpib;
    }
    if (g_hda_tail_seen) {
        if ((now - g_hda_tail_ms) >= 50ULL || lpib >= (g_hda_sound_bytes + 8192U) || lpib < g_hda_sound_bytes) {
            hda_stop_hw();
            g_hda_playing = false;
            g_hda_tail_seen = false;
            g_hda_sound_bytes = 0;
            g_hda_last_lpib = 0;
            spin_unlock_irqrestore(&g_hda_lock, fl);
            kprintf("[HDA] DMA playback finished (one-shot complete)\n");
            return;
        }
    }
    spin_unlock_irqrestore(&g_hda_lock, fl);
}

static const uk_audio_ops_t g_hda_ops = {
    .name = "intel_hda",
    .open = hda_open,
    .write_pcm = hda_write_pcm,
    .close = hda_close,
    .stop = hda_stop,
    .poll = hda_poll,
};

int hda_driver_init(void) {
    int found = 0;
    for (int i = 0; i < pci_dev_count(); i++) {
        const pci_dev_t *d = pci_get_dev(i);
        if (d && d->class_code == 0x04 && (d->subclass == 0x03 || d->subclass == 0x01)) {
            if (d->bar[0]) {
                pci_enable_busmaster(d);
                vmm_map_mmio(d->bar[0], 0x4000);
                if (d->subclass == 0x03) {
                    g_hda_base = (volatile uint8_t *)(uintptr_t)d->bar[0];
                    /* Clear Intel PCH TCSEL (offset 0x44, bits 2:0) so audio DMA uses TC0 */
                    uint32_t tcsel = pci_cfg_read32(d->bus, d->dev, d->func, 0x44);
                    if (tcsel != 0xFFFFFFFFU && (tcsel & 0x07U) != 0) {
                        pci_cfg_write32(d->bus, d->dev, d->func, 0x44, tcsel & ~0x07U);
                    }
                    /* Clear SSYNC (offset 0x38) so streams are not held paused */
                    hda_w32(0x38, 0x00000000U);
                    /* Bring HDA out of reset (GCTL.CRST = 1) with timer_ms() timeout */
                    hda_w32(0x08, hda_r32(0x08) | 1U);
                    uint64_t crst_t0 = timer_ms();
                    while (!(hda_r32(0x08) & 1U) && (timer_ms() - crst_t0) < 100ULL) cpu_pause();
                    timer_sleep_ms(5);
                    uint16_t statests = 0;
                    uint64_t sts_t0 = timer_ms();
                    while ((timer_ms() - sts_t0) < 100ULL) {
                        statests = hda_r16(0x0E);
                        if (statests != 0) break;
                        timer_sleep_ms(2);
                    }
                    uint16_t gcap = hda_r16(0x00);
                    g_hda_iss = (uint8_t)((gcap >> 8) & 0x0FU);
                    g_hda_oss = (uint8_t)((gcap >> 12) & 0x0FU);
                    hda_init_corb_rirb();
                    for (int cad = 0; cad < 15; cad++) {
                        if (statests & (1U << cad)) hda_setup_codec(cad);
                    }
                    g_hda_pcm = (uint8_t *)dma_alloc_coherent(HDA_PCM_CAP, &g_hda_pcm_phys);
                    if (g_hda_pcm) {
                        g_hda_pcm_cap = HDA_PCM_CAP;
                    } else {
                        g_hda_pcm = (uint8_t *)dma_alloc_coherent(262144U, &g_hda_pcm_phys);
                        g_hda_pcm_cap = g_hda_pcm ? 262144U : 0;
                    }
                    g_hda_silence = (uint8_t *)dma_alloc_coherent(HDA_SILENCE_BYTES, &g_hda_silence_phys);
                    g_hda_bdl = (uint32_t *)dma_alloc_coherent(4096, &g_hda_bdl_phys);
                    kprintf("[HDA] Intel HD Audio %02x:%02x.%u ven=%04x dev=%04x corb=%d STATESTS=0x%x codec=%d afg=%u dac=%u pin=%u iss=%u oss=%u pcm=%uK\n",
                            d->bus, d->dev, d->func, d->vendor_id, d->device_id,
                            g_hda_use_corb ? 1 : 0, statests, g_hda_codec, (unsigned)g_hda_afg, (unsigned)g_hda_dac,
                            (unsigned)g_hda_pin, (unsigned)g_hda_iss, (unsigned)g_hda_oss,
                            (unsigned)(g_hda_pcm_cap / 1024U));
                } else {
                    kprintf("[AUDIO] Legacy/AC97 audio controller %02x:%02x.%u\n", d->bus, d->dev, d->func);
                }
                found = 1;
            }
        }
    }
    if (found) uk_audio_register(&g_hda_ops);
    return 0;
}

int printer_driver_init(void) {
    uk_printer_register(&g_default_prn);
    return 0;
}

/* USB Printer Class 1.0 (0x07) Driver — Epson, HP, Canon & Generic */
typedef struct {
    bool           used;
    uk_usb_iface_t iface;
    uint16_t       vid;
    uint16_t       pid;
    char           vendor[16];
    char           dev_id[256];
    uint8_t        last_port_status;
    uint32_t       total_bytes;
    uint32_t       job_count;
} usb_prn_dev_t;

static usb_prn_dev_t g_usb_prns[4];
static int g_usb_prn_count = 0;

static bool up_ci_contains(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return false;
    for (int i = 0; hay[i]; i++) {
        int k = 0;
        while (needle[k] && hay[i + k]) {
            char a = hay[i + k];
            char b = needle[k];
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
            k++;
        }
        if (!needle[k]) return true;
    }
    return false;
}

static const char *usb_prn_vendor_name(uint16_t vid, const char *dev_id) {
    if (vid == 0x04B8U) return "Epson";
    if (vid == 0x03F0U) return "HP";
    if (vid == 0x04A9U) return "Canon";
    if (up_ci_contains(dev_id, "EPSON")) return "Epson";
    if (up_ci_contains(dev_id, "HEWLETT") || up_ci_contains(dev_id, "MFG:HP")) return "HP";
    if (up_ci_contains(dev_id, "CANON")) return "Canon";
    return "USB-Generic";
}

static void usb_prn_query_id(usb_prn_dev_t *d) {
    uint8_t idbuf[258];
    kmemset(idbuf, 0, sizeof(idbuf));
    uint16_t widx = (uint16_t)((uint16_t)d->iface.iface_num << 8);
    if (xhci_control_xfer(&d->iface, 0xA1, 0x00, 0, widx, idbuf, 256) == 0) {
        uint16_t idlen = (uint16_t)(((uint16_t)idbuf[0] << 8) | idbuf[1]);
        if (idlen >= 2U) {
            uint32_t pay = (uint32_t)(idlen - 2U);
            if (pay > 255U) pay = 255U;
            for (uint32_t i = 0; i < pay; i++) {
                uint8_t c = idbuf[2U + i];
                if (c < 0x20U || c > 0x7EU) c = ' ';
                d->dev_id[i] = (char)c;
            }
            d->dev_id[pay] = '\0';
        }
    }
}

static int usb_prn_get_status(void) {
    if (g_usb_prn_count <= 0) return 1;
    usb_prn_dev_t *d = &g_usb_prns[0];
    uint8_t st = 0x18U;
    if (xhci_control_xfer(&d->iface, 0xA1, 0x01, 0, d->iface.iface_num, &st, 1) == 0) {
        d->last_port_status = st;
        if ((st & 0x18U) == 0x18U && !(st & 0x20U)) return 0; /* online & ready */
        return (int)(st ? st : 1U);
    }
    return 0; /* fallback online if control poll unsupported */
}

static int usb_prn_reset(void) {
    if (g_usb_prn_count <= 0) return -1;
    usb_prn_dev_t *d = &g_usb_prns[0];
    int rc = xhci_control_xfer(&d->iface, 0x21, 0x02, 0, d->iface.iface_num, NULL, 0);
    return (rc == 0) ? 0 : -1;
}

static int usb_prn_write(const void *data, uint32_t len) {
    if (g_usb_prn_count <= 0) return spool_write(data, len);
    usb_prn_dev_t *d = &g_usb_prns[0];
    if (!d->iface.ep_out) return spool_write(data, len);
    if (!data || len == 0) return 0;
    const uint8_t *p = (const uint8_t *)data;
    uint32_t done = 0;
    while (done < len) {
        uint32_t chunk = len - done;
        if (chunk > 16384U) chunk = 16384U;
        uint32_t act = 0;
        int rc = xhci_bulk_xfer(&d->iface, false, (void *)(p + done), chunk, &act);
        if (rc != 0) return -1;
        uint32_t step = (act > 0) ? act : chunk;
        done += step;
        d->total_bytes += step;
    }
    return (int)done;
}

static int usb_prn_read(void *buf, uint32_t max_len) {
    if (g_usb_prn_count <= 0 || !buf || max_len == 0) return 0;
    usb_prn_dev_t *d = &g_usb_prns[0];
    if (!d->iface.ep_in) return 0;
    uint32_t want = (max_len > 4096U) ? 4096U : max_len;
    uint32_t act = 0;
    int rc = xhci_bulk_xfer(&d->iface, true, buf, want, &act);
    return (rc == 0) ? (int)act : 0;
}

static int usb_prn_flush(void) {
    if (g_usb_prn_count > 0) g_usb_prns[0].job_count++;
    return 0;
}

static uint32_t usb_prn_total(void) {
    return (g_usb_prn_count > 0) ? g_usb_prns[0].total_bytes : 0U;
}

static uint32_t usb_prn_jobs(void) {
    return (g_usb_prn_count > 0) ? g_usb_prns[0].job_count : 0U;
}

static int usb_prn_get_info(char *out_buf, uint32_t max_len) {
    if (!out_buf || max_len == 0 || g_usb_prn_count <= 0) return -1;
    usb_prn_dev_t *d = &g_usb_prns[0];
    ksnprintf(out_buf, max_len,
              "usb|vid=%04x|pid=%04x|vendor=%s|status=0x%02x|id=%s",
              (unsigned)d->vid, (unsigned)d->pid, d->vendor,
              (unsigned)d->last_port_status, d->dev_id);
    return (int)kstrlen(out_buf);
}

static const uk_printer_ops_t g_usb_prn_ops = {
    .name = "usb_printer",
    .write_bytes = usb_prn_write,
    .get_status = usb_prn_get_status,
    .reset = usb_prn_reset,
    .flush_job = usb_prn_flush,
    .total_bytes = usb_prn_total,
    .job_count = usb_prn_jobs,
    .read_bytes = usb_prn_read,
    .get_device_info = usb_prn_get_info,
};

void usb_printer_bind(uk_usb_iface_t *u) {
    if (!u || g_usb_prn_count >= 4) return;
    usb_prn_dev_t *d = &g_usb_prns[g_usb_prn_count++];
    kmemset(d, 0, sizeof(*d));
    d->used = true;
    d->iface = *u; /* deep copy — caller's uk_usb_iface_t is stack-allocated */
    d->vid = u->vendor_id;
    d->pid = u->product_id;
    d->last_port_status = 0x18U;
    usb_prn_query_id(d);
    const char *vname = usb_prn_vendor_name(d->vid, d->dev_id);
    kstrncpy(d->vendor, vname, sizeof(d->vendor) - 1);
    d->vendor[sizeof(d->vendor) - 1] = '\0';
    (void)usb_prn_get_status();
    if (g_usb_prn_count == 1) {
        uk_printer_register(&g_usb_prn_ops);
    }
    kprintf("[USB-PRN] Bound %s USB Printer slot=%u iface=%u vid=%04x pid=%04x ep_out=%u ep_in=%u status=0x%02x id='%s'\n",
            d->vendor, u->slot_id, u->iface_num, d->vid, d->pid,
            u->ep_out, u->ep_in, (unsigned)d->last_port_status, d->dev_id);
}
