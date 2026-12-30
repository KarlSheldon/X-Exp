#ifdef __AMIGA__

#include "amigabasic.h"
#include "audio.h"
#include "gfx.h"

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/icon.h>
#include <proto/translator.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <exec/io.h>
#include <exec/memory.h>
#include <devices/ahi.h>
#include <devices/narrator.h>
#include <libraries/translator.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Library *TranslatorBase = NULL;

/* AmigaDOS version and stack cookies */
const char amigabasic_ver_cookie[]   = "$VER: AmigaBasic " AB_VERSION " (" AB_DATE ") Amiga 68060 RTG/AGA";
const char amigabasic_stack_cookie[] = "$STACK:262144";
unsigned long __stack = 262144;

/* AHI audio state (ahi.device v4+, unit 0) */
static struct MsgPort    *ahi_mp = NULL;
static struct AHIRequest *ahi_req = NULL;
static int ahi_open = 0;
static int ahi_unavailable = 0;

/* Narrator speech state (narrator.device) & translator.library */
static struct MsgPort     *narr_mp = NULL;
static struct narrator_rb *narr_rb = NULL;
static int narr_open = 0;
static int narr_unavailable = 0;
static int narr_pending = 0;
static char *narr_buf = NULL;
static int trans_unavailable = 0;
static UBYTE narr_masks_default[4] = { 3, 5, 10, 12 };
static UBYTE narr_masks_left[2]    = { 1, 8 };
static UBYTE narr_masks_right[2]   = { 2, 4 };
static UBYTE narr_masks_single[1]  = { 3 };

static BPTR orig_dir_lock = 0;
static int orig_dir_saved = 0;

void ab_sys_init(void)
{
    if (!orig_dir_saved && DOSBase) {
        BPTR lock = CurrentDir(0);
        if (lock) {
            orig_dir_lock = DupLock(lock);
            CurrentDir(lock);
            orig_dir_saved = 1;
        }
    }
}

void ab_sys_shutdown(void)
{
    if (narr_open && narr_rb) {
        if (narr_pending) {
            AbortIO((struct IORequest *)narr_rb);
            WaitIO((struct IORequest *)narr_rb);
            narr_pending = 0;
        }
        CloseDevice((struct IORequest *)narr_rb);
        narr_open = 0;
    }
    if (narr_rb) {
        DeleteIORequest((struct IORequest *)narr_rb);
        narr_rb = NULL;
    }
    if (narr_mp) {
        DeleteMsgPort(narr_mp);
        narr_mp = NULL;
    }
    if (narr_buf) {
        FreeVec(narr_buf);
        narr_buf = NULL;
    }
    if (TranslatorBase) {
        CloseLibrary(TranslatorBase);
        TranslatorBase = NULL;
    }
    if (ahi_open && ahi_req) {
        CloseDevice((struct IORequest *)ahi_req);
        ahi_open = 0;
    }
    if (ahi_req) {
        DeleteIORequest((struct IORequest *)ahi_req);
        ahi_req = NULL;
    }
    if (ahi_mp) {
        DeleteMsgPort(ahi_mp);
        ahi_mp = NULL;
    }
    if (orig_dir_saved && DOSBase && orig_dir_lock) {
        BPTR prev = CurrentDir(orig_dir_lock);
        if (prev) UnLock(prev);
        orig_dir_lock = 0;
        orig_dir_saved = 0;
    }
}

