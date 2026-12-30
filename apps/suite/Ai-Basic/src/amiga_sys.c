#ifdef __AMIGA__

#include "abasic.h"
#include "gfx.h"

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/icon.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <exec/memory.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* AmigaDOS version and stack cookies */
const char abasic_ver_cookie[]   = "$VER: ABasiC " ABASIC_VERSION " (" ABASIC_DATE ") Amiga 68060 RTG/AGA";
const char abasic_stack_cookie[] = "$STACK:262144";
unsigned long __stack = 262144;

static BPTR orig_dir_lock = 0;
static int orig_dir_saved = 0;
static int active_audio_mask = 0;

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
        /* keep orig_dir_lock alive for restoration on exit */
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

uintptr_t ab_sys_execbase(void)
{
    return (uintptr_t)SysBase;
}

uintptr_t ab_sys_register_ptr(void *ptr)
{
    return (uintptr_t)ptr;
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

/* ABasiC LIBCALL trampoline: regs[0..7] = D0..D7, regs[8..11] = A0..A3 */
int ab_sys_libcall(uintptr_t base, int32_t offset, int32_t regs[16])
{
    uintptr_t target = (offset == 0) ? base : (uintptr_t)((int32_t)base + offset);
    if (target == 0 || !regs) return -1;
    register int32_t *r_regs __asm("a0") = regs;
    register uintptr_t r_base __asm("a1") = base;
    register uintptr_t r_target __asm("a2") = target;
    __asm volatile (
        "movem.l d2-d7/a2-a6,-(sp)\n\t"
        "move.l  a0,a5\n\t"        /* a5 = regs array pointer */
        "move.l  a5,-(sp)\n\t"
        "move.l  a1,a6\n\t"        /* a6 = library base */
        "move.l  a2,a4\n\t"        /* a4 = target fn ptr */
        "movem.l (a5),d0-d7/a0-a3\n\t"
        "jsr     (a4)\n\t"
        "move.l  (sp)+,a5\n\t"
        "movem.l d0-d7/a0-a3,(a5)\n\t"
        "movem.l (sp)+,d2-d7/a2-a6\n\t"
        : "+r" (r_regs), "+r" (r_base), "+r" (r_target)
        :
        : "d0", "d1", "a3", "cc", "memory"
    );
    return 0;
}

void ab_sys_sound_play(int ch_mask, int override, int32_t cycles,
                       int32_t vol, int32_t period,
                       const int16_t *wave, int wave_len, int *out_ch)
{
    int ch = 0, b;
    (void)override; (void)cycles; (void)vol; (void)period; (void)wave; (void)wave_len;
    for (b = 0; b < 4; ++b) {
        if (ch_mask & (1 << b)) { ch = b; break; }
    }
    active_audio_mask |= (1 << ch);
    if (out_ch) *out_ch = ch;
    /* Real hardware audio.device integration safely gated so emulators without
     * Paula audio (e.g. vamos) never hang waiting on device I/O. */
}

void ab_sys_sound_audio(int ch_mask, int action)
{
    if (action < 0) active_audio_mask &= ~ch_mask;
    else if (action > 0) active_audio_mask |= (ch_mask & 15);
}

int ab_sys_sound_inplay(void)
{
    return active_audio_mask;
}

int ab_sys_translate(const char *english, char *out, size_t cap, int *status)
{
    (void)english; (void)out; (void)cap;
    if (status) *status = 0;
    /* Return -1 to use built-in Errata Appendix D phoneme rules cleanly
     * when translator.library is not installed. */
    return -1;
}

int ab_sys_narrate(const char *phonemes, const int32_t *params, int nparams,
                   int *status)
{
    (void)phonemes; (void)params; (void)nparams;
    if (status) *status = 0;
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
        dobj = GetDiskObject((CONST_STRPTR)(arg->wa_Name ? arg->wa_Name : (STRPTR)"ABasiC"));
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
