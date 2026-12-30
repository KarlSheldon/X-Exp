#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "amiga_chipset_hle.h"

static int g_fails = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "[FAIL] line %d: %s\n", __LINE__, (msg)); \
        g_fails++; \
    } \
} while (0)

typedef struct test_ctx {
    uint32_t rtg_present_cnt;
    uint32_t rtg_last_w, rtg_last_h;
    uint32_t audio_calls;
    uint32_t audio_frames;
    int32_t  max_abs_l, max_abs_r;
    uint32_t jit_inval_cnt;
    uint32_t jit_last_pa, jit_last_bytes;
    int      last_ipl;
    uint8_t  ser_tx_buf[64];
    uint32_t ser_tx_len;
    int      ser_rx_val;
} test_ctx_t;

static void cb_rtg(void *c, const uint32_t *argb, uint32_t w, uint32_t h) {
    test_ctx_t *t = (test_ctx_t *)c;
    (void)argb;
    t->rtg_present_cnt++;
    t->rtg_last_w = w;
    t->rtg_last_h = h;
}
static void cb_aud(void *c, const int16_t *pcm, uint32_t frames, uint32_t rate) {
    test_ctx_t *t = (test_ctx_t *)c;
    (void)rate;
    t->audio_calls++;
    t->audio_frames += frames;
    for (uint32_t i = 0; i < frames; i++) {
        int32_t l = pcm[i * 2U]; if (l < 0) l = -l;
        int32_t r = pcm[i * 2U + 1U]; if (r < 0) r = -r;
        if (l > t->max_abs_l) t->max_abs_l = l;
        if (r > t->max_abs_r) t->max_abs_r = r;
    }
}
static void cb_stx(void *c, uint8_t ch) {
    test_ctx_t *t = (test_ctx_t *)c;
    if (t->ser_tx_len < sizeof(t->ser_tx_buf)) t->ser_tx_buf[t->ser_tx_len++] = ch;
}
static int cb_srx(void *c) {
    test_ctx_t *t = (test_ctx_t *)c;
    int v = t->ser_rx_val;
    t->ser_rx_val = -1;
    return v;
}
static void cb_rtc(void *c, uint16_t *yr, uint8_t *mo, uint8_t *dy,
                   uint8_t *hr, uint8_t *mi, uint8_t *sc, uint8_t *wd) {
    (void)c;
    *yr = 2026; *mo = 12; *dy = 28; *hr = 14; *mi = 35; *sc = 49; *wd = 1;
}
static void cb_jit(void *c, uint32_t pa, uint32_t bytes) {
    test_ctx_t *t = (test_ctx_t *)c;
    t->jit_inval_cnt++;
    t->jit_last_pa = pa;
    t->jit_last_bytes = bytes;
}
static void cb_irq(void *c, int ipl) {
    ((test_ctx_t *)c)->last_ipl = ipl;
}
static uint32_t cb_dma_xlat(void *c, uint32_t va) {
    (void)c;
    if (va >= 0x40000000U && va < 0x40010000U) return va - 0x40000000U;
    return va;
}

static void w16be(uint8_t *ram, uint32_t pa, uint16_t v) {
    ram[pa] = (uint8_t)(v >> 8);
    ram[pa + 1U] = (uint8_t)(v & 0xFFU);
}
static uint16_t r16be(const uint8_t *ram, uint32_t pa) {
    return (uint16_t)(((uint16_t)ram[pa] << 8) | ram[pa + 1U]);
}

