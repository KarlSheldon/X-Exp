/* Clean-room usergroup.library v4.5 (on-disk Amiga Hunk shared library).
 * Exact AmiTCP SDK 4.3 usergroup_lib.fd ABI (39 LVOs: -30..-258).
 * 0 B ROM cost — staged into SYS:Libs/usergroup.library.
 */
#include "aminet_lib_common.h"

#define UGT_ERRNOBPTR 0x80000001UL
#define UGT_ERRNOWPTR 0x80000002UL
#define UGT_ERRNOLPTR 0x80000004UL
#define UGT_INTRMASK  0x80000010UL
#define UGT_OWNER     0x80000011UL

#define UG_NGROUPS_MAX 16
#define UG_UT_NAMESIZE 32
#define UG_UT_HOSTSIZE 64

struct ug_passwd {
    char  *pw_name;
    char  *pw_passwd;
    LONG   pw_uid;
    LONG   pw_gid;
    char  *pw_gecos;
    char  *pw_dir;
    char  *pw_shell;
};

struct ug_group {
    char  *gr_name;
    char  *gr_passwd;
    LONG   gr_gid;
    char **gr_mem;
};

struct ug_lastlog {
    LONG ll_time;
    LONG ll_uid;
    char ll_name[UG_UT_NAMESIZE];
    char ll_host[UG_UT_HOSTSIZE];
};

struct ug_utmp {
    LONG ut_time;
    LONG ut_sid;
    char ut_name[UG_UT_NAMESIZE];
    char ut_host[UG_UT_HOSTSIZE];
};

struct ug_creds {
    LONG  cr_uid;
    LONG  cr_gid;
    LONG  cr_euid;
    LONG  cr_egid;
    UWORD cr_ngroups;
    LONG  cr_groups[UG_NGROUPS_MAX];
    LONG  cr_login_len;
    char  cr_login[UG_UT_NAMESIZE];
};

static LONG g_uid = 0;
static LONG g_euid = 0;
static LONG g_gid = 0;
static LONG g_egid = 0;
static ULONG g_umask = 022U;
static LONG g_errno = 0;
static LONG g_errno_sz = 0;
static APTR g_errno_ptr = NULL;
static LONG g_sid = 1;
static LONG g_pgrp = 1;
static int  g_ngroups = 2;
static LONG g_groups[UG_NGROUPS_MAX] = { 0, 100 };
static char g_login[UG_UT_NAMESIZE] = "root";
static int  g_pw_idx = 0;
static int  g_gr_idx = 0;
static int  g_ut_idx = 0;
static char g_crypt_buf[16];
static char g_pass_buf[64];
static struct ug_lastlog g_lastlog;
static struct ug_utmp    g_utmp;
static struct ug_creds   g_creds;

static char *g_mem_root[]   = { "root", NULL };
static char *g_mem_users[]  = { "amiga", NULL };
static char *g_mem_nobody[] = { "nobody", NULL };

static struct ug_passwd g_pw_db[3] = {
    { "root",   "*", 0,     0,     "Superuser",    "SYS:", "SYS:C/Shell" },
    { "amiga",  "*", 1000,  100,   "Amiga User",   "SYS:", "SYS:C/Shell" },
    { "nobody", "*", 65534, 65534, "Unprivileged", "RAM:", "" }
};

static struct ug_group g_gr_db[3] = {
    { "wheel",   "*", 0,     g_mem_root   },
    { "users",   "*", 100,   g_mem_users  },
    { "nogroup", "*", 65534, g_mem_nobody }
};

static void ug_set_err(LONG err) {
    g_errno = err;
    if (!g_errno_ptr) return;
    if (g_errno_sz == 4) *(LONG *)g_errno_ptr = err;
    else if (g_errno_sz == 2) *(WORD *)g_errno_ptr = (WORD)err;
    else if (g_errno_sz == 1) *(BYTE *)g_errno_ptr = (BYTE)err;
}

struct Library *ug_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 4;
    lib->lib_Revision = 5;
    g_uid = 0; g_euid = 0; g_gid = 0; g_egid = 0;
    g_umask = 022U; g_errno = 0; g_errno_ptr = NULL; g_errno_sz = 0;
    g_sid = 1; g_pgrp = 1;
    g_ngroups = 2; g_groups[0] = 0; g_groups[1] = 100;
    am_strcpy(g_login, "root");
    g_pw_idx = 0; g_gr_idx = 0; g_ut_idx = 0;
    memset(&g_lastlog, 0, sizeof(g_lastlog));
    am_strcpy(g_lastlog.ll_name, "root");
    am_strcpy(g_lastlog.ll_host, "localhost");
    memset(&g_utmp, 0, sizeof(g_utmp));
    g_utmp.ut_sid = 1;
    am_strcpy(g_utmp.ut_name, "root");
    am_strcpy(g_utmp.ut_host, "console");
    return lib;
}

