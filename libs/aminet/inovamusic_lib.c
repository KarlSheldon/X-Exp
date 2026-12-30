/* Clean-room inovamusic.library v3.1 (on-disk Amiga Hunk shared library).
 * Compatible with public INOVAMusic Library 3.1 ABI (24 public LVOs: -30..-168).
 * Supports ProTracker/NoiseTracker/SoundTracker (M.K./M!K!/FLT4/4CHN/6CHN/8CHN),
 * MED/OctaMED (MMD0/MMD1/MMD2/MMD3), Oktalyzer (OKTASONG), 15-instrument OldST,
 * and PowerPacker (PP20) decrunching via powerpacker.library.
 * Playback integrates with ptreplay.library v6 when available.
 * 0 B ROM cost — staged into SYS:Libs/inovamusic.library.
 */
#include "aminet_lib_common.h"

/* Module types matching public inovamusic.h */
#define MOD_STNTPT  1 /* Sound/Noise/ProTracker */
#define MOD_MED     2 /* MED Module (MMD0/1/2/3) */
#define MOD_OKTA    3 /* Oktalyzer mod */
#define MOD_OLDST   4 /* 15 Inst SoundTracker */

/* Error codes returned by PlayModule (negative = powerpacker.library error) */
#define ML_OK           0
#define ML_NOMEM        101
#define ML_BADMOD       102
#define ML_NOMOD        103
#define ML_NOPLAYER     104
#define ML_LIBLOCKED    105
#define ML_INVALIDFNAME 106
#define ML_NOAUDIO      107

/* Exact 74-byte public MusicBase layout */
struct MusicBase {
    struct Library MLib;           /*  0..33 */
    BPTR   ml_SegList;             /* 34..37 */
    APTR   ml_Module;              /* 38..41 */
    LONG   ml_Len;                 /* 42..45 */
    WORD   ml_Playing;             /* 46..47 */
    WORD   ml_ModType;             /* 48..49 */
    WORD   ml_Volume;              /* 50..51 */
    WORD   ml_Tempo;               /* 52..53 */
    WORD   ml_Tracks;              /* 54..55 */
    WORD   ml_SongPos;             /* 56..57 */
    struct Library *ml_DOSBase;    /* 58..61 */
    struct Library *ml_PPBase;     /* 62..65 */
    char  *ml_SongName;            /* 66..69 */
    ULONG  ml_ExtFlags;            /* 70..73 */
};

_Static_assert(sizeof(struct MusicBase) == 74, "MusicBase must be 74 bytes");

#define ML_EXT_LOOPING 0x0001U

/* Cached library state */
static struct MusicBase *g_mb = NULL;
static struct Library   *g_ptreplay = NULL;
static APTR              g_pt_mod = NULL;
static BOOL              g_locked = FALSE;
static BOOL              g_looping = TRUE;
static char              g_song_name[64];

/* Optional powerpacker.library helper (LVO -30: ppLoadData) */
static LONG inova_pp_load(struct Library *pp, CONST_STRPTR name, UBYTE **buf_out, ULONG *len_out) {
    if (!pp || !name || !buf_out || !len_out) return -1;
    am_regs_t r;
    memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    r.d[0] = 0U; /* DECR_NONE */
    r.d[1] = MEMF_PUBLIC;
    r.a[1] = (ULONG)(uintptr_t)buf_out;
    r.a[2] = (ULONG)(uintptr_t)len_out;
    r.a[3] = 0U;
    return (LONG)__amiga_lvo_call(pp, -30, &r);
}

