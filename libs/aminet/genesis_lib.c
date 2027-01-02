/* Clean-room genesis.library v4.5 (AmiTCP 4.x / Genesis compatibility).
 * On-disk Amiga Hunk shared library — 0 B ROM cost.
 */
#include "aminet_lib_common.h"

struct GenUser {
    char  us_name[32];
    char  us_passwd[32];
    LONG  us_uid;
    LONG  us_gid;
    char  us_gecos[48];
    char  us_dir[64];
    char  us_shell[64];
};

struct GenesisBase {
    struct Library lib;
    struct Library *sysbase;
    struct Library *dosbase;
    struct Library *sockbase;
    struct GenUser  global_user;
    ULONG           attrs[8];
};

static struct GenesisBase *g_gb = NULL;

static void gn_copy(char *d, const char *s, int cap) {
    int i = 0;
    if (!d || cap <= 0) return;
    if (s) { while (i + 1 < cap && s[i]) { d[i] = s[i]; i++; } }
    d[i] = '\0';
}

static APTR gn_alloc(ULONG sz) {
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = sz; r.d[1] = MEMF_PUBLIC | MEMF_CLEAR;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_sysbase, -684, &r); /* AllocVec */
}
static void gn_free(APTR p) {
    if (!p) return;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)p;
    __amiga_lvo_call(g_sysbase, -690, &r); /* FreeVec */
}

struct Library *gn_dos(void) {
    if (g_gb && !g_gb->dosbase) g_gb->dosbase = am_OpenLibrary("dos.library", 37);
    return g_gb ? g_gb->dosbase : NULL;
}

ULONG c_gn_get_username(LONG uid, char *buf, LONG buflen) {
    if (!buf || buflen <= 0) return 0;
    gn_copy(buf, (uid == 0) ? "root" : (uid == 1000 ? "amiga" : "nobody"), buflen);
    return (ULONG)(uintptr_t)buf;
}
ULONG c_gn_get_user(const char *name, const char *pass, const char *title, LONG flags) {
    (void)pass; (void)title; (void)flags;
    if (!g_gb) return 0;
    struct GenUser *u = (struct GenUser *)gn_alloc(sizeof(struct GenUser));
    if (!u) return 0;
    gn_copy(u->us_name, name ? name : "root", 32);
    gn_copy(u->us_passwd, "*", 32);
    u->us_uid = (name && am_stricmp(name, "amiga") == 0) ? 1000 : 0;
    u->us_gid = (u->us_uid == 1000) ? 100 : 0;
    gn_copy(u->us_dir, "SYS:", 64);
    gn_copy(u->us_shell, "SYS:C/Shell", 64);
    return (ULONG)(uintptr_t)u;
}
void c_gn_free_user(APTR u) {
    gn_free(u);
}
ULONG c_gn_get_global_user(void) {
    return g_gb ? (ULONG)(uintptr_t)&g_gb->global_user : 0;
}
void c_gn_set_global_user(APTR u) {
    if (g_gb && u) memcpy(&g_gb->global_user, u, sizeof(struct GenUser));
}
void c_gn_clear_users(void) {
    if (g_gb) memset(&g_gb->global_user, 0, sizeof(struct GenUser));
}
LONG c_gn_reload_users(void) {
    if (g_gb) {
        gn_copy(g_gb->global_user.us_name, "root", 32);
        gn_copy(g_gb->global_user.us_dir, "SYS:", 64);
        gn_copy(g_gb->global_user.us_shell, "SYS:C/Shell", 64);
    }
    return 1;
}
LONG c_gn_read_file(const char *path, APTR buf, LONG len) {
    struct Library *dos = gn_dos();
    if (!dos || !path || !buf || len <= 0) return -1;
    BPTR fh = am_dos_Open(dos, path, 1005);
    if (!fh) return -1;
    LONG n = am_dos_Read(dos, fh, buf, len);
    am_dos_Close(dos, fh);
    return n;
}
LONG c_gn_write_file(const char *path, APTR buf, LONG len) {
    struct Library *dos = gn_dos();
    if (!dos || !path || !buf || len < 0) return -1;
    BPTR fh = am_dos_Open(dos, path, 1006);
    if (!fh) return -1;
    LONG n = am_dos_Write(dos, fh, buf, len);
    am_dos_Close(dos, fh);
    return n;
}
struct gn_parse_state {
    BPTR fh;
    char line[256];
};
LONG c_gn_parse_config(APTR pd, const char *file) {
    struct Library *dos = gn_dos();
    if (!pd || !file || !dos) return 0;
    struct gn_parse_state *ps = (struct gn_parse_state *)pd;
    ps->fh = am_dos_Open(dos, file, 1005);
    ps->line[0] = '\0';
    return ps->fh ? 1 : 0;
}
LONG c_gn_parse_next_line(APTR pd) {
    struct Library *dos = gn_dos();
    struct gn_parse_state *ps = (struct gn_parse_state *)pd;
    if (!ps || !ps->fh || !dos) return 0;
    int i = 0;
    char c = 0;
    while (i < 254 && am_dos_Read(dos, ps->fh, &c, 1) == 1) {
        if (c == '\n') break;
        if (c != '\r') ps->line[i++] = c;
    }
    ps->line[i] = '\0';
    return (i > 0 || c == '\n') ? 1 : 0;
}
LONG c_gn_parse_next(APTR pd) {
    while (c_gn_parse_next_line(pd)) {
        struct gn_parse_state *ps = (struct gn_parse_state *)pd;
        char *p = ps->line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p && *p != '#' && *p != ';') return 1;
    }
    return 0;
}
void c_gn_parse_end(APTR pd) {
    struct Library *dos = gn_dos();
    struct gn_parse_state *ps = (struct gn_parse_state *)pd;
    if (ps && ps->fh && dos) {
        am_dos_Close(dos, ps->fh);
        ps->fh = 0;
    }
}
ULONG c_gn_realloc_copy(APTR *dst, const char *src) {
    if (!g_gb || !dst) return 0;
    if (*dst) gn_free(*dst);
    *dst = NULL;
    if (!src) return 0;
    ULONG n = (ULONG)am_strlen(src) + 1U;
    char *p = (char *)gn_alloc(n);
    if (p) memcpy(p, src, n);
    *dst = p;
    return (ULONG)(uintptr_t)p;
}
LONG c_gn_is_online(LONG flags) {
    (void)flags;
    if (g_gb && !g_gb->sockbase) g_gb->sockbase = am_OpenLibrary("bsdsocket.library", 4);
    return (g_gb && g_gb->sockbase) ? 1 : 0;
}
LONG c_gn_get_filesize(const char *path) {
    struct Library *dos = gn_dos();
    if (!dos || !path) return -1;
    BPTR fh = am_dos_Open(dos, path, 1005);
    if (!fh) return -1;
    am_dos_Seek(dos, fh, 0, 1); /* OFFSET_END */
    LONG sz = am_dos_Seek(dos, fh, 0, -1); /* OFFSET_BEGINNING */
    am_dos_Close(dos, fh);
    return sz;
}
ULONG c_gn_get_attr(ULONG attr) { return (g_gb && attr < 8U) ? g_gb->attrs[attr] : 0U; }
void c_gn_set_attr(ULONG attr, ULONG val) { if (g_gb && attr < 8U) g_gb->attrs[attr] = val; }

