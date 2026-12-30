/* Clean-room filesysbox.library v54.2 (on-disk Amiga Hunk shared library).
 * FUSE-compatible filesystem support layer ABI (14 public LVOs: -30..-108):
 *   -30 FbxQueryMountMsg       -36 FbxSetupFS         -42 FbxEventLoop
 *   -48 FbxCleanupFS           -54 FbxReturnMountMsg  -60 FbxFuseVersion
 *   -66 FbxVersion             -72 FbxSetSignalCallback
 *   -78 FbxInstallTimerCallback -84 FbxUninstallTimerCallback
 *   -90 FbxSignalDiskChange    -96 FbxCopyStringBSTRToC
 *  -102 FbxCopyStringCToBSTR  -108 FbxQueryFS
 * 0 B ROM cost — staged into SYS:Libs/filesysbox.library.
 */
#include "aminet_lib_common.h"

#define FILESYSBOX_VERSION 54
#define FUSE_VERSION       26

#define FBXQMM_MOUNT_NAME    1
#define FBXQMM_MOUNT_CONTROL 2
#define FBXQMM_FSSM          3
#define FBXQMM_ENVIRON       4

#define FBXT_FSFLAGS                 (TAG_USER + 1)
#define FBXT_FSSM                    (TAG_USER + 2)
#define FBXT_DOSTYPE                 (TAG_USER + 3)
#define FBXT_GET_CONTEXT             (TAG_USER + 4)
#define FBXT_ACTIVE_UPDATE_TIMEOUT   (TAG_USER + 5)
#define FBXT_INACTIVE_UPDATE_TIMEOUT (TAG_USER + 6)
#define FBXT_GMT_OFFSET              (TAG_USER + 101)

struct FbxFS {
    ULONG magic; /* 'FBXF' */
    APTR  mount_msg;
    APTR  ops;
    LONG  ops_size;
    APTR  user_data;
    ULONG fs_flags;
    ULONG dostype;
    APTR  sig_cb;
    ULONG sig_mask;
    ULONG disk_changes;
    LONG  active_timeout_ms;
    LONG  inactive_timeout_ms;
};

struct FbxTimerCb {
    ULONG magic; /* 'FBXT' */
    APTR  func;
    ULONG period;
};

#define FBXF_MAGIC 0x46425846UL
#define FBXT_MAGIC 0x46425854UL

struct Library *fbx_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 54;
    lib->lib_Revision = 2;
    return lib;
}

/* LVO -30: FbxQueryMountMsg(a0=msg, d0=attr) */
APTR c_FbxQueryMountMsg(APTR msg, LONG attr) {
    (void)msg;
    switch (attr) {
        case FBXQMM_MOUNT_NAME:
        case FBXQMM_MOUNT_CONTROL:
            return (APTR)"";
        case FBXQMM_FSSM:
        case FBXQMM_ENVIRON:
        default:
            return NULL;
    }
}

/* LVO -36: FbxSetupFS(a0=msg, a1=tags, a2=ops, d0=opssize, a3=udata) */
struct FbxFS *c_FbxSetupFS(APTR msg, const struct TagItem *tags, APTR ops, LONG opssize, APTR udata) {
    struct FbxFS *fs = (struct FbxFS *)am_AllocMem(sizeof(*fs), MEMF_PUBLIC | MEMF_CLEAR);
    if (!fs) return NULL;
    fs->magic = FBXF_MAGIC;
    fs->mount_msg = msg;
    fs->ops = ops;
    fs->ops_size = opssize;
    fs->user_data = udata;
    fs->fs_flags = am_tag_get(tags, FBXT_FSFLAGS, 0);
    fs->dostype = am_tag_get(tags, FBXT_DOSTYPE, 0x46555345UL /* 'FUSE' */);
    fs->active_timeout_ms = (LONG)am_tag_get(tags, FBXT_ACTIVE_UPDATE_TIMEOUT, 10000U);
    fs->inactive_timeout_ms = (LONG)am_tag_get(tags, FBXT_INACTIVE_UPDATE_TIMEOUT, 500U);
    return fs;
}