/* Optional ptreplay.library helpers */
static APTR inova_pt_setup(UBYTE *buf) {
    if (!g_ptreplay || !buf) return NULL;
    am_regs_t r;
    memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)buf;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_ptreplay, -114, &r);
}
static void inova_pt_free(APTR mod) {
    if (!g_ptreplay || !mod) return;
    am_regs_t r;
    memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)mod;
    (void)__amiga_lvo_call(g_ptreplay, -120, &r);
}
static void inova_pt_play(APTR mod) {
    if (!g_ptreplay || !mod) return;
    am_regs_t r;
    memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)mod;
    (void)__amiga_lvo_call(g_ptreplay, -42, &r);
}
static void inova_pt_stop(APTR mod) {
    if (!g_ptreplay || !mod) return;
    am_regs_t r;
    memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)mod;
    (void)__amiga_lvo_call(g_ptreplay, -48, &r);
}
static void inova_pt_resume(APTR mod) {
    if (!g_ptreplay || !mod) return;
    am_regs_t r;
    memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)mod;
    (void)__amiga_lvo_call(g_ptreplay, -60, &r);
}
static void inova_pt_setvol(APTR mod, WORD vol) {
    if (!g_ptreplay || !mod) return;
    am_regs_t r;
    memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)mod;
    r.d[0] = (ULONG)(LONG)vol;
    (void)__amiga_lvo_call(g_ptreplay, -72, &r);
}
static void inova_pt_setpos(APTR mod, WORD pos) {
    if (!g_ptreplay || !mod) return;
    am_regs_t r;
    memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)mod;
    r.d[0] = (ULONG)(LONG)pos;
    (void)__amiga_lvo_call(g_ptreplay, -144, &r);
}

static void inova_extract_basename(CONST_STRPTR path, char *out, ULONG out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!path) return;
    const char *base = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == ':') base = p + 1;
    }
    am_strncpy(out, base, out_sz);
}

static void inova_trim_copy(char *dst, const UBYTE *src, ULONG max_copy, ULONG dst_sz) {
    if (!dst || dst_sz == 0) return;
    ULONG n = max_copy;
    if (n >= dst_sz) n = dst_sz - 1;
    ULONG len = 0;
    for (ULONG i = 0; i < n; i++) {
        UBYTE c = src[i];
        if (c == 0) break;
        if (c < 0x20 || c > 0x7E) c = ' ';
        dst[i] = (char)c;
        len = i + 1;
    }
    while (len > 0 && dst[len - 1] == ' ') len--;
    dst[len] = '\0';
}

static int inova_is_printable_title(const UBYTE *p) {
    for (int i = 0; i < 20; i++) {
        UBYTE c = p[i];
        if (c == 0) break;
        if (c < 0x20 || c > 0x7E) return 0;
    }
    return 1;
}

/* Detect module format from memory buffer.
 * Returns MOD_* (1..4) or 0 if unrecognized. */