static void test_sys_regs(amiga_chipset_hle_t *cs, test_ctx_t *tc) {
    amiga_chipset_hle_reset(cs);
    CHECK(amiga_chipset_hle_custom_read(cs, 0x07CU, 2) == 0x00F8U, "LISAID == 0x00F8");
    CHECK((amiga_chipset_hle_custom_read(cs, 0x004U, 2) & 0xFF00U) == 0xA300U, "VPOSR AGA PAL ID + LOF");

    uint32_t vh0 = amiga_chipset_hle_custom_read(cs, 0x006U, 2);
    uint32_t vh1 = amiga_chipset_hle_custom_read(cs, 0x006U, 2);
    CHECK(vh0 != vh1, "VHPOSR advances on read");

    /* DMACON / INTENA / INTREQ / ADKCON set/clr */
    amiga_chipset_hle_custom_write(cs, 0x096U, 2, 0x81C0U); /* SET BPLEN|COPEN|BLTEN */
    uint32_t d = amiga_chipset_hle_custom_read(cs, 0x002U, 2);
    CHECK((d & 0x03C0U) == 0x03C0U, "DMACON set");
    amiga_chipset_hle_custom_write(cs, 0x096U, 2, 0x0040U); /* CLR BLTEN */
    CHECK((amiga_chipset_hle_custom_read(cs, 0x002U, 2) & 0x0040U) == 0U, "DMACON clr");

    amiga_chipset_hle_custom_write(cs, 0x09AU, 2, 0x8020U); /* SET VERTB */
    CHECK((amiga_chipset_hle_custom_read(cs, 0x01CU, 2) & 0x0020U) != 0U, "INTENA set");
    amiga_chipset_hle_custom_write(cs, 0x09CU, 2, 0x8020U); /* SET VERTB req */
    CHECK((amiga_chipset_hle_custom_read(cs, 0x01EU, 2) & 0x0020U) != 0U, "INTREQ set");
    CHECK(amiga_chipset_hle_pending_ipl(cs) == 3, "VERTB yields IPL 3");
    amiga_chipset_hle_custom_write(cs, 0x09CU, 2, 0x0020U); /* CLR VERTB req */
    CHECK(amiga_chipset_hle_pending_ipl(cs) == 0, "INTREQ clr drops IPL");

    amiga_chipset_hle_custom_write(cs, 0x09EU, 2, 0x9100U); /* SET UARTBRK + FF */
    CHECK((amiga_chipset_hle_custom_read(cs, 0x010U, 2) & 0x1100U) == 0x1100U, "ADKCON set");

    /* Serial */
    tc->ser_tx_len = 0;
    amiga_chipset_hle_custom_write(cs, 0x030U, 2, 0x0141U); /* 'A' */
    CHECK(tc->ser_tx_len == 1 && tc->ser_tx_buf[0] == 'A', "SERDAT TX callback");
    tc->ser_rx_val = 'Z';
    uint32_t sdr = amiga_chipset_hle_custom_read(cs, 0x018U, 2);
    CHECK((sdr & 0x40FFU) == 0x405AU, "SERDATR RX + RBF");

    /* DSKLEN double-write triggers DSKBLK + DSKSYN */
    amiga_chipset_hle_custom_write(cs, 0x09CU, 2, 0x3FFFU);
    amiga_chipset_hle_custom_write(cs, 0x024U, 2, 0x8020U);
    amiga_chipset_hle_custom_write(cs, 0x024U, 2, 0x8020U);
    CHECK((amiga_chipset_hle_custom_read(cs, 0x01EU, 2) & (CS_INT_DSKBLK | CS_INT_DSKSYN)) == (CS_INT_DSKBLK | CS_INT_DSKSYN),
          "DSKLEN double write sets DSKBLK|DSKSYN");

    /* 32-bit write split to COP1LC */
    amiga_chipset_hle_custom_write(cs, 0x080U, 4, 0x00012340U);
    CHECK(amiga_chipset_hle_custom_read(cs, 0x080U, 4) == 0x00012340U, "32-bit split r/w on COP1LC");
}