LONG c_ug_SetupContextTagList(CONST_STRPTR pname, const struct TagItem *tags) {
    (void)pname;
    g_errno_ptr = NULL;
    g_errno_sz = 0;
    if (tags) {
        const struct TagItem *t = tags;
        int guard = 0;
        while (t && guard++ < 128) {
            if (t->ti_Tag == TAG_DONE) break;
            if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
            if (t->ti_Tag == TAG_SKIP) { t += (LONG)t->ti_Data + 1; continue; }
            if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; continue; }
            if (t->ti_Tag == UGT_ERRNOBPTR) { g_errno_ptr = (APTR)(uintptr_t)t->ti_Data; g_errno_sz = 1; }
            else if (t->ti_Tag == UGT_ERRNOWPTR) { g_errno_ptr = (APTR)(uintptr_t)t->ti_Data; g_errno_sz = 2; }
            else if (t->ti_Tag == UGT_ERRNOLPTR) { g_errno_ptr = (APTR)(uintptr_t)t->ti_Data; g_errno_sz = 4; }
            t++;
        }
    }
    ug_set_err(0);
    return 0;
}

LONG c_ug_GetErr(void) { return g_errno; }

CONST_STRPTR c_ug_StrError(LONG code) {
    switch (code) {
        case 0:  return "No error";
        case 1:  return "Operation not permitted";
        case 2:  return "No such file or directory";
        case 12: return "Cannot allocate memory";
        case 13: return "Permission denied";
        case 22: return "Invalid argument";
        default: return "Unknown usergroup error";
    }
}

LONG c_getuid(void) { return g_uid; }
LONG c_geteuid(void) { return g_euid; }
LONG c_setreuid(LONG r, LONG e) { if (r >= 0) g_uid = r; if (e >= 0) g_euid = e; return 0; }
LONG c_setuid(LONG id) { g_uid = id; g_euid = id; return 0; }
LONG c_getgid(void) { return g_gid; }
LONG c_getegid(void) { return g_egid; }
LONG c_setregid(LONG r, LONG e) { if (r >= 0) g_gid = r; if (e >= 0) g_egid = e; return 0; }
LONG c_setgid(LONG id) { g_gid = id; g_egid = id; return 0; }

LONG c_getgroups(LONG ngroups, LONG *groups) {
    if (ngroups <= 0) return g_ngroups;
    if (!groups) { ug_set_err(22); return -1; }
    LONG n = g_ngroups < ngroups ? g_ngroups : ngroups;
    for (LONG i = 0; i < n; i++) groups[i] = g_groups[i];
    return n;
}

LONG c_setgroups(LONG ngroups, const LONG *groups) {
    if (ngroups < 0 || ngroups > UG_NGROUPS_MAX || (ngroups > 0 && !groups)) {
        ug_set_err(22); return -1;
    }
    g_ngroups = (int)ngroups;
    for (int i = 0; i < g_ngroups; i++) g_groups[i] = groups[i];
    return 0;
}

LONG c_initgroups(CONST_STRPTR name, LONG basegroup) {
    (void)name;
    g_ngroups = 1;
    g_groups[0] = basegroup;
    return 0;
}

struct ug_passwd *c_getpwnam(CONST_STRPTR name) {
    if (!name) return NULL;
    for (int i = 0; i < 3; i++) {
        if (am_strcmp(g_pw_db[i].pw_name, name) == 0) return &g_pw_db[i];
    }
    return NULL;
}
struct ug_passwd *c_getpwuid(LONG uid) {
    for (int i = 0; i < 3; i++) {
        if (g_pw_db[i].pw_uid == uid) return &g_pw_db[i];
    }
    return NULL;
}
void c_setpwent(void) { g_pw_idx = 0; }
struct ug_passwd *c_getpwent(void) { return (g_pw_idx < 3) ? &g_pw_db[g_pw_idx++] : NULL; }
void c_endpwent(void) { g_pw_idx = 0; }

struct ug_group *c_getgrnam(CONST_STRPTR name) {
    if (!name) return NULL;
    for (int i = 0; i < 3; i++) {
        if (am_strcmp(g_gr_db[i].gr_name, name) == 0) return &g_gr_db[i];
    }
    return NULL;
}
struct ug_group *c_getgrgid(LONG gid) {
    for (int i = 0; i < 3; i++) {
        if (g_gr_db[i].gr_gid == gid) return &g_gr_db[i];
    }
    return NULL;
}
void c_setgrent(void) { g_gr_idx = 0; }
struct ug_group *c_getgrent(void) { return (g_gr_idx < 3) ? &g_gr_db[g_gr_idx++] : NULL; }
void c_endgrent(void) { g_gr_idx = 0; }