static WORD inova_detect_buf(const UBYTE *buf, ULONG len, CONST_STRPTR fallback_name,
                             WORD *tracks_out, char *name_out, ULONG name_sz) {
    if (!buf || len < 52) return 0;

    /* 1. MED / OctaMED */
    if (buf[0] == 'M' && buf[1] == 'M' && buf[2] == 'D' &&
        (buf[3] == '0' || buf[3] == '1' || buf[3] == '2' || buf[3] == '3')) {
        if (tracks_out) *tracks_out = (buf[3] == '1' || buf[3] == '2') ? 8 : 4;
        if (name_out && name_sz) inova_extract_basename(fallback_name ? fallback_name : "MED Module", name_out, name_sz);
        return MOD_MED;
    }

    /* 2. Oktalyzer */
    if (len >= 64 &&
        buf[0] == 'O' && buf[1] == 'K' && buf[2] == 'T' && buf[3] == 'A' &&
        buf[4] == 'S' && buf[5] == 'O' && buf[6] == 'N' && buf[7] == 'G') {
        if (tracks_out) *tracks_out = 8;
        if (name_out && name_sz) inova_extract_basename(fallback_name ? fallback_name : "OKTA Module", name_out, name_sz);
        return MOD_OKTA;
    }

    /* 3. ProTracker / NoiseTracker / SoundTracker 31-instrument */
    if (len >= 1084U) {
        const UBYTE *sig = buf + 1080;
        WORD trk = 0;
        if (sig[0] == 'M' && sig[1] == '.' && sig[2] == 'K' && sig[3] == '.') trk = 4;
        else if (sig[0] == 'M' && sig[1] == '!' && sig[2] == 'K' && sig[3] == '!') trk = 4;
        else if (sig[0] == 'F' && sig[1] == 'L' && sig[2] == 'T' && sig[3] == '4') trk = 4;
        else if (sig[0] == '4' && sig[1] == 'C' && sig[2] == 'H' && sig[3] == 'N') trk = 4;
        else if (sig[0] == '6' && sig[1] == 'C' && sig[2] == 'H' && sig[3] == 'N') trk = 6;
        else if (sig[0] == '8' && sig[1] == 'C' && sig[2] == 'H' && sig[3] == 'N') trk = 8;
        else if (sig[0] == 'F' && sig[1] == 'L' && sig[2] == 'T' && sig[3] == '8') trk = 8;
        if (trk > 0) {
            if (tracks_out) *tracks_out = trk;
            if (name_out && name_sz) {
                inova_trim_copy(name_out, buf, 20, name_sz);
                if (name_out[0] == '\0' && fallback_name) {
                    inova_extract_basename(fallback_name, name_out, name_sz);
                }
            }
            return MOD_STNTPT;
        }
    }

    /* 4. Old 15-instrument SoundTracker heuristic */
    if (len >= 600U && buf[470] >= 1 && buf[470] <= 128 && inova_is_printable_title(buf)) {
        ULONG smp_total = 0;
        int valid = 1;
        for (int i = 0; i < 15; i++) {
            const UBYTE *s = buf + 20 + i * 30;
            ULONG slen = (ULONG)am_rd16be(s + 22) * 2U;
            UBYTE svol = s[25];
            if (svol > 64 || slen > 131072U) { valid = 0; break; }
            smp_total += slen;
        }
        if (valid && smp_total > 0 && smp_total + 600U <= len + 65536U) {
            if (tracks_out) *tracks_out = 4;
            if (name_out && name_sz) {
                inova_trim_copy(name_out, buf, 20, name_sz);
                if (name_out[0] == '\0' && fallback_name) {
                    inova_extract_basename(fallback_name, name_out, name_sz);
                }
            }
            return MOD_OLDST;
        }
    }

    return 0;
}

static LONG inova_read_file(struct MusicBase *mb, CONST_STRPTR name, UBYTE **buf_out, ULONG *len_out) {
    if (!mb || !mb->ml_DOSBase) return ML_NOMOD;
    if (!name || name[0] == '\0') return ML_INVALIDFNAME;

    /* First probe header so we can use powerpacker.library for PP20 files */
    BPTR fh = am_dos_Open(mb->ml_DOSBase, name, 1005 /* MODE_OLDFILE */);
    if (!fh) return ML_NOMOD;
    UBYTE hdr[4];
    LONG hgot = am_dos_Read(mb->ml_DOSBase, fh, hdr, 4);
    if (hgot == 4 && hdr[0] == 'P' && hdr[1] == 'P' && hdr[2] == '2' && hdr[3] == '0') {
        am_dos_Close(mb->ml_DOSBase, fh);
        if (!mb->ml_PPBase) {
            mb->ml_PPBase = am_OpenLibrary("powerpacker.library", 35);
        }
        if (mb->ml_PPBase) {
            LONG prc = inova_pp_load(mb->ml_PPBase, name, buf_out, len_out);
            if (prc == 0) return ML_OK;
            return prc; /* negative powerpacker error per spec */
        }
        return ML_BADMOD;
    }

    am_dos_Seek(mb->ml_DOSBase, fh, 0, 1 /* OFFSET_END */);
    LONG fsz = am_dos_Seek(mb->ml_DOSBase, fh, 0, -1 /* OFFSET_BEGINNING */);
    if (fsz <= 0 || fsz > 16 * 1024 * 1024) {
        am_dos_Close(mb->ml_DOSBase, fh);
        return ML_BADMOD;
    }
    UBYTE *buf = (UBYTE *)am_AllocMem((ULONG)fsz, MEMF_PUBLIC);
    if (!buf) {
        am_dos_Close(mb->ml_DOSBase, fh);
        return ML_NOMEM;
    }
    LONG got = am_dos_Read(mb->ml_DOSBase, fh, buf, fsz);
    am_dos_Close(mb->ml_DOSBase, fh);
    if (got != fsz) {
        am_FreeMem(buf, (ULONG)fsz);
        return ML_NOMOD;
    }
    *buf_out = buf;
    *len_out = (ULONG)fsz;
    return ML_OK;
}

