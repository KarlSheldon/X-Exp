/* Clean-room wbstart.library v2.2 (on-disk Amiga Hunk shared library).
 * Public API per Stefan Becker / MorphOS libraries/wbstart.h:
 *   -30 WBStartPrivate (reserved)
 *   -36 WBStartTagList(tags)(a0)
 *
 * Launches a program with optional directory lock/name, stack size, priority,
 * and WBArg list via dos.library SystemTagList().
 */
#include "aminet_lib_common.h"

#define WBStart_Name          (TAG_USER + 1U)
#define WBStart_DirectoryName (TAG_USER + 2U)
#define WBStart_DirectoryLock (TAG_USER + 3U)
#define WBStart_Stack         (TAG_USER + 4U)
#define WBStart_Priority      (TAG_USER + 5U)
#define WBStart_ArgumentCount (TAG_USER + 6U)
#define WBStart_ArgumentList  (TAG_USER + 7U)

#define SYS_Dummy   (TAG_USER + 32U)
#define SYS_Asynch  (SYS_Dummy + 3U)
#define NP_Dummy    (TAG_USER + 1000U)
#define NP_StackSize (NP_Dummy + 11U)
#define NP_Priority  (NP_Dummy + 13U)

struct WBArg {
    BPTR   wa_Lock;
    STRPTR wa_Name;
};

struct Library *wbs_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 2;
    lib->lib_Revision = 2;
    return lib;
}

static LONG wbs_NameFromLock(struct Library *dos, BPTR lock, STRPTR buf, LONG len) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = lock;
    r.d[2] = (ULONG)(uintptr_t)buf;
    r.d[3] = (ULONG)len;
    return (LONG)__amiga_lvo_call(dos, -402, &r);
}

static LONG wbs_SystemTagList(struct Library *dos, CONST_STRPTR cmd, const struct TagItem *tags) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)cmd;
    r.d[2] = (ULONG)(uintptr_t)tags;
    return (LONG)__amiga_lvo_call(dos, -606, &r);
}

static BPTR wbs_CurrentDir(struct Library *dos, BPTR lock) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = lock;
    return (BPTR)__amiga_lvo_call(dos, -126, &r);
}

static void wbs_append(char *dst, unsigned long maxsz, const char *s) {
    if (!dst || !s || maxsz == 0) return;
    unsigned long cur = am_strlen(dst);
    for (unsigned long i = 0; s[i] && cur + 1 < maxsz; i++) {
        dst[cur++] = s[i];
    }
    dst[cur] = '\0';
}

static void wbs_append_quoted(char *dst, unsigned long maxsz, const char *s) {
    if (!s || !s[0]) return;
    int need_q = 0;
    for (unsigned long i = 0; s[i]; i++) {
        if (s[i] == ' ' || s[i] == '\t') { need_q = 1; break; }
    }
    if (need_q) wbs_append(dst, maxsz, "\"");
    wbs_append(dst, maxsz, s);
    if (need_q) wbs_append(dst, maxsz, "\"");
}

static ULONG wbs_find_tag(const struct TagItem *tags, ULONG tag, ULONG def) {
    if (!tags) return def;
    const struct TagItem *t = tags;
    for (int guard = 0; guard < 128; guard++) {
        if (t->ti_Tag == TAG_DONE) break;
        if (t->ti_Tag == TAG_MORE) {
            t = (const struct TagItem *)(uintptr_t)t->ti_Data;
            if (!t) break;
            continue;
        }
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += 1 + (LONG)t->ti_Data; continue; }
        if (t->ti_Tag == tag) return t->ti_Data;
        t++;
    }
    return def;
}

LONG c_WBStartPrivate(void) {
    return 0;
}