/* LVO -42: FbxEventLoop(a0=fs) */
LONG c_FbxEventLoop(struct FbxFS *fs) {
    if (!fs || fs->magic != FBXF_MAGIC) return -1;
    return 0;
}

/* LVO -48: FbxCleanupFS(a0=fs) */
void c_FbxCleanupFS(struct FbxFS *fs) {
    if (!fs || fs->magic != FBXF_MAGIC) return;
    fs->magic = 0;
    am_FreeMem(fs, sizeof(*fs));
}

/* LVO -54: FbxReturnMountMsg(a0=msg, d0=r1, d1=r2) */
void c_FbxReturnMountMsg(APTR msg, LONG r1, LONG r2) {
    if (!msg) return;
    struct Message *m = (struct Message *)msg;
    UBYTE *dp = (UBYTE *)m->mn_Node.ln_Name;
    if (dp) {
        am_wr32be(dp + 12, (ULONG)r1); /* dp_Res1 */
        am_wr32be(dp + 16, (ULONG)r2); /* dp_Res2 */
    }
    if (g_sysbase && m->mn_ReplyPort) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[1] = (ULONG)(uintptr_t)m;
        (void)__amiga_lvo_call(g_sysbase, -378 /* ReplyMsg */, &r);
    }
}

/* LVO -60: FbxFuseVersion() */
LONG c_FbxFuseVersion(void) {
    return FUSE_VERSION;
}

/* LVO -66: FbxVersion() */
LONG c_FbxVersion(void) {
    return FILESYSBOX_VERSION;
}

/* LVO -72: FbxSetSignalCallback(a0=fs, a1=func, d0=signals) */
void c_FbxSetSignalCallback(struct FbxFS *fs, APTR func, ULONG signals) {
    if (!fs || fs->magic != FBXF_MAGIC) return;
    fs->sig_cb = func;
    fs->sig_mask = signals;
}

/* LVO -78: FbxInstallTimerCallback(a0=fs, a1=func, d0=period) */
APTR c_FbxInstallTimerCallback(struct FbxFS *fs, APTR func, ULONG period) {
    if (!fs || fs->magic != FBXF_MAGIC) return NULL;
    struct FbxTimerCb *cb = (struct FbxTimerCb *)am_AllocMem(sizeof(*cb), MEMF_PUBLIC | MEMF_CLEAR);
    if (!cb) return NULL;
    cb->magic = FBXT_MAGIC;
    cb->func = func;
    cb->period = period;
    return cb;
}

/* LVO -84: FbxUninstallTimerCallback(a0=fs, a1=cb) */
void c_FbxUninstallTimerCallback(struct FbxFS *fs, APTR cb_ptr) {
    (void)fs;
    struct FbxTimerCb *cb = (struct FbxTimerCb *)cb_ptr;
    if (!cb || cb->magic != FBXT_MAGIC) return;
    cb->magic = 0;
    am_FreeMem(cb, sizeof(*cb));
}

/* LVO -90: FbxSignalDiskChange(a0=fs) */
void c_FbxSignalDiskChange(struct FbxFS *fs) {
    if (!fs || fs->magic != FBXF_MAGIC) return;
    fs->disk_changes++;
}

/* LVO -96: FbxCopyStringBSTRToC(a0=bstr_bptr, a1=dst, d0=size) */
void c_FbxCopyStringBSTRToC(BPTR bstr, STRPTR dst, ULONG size) {
    if (!dst || size == 0) return;
    dst[0] = '\0';
    if (!bstr) return;
    const UBYTE *p = (const UBYTE *)(uintptr_t)(bstr << 2);
    ULONG slen = (ULONG)p[0];
    if (slen >= size) slen = size - 1;
    memcpy(dst, p + 1, slen);
    dst[slen] = '\0';
}