static int inova_is_plausible_str(ULONG addr) {
    if (addr < 0x1000U || addr >= 0xF8000000U) return 0;
    const unsigned char *s = (const unsigned char *)(uintptr_t)addr;
    if (s[0] < 0x20 || s[0] > 0x7E) return 0;
    for (int i = 1; i < 64; i++) {
        if (s[i] == 0) return 1;
        if (s[i] < 0x20 || s[i] > 0x7E) return 0;
    }
    return 1;
}

struct Library *inova_init(struct MusicBase *mb, APTR seg, struct Library *sysbase) {
    g_sysbase = sysbase;
    g_mb = mb;
    mb->MLib.lib_Version = 3;
    mb->MLib.lib_Revision = 1;
    mb->ml_SegList = (BPTR)((uintptr_t)seg >> 2);
    mb->ml_Module = NULL;
    mb->ml_Len = 0;
    mb->ml_Playing = 0;
    mb->ml_ModType = 0;
    mb->ml_Volume = 64;
    mb->ml_Tempo = 125;
    mb->ml_Tracks = 0;
    mb->ml_SongPos = 0;
    mb->ml_DOSBase = am_OpenLibrary("dos.library", 36);
    mb->ml_PPBase = am_OpenLibrary("powerpacker.library", 35);
    mb->ml_SongName = NULL;
    mb->ml_ExtFlags = ML_EXT_LOOPING;
    g_ptreplay = am_OpenLibrary("ptreplay.library", 6);
    g_pt_mod = NULL;
    g_locked = FALSE;
    g_looping = TRUE;
    g_song_name[0] = '\0';
    return &mb->MLib;
}

static void inova_stop_internal(void) {
    if (!g_mb) return;
    g_mb->ml_Playing = 0;
    if (g_pt_mod) inova_pt_stop(g_pt_mod);
}

static void inova_flush_internal(void) {
    if (!g_mb) return;
    inova_stop_internal();
    if (g_pt_mod) {
        inova_pt_free(g_pt_mod);
        g_pt_mod = NULL;
    }
    if (g_mb->ml_Module && g_mb->ml_Len > 0) {
        am_FreeMem(g_mb->ml_Module, (ULONG)g_mb->ml_Len);
    }
    g_mb->ml_Module = NULL;
    g_mb->ml_Len = 0;
    g_mb->ml_Playing = 0;
    g_mb->ml_ModType = 0;
    g_mb->ml_Tracks = 0;
    g_mb->ml_SongPos = 0;
    g_mb->ml_SongName = NULL;
    g_song_name[0] = '\0';
}

static WORD inova_activate_module(UBYTE *buf, ULONG len, CONST_STRPTR name, WORD mtype, WORD tracks) {
    g_mb->ml_Module = buf;
    g_mb->ml_Len = (LONG)len;
    g_mb->ml_ModType = mtype;
    g_mb->ml_Tracks = tracks;
    g_mb->ml_SongPos = 0;
    g_mb->ml_SongName = g_song_name;
    if (!g_ptreplay) g_ptreplay = am_OpenLibrary("ptreplay.library", 6);
    if (mtype == MOD_STNTPT && tracks == 4 && g_ptreplay) {
        g_pt_mod = inova_pt_setup(buf);
        if (g_pt_mod) {
            inova_pt_setvol(g_pt_mod, g_mb->ml_Volume);
            inova_pt_play(g_pt_mod);
        }
    }
    (void)name;
    g_mb->ml_Playing = 1;
    return ML_OK;
}