STRPTR c_crypt(CONST_STRPTR key, CONST_STRPTR salt) {
    static const char alpha[] = "./0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    char s0 = (salt && salt[0]) ? salt[0] : 'a';
    char s1 = (salt && salt[0] && salt[1]) ? salt[1] : s0;
    ULONG h = 2166136261UL ^ ((ULONG)(UBYTE)s0 << 8) ^ (ULONG)(UBYTE)s1;
    if (key) {
        for (const char *p = key; *p; p++) {
            h ^= (ULONG)(UBYTE)*p;
            h *= 16777619UL;
        }
    }
    g_crypt_buf[0] = s0;
    g_crypt_buf[1] = s1;
    for (int i = 2; i < 13; i++) {
        h ^= (h >> 13);
        h *= 0x5BD1E995UL;
        g_crypt_buf[i] = alpha[h & 63U];
    }
    g_crypt_buf[13] = '\0';
    return g_crypt_buf;
}

STRPTR c_ug_GetSalt(const struct ug_passwd *user, STRPTR buf, ULONG size) {
    if (!buf || size < 3) return NULL;
    const char *pw = (user && user->pw_passwd) ? user->pw_passwd : "aa";
    buf[0] = pw[0] ? pw[0] : 'a';
    buf[1] = (pw[0] && pw[1]) ? pw[1] : 'a';
    buf[2] = '\0';
    return buf;
}

STRPTR c_getpass(CONST_STRPTR prompt) {
    (void)prompt;
    g_pass_buf[0] = '\0';
    return g_pass_buf;
}

ULONG c_umask(ULONG mask) { ULONG old = g_umask; g_umask = mask & 0777U; return old; }
ULONG c_getumask(void) { return g_umask; }
LONG c_setsid(void) { g_sid++; g_pgrp = g_sid; return g_sid; }
LONG c_getpgrp(void) { return g_pgrp; }
STRPTR c_getlogin(void) { return g_login; }
LONG c_setlogin(CONST_STRPTR buffer) {
    if (!buffer) { ug_set_err(22); return -1; }
    am_strncpy(g_login, buffer, sizeof(g_login));
    return 0;
}

void c_setutent(void) { g_ut_idx = 0; }
struct ug_utmp *c_getutent(void) { return (g_ut_idx++ == 0) ? &g_utmp : NULL; }
void c_endutent(void) { g_ut_idx = 0; }

struct ug_lastlog *c_getlastlog(LONG uid) {
    g_lastlog.ll_uid = uid;
    return &g_lastlog;
}
LONG c_setlastlog(LONG uid, CONST_STRPTR name, CONST_STRPTR host) {
    g_lastlog.ll_uid = uid;
    if (name) am_strncpy(g_lastlog.ll_name, name, sizeof(g_lastlog.ll_name));
    if (host) am_strncpy(g_lastlog.ll_host, host, sizeof(g_lastlog.ll_host));
    return 0;
}

struct ug_creds *c_getcredentials(APTR task) {
    (void)task;
    memset(&g_creds, 0, sizeof(g_creds));
    g_creds.cr_uid = g_uid;
    g_creds.cr_euid = g_euid;
    g_creds.cr_gid = g_gid;
    g_creds.cr_egid = g_egid;
    g_creds.cr_ngroups = (UWORD)g_ngroups;
    for (int i = 0; i < g_ngroups && i < UG_NGROUPS_MAX; i++) g_creds.cr_groups[i] = g_groups[i];
    g_creds.cr_login_len = (LONG)am_strlen(g_login);
    am_strncpy(g_creds.cr_login, g_login, sizeof(g_creds.cr_login));
    return &g_creds;
}

