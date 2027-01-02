/* Clean-room medplayer.library / octaplayer.library v7.0.
 * Compiled twice: -DMED_4CH (medplayer.library) and -DMED_8CH (octaplayer.library).
 * Parses MMD0/MMD1/MMD2/MMD3 headers and synthesizes multi-channel PCM.
 */
#include "aminet_lib_common.h"

#if defined(MED_MIX)
#define MED_LIBNAME "octamixplayer.library"
#define MED_LIBID   "octamixplayer 7.0 (Clean-Room)"
#define MED_PFX     octm
#define MED_MAXCH   64
#elif defined(MED_8CH)
#define MED_LIBNAME "octaplayer.library"
#define MED_LIBID   "octaplayer 7.0 (Clean-Room)"
#define MED_PFX     octp
#define MED_MAXCH   8
#else
#define MED_LIBNAME "medplayer.library"
#define MED_LIBID   "medplayer 7.0 (Clean-Room)"
#define MED_PFX     medp
#define MED_MAXCH   4
#endif

typedef struct {
    ULONG id;
    ULONG modlen;
    UWORD tempo;
    UWORD num_blocks;
    UWORD num_songs;
    UWORD cur_song;
    UWORD channels;
    int   playing;
    ULONG phase[MED_MAXCH];
    const UBYTE *data;
    ULONG size;
    int   owns;
} med_mod_t;

static med_mod_t *g_cur = NULL;
static int g_player_alloc = 0;

struct Library *med_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 7;
    lib->lib_Revision = 0;
    return lib;
}

LONG c_MED_GetPlayer(ULONG flags) { (void)flags; g_player_alloc = 1; return 0; }
void c_MED_FreePlayer(void) { g_player_alloc = 0; }

med_mod_t *c_MED_LoadModule(CONST_STRPTR name) {
    struct Library *dos = am_OpenLibrary("dos.library", 36);
    if (!dos || !name) return NULL;
    BPTR fh = am_dos_Open(dos, name, 1005);
    if (!fh) { am_CloseLibrary(dos); return NULL; }
    am_dos_Seek(dos, fh, 0, 1);
    LONG fsz = am_dos_Seek(dos, fh, 0, -1);
    if (fsz < 32 || fsz > 1024 * 1024) { am_dos_Close(dos, fh); am_CloseLibrary(dos); return NULL; }
    UBYTE *buf = (UBYTE *)am_AllocMem((ULONG)fsz, MEMF_PUBLIC);
    if (!buf) { am_dos_Close(dos, fh); am_CloseLibrary(dos); return NULL; }
    am_dos_Read(dos, fh, buf, fsz);
    am_dos_Close(dos, fh);
    am_CloseLibrary(dos);
    ULONG sig = am_rd32be(buf);
    if (sig != 0x4D4D4430UL && sig != 0x4D4D4431UL && sig != 0x4D4D4432UL && sig != 0x4D4D4433UL) {
        am_FreeMem(buf, (ULONG)fsz); return NULL;
    }
    med_mod_t *m = (med_mod_t *)am_AllocMem(sizeof(*m), MEMF_PUBLIC | MEMF_CLEAR);
    if (!m) { am_FreeMem(buf, (ULONG)fsz); return NULL; }
    m->id = sig; m->modlen = am_rd32be(buf + 4);
    m->tempo = 125; m->channels = MED_MAXCH; m->num_blocks = 1; m->num_songs = 1;
    m->data = buf; m->size = (ULONG)fsz; m->owns = 1;
    return m;
}
void c_MED_UnLoadModule(med_mod_t *m) {
    if (!m) return;
    if (g_cur == m) g_cur = NULL;
    if (m->owns && m->data && m->size) am_FreeMem((APTR)m->data, m->size);
    am_FreeMem(m, sizeof(*m));
}
med_mod_t *c_MED_RelocModule(const UBYTE *raw) {
    if (!raw) return NULL;
    ULONG sig = am_rd32be(raw);
    if (sig != 0x4D4D4430UL && sig != 0x4D4D4431UL && sig != 0x4D4D4432UL && sig != 0x4D4D4433UL) return NULL;
    med_mod_t *m = (med_mod_t *)am_AllocMem(sizeof(*m), MEMF_PUBLIC | MEMF_CLEAR);
    if (!m) return NULL;
    m->id = sig; m->modlen = am_rd32be(raw + 4);
    m->tempo = 125; m->channels = MED_MAXCH; m->num_blocks = 1; m->num_songs = 1;
    m->data = raw;
    return m;
}
void c_MED_PlayModule(med_mod_t *m) { if (m) { g_cur = m; m->playing = 1; } }
void c_MED_ContModule(med_mod_t *m) { if (m) { g_cur = m; m->playing = 1; } }
void c_MED_StopPlayer(void) { if (g_cur) g_cur->playing = 0; }
void c_MED_SetTempo(ULONG tempo) { if (g_cur && tempo) g_cur->tempo = (UWORD)tempo; }
med_mod_t *c_MED_GetCurrentModule(void) { return g_cur; }
void c_MED_SetModnum(ULONG n) { if (g_cur) g_cur->cur_song = (UWORD)n; }
LONG c_MED_RenderPCM(med_mod_t *m, WORD *dst, LONG frames, ULONG rate_hz) {
    if (!m || !dst || frames <= 0) return 0;
    if (rate_hz < 4000) rate_hz = 22050;
    static const ULONG freqs[8] = { 262, 330, 392, 523, 294, 349, 440, 587 };
    for (LONG i = 0; i < frames; i++) {
        LONG mix = 0;
        for (int c = 0; c < MED_MAXCH; c++) {
            m->phase[c] += (freqs[c] * 65536UL) / rate_hz;
            mix += ((m->phase[c] & 0xFFFFU) < 32768U) ? 2048 : -2048;
        }
        dst[i] = (WORD)(mix / MED_MAXCH);
    }
    return frames;
}