struct Library *genesis_init(struct Library *lib, APTR seglist, struct Library *sysbase) {
    (void)seglist;
    g_sysbase = sysbase;
    g_gb = (struct GenesisBase *)lib;
    g_gb->sysbase = sysbase;
    g_gb->dosbase = NULL;
    g_gb->sockbase = NULL;
    gn_copy(g_gb->global_user.us_name, "root", 32);
    gn_copy(g_gb->global_user.us_dir, "SYS:", 64);
    gn_copy(g_gb->global_user.us_shell, "SYS:C/Shell", 64);
    lib->lib_Version = 4;
    lib->lib_Revision = 5;
    return lib;
}

AMINET_LIB_BASE_STUBS(genesis, genesis_init)
LVO_FN3(_gn_uname,    c_gn_get_username,   "%d0", "%a0", "%d1")
LVO_FN4(_gn_getusr,   c_gn_get_user,       "%a0", "%a1", "%a2", "%d0")
LVO_FN1(_gn_freeusr,  c_gn_free_user,      "%a0")
LVO_FN0(_gn_getgl,    c_gn_get_global_user)
LVO_FN1(_gn_setgl,    c_gn_set_global_user,"%a0")
LVO_FN0(_gn_clrusrs,  c_gn_clear_users)
LVO_FN0(_gn_relusrs,  c_gn_reload_users)
LVO_FN3(_gn_rdf,      c_gn_read_file,      "%a0", "%a1", "%d0")
LVO_FN3(_gn_wrf,      c_gn_write_file,     "%a0", "%a1", "%d0")
LVO_FN2(_gn_pcfg,     c_gn_parse_config,   "%a0", "%a1")
LVO_FN1(_gn_pnext,    c_gn_parse_next,     "%a0")
LVO_FN1(_gn_pnextl,   c_gn_parse_next_line,"%a0")
LVO_FN1(_gn_pend,     c_gn_parse_end,      "%a0")
LVO_FN2(_gn_rcopy,    c_gn_realloc_copy,   "%a0", "%a1")
LVO_FN1(_gn_online,   c_gn_is_online,      "%d0")
LVO_FN1(_gn_fsize,    c_gn_get_filesize,   "%a0")
LVO_FN1(_gn_gattr,    c_gn_get_attr,       "%d0")
LVO_FN2(_gn_sattr,    c_gn_set_attr,       "%d0", "%d1")

static const APTR g_genesis_functable[] __attribute__((section(".rodata"))) = {
    (APTR)_genesis_open_entry,
    (APTR)_genesis_close_entry,
    (APTR)_genesis_expunge_entry,
    (APTR)_genesis_extfunc_entry,
    (APTR)_gn_uname,    /* -30  GetUserName */
    (APTR)_gn_getusr,   /* -36  GetUser */
    (APTR)_gn_freeusr,  /* -42  FreeUser */
    (APTR)_gn_getgl,    /* -48  GetGlobalUser */
    (APTR)_gn_setgl,    /* -54  SetGlobalUser */
    (APTR)_gn_clrusrs,  /* -60  ClearUserList */
    (APTR)_gn_relusrs,  /* -66  ReloadUserList */
    (APTR)_gn_rdf,      /* -72  ReadFile */
    (APTR)_gn_wrf,      /* -78  WriteFile */
    (APTR)_gn_pcfg,     /* -84  ParseConfig */
    (APTR)_gn_pnext,    /* -90  ParseNext */
    (APTR)_gn_pnextl,   /* -96  ParseNextLine */
    (APTR)_gn_pend,     /* -102 ParseEnd */
    (APTR)_gn_rcopy,    /* -108 ReallocCopy */
    (APTR)_gn_online,   /* -114 IsOnline */
    (APTR)_gn_fsize,    /* -120 GetFileSize */
    (APTR)_gn_gattr,    /* -126 GenesisGetAttr */
    (APTR)_gn_sattr,    /* -132 GenesisSetAttr */
    (APTR)0xFFFFFFFFUL
};

AMINET_LIB_ROMTAG_EX(genesis, "genesis.library", "genesis 4.5 (AmI x64 AmiTCP/Genesis compat)", 4, sizeof(struct GenesisBase))