AMINET_LIB_BASE_STUBS(ug, ug_init)
LVO_FN2(lvo_ug_setup,   c_ug_SetupContextTagList, "%a0", "%a1")
LVO_FN0(lvo_ug_geterr,  c_ug_GetErr)
LVO_FN1(lvo_ug_strerr,  c_ug_StrError, "%d1")
LVO_FN0(lvo_ug_getuid,  c_getuid)
LVO_FN0(lvo_ug_geteuid, c_geteuid)
LVO_FN2(lvo_ug_setreuid,c_setreuid, "%d0", "%d1")
LVO_FN1(lvo_ug_setuid,  c_setuid, "%d0")
LVO_FN0(lvo_ug_getgid,  c_getgid)
LVO_FN0(lvo_ug_getegid, c_getegid)
LVO_FN2(lvo_ug_setregid,c_setregid, "%d0", "%d1")
LVO_FN1(lvo_ug_setgid,  c_setgid, "%d0")
LVO_FN2(lvo_ug_getgrps, c_getgroups, "%d0", "%a1")
LVO_FN2(lvo_ug_setgrps, c_setgroups, "%d0", "%a1")
LVO_FN2(lvo_ug_initgrps,c_initgroups, "%a1", "%d0")
LVO_FN1(lvo_ug_getpwn,  c_getpwnam, "%a1")
LVO_FN1(lvo_ug_getpwu,  c_getpwuid, "%d0")
LVO_FN0(lvo_ug_setpwe,  c_setpwent)
LVO_FN0(lvo_ug_getpwe,  c_getpwent)
LVO_FN0(lvo_ug_endpwe,  c_endpwent)
LVO_FN1(lvo_ug_getgrn,  c_getgrnam, "%a1")
LVO_FN1(lvo_ug_getgrg,  c_getgrgid, "%d0")
LVO_FN0(lvo_ug_setgre,  c_setgrent)
LVO_FN0(lvo_ug_getgre,  c_getgrent)
LVO_FN0(lvo_ug_endgre,  c_endgrent)
LVO_FN2(lvo_ug_crypt,   c_crypt, "%a0", "%a1")
LVO_FN3(lvo_ug_getsalt, c_ug_GetSalt, "%a0", "%a1", "%d0")
LVO_FN1(lvo_ug_getpass, c_getpass, "%a1")
LVO_FN1(lvo_ug_umask,   c_umask, "%d0")
LVO_FN0(lvo_ug_getumsk, c_getumask)
LVO_FN0(lvo_ug_setsid,  c_setsid)
LVO_FN0(lvo_ug_getpgrp, c_getpgrp)
LVO_FN0(lvo_ug_getlog,  c_getlogin)
LVO_FN1(lvo_ug_setlog,  c_setlogin, "%a1")
LVO_FN0(lvo_ug_setute,  c_setutent)
LVO_FN0(lvo_ug_getute,  c_getutent)
LVO_FN0(lvo_ug_endute,  c_endutent)
LVO_FN1(lvo_ug_getll,   c_getlastlog, "%d0")
LVO_FN3(lvo_ug_setll,   c_setlastlog, "%d0", "%a0", "%a1")
LVO_FN1(lvo_ug_getcred, c_getcredentials, "%a0")

static const APTR g_ug_functable[] = {
    (APTR)_ug_open_entry,
    (APTR)_ug_close_entry,
    (APTR)_ug_expunge_entry,
    (APTR)_ug_extfunc_entry,
    (APTR)lvo_ug_setup,    /* -30 */
    (APTR)lvo_ug_geterr,   /* -36 */
    (APTR)lvo_ug_strerr,   /* -42 */
    (APTR)lvo_ug_getuid,   /* -48 */
    (APTR)lvo_ug_geteuid,  /* -54 */
    (APTR)lvo_ug_setreuid, /* -60 */
    (APTR)lvo_ug_setuid,   /* -66 */
    (APTR)lvo_ug_getgid,   /* -72 */
    (APTR)lvo_ug_getegid,  /* -78 */
    (APTR)lvo_ug_setregid, /* -84 */
    (APTR)lvo_ug_setgid,   /* -90 */
    (APTR)lvo_ug_getgrps,  /* -96 */
    (APTR)lvo_ug_setgrps,  /* -102 */
    (APTR)lvo_ug_initgrps, /* -108 */
    (APTR)lvo_ug_getpwn,   /* -114 */
    (APTR)lvo_ug_getpwu,   /* -120 */
    (APTR)lvo_ug_setpwe,   /* -126 */
    (APTR)lvo_ug_getpwe,   /* -132 */
    (APTR)lvo_ug_endpwe,   /* -138 */
    (APTR)lvo_ug_getgrn,   /* -144 */
    (APTR)lvo_ug_getgrg,   /* -150 */
    (APTR)lvo_ug_setgre,   /* -156 */
    (APTR)lvo_ug_getgre,   /* -162 */
    (APTR)lvo_ug_endgre,   /* -168 */
    (APTR)lvo_ug_crypt,    /* -174 */
    (APTR)lvo_ug_getsalt,  /* -180 */
    (APTR)lvo_ug_getpass,  /* -186 */
    (APTR)lvo_ug_umask,    /* -192 */
    (APTR)lvo_ug_getumsk,  /* -198 */
    (APTR)lvo_ug_setsid,   /* -204 */
    (APTR)lvo_ug_getpgrp,  /* -210 */
    (APTR)lvo_ug_getlog,   /* -216 */
    (APTR)lvo_ug_setlog,   /* -222 */
    (APTR)lvo_ug_setute,   /* -228 */
    (APTR)lvo_ug_getute,   /* -234 */
    (APTR)lvo_ug_endute,   /* -240 */
    (APTR)lvo_ug_getll,    /* -246 */
    (APTR)lvo_ug_setll,    /* -252 */
    (APTR)lvo_ug_getcred,  /* -258 */
    (APTR)-1
};

AMINET_LIB_ROMTAG(ug, "usergroup.library", "usergroup 4.5 (Clean-Room)", 4)
