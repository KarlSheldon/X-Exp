#ifndef AMIGA_CHIPSET_HLE_H
#define AMIGA_CHIPSET_HLE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* ============================================================================
 * Host-Side HLE Amiga OCS/ECS/AGA Chipset Subsystem
 *
 * Emulates:
 *   - Custom chips ($00DFF000..$00DFF1FE): DMACON, INTENA, INTREQ, ADKCON,
 *     VPOSR/VHPOSR, LISAID, immediate hardware Blitter (area + fill + line),
 *     Copper (MOVE/WAIT/SKIP + CDANG), Denise/Lisa/AGA bitplanes (1..8 planes,
 *     EHB, HAM6, HAM8, Dual Playfield, 256-color 24-bit BPLCON3 palette),
 *     8 hardware sprites (4-color & attached 16-color), CLXCON/CLXDAT,
 *     Paula 4-channel DMA audio, JOY0DAT/JOY1DAT/POTGO/POTGOR, SERDAT/SERDATR,
 *     DSKPTH/L/DSKLEN/DSKSYNC/DSKBYTR.
 *   - Dual CIA-8520: CIA-A ($00BFE001..$00BFEFF1) & CIA-B ($00BFD000..$00BFDF00).
 *   - BattClock RTC ($00DC0000..$00DC003F) Ricoh/OKI 4-bit BCD registers.
 *   - Paravirtual control/status page PV_CHIPSET_BASE ($FF00F000).
 *
 * Pure freestanding C11 (zero libc, zero float, zero VLAs, zero GNU attrs).
 * ============================================================================ */

#define PV_CHIPSET_BASE       0xFF00F000U

#define PV_CS_CMD             0x00U
#define PV_CS_CTL             0x04U
#define PV_CS_STATUS          0x08U
#define PV_CS_VBEAM           0x0CU
#define PV_CS_JOY0            0x10U
#define PV_CS_JOY1            0x14U
#define PV_CS_LAST_KEY        0x18U
#define PV_CS_KEYMAP0         0x1CU
#define PV_CS_KEYMAP1         0x20U
#define PV_CS_KEYMAP2         0x24U
#define PV_CS_KEYMAP3         0x28U
#define PV_CS_ARG0            0x2CU
#define PV_CS_ARG1            0x30U
#define PV_CS_ARG2            0x34U
#define PV_CS_ARG3            0x38U
#define PV_CS_RES             0x3CU
#define PV_CS_BLIT_CNT        0x40U
#define PV_CS_COP_CNT         0x44U
#define PV_CS_AUD_FRAMES      0x48U
#define PV_CS_RTG_FRAMES      0x4CU

/* PV_CS_CMD commands */
#define CS_CMD_RESET          1U
#define CS_CMD_PRESENT_RTG    2U
#define CS_CMD_RUN_COPPER     3U
#define CS_CMD_MIX_AUDIO      4U
#define CS_CMD_SET_USER_COP   5U /* ARG0=guest PA of (reg16,val16) pairs, ARG1=pair count */
#define CS_CMD_AUD_PLAY       6U /* ARG0=ch 0..3, ARG1=guest PA, ARG2=len_bytes, ARG3=(per<<16)|vol */
#define CS_CMD_AUD_STOP       7U /* ARG0=channel bitmask 0..3 */
#define CS_CMD_AUD_PERVOL     8U /* ARG0=channel bitmask 0..3, ARG1=(per<<16)|vol */
#define CS_CMD_SET_MASTER_VOL 9U /* ARG0=0..64 */

/* PV_CS_CTL flags */
#define CS_CTL_RTG_TAKEOVER   (1U << 0)
#define CS_CTL_PAULA_EN       (1U << 1)
#define CS_CTL_AUTO_PRESENT   (1U << 2)
#define CS_CTL_IRQ_DELIVERY   (1U << 3)

/* PV_CS_STATUS flags */
#define CS_STAT_AUD_MASK      0x0000000FU
#define CS_STAT_RTG_ACTIVE    (1U << 4)
#define CS_STAT_BPL_SHIFT     8U
#define CS_STAT_BPL_MASK      (0x0FU << CS_STAT_BPL_SHIFT)
#define CS_STAT_LED           (1U << 12)

/* lowlevel.library JP_* constants (NDK 3.2R4 libraries/lowlevel.h) */
#define CS_JP_TYPE_NOTAVAIL   0x00000000U
#define CS_JP_TYPE_GAMECTLR   0x10000000U
#define CS_JP_TYPE_MOUSE      0x20000000U
#define CS_JP_TYPE_JOYSTK     0x30000000U
#define CS_JPF_BUTTON_BLUE    (1U << 23) /* RMB / fire2 */
#define CS_JPF_BUTTON_RED     (1U << 22) /* LMB / fire1 */
#define CS_JPF_BUTTON_YELLOW  (1U << 21)
#define CS_JPF_BUTTON_GREEN   (1U << 20)
#define CS_JPF_BUTTON_FORWARD (1U << 19)
#define CS_JPF_BUTTON_REVERSE (1U << 18)
#define CS_JPF_BUTTON_PLAY    (1U << 17)
#define CS_JPF_JOY_UP         (1U << 3)
#define CS_JPF_JOY_DOWN       (1U << 2)
#define CS_JPF_JOY_LEFT       (1U << 1)
#define CS_JPF_JOY_RIGHT      (1U << 0)