static void test_blitter(amiga_chipset_hle_t *cs, uint8_t *ram, test_ctx_t *tc) {
    amiga_chipset_hle_reset(cs);
    tc->jit_inval_cnt = 0;

    /* Cookie-cut minterm 0xCA with mask A, src B, dst C -> D */
    w16be(ram, 0x2000U, 0xF0F0U); /* A */
    w16be(ram, 0x2100U, 0xAAAAU); /* B */
    w16be(ram, 0x2200U, 0x5555U); /* C */
    w16be(ram, 0x2300U, 0x0000U); /* D */

    amiga_chipset_hle_custom_write(cs, 0x040U, 2, 0x0FCAU); /* USEA|B|C|D, LF=CA */
    amiga_chipset_hle_custom_write(cs, 0x042U, 2, 0x0000U);
    amiga_chipset_hle_custom_write(cs, 0x044U, 2, 0xFFFFU);
    amiga_chipset_hle_custom_write(cs, 0x046U, 2, 0xFFFFU);
    amiga_chipset_hle_custom_write(cs, 0x050U, 4, 0x2000U);
    amiga_chipset_hle_custom_write(cs, 0x04CU, 4, 0x2100U);
    amiga_chipset_hle_custom_write(cs, 0x048U, 4, 0x2200U);
    amiga_chipset_hle_custom_write(cs, 0x054U, 4, 0x2300U);
    amiga_chipset_hle_custom_write(cs, 0x060U, 2, 0U);
    amiga_chipset_hle_custom_write(cs, 0x062U, 2, 0U);
    amiga_chipset_hle_custom_write(cs, 0x064U, 2, 0U);
    amiga_chipset_hle_custom_write(cs, 0x066U, 2, 0U);
    amiga_chipset_hle_custom_write(cs, 0x058U, 2, (1U << 6) | 1U); /* 1x1 */

    uint16_t exp = (uint16_t)((0xF0F0U & 0xAAAAU) | ((uint16_t)(~0xF0F0U) & 0x5555U));
    CHECK(r16be(ram, 0x2300U) == exp, "Blitter cookie-cut 0xCA");
    CHECK((amiga_chipset_hle_custom_read(cs, 0x01EU, 2) & CS_INT_BLIT) != 0U, "Blitter sets INTREQ BLIT");
    CHECK(tc->jit_inval_cnt > 0U, "Blitter calls on_jit_invalidate");
    CHECK((amiga_chipset_hle_custom_read(cs, 0x002U, 2) & CS_DMA_BZERO) == 0U, "BZERO clear on non-zero blit");

    /* Zero fill + BZERO check via ECS BLTSIZV/H */
    amiga_chipset_hle_custom_write(cs, 0x040U, 2, 0x0100U); /* USED, LF=0x00 */
    amiga_chipset_hle_custom_write(cs, 0x054U, 4, 0x2400U);
    amiga_chipset_hle_custom_write(cs, 0x05CU, 2, 2U); /* BLTSIZV = 2 lines */
    amiga_chipset_hle_custom_write(cs, 0x05EU, 2, 2U); /* BLTSIZH = 2 words */
    CHECK((amiga_chipset_hle_custom_read(cs, 0x002U, 2) & CS_DMA_BZERO) != 0U, "BZERO set on zero blit");

    /* Line draw */
    memset(ram + 0x2500U, 0, 512U);
    amiga_chipset_hle_custom_write(cs, 0x040U, 2, 0x0BCAU); /* USEA|C|D, LF=CA */
    amiga_chipset_hle_custom_write(cs, 0x042U, 2, 0x0011U); /* LINE + octant 4 (major X +dx,+dy) */
    amiga_chipset_hle_custom_write(cs, 0x074U, 2, 0x8000U); /* ADAT */
    amiga_chipset_hle_custom_write(cs, 0x072U, 2, 0xFFFFU); /* BDAT solid */
    amiga_chipset_hle_custom_write(cs, 0x060U, 2, 40U);     /* row bytes */
    amiga_chipset_hle_custom_write(cs, 0x064U, 2, 4U);      /* amod */
    amiga_chipset_hle_custom_write(cs, 0x062U, 2, 4U);      /* bmod */
    amiga_chipset_hle_custom_write(cs, 0x050U, 4, 0U);      /* err=0 */
    amiga_chipset_hle_custom_write(cs, 0x048U, 4, 0x2500U);
    amiga_chipset_hle_custom_write(cs, 0x054U, 4, 0x2500U);
    amiga_chipset_hle_custom_write(cs, 0x058U, 2, (8U << 6) | 2U);
    CHECK(r16be(ram, 0x2500U) != 0U, "Blitter line mode plotted pixels");

    /* Descending inclusive fill */
    w16be(ram, 0x2800U, 0x0101U);
    amiga_chipset_hle_custom_write(cs, 0x040U, 2, 0x09F0U); /* USEA|D, LF=F0 */
    amiga_chipset_hle_custom_write(cs, 0x042U, 2, 0x000AU); /* DESC + IFE */
    amiga_chipset_hle_custom_write(cs, 0x050U, 4, 0x2800U);
    amiga_chipset_hle_custom_write(cs, 0x054U, 4, 0x2810U);
    amiga_chipset_hle_custom_write(cs, 0x058U, 2, (1U << 6) | 1U);
    CHECK(r16be(ram, 0x2810U) == 0x01FFU, "Blitter descending inclusive fill");
}

