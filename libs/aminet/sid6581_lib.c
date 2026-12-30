/* Clean-room 6581sid.library v1.1 (MOS 6581/8580 SID register bank, PSID parser & 3-voice synth).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * Note: uses valid C identifier prefix `sid6581`.
 * LVOs: -30..-78 (9 functions).
 */
#include "aminet_lib_common.h"

typedef struct {
    UBYTE regs[32];
    ULONG clock_hz;
    ULONG phase[3];
    ULONG lfsr;
} sid_ctx_t;

typedef struct {
    UWORD version;
    UWORD load_addr;
    UWORD init_addr;
    UWORD play_addr;
    UWORD songs;
    UWORD start_song;
    char  name[33];
    char  author[33];
    char  released[33];
} psid_info_t;

struct Library *sid6581_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 1;
    lib->lib_Revision = 1;
    return lib;
}

sid_ctx_t *c_SID_Alloc(void) {
    sid_ctx_t *s = (sid_ctx_t *)am_AllocMem(sizeof(*s), MEMF_PUBLIC | MEMF_CLEAR);
    if (!s) return NULL;
    s->clock_hz = 985248UL; /* PAL C64 */
    s->lfsr = 0x7FFFF8UL;
    return s;
}
void c_SID_Free(sid_ctx_t *s) {
    if (s) am_FreeMem(s, sizeof(*s));
}
void c_SID_Reset(sid_ctx_t *s) {
    if (!s) return;
    memset(s->regs, 0, sizeof(s->regs));
    s->phase[0] = s->phase[1] = s->phase[2] = 0;
    s->lfsr = 0x7FFFF8UL;
}
void c_SID_WriteReg(sid_ctx_t *s, ULONG reg, ULONG val) {
    if (!s || reg >= 29) return;
    s->regs[reg] = (UBYTE)(val & 0xFFU);
}
ULONG c_SID_ReadReg(sid_ctx_t *s, ULONG reg) {
    if (!s || reg >= 29) return 0;
    return (ULONG)s->regs[reg];
}
LONG c_SID_ParsePSID(const UBYTE *data, ULONG len, psid_info_t *out) {
    if (!data || len < 0x76 || !out) return -1;
    if (am_memcmp(data, "PSID", 4) != 0 && am_memcmp(data, "RSID", 4) != 0) return -2;
    memset(out, 0, sizeof(*out));
    out->version = am_rd16be(data + 4);
    out->load_addr = am_rd16be(data + 8);
    out->init_addr = am_rd16be(data + 10);
    out->play_addr = am_rd16be(data + 12);
    out->songs = am_rd16be(data + 14);
    out->start_song = am_rd16be(data + 16);
    memcpy(out->name, data + 0x16, 32); out->name[32] = '\0';
    memcpy(out->author, data + 0x36, 32); out->author[32] = '\0';
    memcpy(out->released, data + 0x56, 32); out->released[32] = '\0';
    return 0;
}
LONG c_SID_RenderPCM(sid_ctx_t *s, WORD *dst, LONG frames, ULONG rate_hz) {
    if (!s || !dst || frames <= 0) return 0;
    if (rate_hz < 4000) rate_hz = 22050;
    LONG master = (LONG)(s->regs[24] & 0x0FU);
    if (master == 0) master = 15;
    for (LONG i = 0; i < frames; i++) {
        LONG acc = 0;
        for (int v = 0; v < 3; v++) {
            const UBYTE *vr = &s->regs[v * 7];
            ULONG freg = (ULONG)vr[0] | ((ULONG)vr[1] << 8);
            ULONG ctrl = vr[4];
            if (!(ctrl & 0xF0U) || !freg) continue;
            /* Approximate SID freq_hz = freg * clock_hz / 16777216 */
            ULONG step = (freg * (s->clock_hz >> 8)) / rate_hz;
            s->phase[v] = (s->phase[v] + step) & 0xFFFFUL;
            ULONG p = s->phase[v];
            LONG sample = 0;
            if (ctrl & 0x40U) { /* pulse */
                ULONG pw = (((ULONG)vr[2] | ((ULONG)(vr[3] & 0x0FU) << 8)) << 4);
                sample = (p < pw) ? 16000 : -16000;
            } else if (ctrl & 0x20U) { /* saw */
                sample = (LONG)p - 32768;
            } else if (ctrl & 0x10U) { /* tri */
                sample = (p < 32768U) ? ((LONG)p * 2 - 32768) : (98303 - (LONG)p * 2);
            } else if (ctrl & 0x80U) { /* noise LFSR */
                ULONG bit = ((s->lfsr >> 22) ^ (s->lfsr >> 17)) & 1UL;
                s->lfsr = ((s->lfsr << 1) | bit) & 0x7FFFFFUL;
                sample = (s->lfsr & 1UL) ? 12000 : -12000;
            }
            acc += sample;
        }
        LONG out = (acc * master) / 45;
        if (out < -32768) out = -32768;
        if (out > 32767) out = 32767;
        dst[i] = (WORD)out;
    }
    return frames;
}
void c_SID_SetClock(sid_ctx_t *s, ULONG hz) { if (s && hz) s->clock_hz = hz; }
ULONG c_SID_GetVersion(void) { return (1U << 16) | 1U; }

AMINET_LIB_BASE_STUBS(sid6581, sid6581_init)
LVO_FN0(_sid_alloc,  c_SID_Alloc)
LVO_FN1(_sid_free,   c_SID_Free,       "%a0")
LVO_FN1(_sid_reset,  c_SID_Reset,      "%a0")
LVO_FN3(_sid_wreg,   c_SID_WriteReg,   "%a0", "%d0", "%d1")
LVO_FN2(_sid_rreg,   c_SID_ReadReg,    "%a0", "%d0")
LVO_FN3(_sid_psid,   c_SID_ParsePSID,  "%a0", "%d0", "%a1")
LVO_FN4(_sid_rend,   c_SID_RenderPCM,  "%a0", "%a1", "%d0", "%d1")
LVO_FN2(_sid_clk,    c_SID_SetClock,   "%a0", "%d0")
LVO_FN0(_sid_ver,    c_SID_GetVersion)

static const ULONG g_sid6581_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_sid6581_open_entry, (ULONG)_sid6581_close_entry, (ULONG)_sid6581_expunge_entry, (ULONG)_sid6581_extfunc_entry,
    (ULONG)_sid_alloc, /* -30 */ (ULONG)_sid_free,  /* -36 */
    (ULONG)_sid_reset, /* -42 */ (ULONG)_sid_wreg,  /* -48 */
    (ULONG)_sid_rreg,  /* -54 */ (ULONG)_sid_psid,  /* -60 */
    (ULONG)_sid_rend,  /* -66 */ (ULONG)_sid_clk,   /* -72 */
    (ULONG)_sid_ver,   /* -78 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(sid6581, "6581sid.library", "6581sid 1.1 (Clean-Room)", 1)