/* LVO -102: FbxCopyStringCToBSTR(a0=src, a1=dst_bptr, d0=size) */
void c_FbxCopyStringCToBSTR(CONST_STRPTR src, BPTR dst_bstr, ULONG size) {
    if (!dst_bstr || size == 0) return;
    UBYTE *dst = (UBYTE *)(uintptr_t)(dst_bstr << 2);
    if (!src) { dst[0] = 0; if (size > 1) dst[1] = '\0'; return; }
    ULONG slen = am_strlen(src);
    if (slen > 255) slen = 255;
    if (size > 1 && slen >= size - 1) slen = size - 2;
    dst[0] = (UBYTE)slen;
    if (slen > 0) memcpy(dst + 1, src, slen);
    if (slen + 1 < size) dst[slen + 1] = '\0';
}

/* LVO -108: FbxQueryFS(a0=fs, a1=tags) */
void c_FbxQueryFS(struct FbxFS *fs, struct TagItem *tags) {
    (void)fs;
    struct TagItem *t = tags;
    int guard = 0;
    while (t && guard++ < 64) {
        if (t->ti_Tag == TAG_DONE) break;
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (struct TagItem *)(uintptr_t)t->ti_Data; continue; }
        if (t->ti_Tag == FBXT_GMT_OFFSET && t->ti_Data) {
            *(LONG *)(uintptr_t)t->ti_Data = 0;
        }
        t++;
    }
}

AMINET_LIB_BASE_STUBS(fbx, fbx_init)
LVO_FN2(_fbx_qmm,      c_FbxQueryMountMsg,       "%a0", "%d0")
LVO_FN5(_fbx_setup,    c_FbxSetupFS,             "%a0", "%a1", "%a2", "%d0", "%a3")
LVO_FN1(_fbx_loop,     c_FbxEventLoop,           "%a0")
LVO_FN1(_fbx_cleanup,  c_FbxCleanupFS,           "%a0")
LVO_FN3(_fbx_retmsg,   c_FbxReturnMountMsg,      "%a0", "%d0", "%d1")
LVO_FN0(_fbx_fusever,  c_FbxFuseVersion)
LVO_FN0(_fbx_ver,      c_FbxVersion)
LVO_FN3(_fbx_sigcb,    c_FbxSetSignalCallback,   "%a0", "%a1", "%d0")
LVO_FN3(_fbx_insttmr,  c_FbxInstallTimerCallback,"%a0", "%a1", "%d0")
LVO_FN2(_fbx_uninsttmr,c_FbxUninstallTimerCallback,"%a0", "%a1")
LVO_FN1(_fbx_dskchg,   c_FbxSignalDiskChange,    "%a0")
LVO_FN3(_fbx_b2c,      c_FbxCopyStringBSTRToC,   "%a0", "%a1", "%d0")
LVO_FN3(_fbx_c2b,      c_FbxCopyStringCToBSTR,   "%a0", "%a1", "%d0")
LVO_FN2(_fbx_queryfs,  c_FbxQueryFS,             "%a0", "%a1")

static const ULONG g_fbx_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_fbx_open_entry, (ULONG)_fbx_close_entry, (ULONG)_fbx_expunge_entry, (ULONG)_fbx_extfunc_entry,
    (ULONG)_fbx_qmm,       /* -30  */
    (ULONG)_fbx_setup,     /* -36  */
    (ULONG)_fbx_loop,      /* -42  */
    (ULONG)_fbx_cleanup,   /* -48  */
    (ULONG)_fbx_retmsg,    /* -54  */
    (ULONG)_fbx_fusever,   /* -60  */
    (ULONG)_fbx_ver,       /* -66  */
    (ULONG)_fbx_sigcb,     /* -72  */
    (ULONG)_fbx_insttmr,   /* -78  */
    (ULONG)_fbx_uninsttmr, /* -84  */
    (ULONG)_fbx_dskchg,    /* -90  */
    (ULONG)_fbx_b2c,       /* -96  */
    (ULONG)_fbx_c2b,       /* -102 */
    (ULONG)_fbx_queryfs,   /* -108 */
    0xFFFFFFFFUL
};

AMINET_LIB_ROMTAG(fbx, "filesysbox.library",
                  "filesysbox 54.2 (28.12.2026) AmI x64 Clean-Room\r\n", 54)