static void test_copper_and_aga_rtg(amiga_chipset_hle_t *cs, uint8_t *ram, uint32_t *rtg, test_ctx_t *tc) {
    amiga_chipset_hle_reset(cs);
    tc->rtg_present_cnt = 0;

    /* Copper list: set COLOR00 = $0F00, WAIT line 128, set COLOR00 = $00F0, END */
    uint32_t cp = 0x3000U;
    w16be(ram, cp + 0,  0x0180U); w16be(ram, cp + 2,  0x0F00U);
    w16be(ram, cp + 4,  0x009CU); w16be(ram, cp + 6,  0x8010U); /* INTREQ COPER */
    w16be(ram, cp + 8,  0xFFFFU); w16be(ram, cp + 10, 0xFFFEU);
    amiga_chipset_hle_custom_write(cs, 0x080U, 4, cp);
    amiga_chipset_hle_custom_write(cs, 0x096U, 2, 0x8280U); /* DMAEN | COPEN */
    amiga_chipset_hle_custom_write(cs, 0x088U, 2, 0U);      /* COPJMP1 */
    CHECK(cs->palette_aga[0] == 0x00FF0000U, "Copper MOVE COLOR00 = red");
    CHECK((amiga_chipset_hle_custom_read(cs, 0x01EU, 2) & CS_INT_COPER) != 0U, "Copper set COPER INTREQ");

    /* CDANG protection: halt before writing $0040 when CDANG=0 */
    w16be(ram, cp + 0, 0x0040U); w16be(ram, cp + 2, 0x0123U);
    w16be(ram, cp + 4, 0x0180U); w16be(ram, cp + 6, 0x000FU);
    w16be(ram, cp + 8, 0xFFFFU); w16be(ram, cp + 10, 0xFFFEU);
    amiga_chipset_hle_custom_write(cs, 0x02EU, 2, 0x0000U); /* CDANG=0 */
    amiga_chipset_hle_custom_write(cs, 0x088U, 2, 0U);
    CHECK(cs->palette_aga[0] == 0x00FF0000U, "Copper CDANG=0 blocks reg $040");

    /* AGA 24-bit palette bank 5, index 2 (162) via BPLCON3 LOCT */
    amiga_chipset_hle_custom_write(cs, 0x106U, 2, (5U << 13));          /* bank 5, LOCT=0 */
    amiga_chipset_hle_custom_write(cs, 0x184U, 2, 0x0A5CU);             /* hi: A, 5, C */
    amiga_chipset_hle_custom_write(cs, 0x106U, 2, (5U << 13) | 0x0200U);/* bank 5, LOCT=1 */
    amiga_chipset_hle_custom_write(cs, 0x184U, 2, 0x0123U);             /* lo: 1, 2, 3 */
    CHECK(cs->palette_aga[162] == 0x00A152C3U, "AGA 24-bit BPLCON3 bank+LOCT palette");

    /* Render 1-plane LoRes frame with sprite 0 + collision check */
    amiga_chipset_hle_reset(cs);
    amiga_chipset_hle_custom_write(cs, 0x100U, 2, 0x1000U); /* 1 plane LoRes */
    amiga_chipset_hle_custom_write(cs, 0x180U, 2, 0x0111U); /* color 0 */
    amiga_chipset_hle_custom_write(cs, 0x182U, 2, 0x00F0U); /* color 1 = green */
    amiga_chipset_hle_custom_write(cs, 0x1A2U, 2, 0x0F00U); /* sprite 0 color 1 = red */
    memset(ram + 0x4000U, 0xFF, 40U * 256U);                /* solid pen 1 */
    amiga_chipset_hle_custom_write(cs, 0x0E0U, 4, 0x4000U);
    /* Sprite 0 at (diw_vstrt, diw_hstrt) = (0x2C, 0x81) */
    uint32_t sp = 0x7000U;
    w16be(ram, sp + 0, 0x2C40U); /* vstart=0x2C, hstart=0x80+1 */
    w16be(ram, sp + 2, 0x3C01U); /* vstop=0x3C, hstart low bit=1 */
    w16be(ram, sp + 4, 0xFFFFU); w16be(ram, sp + 6, 0x0000U);
    w16be(ram, sp + 8, 0xFFFFU); w16be(ram, sp + 10, 0x0000U);
    amiga_chipset_hle_custom_write(cs, 0x120U, 4, sp);
    amiga_chipset_hle_custom_write(cs, 0x096U, 2, 0x8320U); /* DMAEN | BPLEN | SPREN */
    CHECK(amiga_chipset_hle_render_frame(cs, true), "RTG render succeeded");
    CHECK(tc->rtg_present_cnt == 1U && tc->rtg_last_w == 320U && tc->rtg_last_h == 256U, "RTG callback 320x256");
    CHECK((rtg[0] & 0x00FFFFFFU) == 0x00FF0000U, "Sprite 0 rendered over playfield");
    CHECK((rtg[100] & 0x00FFFFFFU) == 0x0000FF00U, "Playfield pen 1 green");
    uint32_t clx = amiga_chipset_hle_custom_read(cs, 0x00EU, 2);
    CHECK((clx & 0x0002U) != 0U, "CLXDAT detected sprite0-vs-playfield collision");
    CHECK(amiga_chipset_hle_custom_read(cs, 0x00EU, 2) == 0U, "CLXDAT cleared on read");

    /* Copper scanline split test (no COPER interrupt, just COLOR00 change mid-screen) */
    cp = 0x3200U;
    w16be(ram, cp + 0, 0x0180U); w16be(ram, cp + 2, 0x000FU);  /* blue at top */
    w16be(ram, cp + 4, 0x8001U); w16be(ram, cp + 6, 0xFFFEU);  /* WAIT line 128 (0x80) */
    w16be(ram, cp + 8, 0x0180U); w16be(ram, cp + 10, 0x0FF0U); /* yellow below */
    w16be(ram, cp + 12, 0xFFFFU); w16be(ram, cp + 14, 0xFFFEU);
    amiga_chipset_hle_custom_write(cs, 0x100U, 2, 0x0000U);    /* 0 planes (bg only) */
    amiga_chipset_hle_custom_write(cs, 0x080U, 4, cp);
    amiga_chipset_hle_custom_write(cs, 0x096U, 2, 0x8280U);    /* DMAEN | COPEN */
    CHECK(amiga_chipset_hle_render_frame(cs, true), "Copper split frame rendered");
    CHECK((rtg[0] & 0x00FFFFFFU) == 0x000000FFU, "Top scanline blue");
    CHECK((rtg[200U * 320U] & 0x00FFFFFFU) == 0x00FFFF00U, "Bottom scanline yellow");
}