int ab_sys_check_ctrl_c(void)
{
    return (SetSignal(0L, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) != 0;
}

void ab_sys_sleep_ms(uint32_t ms)
{
    LONG ticks = (LONG)((ms + 19U) / 20U);
    if (ticks <= 0) ticks = 1;
    while (ticks > 0) {
        LONG slice = ticks > 5 ? 5 : ticks;
        Delay(slice);
        ticks -= slice;
        if (ab_sys_check_ctrl_c()) break;
    }
}

int ab_sys_shell(const char *cmd)
{
    if (!cmd || !DOSBase) return -1;
    return Execute((CONST_STRPTR)cmd, 0, 0) ? 0 : (int)IoErr();
}

int ab_sys_getcwd(char *buf, size_t cap)
{
    if (!buf || cap == 0) return -1;
    if (DOSBase) {
        BPTR lock = CurrentDir(0);
        if (lock) {
            BOOL ok = NameFromLock(lock, (STRPTR)buf, (LONG)cap);
            CurrentDir(lock);
            if (ok) return 0;
        }
    }
    buf[0] = '\0';
    return 0;
}

int ab_sys_chdir(const char *path)
{
    BPTR lock, old_lock;
    if (!path || !DOSBase) return -1;
    lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (!lock) return -1;
    old_lock = CurrentDir(lock);
    if (old_lock && old_lock != orig_dir_lock) {
        UnLock(old_lock);
    }
    return 0;
}

int ab_sys_list_dir(const char *path,
                    void (*cb)(void *ctx, const char *name, int is_dir, uint32_t size),
                    void *ctx)
{
    BPTR lock;
    struct FileInfoBlock *fib;
    if (!DOSBase || !cb) return -1;
    lock = Lock((CONST_STRPTR)(path && *path ? path : ""), ACCESS_READ);
    if (!lock) return -1;
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (!fib) {
        UnLock(lock);
        return -1;
    }
    if (Examine(lock, fib)) {
        if (fib->fib_DirEntryType > 0) {
            while (ExNext(lock, fib)) {
                cb(ctx, (const char *)fib->fib_FileName,
                   fib->fib_DirEntryType > 0 ? 1 : 0,
                   (uint32_t)fib->fib_Size);
            }
        } else {
            cb(ctx, (const char *)fib->fib_FileName, 0, (uint32_t)fib->fib_Size);
        }
    }
    FreeDosObject(DOS_FIB, fib);
    UnLock(lock);
    return 0;
}

int ab_sys_file_exists(const char *path)
{
    BPTR lock;
    if (!path || !*path || !DOSBase) return 0;
    lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (lock) {
        UnLock(lock);
        return 1;
    }
    return 0;
}

uint32_t ab_sys_free_mem(void)
{
    return (uint32_t)AvailMem(MEMF_ANY);
}

double ab_sys_timer(void)
{
    struct DateStamp ds;
    if (!DOSBase) return 0.0;
    DateStamp(&ds);
    return (double)ds.ds_Minute * 60.0 + (double)ds.ds_Tick / 50.0;
}

static int is_leap_year(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

void ab_sys_date_str(char *buf, size_t cap)
{
    struct DateStamp ds;
    int days, year = 1978, month = 1, mday;
    static const int mdays[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    if (!buf || cap == 0) return;
    if (!DOSBase) {
        snprintf(buf, cap, "01-01-1978");
        return;
    }
    DateStamp(&ds);
    days = (int)ds.ds_Days;
    while (days >= (is_leap_year(year) ? 366 : 365)) {
        days -= is_leap_year(year) ? 366 : 365;
        year++;
    }
    while (month <= 12) {
        int dim = mdays[month - 1];
        if (month == 2 && is_leap_year(year)) dim = 29;
        if (days < dim) break;
        days -= dim;
        month++;
    }
    mday = days + 1;
    snprintf(buf, cap, "%02d-%02d-%04d", month, mday, year);
}

void ab_sys_time_str(char *buf, size_t cap)
{
    struct DateStamp ds;
    int h, m, s;
    if (!buf || cap == 0) return;
    if (!DOSBase) {
        snprintf(buf, cap, "00:00:00");
        return;
    }
    DateStamp(&ds);
    h = (int)(ds.ds_Minute / 60);
    m = (int)(ds.ds_Minute % 60);
    s = (int)(ds.ds_Tick / 50);
    if (s > 59) s = 59;
    snprintf(buf, cap, "%02d:%02d:%02d", h, m, s);
}

uintptr_t ab_sys_register_ptr(void *p)
{
    return (uintptr_t)p;
}

uint8_t ab_sys_peek8(uintptr_t addr)
{
    if (addr == 0) return 0;
    return *(volatile uint8_t *)addr;
}

uint16_t ab_sys_peek16(uintptr_t addr)
{
    if (addr == 0) return 0;
    return *(volatile uint16_t *)addr;
}

uint32_t ab_sys_peek32(uintptr_t addr)
{
    if (addr == 0) return 0;
    return *(volatile uint32_t *)addr;
}

void ab_sys_poke8(uintptr_t addr, uint8_t val)
{
    if (addr == 0) return;
    *(volatile uint8_t *)addr = val;
}

void ab_sys_poke16(uintptr_t addr, uint16_t val)
{
    if (addr == 0) return;
    *(volatile uint16_t *)addr = val;
}

void ab_sys_poke32(uintptr_t addr, uint32_t val)
{
    if (addr == 0) return;
    *(volatile uint32_t *)addr = val;
}

uintptr_t ab_sys_open_library(const char *name)
{
    struct Library *lib;
    if (!name || !*name) return 0;
    lib = OpenLibrary((CONST_STRPTR)name, 0);
    return (uintptr_t)lib;
}

void ab_sys_close_library(uintptr_t handle)
{
    if (handle) CloseLibrary((struct Library *)handle);
}

static int ensure_ahi(void)
{
    if (ahi_open) return 1;
    if (ahi_unavailable) return 0;

    ahi_mp = CreateMsgPort();
    if (!ahi_mp) {
        ahi_unavailable = 1;
        return 0;
    }
    ahi_req = (struct AHIRequest *)CreateIORequest(ahi_mp, sizeof(struct AHIRequest));
    if (!ahi_req) {
        DeleteMsgPort(ahi_mp);
        ahi_mp = NULL;
        ahi_unavailable = 1;
        return 0;
    }
    ahi_req->ahir_Version = 4;
    if (OpenDevice((CONST_STRPTR)AHINAME, AHI_DEFAULT_UNIT,
                   (struct IORequest *)ahi_req, 0L) != 0) {
        DeleteIORequest((struct IORequest *)ahi_req);
        ahi_req = NULL;
        DeleteMsgPort(ahi_mp);
        ahi_mp = NULL;
        ahi_unavailable = 1;
        return 0;
    }
    ahi_open = 1;
    return 1;
}

static void ahi_play_owned(int16_t *buf, size_t num_samples, int vol, int pan)
{
    ULONG bytes = (ULONG)(num_samples * sizeof(int16_t));
    if (vol < 0) vol = 0;
    if (vol > 255) vol = 255;
    if (pan < 0) pan = 0;
    if (pan > 0x10000) pan = 0x10000;

    ahi_req->ahir_Std.io_Command = CMD_WRITE;
    ahi_req->ahir_Std.io_Data    = buf;
    ahi_req->ahir_Std.io_Length  = bytes;
    ahi_req->ahir_Std.io_Offset  = 0;
    ahi_req->ahir_Type           = AHIST_M16S;
    ahi_req->ahir_Frequency      = AB_AUDIO_RATE;
    ahi_req->ahir_Volume         = (Fixed)(((ULONG)vol * 0x10000UL) / 255UL);
    ahi_req->ahir_Position       = (Fixed)pan;
    ahi_req->ahir_Link           = NULL;
    DoIO((struct IORequest *)ahi_req);
}

void ab_sys_sound_pcm(const int16_t *pcm, size_t num_samples, int vol, int pan)
{
    int16_t *buf;
    ULONG bytes;
    if (!pcm || num_samples == 0) return;
    if (num_samples > AB_AUDIO_MAX_SAMPLES) num_samples = AB_AUDIO_MAX_SAMPLES;
    if (!ensure_ahi()) return;

    bytes = (ULONG)(num_samples * sizeof(int16_t));
    buf = (int16_t *)AllocVec(bytes, MEMF_PUBLIC);
    if (!buf) return;
    memcpy(buf, pcm, bytes);
    ahi_play_owned(buf, num_samples, vol, pan);
    FreeVec(buf);
}

void ab_sys_sound(double freq, double dur_ticks, int vol, int voice,
                  const int16_t *wave, int wave_len)
{
    size_t n = ab_audio_calc_samples(dur_ticks);
    int16_t *buf;
    int pan;
    if (n == 0) return;
    if (!ensure_ahi()) return;

    buf = (int16_t *)AllocVec((ULONG)(n * sizeof(int16_t)), MEMF_PUBLIC);
    if (!buf) return;
    ab_audio_synth_tone(buf, n, freq, wave, wave_len, 0);
    pan = (voice == 1 || voice == 2) ? 0xC000 : 0x4000;
    ahi_play_owned(buf, n, vol, pan);
    FreeVec(buf);
}

void ab_sys_beep(void)
{
    size_t n = ab_audio_calc_samples(2.2); /* ~120 ms crisp chime at 880 Hz */
    int16_t *buf;
    if (n == 0 || !ensure_ahi()) return;
    buf = (int16_t *)AllocVec((ULONG)(n * sizeof(int16_t)), MEMF_PUBLIC);
    if (!buf) return;
    ab_audio_synth_tone(buf, n, 880.0, NULL, 0, 0);
    ahi_play_owned(buf, n, 180, 0x8000);
    FreeVec(buf);
}

static int ensure_narrator(void)
{
    if (narr_open) return 1;
    if (narr_unavailable) return 0;

    narr_mp = CreateMsgPort();
    if (!narr_mp) {
        narr_unavailable = 1;
        return 0;
    }
    narr_rb = (struct narrator_rb *)CreateIORequest(narr_mp, sizeof(struct narrator_rb));
    if (!narr_rb) {
        DeleteMsgPort(narr_mp);
        narr_mp = NULL;
        narr_unavailable = 1;
        return 0;
    }
    if (OpenDevice((CONST_STRPTR)"narrator.device", 0L,
                   (struct IORequest *)narr_rb, 0L) != 0) {
        DeleteIORequest((struct IORequest *)narr_rb);
        narr_rb = NULL;
        DeleteMsgPort(narr_mp);
        narr_mp = NULL;
        narr_unavailable = 1;
        return 0;
    }
    narr_open = 1;
    return 1;
}

int ab_sys_translate(const char *english, char *out, size_t cap)
{
    LONG rc;
    if (!english || !*english || !out || cap < 2) return -1;
    if (!TranslatorBase && !trans_unavailable) {
        TranslatorBase = OpenLibrary((CONST_STRPTR)"translator.library", 0L);
        if (!TranslatorBase) trans_unavailable = 1;
    }
    if (!TranslatorBase) return -1;

    out[0] = '\0';
    rc = Translate((STRPTR)english, (LONG)strlen(english),
                   (STRPTR)out, (LONG)(cap - 1));
    out[cap - 1] = '\0';
    return (rc >= 0 && out[0] != '\0') ? 0 : -1;
}

int ab_sys_say(const char *phonemes, const int16_t *mode_arr, int mode_len)
{
    size_t len;
    int pitch = DEFPITCH;
    int mode = DEFMODE;
    int rate = DEFRATE;
    int sex = DEFSEX;
    int sampfreq = DEFFREQ;
    int volume = DEFVOL;
    int async = 0;
    int mouths = 0;
    UBYTE *masks = narr_masks_default;
    UWORD nmasks = 4;

    if (!phonemes || !*phonemes) return 0;
    if (!ensure_narrator()) return -1;

    if (narr_pending) {
        WaitIO((struct IORequest *)narr_rb);
        narr_pending = 0;
    }

    len = strlen(phonemes);
    if (narr_buf) {
        FreeVec(narr_buf);
        narr_buf = NULL;
    }
    narr_buf = (char *)AllocVec((ULONG)(len + 1), MEMF_PUBLIC);
    if (!narr_buf) return -1;
    memcpy(narr_buf, phonemes, len + 1);

    if (mode_arr && mode_len > 0) {
        pitch = (int)mode_arr[0];
        if (mode_len > 1) mode = (int)mode_arr[1];
        if (mode_len > 2) rate = (int)mode_arr[2];
        if (mode_len > 3) sex = (int)mode_arr[3];
        if (mode_len > 4) sampfreq = (int)mode_arr[4];
        if (mode_len > 5) volume = (int)mode_arr[5];
        if (mode_len > 6) {
            int ch = (int)mode_arr[6];
            if (ch == 1) {
                masks = narr_masks_left;
                nmasks = 2;
            } else if (ch == 2) {
                masks = narr_masks_right;
                nmasks = 2;
            } else if (ch >= 3 && ch <= 10) {
                static const UBYTE map[8] = { 1, 2, 4, 8, 3, 5, 10, 12 };
                narr_masks_single[0] = map[ch - 3];
                masks = narr_masks_single;
                nmasks = 1;
            } else {
                masks = narr_masks_default;
                nmasks = 4;
            }
        }
        if (mode_len > 7) async = (mode_arr[7] != 0);
        if (mode_len > 8) mouths = (mode_arr[8] != 0);
    }

    if (pitch < MINPITCH) pitch = MINPITCH;
    if (pitch > MAXPITCH) pitch = MAXPITCH;
    if (mode != NATURALF0 && mode != ROBOTICF0) mode = NATURALF0;
    if (rate < MINRATE) rate = MINRATE;
    if (rate > MAXRATE) rate = MAXRATE;
    if (sex != MALE && sex != FEMALE) sex = MALE;
    if (sampfreq < MINFREQ) sampfreq = MINFREQ;
    if (sampfreq > MAXFREQ) sampfreq = MAXFREQ;
    if (volume < MINVOL) volume = MINVOL;
    if (volume > MAXVOL) volume = MAXVOL;

    narr_rb->rate     = (UWORD)rate;
    narr_rb->pitch    = (UWORD)pitch;
    narr_rb->mode     = (UWORD)mode;
    narr_rb->sex      = (UWORD)sex;
    narr_rb->ch_masks = masks;
    narr_rb->nm_masks = nmasks;
    narr_rb->volume   = (UWORD)volume;
    narr_rb->sampfreq = (UWORD)sampfreq;
    narr_rb->mouths   = (UBYTE)(mouths ? 1 : 0);

    narr_rb->message.io_Command = CMD_WRITE;
    narr_rb->message.io_Data    = narr_buf;
    narr_rb->message.io_Length  = (ULONG)len;
    narr_rb->message.io_Offset  = 0;

    if (async) {
        SendIO((struct IORequest *)narr_rb);
        narr_pending = 1;
    } else {
        DoIO((struct IORequest *)narr_rb);
    }
    return 0;
}

/* Workbench startup: parse WBStartup tooltypes WITHOUT calling ReplyMsg! */
int ab_sys_parse_workbench(void *wbstartup, AbRunOptions *opts)
{
    struct WBStartup *wbs = (struct WBStartup *)wbstartup;
    struct Library *IconBase;
    static char wb_proj_buf[512];
    if (!wbs || !opts) return 0;

    opts->mode_ide = 1;
    IconBase = OpenLibrary((CONST_STRPTR)"icon.library", 36);
    if (IconBase) {
        struct WBArg *arg = &wbs->sm_ArgList[0];
        BPTR old_dir = 0;
        struct DiskObject *dobj;
        if (wbs->sm_NumArgs > 1 && wbs->sm_ArgList[1].wa_Name) {
            arg = &wbs->sm_ArgList[1];
            snprintf(wb_proj_buf, sizeof(wb_proj_buf), "%s", (const char *)arg->wa_Name);
            opts->program_path = wb_proj_buf;
        }
        if (arg->wa_Lock) old_dir = CurrentDir(arg->wa_Lock);
        dobj = GetDiskObject((CONST_STRPTR)(arg->wa_Name ? arg->wa_Name : (STRPTR)"AmigaBasic"));
        if (dobj && dobj->do_ToolTypes) {
            STRPTR val;
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"DISPLAY");
            if (val) {
                if (MatchToolValue(val, (STRPTR)"RTG")) opts->display_mode = GFX_DISPLAY_RTG;
                else if (MatchToolValue(val, (STRPTR)"AGA")) opts->display_mode = GFX_DISPLAY_AGA;
                else opts->display_mode = GFX_DISPLAY_AUTO;
            }
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"WIDTH");
            if (val) opts->req_width = atoi((const char *)val);
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"HEIGHT");
            if (val) opts->req_height = atoi((const char *)val);
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"DEPTH");
            if (val) opts->req_depth = atoi((const char *)val);
            val = FindToolType((STRPTR *)dobj->do_ToolTypes, (STRPTR)"AUTORUN");
            if (val && MatchToolValue(val, (STRPTR)"YES")) {
                opts->autorun = 1;
                opts->mode_ide = 0;
            }
            FreeDiskObject(dobj);
        }
        if (arg->wa_Lock) CurrentDir(old_dir);
        CloseLibrary(IconBase);
    }
    return 1;
}

void ab_sys_enable_raw_cli(int enable)
{
    if (DOSBase) {
        BPTR in = Input();
        if (in) SetMode(in, enable ? 1 : 0);
    }
}

#endif /* __AMIGA__ */