#define CS_PAL_CLOCK_HZ       3546895U
#define CS_MIX_RATE_HZ        44100U
#define CS_CIA_E_CLOCK_HZ     709379U
#define CS_MAX_USER_COP       512U

/* INTREQ / INTENA bits */
#define CS_INT_TBE            (1U << 0)
#define CS_INT_DSKBLK         (1U << 1)
#define CS_INT_SOFT           (1U << 2)
#define CS_INT_PORTS          (1U << 3)
#define CS_INT_COPER          (1U << 4)
#define CS_INT_VERTB          (1U << 5)
#define CS_INT_BLIT           (1U << 6)
#define CS_INT_AUD0           (1U << 7)
#define CS_INT_AUD1           (1U << 8)
#define CS_INT_AUD2           (1U << 9)
#define CS_INT_AUD3           (1U << 10)
#define CS_INT_RBF            (1U << 11)
#define CS_INT_DSKSYN         (1U << 12)
#define CS_INT_EXTER          (1U << 13)
#define CS_INT_INTEN          (1U << 14)

/* DMACON bits */
#define CS_DMA_AUD0EN         (1U << 0)
#define CS_DMA_AUD1EN         (1U << 1)
#define CS_DMA_AUD2EN         (1U << 2)
#define CS_DMA_AUD3EN         (1U << 3)
#define CS_DMA_DSKEN          (1U << 4)
#define CS_DMA_SPREN          (1U << 5)
#define CS_DMA_BLTEN          (1U << 6)
#define CS_DMA_COPEN          (1U << 7)
#define CS_DMA_BPLEN          (1U << 8)
#define CS_DMA_DMAEN          (1U << 9)
#define CS_DMA_BLTPRI         (1U << 10)
#define CS_DMA_BZERO          (1U << 13)
#define CS_DMA_BBUSY          (1U << 14)

typedef struct amiga_chipset_host_ops {
    void (*on_rtg_present)(void *ctx, const uint32_t *argb32, uint32_t w, uint32_t h);
    void (*on_audio_pcm)(void *ctx, const int16_t *stereo_s16le, uint32_t frames, uint32_t rate);
    void (*on_serial_tx)(void *ctx, uint8_t ch);
    int  (*on_serial_rx)(void *ctx);
    void (*on_rtc_read)(void *ctx, uint16_t *year, uint8_t *month, uint8_t *day,
                        uint8_t *hour, uint8_t *min, uint8_t *sec, uint8_t *wday);
    void (*on_jit_invalidate)(void *ctx, uint32_t pa, uint32_t bytes);
    void (*on_irq_level)(void *ctx, int ipl);
    uint32_t (*on_dma_translate)(void *ctx, uint32_t va);
    void *ctx;
} amiga_chipset_host_ops_t;

typedef struct cs_paula_ch {
    uint32_t lc;
    uint16_t len_words;
    uint16_t per;
    uint16_t vol;
    uint16_t dat;
    uint32_t cur_ptr;
    uint32_t rem_bytes;
    uint32_t phase_16_16;
    int32_t  last_sample;
    uint8_t  active;
    uint8_t  one_shot;
    uint8_t  pad[2];
} cs_paula_ch_t;

typedef struct cs_cia {
    uint8_t  pra, prb, ddra, ddrb;
    uint16_t ta_cnt, ta_latch;
    uint16_t tb_cnt, tb_latch;
    uint32_t tod_cnt, tod_alarm, tod_latch;
    uint8_t  tod_latched;
    uint8_t  tod_stopped;
    uint8_t  sdr;
    uint8_t  icr_data;
    uint8_t  icr_mask;
    uint8_t  cra, crb;
    uint8_t  pad;
} cs_cia_t;

typedef struct cs_cop_pair {
    uint16_t reg;
    uint16_t val;
} cs_cop_pair_t;

