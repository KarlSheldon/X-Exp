#include "ukernel.h"

/* Loadable ELF64 Intel ICH/AC'97 Audio Expansion Module (.kmod)
 * Activates when PCI class 0x04:0x01 is present; otherwise stays on standby beside Intel HDA. */

const char kmod_desc[] = "Intel ICH/AC'97 Audio Expansion Driver v1.0 (.kmod)";

#define AC97_NAM_RESET      0x00
#define AC97_NAM_MASTER_VOL 0x02
#define AC97_NAM_PCM_VOL    0x18
#define AC97_NAM_EXT_CTRL   0x2A
#define AC97_NAM_PCM_RATE   0x2C
#define AC97_NABM_POBDBAR   0x10
#define AC97_NABM_POLVI     0x15
#define AC97_NABM_POCTRL    0x1B
#define AC97_NABM_GLB_CTRL  0x2C

typedef struct {
    uint32_t addr;
    uint16_t samples;
    uint16_t flags;
} ac97_bdl_t;

static uint16_t g_nam = 0, g_nabm = 0;
static ac97_bdl_t *g_bdl = NULL;
static uint64_t g_bdl_phys = 0;
static uint8_t *g_pcm = NULL;
static uint64_t g_pcm_phys = 0;
static uint32_t g_rate = 44100;
static uint8_t  g_ch = 2, g_bits = 16;
static bool     g_active = false;

static int ac97_open(uint32_t rate, uint8_t ch, uint8_t bits) {
    g_rate = (rate >= 8000U && rate <= 48000U) ? rate : 44100U;
    g_ch   = (ch == 2) ? 2 : 1;
    g_bits = (bits == 16) ? 16 : 8;
    if (g_nam) uk_outw((uint16_t)(g_nam + AC97_NAM_PCM_RATE), (uint16_t)g_rate);
    return 0;
}

static int ac97_write_pcm(const void *samples, uint32_t bytes) {
    if (!g_active || !samples || !g_pcm || !g_bdl || bytes == 0) return (int)bytes;
    uint32_t frame_bytes = (uint32_t)g_ch * (uint32_t)(g_bits / 8U);
    if (frame_bytes == 0) frame_bytes = 1;
    uint32_t in_frames = bytes / frame_bytes;
    if (in_frames > 16384U) in_frames = 16384U;
    int16_t *dst = (int16_t *)g_pcm;
    const uint8_t *src = (const uint8_t *)samples;
    for (uint32_t i = 0; i < in_frames; i++) {
        const uint8_t *fp = src + i * frame_bytes;
        int16_t l = (g_bits == 16) ? (int16_t)((uint16_t)fp[0] | ((uint16_t)fp[1] << 8))
                                   : (int16_t)(((int)fp[0] - 128) * 256);
        int16_t r = (g_ch == 2)
                    ? ((g_bits == 16) ? (int16_t)((uint16_t)fp[2] | ((uint16_t)fp[3] << 8))
                                      : (int16_t)(((int)fp[1] - 128) * 256))
                    : l;
        dst[i * 2] = l;
        dst[i * 2 + 1] = r;
    }
    g_bdl[0].addr = (uint32_t)g_pcm_phys;
    g_bdl[0].samples = (uint16_t)(in_frames * 2U);
    g_bdl[0].flags = 0x4000U; /* BUP */
    uk_outb((uint16_t)(g_nabm + AC97_NABM_POCTRL), 0x02U); /* RR */
    timer_sleep_ms(1);
    uk_outl((uint16_t)(g_nabm + AC97_NABM_POBDBAR), (uint32_t)g_bdl_phys);
    uk_outb((uint16_t)(g_nabm + AC97_NABM_POLVI), 0U);
    uk_outb((uint16_t)(g_nabm + AC97_NABM_POCTRL), 0x01U); /* RPBM */
    return (int)bytes;
}

static void ac97_close(void) {}

static void ac97_stop(void) {
    if (g_active && g_nabm) {
        uk_outb((uint16_t)(g_nabm + AC97_NABM_POCTRL), 0x00U);
        uk_outb((uint16_t)(g_nabm + AC97_NABM_POCTRL), 0x02U);
    }
    if (g_pcm) kmemset(g_pcm, 0, 65536);
}

static const uk_audio_ops_t g_ac97_ops = {
    .name = "intel_ac97",
    .open = ac97_open,
    .write_pcm = ac97_write_pcm,
    .close = ac97_close,
    .stop = ac97_stop,
    .poll = NULL,
};

int kmod_init(void) {
    for (int i = 0; i < pci_dev_count(); i++) {
        const pci_dev_t *d = pci_get_dev(i);
        if (!d || d->class_code != 0x04 || d->subclass != 0x01) continue;
        if (!d->bar_is_io[0] || !d->bar_is_io[1] || !d->bar[0] || !d->bar[1]) continue;
        g_nam = (uint16_t)d->bar[0];
        g_nabm = (uint16_t)d->bar[1];
        pci_enable_busmaster(d);
        g_bdl = (ac97_bdl_t *)dma_alloc_coherent(4096, &g_bdl_phys);
        g_pcm = (uint8_t *)dma_alloc_coherent(65536, &g_pcm_phys);
        if (!g_bdl || !g_pcm) break;

        uk_outl((uint16_t)(g_nabm + AC97_NABM_GLB_CTRL), 0x02U); /* cold reset off */
        timer_sleep_ms(5);
        uk_outw((uint16_t)(g_nam + AC97_NAM_RESET), 0);
        uk_outw((uint16_t)(g_nam + AC97_NAM_MASTER_VOL), 0x0000U);
        uk_outw((uint16_t)(g_nam + AC97_NAM_PCM_VOL), 0x0000U);
        uk_outw((uint16_t)(g_nam + AC97_NAM_EXT_CTRL), 0x0001U); /* VRA */
        g_active = true;
        uk_audio_register(&g_ac97_ops);
        kprintf("[KMOD-AC97] AC'97 audio online (%02x:%02x.%u ven=%04x dev=%04x nam=0x%x nabm=0x%x)\n",
                d->bus, d->dev, d->func, d->vendor_id, d->device_id, g_nam, g_nabm);
        return 0;
    }
    kprintf("[KMOD-AC97] AC'97 expansion module loaded (standby; %s active)\n",
            uk_audio_get() ? uk_audio_get()->name : "no audio");
    return 0;
}

int kmod_exit(void) {
    if (g_active && g_nabm) {
        uk_outb((uint16_t)(g_nabm + AC97_NABM_POCTRL), 0x00U);
        g_active = false;
    }
    kprintf("[KMOD-AC97] AC'97 expansion module unloaded.\n");
    return 0;
}