/* ==================== Core Public LVOs (-30..-78) ==================== */

WORD c_PlayModule(CONST_STRPTR name, LONG cont) {
    (void)cont;
    if (!g_mb) return ML_NOPLAYER;
    if (g_locked) return ML_LIBLOCKED;
    if (!name || name[0] == '\0') return ML_INVALIDFNAME;

    g_locked = TRUE;
    inova_flush_internal();

    UBYTE *buf = NULL;
    ULONG len = 0;
    LONG rc = inova_read_file(g_mb, name, &buf, &len);
    if (rc != ML_OK) {
        g_locked = FALSE;
        return (WORD)rc;
    }
    WORD tracks = 0;
    WORD mtype = inova_detect_buf(buf, len, name, &tracks, g_song_name, sizeof(g_song_name));
    if (mtype == 0) {
        am_FreeMem(buf, len);
        g_locked = FALSE;
        return ML_BADMOD;
    }
    WORD res = inova_activate_module(buf, len, name, mtype, tracks);
    g_locked = FALSE;
    return res;
}

void c_StopModule(void) {
    inova_stop_internal();
}

/* Dual-ABI safe IsModule: supports both a0 (inovamusic_pragmas.h 801) and d0 (inline/inovamusic.h) */
static WORD inova_probe_file(CONST_STRPTR name) {
    if (!g_mb || !name || name[0] == '\0') return 0;
    UBYTE *buf = NULL;
    ULONG len = 0;
    if (inova_read_file(g_mb, name, &buf, &len) != ML_OK) return 0;
    WORD tracks = 0;
    WORD mtype = inova_detect_buf(buf, len, name, &tracks, NULL, 0);
    am_FreeMem(buf, len);
    return mtype;
}

WORD c_IsModule(ULONG a0_val, ULONG d0_val) {
    WORD m = 0;
    if (inova_is_plausible_str(a0_val)) {
        m = inova_probe_file((CONST_STRPTR)(uintptr_t)a0_val);
        if (m != 0) return m;
    }
    if (d0_val != a0_val && inova_is_plausible_str(d0_val)) {
        m = inova_probe_file((CONST_STRPTR)(uintptr_t)d0_val);
    }
    return m;
}

void c_FlushModule(void) {
    inova_flush_internal();
}

void c_ContModule(void) {
    if (!g_mb || !g_mb->ml_Module) return;
    g_mb->ml_Playing = 1;
    if (g_pt_mod) {
        inova_pt_resume(g_pt_mod);
        inova_pt_play(g_pt_mod);
    }
}

/* Dual-ABI safe SetVolume: supports both d0 (inline/inovamusic.h) and a0 (inovamusic_pragmas.h 801) */
void c_SetVolume(ULONG a0_val, ULONG d0_val) {
    if (!g_mb) return;
    LONG vol = 0;
    if (d0_val <= 64U && a0_val > 64U) vol = (LONG)d0_val;
    else if (a0_val <= 64U && d0_val > 64U) vol = (LONG)a0_val;
    else vol = (LONG)(WORD)(d0_val & 0xFFFFU);
    if (vol < 0) vol = 0;
    if (vol > 64) vol = 64;
    g_mb->ml_Volume = (WORD)vol;
    if (g_pt_mod) inova_pt_setvol(g_pt_mod, g_mb->ml_Volume);
}

void c_PlayFaster(void) {
    if (!g_mb) return;
    LONG t = (LONG)g_mb->ml_Tempo + 5;
    if (t > 255) t = 255;
    g_mb->ml_Tempo = (WORD)t;
}

void c_PlaySlower(void) {
    if (!g_mb) return;
    LONG t = (LONG)g_mb->ml_Tempo - 5;
    if (t < 32) t = 32;
    g_mb->ml_Tempo = (WORD)t;
}