static void test_paula_audio(amiga_chipset_hle_t *cs, uint8_t *ram, test_ctx_t *tc) {
    amiga_chipset_hle_reset(cs);
    tc->audio_calls = 0; tc->audio_frames = 0; tc->max_abs_l = 0; tc->max_abs_r = 0;

    /* Fill 32-byte square wave at 0x8000 */
    for (uint32_t i = 0; i < 32U; i++) {
        ram[0x8000U + i] = (uint8_t)((i < 16U) ? 100 : -100);
    }
    /* Ch 0 (Left) */
    amiga_chipset_hle_custom_write(cs, 0x0A0U, 4, 0x8000U);
    amiga_chipset_hle_custom_write(cs, 0x0A4U, 2, 16U);   /* 32 bytes */
    amiga_chipset_hle_custom_write(cs, 0x0A6U, 2, 200U);  /* period */
    amiga_chipset_hle_custom_write(cs, 0x0A8U, 2, 64U);   /* max vol */
    amiga_chipset_hle_custom_write(cs, 0x096U, 2, 0x8201U); /* DMAEN | AUD0EN */

    int16_t pcm[512 * 2];
    uint32_t n = amiga_chipset_hle_mix_audio(cs, pcm, 512U);
    CHECK(n == 512U && tc->max_abs_l > 1000 && tc->max_abs_r == 0, "Paula ch0 panned left");
    CHECK((amiga_chipset_hle_custom_read(cs, 0x01EU, 2) & CS_INT_AUD0) != 0U, "Paula ch0 wrap sets AUD0 INTREQ");

    /* Ch 1 (Right) */
    tc->max_abs_l = 0; tc->max_abs_r = 0;
    amiga_chipset_hle_custom_write(cs, 0x096U, 2, 0x0001U); /* stop ch0 */
    amiga_chipset_hle_custom_write(cs, 0x0B0U, 4, 0x8000U);
    amiga_chipset_hle_custom_write(cs, 0x0B4U, 2, 16U);
    amiga_chipset_hle_custom_write(cs, 0x0B6U, 2, 200U);
    amiga_chipset_hle_custom_write(cs, 0x0B8U, 2, 48U);
    amiga_chipset_hle_custom_write(cs, 0x096U, 2, 0x8202U); /* DMAEN | AUD1EN */
    n = amiga_chipset_hle_mix_audio(cs, pcm, 512U);
    CHECK(n == 512U && tc->max_abs_r > 1000 && tc->max_abs_l == 0, "Paula ch1 panned right");
}