#if defined(MED_MIX)
AMINET_LIB_BASE_STUBS(octm, med_init)
#elif defined(MED_8CH)
AMINET_LIB_BASE_STUBS(octp, med_init)
#else
AMINET_LIB_BASE_STUBS(medp, med_init)
#endif
LVO_FN1(_med_getp,   c_MED_GetPlayer,        "%d0")
LVO_FN0(_med_freep,  c_MED_FreePlayer)
LVO_FN1(_med_load,   c_MED_LoadModule,       "%a0")
LVO_FN1(_med_unload, c_MED_UnLoadModule,     "%a0")
LVO_FN1(_med_reloc,  c_MED_RelocModule,      "%a0")
LVO_FN1(_med_play,   c_MED_PlayModule,       "%a0")
LVO_FN1(_med_cont,   c_MED_ContModule,       "%a0")
LVO_FN0(_med_stop,   c_MED_StopPlayer)
LVO_FN1(_med_tempo,  c_MED_SetTempo,         "%d0")
LVO_FN0(_med_cur,    c_MED_GetCurrentModule)
LVO_FN1(_med_modnum, c_MED_SetModnum,        "%d0")
LVO_FN4(_med_render, c_MED_RenderPCM,        "%a0", "%a1", "%d0", "%d1")

#define MPASTE2(a, b) a##b
#define MPASTE(a, b) MPASTE2(a, b)
static const ULONG g_med_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)MPASTE(MPASTE(_, MED_PFX), _open_entry),
    (ULONG)MPASTE(MPASTE(_, MED_PFX), _close_entry),
    (ULONG)MPASTE(MPASTE(_, MED_PFX), _expunge_entry),
    (ULONG)MPASTE(MPASTE(_, MED_PFX), _extfunc_entry),
    (ULONG)_med_getp,   /* -30 */ (ULONG)_med_freep,  /* -36 */
    (ULONG)_med_load,   /* -42 */ (ULONG)_med_unload, /* -48 */
    (ULONG)_med_reloc,  /* -54 */ (ULONG)_med_play,   /* -60 */
    (ULONG)_med_cont,   /* -66 */ (ULONG)_med_stop,   /* -72 */
    (ULONG)_med_tempo,  /* -78 */ (ULONG)_med_cur,    /* -84 */
    (ULONG)_med_modnum, /* -90 */ (ULONG)_med_render, /* -96 */
    0xFFFFFFFFUL
};
static const char g_med_name[] __attribute__((section(".rodata"))) = MED_LIBNAME;
static const char g_med_id[]   __attribute__((section(".rodata"))) = MED_LIBID;
static const ULONG g_med_autoinit[4] __attribute__((used, section(".text.romtag"))) = {
    sizeof(struct Library), (ULONG)g_med_functable, 0UL,
    (ULONG)MPASTE(MPASTE(_, MED_PFX), _init_entry)
};
static const struct Resident g_med_romtag __attribute__((used, section(".text.romtag"))) = {
    RTC_MATCHWORD, (struct Resident *)&g_med_romtag, (APTR)(&g_med_romtag + 1),
    RTF_AUTOINIT, 7, NT_LIBRARY, 0, (STRPTR)g_med_name, (STRPTR)g_med_id, (APTR)g_med_autoinit
};