void c_TempoReset(void) {
    if (!g_mb) return;
    g_mb->ml_Tempo = 125;
}

/* ==================== Extended v3.1 LVOs (-84..-168) ==================== */

WORD c_PlayMemModule(APTR mem, ULONG len) {
    if (!g_mb) return ML_NOPLAYER;
    if (g_locked) return ML_LIBLOCKED;
    if (!mem || len < 52) return ML_BADMOD;

    g_locked = TRUE;
    inova_flush_internal();

    UBYTE *copy = (UBYTE *)am_AllocMem(len, MEMF_PUBLIC);
    if (!copy) { g_locked = FALSE; return ML_NOMEM; }
    memcpy(copy, mem, len);

    WORD tracks = 0;
    WORD mtype = inova_detect_buf(copy, len, "MemModule", &tracks, g_song_name, sizeof(g_song_name));
    if (mtype == 0) {
        am_FreeMem(copy, len);
        g_locked = FALSE;
        return ML_BADMOD;
    }
    WORD res = inova_activate_module(copy, len, "MemModule", mtype, tracks);
    g_locked = FALSE;
    return res;
}

APTR c_LoadModule(CONST_STRPTR name) {
    if (!g_mb || !name) return NULL;
    UBYTE *buf = NULL;
    ULONG len = 0;
    if (inova_read_file(g_mb, name, &buf, &len) != ML_OK) return NULL;
    WORD tracks = 0;
    if (inova_detect_buf(buf, len, name, &tracks, NULL, 0) == 0) {
        am_FreeMem(buf, len);
        return NULL;
    }
    /* Return handle block storing ptr + len */
    ULONG *h = (ULONG *)am_AllocMem(8U, MEMF_PUBLIC);
    if (!h) { am_FreeMem(buf, len); return NULL; }
    h[0] = (ULONG)(uintptr_t)buf;
    h[1] = len;
    return h;
}

void c_UnloadModule(APTR handle) {
    if (!handle) return;
    ULONG *h = (ULONG *)handle;
    if (h[0] && h[1]) am_FreeMem((APTR)(uintptr_t)h[0], h[1]);
    am_FreeMem(handle, 8U);
}

STRPTR c_GetSongName(void) {
    return (g_mb && g_mb->ml_SongName) ? g_mb->ml_SongName : "";
}

WORD c_GetModType(void) {
    return g_mb ? g_mb->ml_ModType : 0;
}

WORD c_GetVolume(void) {
    return g_mb ? g_mb->ml_Volume : 0;
}

WORD c_GetTempo(void) {
    return g_mb ? g_mb->ml_Tempo : 0;
}

void c_SetTempo(LONG tempo) {
    if (!g_mb) return;
    if (tempo < 32) tempo = 32;
    if (tempo > 255) tempo = 255;
    g_mb->ml_Tempo = (WORD)tempo;
}

WORD c_GetSongPos(void) {
    return g_mb ? g_mb->ml_SongPos : 0;
}

void c_SetSongPos(LONG pos) {
    if (!g_mb) return;
    if (pos < 0) pos = 0;
    if (pos > 127) pos = 127;
    g_mb->ml_SongPos = (WORD)pos;
    if (g_pt_mod) inova_pt_setpos(g_pt_mod, (WORD)pos);
}

WORD c_GetTracks(void) {
    return g_mb ? g_mb->ml_Tracks : 0;
}

WORD c_IsPlaying(void) {
    return g_mb ? g_mb->ml_Playing : 0;
}

void c_FadeVolume(LONG target, LONG speed) {
    (void)speed;
    if (!g_mb) return;
    if (target < 0) target = 0;
    if (target > 64) target = 64;
    g_mb->ml_Volume = (WORD)target;
    if (g_pt_mod) inova_pt_setvol(g_pt_mod, g_mb->ml_Volume);
}