LONG c_WBStartTagList(const struct TagItem *tags) {
    if (!tags || !g_sysbase) return 10;
    CONST_STRPTR name = (CONST_STRPTR)(uintptr_t)wbs_find_tag(tags, WBStart_Name, 0);
    if (!name || !name[0]) return 205; /* ERROR_OBJECT_NOT_FOUND */

    CONST_STRPTR dir_name = (CONST_STRPTR)(uintptr_t)wbs_find_tag(tags, WBStart_DirectoryName, 0);
    BPTR dir_lock = (BPTR)wbs_find_tag(tags, WBStart_DirectoryLock, 0);
    ULONG stack_sz = wbs_find_tag(tags, WBStart_Stack, 16384U);
    LONG pri = (LONG)wbs_find_tag(tags, WBStart_Priority, 0);
    ULONG argc = wbs_find_tag(tags, WBStart_ArgumentCount, 0);
    const struct WBArg *argv = (const struct WBArg *)(uintptr_t)wbs_find_tag(tags, WBStart_ArgumentList, 0);

    struct Library *dos = am_OpenLibrary("dos.library", 36);
    if (!dos) return 103; /* ERROR_NO_FREE_STORE */

    char cmd[512];
    char tmp[256];
    cmd[0] = '\0';

    /* Build full command line */
    int has_colon = 0;
    for (unsigned long i = 0; name[i]; i++) {
        if (name[i] == ':') { has_colon = 1; break; }
    }
    if (!has_colon && dir_name && dir_name[0]) {
        unsigned long dl = am_strlen(dir_name);
        wbs_append_quoted(cmd, sizeof(cmd), dir_name);
        if (cmd[0] && cmd[am_strlen(cmd) - 1] == '"') {
            cmd[0] = '\0';
            wbs_append(cmd, sizeof(cmd), "\"");
            wbs_append(cmd, sizeof(cmd), dir_name);
            if (dl > 0 && dir_name[dl - 1] != ':' && dir_name[dl - 1] != '/')
                wbs_append(cmd, sizeof(cmd), "/");
            wbs_append(cmd, sizeof(cmd), name);
            wbs_append(cmd, sizeof(cmd), "\"");
        } else {
            if (dl > 0 && dir_name[dl - 1] != ':' && dir_name[dl - 1] != '/')
                wbs_append(cmd, sizeof(cmd), "/");
            wbs_append(cmd, sizeof(cmd), name);
        }
    } else {
        wbs_append_quoted(cmd, sizeof(cmd), name);
    }

    for (ULONG i = 0; argv && i < argc && i < 16U; i++) {
        tmp[0] = '\0';
        if (argv[i].wa_Lock) {
            if (wbs_NameFromLock(dos, argv[i].wa_Lock, tmp, (LONG)sizeof(tmp)) == 0)
                tmp[0] = '\0';
        }
        if (argv[i].wa_Name && argv[i].wa_Name[0]) {
            unsigned long tl = am_strlen(tmp);
            if (tl > 0 && tmp[tl - 1] != ':' && tmp[tl - 1] != '/')
                wbs_append(tmp, sizeof(tmp), "/");
            wbs_append(tmp, sizeof(tmp), argv[i].wa_Name);
        }
        if (tmp[0]) {
            wbs_append(cmd, sizeof(cmd), " ");
            wbs_append_quoted(cmd, sizeof(cmd), tmp);
        }
    }

    BPTR old_cd = 0;
    BPTR own_lock = 0;
    if (dir_lock) {
        old_cd = wbs_CurrentDir(dos, dir_lock);
    } else if (dir_name && dir_name[0]) {
        own_lock = am_dos_Lock(dos, dir_name, -2 /* ACCESS_READ */);
        if (own_lock) old_cd = wbs_CurrentDir(dos, own_lock);
    }

    if (stack_sz < 4096U) stack_sz = 4096U;
    struct TagItem sys_tags[4];
    sys_tags[0].ti_Tag = SYS_Asynch;   sys_tags[0].ti_Data = TRUE;
    sys_tags[1].ti_Tag = NP_StackSize; sys_tags[1].ti_Data = stack_sz;
    sys_tags[2].ti_Tag = NP_Priority;  sys_tags[2].ti_Data = (ULONG)pri;
    sys_tags[3].ti_Tag = TAG_DONE;     sys_tags[3].ti_Data = 0;

    LONG rc = wbs_SystemTagList(dos, cmd, sys_tags);

    if (dir_lock || own_lock) (void)wbs_CurrentDir(dos, old_cd);
    if (own_lock) am_dos_UnLock(dos, own_lock);
    am_CloseLibrary(dos);
    return (rc == -1) ? 205 : 0;
}

AMINET_LIB_BASE_STUBS(wbs, wbs_init)
LVO_FN0(_wbs_priv, c_WBStartPrivate)
LVO_FN1(_wbs_taglist, c_WBStartTagList, "%a0")

static const ULONG g_wbs_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_wbs_open_entry, (ULONG)_wbs_close_entry, (ULONG)_wbs_expunge_entry, (ULONG)_wbs_extfunc_entry,
    (ULONG)_wbs_priv,    /* -30 */
    (ULONG)_wbs_taglist, /* -36 WBStartTagList */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(wbs, "wbstart.library", "wbstart 2.2 (Clean-Room)", 2)