static void test_cia_rtc_hid_pv(amiga_chipset_hle_t *cs) {
    amiga_chipset_hle_reset(cs);

    /* HID mouse & keyboard -> CIA-A PRA/SDR, JOY0DAT, POTGOR, lowlevel */
    amiga_chipset_hle_feed_hid_mouse(cs, 12, -5, 3); /* LMB+RMB down */
    CHECK((amiga_chipset_hle_cia_read(cs, 0, 0x001U, 1) & 0x40U) == 0U, "CIA-A PRA bit 6 LMB active low");
    CHECK((amiga_chipset_hle_custom_read(cs, 0x016U, 2) & (1U << 10)) == 0U, "POTGOR bit 10 RMB active low");
    CHECK((amiga_chipset_hle_joyport_state(cs, 0U) & (CS_JP_TYPE_MOUSE | CS_JPF_BUTTON_RED | CS_JPF_BUTTON_BLUE)) ==
          (CS_JP_TYPE_MOUSE | CS_JPF_BUTTON_RED | CS_JPF_BUTTON_BLUE), "JOY0 lowlevel mouse+buttons");

    amiga_chipset_hle_cia_write(cs, 0, 0xD01U, 1, 0x89U); /* Enable ICR TA + SP */
    amiga_chipset_hle_feed_hid_key(cs, 0x45U, 0x0001U);   /* ESC down */
    CHECK((amiga_chipset_hle_cia_read(cs, 0, 0xC01U, 1)) == (uint8_t)~((0x45U << 1) | 0U), "CIA-A SDR rawkey");
    CHECK((amiga_chipset_hle_pv_read(cs, PV_CS_KEYMAP2) & (1U << (0x45U - 64U))) != 0U, "KEYMAP tracks pressed key");

    /* CIA-A Timer A countdown & ICR read-clear */
    amiga_chipset_hle_cia_write(cs, 0, 0x401U, 1, 0x64U); /* latch = 100 */
    amiga_chipset_hle_cia_write(cs, 0, 0x501U, 1, 0x00U);
    amiga_chipset_hle_cia_write(cs, 0, 0xE01U, 1, 0x11U); /* LOAD + START */
    amiga_chipset_hle_tick(cs, 1000ULL);
    amiga_chipset_hle_tick(cs, 1020ULL); /* 20ms -> ~14187 E-clocks */
    uint32_t icr = amiga_chipset_hle_cia_read(cs, 0, 0xD01U, 1);
    CHECK((icr & 0x81U) == 0x81U, "CIA-A Timer A underflow flagged ICR");
    CHECK(amiga_chipset_hle_cia_read(cs, 0, 0xD01U, 1) == 0U, "CIA-A ICR cleared on read");
    CHECK(cs->cia[0].tod_cnt >= 1U, "CIA-A TOD incremented at VBlank");

    /* BattClock RTC BCD */
    CHECK(amiga_chipset_hle_rtc_read(cs, 0U, 1) == 9U, "RTC sec1 = 9");
    CHECK(amiga_chipset_hle_rtc_read(cs, 4U, 1) == 4U, "RTC sec10 = 4");
    CHECK(amiga_chipset_hle_rtc_read(cs, 40U, 1) == 6U, "RTC yr1 = 6");
    CHECK(amiga_chipset_hle_rtc_read(cs, 44U, 1) == 2U, "RTC yr10 = 2");

    /* PV_CHIPSET telemetry & commands */
    CHECK(amiga_chipset_hle_pv_read(cs, PV_CS_JOY1) == CS_JP_TYPE_GAMECTLR, "JOY1 default type");
    amiga_chipset_hle_pv_write(cs, PV_CS_ARG0, 32U);
    amiga_chipset_hle_pv_write(cs, PV_CS_CMD, CS_CMD_SET_MASTER_VOL);
    CHECK(cs->master_vol == 32U, "PV_CS_CMD SET_MASTER_VOL");
}