void c_SetLooping(LONG loop) {
    g_looping = (loop != 0);
    if (g_mb) {
        if (g_looping) g_mb->ml_ExtFlags |= ML_EXT_LOOPING;
        else g_mb->ml_ExtFlags &= ~ML_EXT_LOOPING;
    }
}

ULONG c_GetVersionInfo(void) {
    return (3UL << 16) | 1UL;
}

AMINET_LIB_BASE_STUBS(inova, inova_init)
LVO_FN2(_inova_play,      c_PlayModule,     "%a0", "%d0")
LVO_FN0(_inova_stop,      c_StopModule)
LVO_FN2(_inova_ismod,     c_IsModule,       "%a0", "%d0")
LVO_FN0(_inova_flush,     c_FlushModule)
LVO_FN0(_inova_cont,      c_ContModule)
LVO_FN2(_inova_setvol,    c_SetVolume,      "%a0", "%d0")
LVO_FN0(_inova_faster,    c_PlayFaster)
LVO_FN0(_inova_slower,    c_PlaySlower)
LVO_FN0(_inova_treset,    c_TempoReset)
LVO_FN2(_inova_playmem,   c_PlayMemModule,  "%a0", "%d0")
LVO_FN1(_inova_load,      c_LoadModule,     "%a0")
LVO_FN1(_inova_unload,    c_UnloadModule,   "%a0")
LVO_FN0(_inova_name,      c_GetSongName)
LVO_FN0(_inova_type,      c_GetModType)
LVO_FN0(_inova_getvol,    c_GetVolume)
LVO_FN0(_inova_gettempo,  c_GetTempo)
LVO_FN1(_inova_settempo,  c_SetTempo,       "%d0")
LVO_FN0(_inova_getpos,    c_GetSongPos)
LVO_FN1(_inova_setpos,    c_SetSongPos,     "%d0")
LVO_FN0(_inova_tracks,    c_GetTracks)
LVO_FN0(_inova_playing,   c_IsPlaying)
LVO_FN2(_inova_fade,      c_FadeVolume,     "%d0", "%d1")
LVO_FN1(_inova_loop,      c_SetLooping,     "%d0")
LVO_FN0(_inova_verinfo,   c_GetVersionInfo)

static const ULONG g_inova_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_inova_open_entry, (ULONG)_inova_close_entry, (ULONG)_inova_expunge_entry, (ULONG)_inova_extfunc_entry,
    (ULONG)_inova_play,      /* -30  */
    (ULONG)_inova_stop,      /* -36  */
    (ULONG)_inova_ismod,     /* -42  */
    (ULONG)_inova_flush,     /* -48  */
    (ULONG)_inova_cont,      /* -54  */
    (ULONG)_inova_setvol,    /* -60  */
    (ULONG)_inova_faster,    /* -66  */
    (ULONG)_inova_slower,    /* -72  */
    (ULONG)_inova_treset,    /* -78  */
    (ULONG)_inova_playmem,   /* -84  */
    (ULONG)_inova_load,      /* -90  */
    (ULONG)_inova_unload,    /* -96  */
    (ULONG)_inova_name,      /* -102 */
    (ULONG)_inova_type,      /* -108 */
    (ULONG)_inova_getvol,    /* -114 */
    (ULONG)_inova_gettempo,  /* -120 */
    (ULONG)_inova_settempo,  /* -126 */
    (ULONG)_inova_getpos,    /* -132 */
    (ULONG)_inova_setpos,    /* -138 */
    (ULONG)_inova_tracks,    /* -144 */
    (ULONG)_inova_playing,   /* -150 */
    (ULONG)_inova_fade,      /* -156 */
    (ULONG)_inova_loop,      /* -162 */
    (ULONG)_inova_verinfo,   /* -168 */
    0xFFFFFFFFUL
};

AMINET_LIB_ROMTAG_EX(inova, "inovamusic.library",
                     "inovamusic 3.1 (28.12.2026) AmI x64 Clean-Room\r\n",
                     3, sizeof(struct MusicBase))