typedef struct amiga_chipset_hle {
    uint16_t custom[256];
    uint16_t dmacon;
    uint16_t intena;
    uint16_t intreq;
    uint16_t adkcon;
    uint16_t clxdat;
    uint16_t dsklen_prev;
    uint8_t  dsklen_armed;
    uint8_t  blt_zero;
    uint8_t  lof;
    uint8_t  master_vol; /* 0..64 */

    uint32_t palette_aga[256]; /* 0x00RRGGBB */

    uint32_t vpos;
    uint32_t hpos;
    uint64_t last_tick_ms;
    uint64_t vblank_count;
    uint32_t cia_e_rem; /* fractional ms->E-clock accumulator */
    uint32_t aud_rem_ms;
    uint32_t vblank_rem_ms;

    cs_paula_ch_t aud[4];
    cs_cia_t      cia[2]; /* 0 = CIA-A ($BFE001), 1 = CIA-B ($BFD000) */

    /* Live HID input state */
    int32_t  mouse_x;
    int32_t  mouse_y;
    uint8_t  mouse_buttons; /* bit 0=LMB, bit 1=RMB, bit 2=MMB */
    uint8_t  joy1_dirs;     /* CS_JPF_JOY_UP/DOWN/LEFT/RIGHT */
    uint16_t joy1_buttons;  /* bit 0=red, bit 1=blue, bit 2=yellow, bit 3=green, etc. */
    uint16_t last_rawkey;   /* 0xFFFF = none */
    uint16_t key_qualifiers;
    uint32_t key_bitmap[4]; /* 128 Amiga rawkeys */

    /* Optional user Copper list submitted via PV_CS_CMD = 5 */
    cs_cop_pair_t user_cop[CS_MAX_USER_COP];
    uint32_t      user_cop_count;

    /* PV_CHIPSET control page state */
    uint32_t pv_ctl;
    uint32_t pv_arg[4];
    uint32_t pv_res;

    /* Telemetry */
    uint32_t blit_count;
    uint32_t cop_count;
    uint32_t aud_frames;
    uint32_t rtg_frames;

    /* Guest RAM & host RTG surface */
    uint8_t  *ram;
    uint32_t  ram_size;
    uint32_t *rtg_buf;
    uint32_t  rtg_max_w;
    uint32_t  rtg_max_h;
    uint32_t  rtg_last_w;
    uint32_t  rtg_last_h;
    uint8_t   rtg_active;
    uint8_t   bpl_written;
    uint8_t   pad_end[2];

    amiga_chipset_host_ops_t ops;
} amiga_chipset_hle_t;

void     amiga_chipset_hle_init(amiga_chipset_hle_t *cs,
                                uint8_t *ram, uint32_t ram_size,
                                uint32_t *rtg_buf, uint32_t rtg_max_w, uint32_t rtg_max_h,
                                const amiga_chipset_host_ops_t *ops);
void     amiga_chipset_hle_reset(amiga_chipset_hle_t *cs);

/* Direct hardware register access (off is offset within 4 KiB page) */
uint32_t amiga_chipset_hle_custom_read(amiga_chipset_hle_t *cs, uint32_t off, int size);
void     amiga_chipset_hle_custom_write(amiga_chipset_hle_t *cs, uint32_t off, int size, uint32_t val);

uint32_t amiga_chipset_hle_cia_read(amiga_chipset_hle_t *cs, int is_b, uint32_t off, int size);
void     amiga_chipset_hle_cia_write(amiga_chipset_hle_t *cs, int is_b, uint32_t off, int size, uint32_t val);

uint32_t amiga_chipset_hle_rtc_read(amiga_chipset_hle_t *cs, uint32_t off, int size);
void     amiga_chipset_hle_rtc_write(amiga_chipset_hle_t *cs, uint32_t off, int size, uint32_t val);

/* Paravirtual control page ($FF00F000) */
uint32_t amiga_chipset_hle_pv_read(amiga_chipset_hle_t *cs, uint32_t off);
void     amiga_chipset_hle_pv_write(amiga_chipset_hle_t *cs, uint32_t off, uint32_t val);

/* Live HID input feeds */
void     amiga_chipset_hle_feed_hid_mouse(amiga_chipset_hle_t *cs, int32_t dx, int32_t dy, uint8_t buttons);
void     amiga_chipset_hle_feed_hid_key(amiga_chipset_hle_t *cs, uint8_t rawkey, uint16_t qualifiers);
void     amiga_chipset_hle_feed_joy1(amiga_chipset_hle_t *cs, uint8_t dirs, uint16_t buttons);

/* Direct engine entry points (also used by host unit tests) */
void     amiga_chipset_hle_exec_blitter(amiga_chipset_hle_t *cs, uint16_t width_words, uint16_t height_lines);
uint32_t amiga_chipset_hle_run_copper(amiga_chipset_hle_t *cs, uint32_t list_addr, uint32_t stop_vpos, uint32_t max_insns);
bool     amiga_chipset_hle_render_frame(amiga_chipset_hle_t *cs, bool force_present);
uint32_t amiga_chipset_hle_mix_audio(amiga_chipset_hle_t *cs, int16_t *out_stereo, uint32_t max_frames);
void     amiga_chipset_hle_tick(amiga_chipset_hle_t *cs, uint64_t now_ms);

/* Helpers */
int      amiga_chipset_hle_pending_ipl(const amiga_chipset_hle_t *cs);
uint32_t amiga_chipset_hle_joyport_state(const amiga_chipset_hle_t *cs, uint32_t port);

#endif /* AMIGA_CHIPSET_HLE_H */