int main(void) {
    uint8_t *ram = (uint8_t *)calloc(1, 0x10000U);
    uint32_t *rtg = (uint32_t *)calloc(640U * 512U, sizeof(uint32_t));
    if (!ram || !rtg) return 2;

    test_ctx_t tc;
    memset(&tc, 0, sizeof(tc));
    tc.ser_rx_val = -1;

    amiga_chipset_host_ops_t ops;
    memset(&ops, 0, sizeof(ops));
    ops.on_rtg_present    = cb_rtg;
    ops.on_audio_pcm      = cb_aud;
    ops.on_serial_tx      = cb_stx;
    ops.on_serial_rx      = cb_srx;
    ops.on_rtc_read       = cb_rtc;
    ops.on_jit_invalidate = cb_jit;
    ops.on_irq_level      = cb_irq;
    ops.on_dma_translate  = cb_dma_xlat;
    ops.ctx               = &tc;

    amiga_chipset_hle_t cs;
    amiga_chipset_hle_init(&cs, ram, 0x10000U, rtg, 640U, 512U, &ops);

    test_sys_regs(&cs, &tc);
    test_blitter(&cs, ram, &tc);
    test_copper_and_aga_rtg(&cs, ram, rtg, &tc);
    test_paula_audio(&cs, ram, &tc);
    test_cia_rtc_hid_pv(&cs);

    /* Virtual DMA translation test (Blitter + Copper via 0x4000xxxx -> 0x0000xxxx) */
    w16be(ram, 0x2900U, 0xCAFEU);
    w16be(ram, 0x2910U, 0x0000U);
    amiga_chipset_hle_custom_write(&cs, 0x040U, 2, 0x09F0U); /* USEA|D, LF=F0 */
    amiga_chipset_hle_custom_write(&cs, 0x042U, 2, 0x0000U);
    amiga_chipset_hle_custom_write(&cs, 0x044U, 2, 0xFFFFU);
    amiga_chipset_hle_custom_write(&cs, 0x046U, 2, 0xFFFFU);
    amiga_chipset_hle_custom_write(&cs, 0x050U, 4, 0x40002900U);
    amiga_chipset_hle_custom_write(&cs, 0x054U, 4, 0x40002910U);
    amiga_chipset_hle_custom_write(&cs, 0x058U, 2, (1U << 6) | 1U);
    CHECK(r16be(ram, 0x2910U) == 0xCAFEU, "Blitter via translated DMA VA");
    w16be(ram, 0x2920U, 0x0180U); w16be(ram, 0x2922U, 0x00F0U);
    w16be(ram, 0x2924U, 0xFFFFU); w16be(ram, 0x2926U, 0xFFFEU);
    amiga_chipset_hle_custom_write(&cs, 0x080U, 4, 0x40002920U);
    amiga_chipset_hle_custom_write(&cs, 0x096U, 2, 0x8280U);
    amiga_chipset_hle_custom_write(&cs, 0x088U, 2, 0U);
    CHECK(cs.palette_aga[0] == 0x0000FF00U, "Copper via translated DMA VA");

    free(rtg);
    free(ram);
    if (g_fails == 0) {
        printf("[CHIPSET-HLE] ALL TESTS PASSED\n");
        return 0;
    }
    fprintf(stderr, "[CHIPSET-HLE] %d FAILED\n", g_fails);
    return 1;
}
