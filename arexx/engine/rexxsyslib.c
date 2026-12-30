#include "arexx_int.h"
#include "workbench_apps.h"

/* Clean-room AmigaOS 3.1/3.2 rexxsyslib.library v36.23, RexxMast host ports, ClipList & LibList */

_Static_assert(sizeof(struct RexxMsg) == 128, "struct RexxMsg must be exactly 128 bytes (NDK ABI)");

int  g_rx_global_trace = 0;
int  g_rx_halt = 0;
int  g_rx_trace_con = 0;
rx_lib_entry_t g_rx_libs[RX_MAX_LIBS];
int            g_rx_lib_count = 0;

typedef struct {
    char name[32];
    char val[192];
    int  used;
} rx_clip_t;

static rx_clip_t g_rx_clips[RX_MAX_CLIPS];
static ULONG     g_rxs_lock_cnt = 0;
static int       g_dispatch_depth = 0;

#define MAX_AREXX_HOSTS 48
typedef struct {
    char                  name[40];
    struct MsgPort       *mp;
    arexx_port_handler_fn fn;
    void                 *user_data;
    int                   is_async;
    int                   used;
} rx_host_entry_t;

static rx_host_entry_t g_rx_hosts[MAX_AREXX_HOSTS];

/* Stateful backing for resident Workbench app ports */
static char  g_mv_path[128];
static char  g_ag_path[128];
static char  g_ag_node[64];
static char  g_te_path[128];
static char *g_te_buf = NULL;
static int   g_te_len = 0;
#define TE_BUF_CAP 4096
static char  g_calc_last[64] = "0";

static void rxs_copy_trim(const char *in, char *out, size_t osz) {
    if (!osz) return;
    if (!in) { out[0] = '\0'; return; }
    while (*in == ' ' || *in == '\t' || *in == '\r' || *in == '\n') in++;
    size_t n = k68_strlen(in);
    while (n > 0 && (in[n - 1] == ' ' || in[n - 1] == '\t' || in[n - 1] == '\r' || in[n - 1] == '\n')) n--;
    if (n >= osz) n = osz - 1;
    k68_memcpy(out, in, n);
    out[n] = '\0';
}

static void rxs_split_cmd(const char *line, char *verb, size_t vsz, const char **rest) {
    while (*line == ' ' || *line == '\t') line++;
    size_t i = 0;
    while (*line && *line != ' ' && *line != '\t' && i + 1 < vsz) {
        verb[i++] = *line++;
    }
    verb[i] = '\0';
    while (*line == ' ' || *line == '\t') line++;
    *rest = line;
}

void rxs_split_cmd_pub(const char *line, char *verb, size_t vsz, const char **rest) {
    rxs_split_cmd(line, verb, vsz, rest);
}

static struct Library *rxs_lib_base(void) {
    return (struct Library *)exec_find_name(&g_sysbase->LibList, "rexxsyslib.library");
}

/* ==================== rexxsyslib.library v36.23 LVOs ==================== */

STRPTR rxs_CreateArgstring(const char *str, ULONG length) {
    if (length > 65000U) return NULL;
    ULONG total = 8U + length + 1U;
    struct RexxArg *ra = (struct RexxArg *)exec_alloc_mem(total, MEMF_PUBLIC | MEMF_CLEAR);
    if (!ra) return NULL;
    ra->ra_Size = (LONG)total;
    ra->ra_Length = (UWORD)length;
    ra->ra_Flags = NSB_STRING;
    UBYTE h = 0;
    if (str && length > 0) {
        for (ULONG i = 0; i < length; i++) {
            ra->ra_Buff[i] = str[i];
            h = (UBYTE)(h + (UBYTE)str[i]);
        }
    }
    ra->ra_Buff[length] = '\0';
    ra->ra_Hash = h;
    return (STRPTR)ra->ra_Buff;
}

void rxs_DeleteArgstring(STRPTR argstring) {
    if (!argstring) return;
    struct RexxArg *ra = (struct RexxArg *)((UBYTE *)argstring - 8);
    if (ra->ra_Size >= 9 && (ra->ra_Flags & NSB_STRING)) {
        ULONG total = (ULONG)ra->ra_Size;
        ra->ra_Flags = 0;
        exec_free_mem(ra, total);
    }
}

LONG rxs_LengthArgstring(const char *argstring) {
    if (!argstring) return 0;
    const struct RexxArg *ra = (const struct RexxArg *)((const UBYTE *)argstring - 8);
    return (LONG)ra->ra_Length;
}

struct RexxMsg *rxs_CreateRexxMsg(struct MsgPort *port, const char *extension, const char *host) {
    struct RexxMsg *rm = (struct RexxMsg *)exec_alloc_mem(sizeof(struct RexxMsg), MEMF_PUBLIC | MEMF_CLEAR);
    if (!rm) return NULL;
    rm->rm_Node.mn_Node.ln_Type = 5; /* NT_MESSAGE */
    rm->rm_Node.mn_ReplyPort = port;
    rm->rm_Node.mn_Length = (UWORD)sizeof(struct RexxMsg);
    rm->rm_TaskBlock = (APTR)g_sysbase->ThisTask;
    rm->rm_LibBase = (APTR)rxs_lib_base();
    rm->rm_FileExt = (STRPTR)(extension ? extension : "rexx");
    rm->rm_CommAddr = (STRPTR)(host ? host : "REXX");
    return rm;
}

void rxs_DeleteRexxMsg(struct RexxMsg *packet) {
    if (!packet) return;
    packet->rm_LibBase = NULL;
    packet->rm_Node.mn_Length = 0;
    exec_free_mem(packet, sizeof(struct RexxMsg));
}

void rxs_ClearRexxMsg(struct RexxMsg *msgptr, ULONG count) {
    if (!msgptr) return;
    if (count > 16U) count = 16U;
    for (ULONG i = 0; i < count; i++) {
        if (msgptr->rm_Args[i]) {
            rxs_DeleteArgstring(msgptr->rm_Args[i]);
            msgptr->rm_Args[i] = NULL;
        }
    }
}

BOOL rxs_FillRexxMsg(struct RexxMsg *msgptr, ULONG count, ULONG mask) {
    if (!msgptr) return FALSE;
    if (count > 16U) count = 16U;
    for (ULONG i = 0; i < count; i++) {
        if (mask & (1UL << i)) {
            /* NDK convention: bit set => slot holds a LONG integer to format as decimal argstring */
            char num[32];
            k68_snprintf(num, sizeof(num), "%d", (int)(LONG)(uintptr_t)msgptr->rm_Args[i]);
            STRPTR arg = rxs_CreateArgstring(num, (ULONG)k68_strlen(num));
            if (!arg) { rxs_ClearRexxMsg(msgptr, i); return FALSE; }
            msgptr->rm_Args[i] = arg;
        } else {
            /* Bit clear => slot holds a NUL-terminated C string pointer (NULL stays NULL) */
            const char *s = (const char *)msgptr->rm_Args[i];
            if (s) {
                STRPTR arg = rxs_CreateArgstring(s, (ULONG)k68_strlen(s));
                if (!arg) { rxs_ClearRexxMsg(msgptr, i); return FALSE; }
                msgptr->rm_Args[i] = arg;
            }
        }
    }
    return TRUE;
}

BOOL rxs_IsRexxMsg(const struct RexxMsg *msgptr) {
    if (!msgptr) return FALSE;
    if (msgptr->rm_Node.mn_Length < sizeof(struct RexxMsg)) return FALSE;
    struct Library *base = rxs_lib_base();
    if (!base) return FALSE;
    return (msgptr->rm_LibBase == (APTR)base) ? TRUE : FALSE;
}

ULONG rxs_LockRexxBase(ULONG resource) {
    (void)resource;
    return ++g_rxs_lock_cnt;
}

void rxs_UnlockRexxBase(ULONG resource) {
    (void)resource;
    if (g_rxs_lock_cnt > 0) g_rxs_lock_cnt--;
}

/* ==================== ClipList & LibList ==================== */

int rx_clip_get(const char *name, char *out, size_t osz) {
    if (out && osz) out[0] = '\0';
    if (!name || !name[0]) return 0;
    for (int i = 0; i < RX_MAX_CLIPS; i++) {
        if (g_rx_clips[i].used && k68_stricmp(g_rx_clips[i].name, name) == 0) {
            if (out && osz) k68_strncpy(out, g_rx_clips[i].val, osz);
            return 1;
        }
    }
    return 0;
}

int rx_clip_set(const char *name, const char *val) {
    if (!name || !name[0]) return 0;
    if (!val) return rx_clip_del(name);
    for (int i = 0; i < RX_MAX_CLIPS; i++) {
        if (g_rx_clips[i].used && k68_stricmp(g_rx_clips[i].name, name) == 0) {
            k68_strncpy(g_rx_clips[i].val, val, sizeof(g_rx_clips[i].val));
            return 1;
        }
    }
    for (int i = 0; i < RX_MAX_CLIPS; i++) {
        if (!g_rx_clips[i].used) {
            g_rx_clips[i].used = 1;
            k68_strncpy(g_rx_clips[i].name, name, sizeof(g_rx_clips[i].name));
            k68_strncpy(g_rx_clips[i].val, val, sizeof(g_rx_clips[i].val));
            return 1;
        }
    }
    return 0;
}

int rx_clip_del(const char *name) {
    if (!name || !name[0]) return 0;
    for (int i = 0; i < RX_MAX_CLIPS; i++) {
        if (g_rx_clips[i].used && k68_stricmp(g_rx_clips[i].name, name) == 0) {
            g_rx_clips[i].used = 0;
            g_rx_clips[i].name[0] = '\0';
            g_rx_clips[i].val[0] = '\0';
            return 1;
        }
    }
    return 0;
}

void rx_clip_list(char *out, size_t osz) {
    if (!out || !osz) return;
    out[0] = '\0';
    for (int i = 0; i < RX_MAX_CLIPS; i++) {
        if (!g_rx_clips[i].used) continue;
        size_t cur = k68_strlen(out);
        size_t add = k68_strlen(g_rx_clips[i].name) + (cur ? 1 : 0);
        if (cur + add >= osz) break;
        if (cur) k68_strcat(out, " ");
        k68_strcat(out, g_rx_clips[i].name);
    }
}

static void rx_lib_sort(void) {
    for (int i = 0; i < g_rx_lib_count; i++) {
        for (int j = i + 1; j < g_rx_lib_count; j++) {
            if (g_rx_libs[j].priority > g_rx_libs[i].priority) {
                rx_lib_entry_t tmp = g_rx_libs[i];
                g_rx_libs[i] = g_rx_libs[j];
                g_rx_libs[j] = tmp;
            }
        }
    }
}

int rx_lib_exists(const char *name) {
    if (!name || !name[0]) return 0;
    for (int i = 0; i < g_rx_lib_count; i++) {
        if (k68_stricmp(g_rx_libs[i].name, name) == 0) return 1;
    }
    return 0;
}

int rx_lib_add_ex(const char *name, int prio, int offset, int ver) {
    if (!name || !name[0]) return 0;
    if (offset == 0) offset = -30;
    if (ver < 0) ver = 0;
    for (int i = 0; i < g_rx_lib_count; i++) {
        if (k68_stricmp(g_rx_libs[i].name, name) == 0) {
            g_rx_libs[i].priority = prio;
            g_rx_libs[i].offset = offset;
            g_rx_libs[i].version = ver;
            rx_lib_sort();
            return 1;
        }
    }
    if (g_rx_lib_count >= RX_MAX_LIBS) return 0;
    rx_lib_entry_t *e = &g_rx_libs[g_rx_lib_count++];
    k68_strncpy(e->name, name, 31);
    e->name[31] = '\0';
    e->priority = prio;
    e->offset = offset;
    e->version = ver;
    e->handle = NULL;
    rx_lib_sort();
    return 1;
}

int rx_lib_add(const char *name) {
    return rx_lib_add_ex(name, 0, -30, 0);
}

int rx_lib_rem(const char *name) {
    if (!name || !name[0]) return 0;
    for (int i = 0; i < g_rx_lib_count; i++) {
        if (k68_stricmp(g_rx_libs[i].name, name) == 0) {
            if (g_rx_libs[i].handle) {
                exec_close_library(g_rx_libs[i].handle);
                g_rx_libs[i].handle = NULL;
            }
            for (int j = i; j + 1 < g_rx_lib_count; j++) {
                g_rx_libs[j] = g_rx_libs[j + 1];
            }
            g_rx_lib_count--;
            k68_memset(&g_rx_libs[g_rx_lib_count], 0, sizeof(g_rx_libs[0]));
            return 1;
        }
    }
    return 0;
}

int rx_lib_call_external(const char *fn, int argc, char **argv, char *out, size_t osz) {
#ifdef PFS3_FREESTANDING
    extern LONG k68_call_arexx_query(APTR lib, LONG lvo, APTR rm, APTR *res_out);
    if (!fn || !fn[0] || !out || !osz) return 0;
    int narg = (argc < RX_MAX_ARGS) ? argc : RX_MAX_ARGS;
    for (int i = 0; i < g_rx_lib_count; i++) {
        rx_lib_entry_t *e = &g_rx_libs[i];
        if (!e->handle) {
            e->handle = exec_open_library(e->name, (ULONG)(e->version > 0 ? e->version : 0));
            if (!e->handle) continue;
        }
        struct RexxMsg rm;
        k68_memset(&rm, 0, sizeof(rm));
        rm.rm_Node.mn_Node.ln_Type = 5; /* NT_MESSAGE */
        rm.rm_Node.mn_Length = (UWORD)sizeof(struct RexxMsg);
        rm.rm_TaskBlock = (APTR)g_sysbase->ThisTask;
        rm.rm_LibBase = (APTR)rxs_lib_base();
        rm.rm_Action = RXFUNC | (LONG)(narg & 0x0F);
        rm.rm_Args[0] = rxs_CreateArgstring(fn, (ULONG)k68_strlen(fn));
        if (!rm.rm_Args[0]) continue;
        int ok_args = 1;
        for (int a = 0; a < narg; a++) {
            const char *av = argv[a] ? argv[a] : "";
            rm.rm_Args[a + 1] = rxs_CreateArgstring(av, (ULONG)k68_strlen(av));
            if (!rm.rm_Args[a + 1]) { ok_args = 0; break; }
        }
        if (!ok_args) {
            rxs_ClearRexxMsg(&rm, (ULONG)(narg + 1));
            continue;
        }
        APTR res_arg = NULL;
        LONG rc = k68_call_arexx_query(e->handle, (LONG)e->offset, &rm, &res_arg);
        if (rc == 0) {
            if (!res_arg && rm.rm_Result2) res_arg = (APTR)(uintptr_t)rm.rm_Result2;
            if (res_arg) {
                k68_strncpy(out, (const char *)res_arg, osz);
                rxs_DeleteArgstring((STRPTR)res_arg);
            } else {
                out[0] = '\0';
            }
            rxs_ClearRexxMsg(&rm, (ULONG)(narg + 1));
            return 1;
        }
        if (res_arg) rxs_DeleteArgstring((STRPTR)res_arg);
        else if (rm.rm_Result2) rxs_DeleteArgstring((STRPTR)(uintptr_t)rm.rm_Result2);
        rxs_ClearRexxMsg(&rm, (ULONG)(narg + 1));
    }
#else
    (void)fn; (void)argc; (void)argv; (void)out; (void)osz;
#endif
    return 0;
}

void rx_lib_list_sep(char *out, size_t osz, char sep) {
    if (!out || !osz) return;
    out[0] = '\0';
    char sbuf[2]; sbuf[0] = sep ? sep : ' '; sbuf[1] = '\0';
    for (int i = 0; i < g_rx_lib_count; i++) {
        size_t cur = k68_strlen(out);
        size_t add = k68_strlen(g_rx_libs[i].name) + (cur ? 1 : 0);
        if (cur + add >= osz) break;
        if (cur) k68_strcat(out, sbuf);
        k68_strcat(out, g_rx_libs[i].name);
    }
}

void rx_lib_list(char *out, size_t osz) {
    rx_lib_list_sep(out, osz, ' ');
}

/* ==================== Resident Host Port Dispatch ==================== */

static int dispatch_workbench(const char *cmd, char *res, size_t rsz) {
    char verb[32]; const char *rest;
    rxs_split_cmd(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "VERSION") == 0) {
        k68_snprintf(res, rsz, "Workbench 47.3 (AmigaOS68k)");
        return 0;
    }
    if (k68_stricmp(verb, "STATUS") == 0) {
        k68_snprintf(res, rsz, "%s", wb_desktop_is_running() ? "running" : "shell");
        return 0;
    }
    if (k68_stricmp(verb, "OPEN") == 0 && rest[0]) {
        if (wb_desktop_is_running()) wb_desktop_open_drawer(rest);
        k68_snprintf(res, rsz, "OK %s", rest);
        return 0;
    }
    if ((k68_stricmp(verb, "INFO") == 0 || k68_stricmp(verb, "SETTEXT") == 0) && rest[0]) {
        if (wb_desktop_is_running()) wb_desktop_set_status(rest);
        k68_snprintf(res, rsz, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "RUN") == 0 && rest[0]) {
        if (wb_desktop_is_running()) wb_desktop_run_command(rest);
        else dos_run_command_line(rest);
        k68_snprintf(res, rsz, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "DRAWERS") == 0) {
        k68_snprintf(res, rsz, "SYS: RAM:");
        return 0;
    }
    if (k68_stricmp(verb, "QUIT") == 0) {
        if (wb_desktop_is_running()) wb_desktop_request_quit();
        k68_snprintf(res, rsz, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_snprintf(res, rsz, "VERSION STATUS OPEN INFO SETTEXT RUN DRAWERS WINDOWS WINDOW GETATTR THEME NEWDRAWER DELETE RENAME FAULT QUIT HELP");
        return 0;
    }
    {
        extern int arexx_wb_ext(const char *verb, const char *rest, char *res, size_t rsz);
        int ext_rc = arexx_wb_ext(verb, rest, res, rsz);
        if (ext_rc >= 0) return ext_rc;
    }
    k68_snprintf(res, rsz, "ERR unknown WORKBENCH command: %s", verb);
    return 10;
}

static const char *prn_drv_name(uint8_t m) {
    return m == PRN_DRV_PDF ? "PDF" : m == PRN_DRV_ESCP2 ? "ESCP2" : m == PRN_DRV_PS ? "PS" : "RAW";
}
static const char *prn_paper_name(uint8_t m) {
    return m == 0 ? "A4" : m == 1 ? "LETTER" : "FANFOLD";
}
static const char *prn_color_name(uint8_t m) {
    return m == PRN_COLOR_AUTO_RGB ? "AUTO" : m == PRN_COLOR_GRAY8 ? "GRAY" : m == PRN_COLOR_MONO1 ? "MONO" : "RGB";
}

static int dispatch_printer(const char *cmd, char *res, size_t rsz) {
    char verb[32]; const char *rest;
    rxs_split_cmd(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "GET") == 0 || k68_stricmp(verb, "QUERY") == 0 || k68_stricmp(verb, "STATUS") == 0) {
        k68_prn_prefs_t p;
        prn_get_prefs(&p);
        k68_snprintf(res, rsz, "DRIVER=%s PAPER=%s ORIENT=%s QUALITY=%s COLOR=%s PREVIEW=%u OUTPUT=%s",
                     prn_drv_name(p.driver_mode), prn_paper_name(p.paper_size),
                     p.orientation ? "LANDSCAPE" : "PORTRAIT",
                     p.quality ? "HIGH" : "DRAFT",
                     prn_color_name(p.color_mode), (unsigned)p.preview, p.output_path);
        return 0;
    }
    if (k68_stricmp(verb, "SET") == 0 && rest[0]) {
        k68_prn_prefs_t p;
        prn_get_prefs(&p);
        const char *q = rest;
        while (*q) {
            while (*q == ' ' || *q == '\t') q++;
            if (!*q) break;
            char tok[160]; size_t ti = 0;
            while (*q && *q != ' ' && *q != '\t' && ti + 1 < sizeof(tok)) tok[ti++] = *q++;
            tok[ti] = '\0';
            char *eq = k68_strchr(tok, '=');
            if (!eq) continue;
            *eq = '\0';
            const char *v = eq + 1;
            if (k68_stricmp(tok, "DRIVER") == 0) {
                if (k68_stricmp(v, "PDF") == 0) p.driver_mode = PRN_DRV_PDF;
                else if (k68_stricmp(v, "ESCP2") == 0) p.driver_mode = PRN_DRV_ESCP2;
                else if (k68_stricmp(v, "PS") == 0) p.driver_mode = PRN_DRV_PS;
                else if (k68_stricmp(v, "RAW") == 0) p.driver_mode = PRN_DRV_RAW;
            } else if (k68_stricmp(tok, "PAPER") == 0) {
                if (k68_stricmp(v, "A4") == 0) p.paper_size = 0;
                else if (k68_stricmp(v, "LETTER") == 0) p.paper_size = 1;
                else if (k68_stricmp(v, "FANFOLD") == 0) p.paper_size = 2;
            } else if (k68_stricmp(tok, "ORIENT") == 0) {
                p.orientation = (k68_stricmp(v, "LANDSCAPE") == 0) ? 1 : 0;
            } else if (k68_stricmp(tok, "QUALITY") == 0) {
                p.quality = (k68_stricmp(v, "DRAFT") == 0) ? 0 : 1;
            } else if (k68_stricmp(tok, "COLOR") == 0) {
                if (k68_stricmp(v, "AUTO") == 0) p.color_mode = PRN_COLOR_AUTO_RGB;
                else if (k68_stricmp(v, "GRAY") == 0) p.color_mode = PRN_COLOR_GRAY8;
                else if (k68_stricmp(v, "MONO") == 0) p.color_mode = PRN_COLOR_MONO1;
                else if (k68_stricmp(v, "RGB") == 0) p.color_mode = PRN_COLOR_FORCE_RGB;
            } else if (k68_stricmp(tok, "PREVIEW") == 0) {
                p.preview = (uint8_t)(k68_atoi(v) ? 1 : 0);
            } else if (k68_stricmp(tok, "COPIES") == 0) {
                int c = k68_atoi(v); if (c < 1) c = 1; if (c > 5) c = 5;
                p.copies = (uint8_t)c;
            } else if (k68_stricmp(tok, "MARGIN") == 0) {
                int m = k68_atoi(v); if (m < 0) m = 0; if (m > 96) m = 96;
                p.margin_pt = (uint8_t)m;
            } else if (k68_stricmp(tok, "OUTPUT") == 0) {
                k68_strncpy(p.output_path, v, sizeof(p.output_path));
                p.output_path[sizeof(p.output_path) - 1] = '\0';
            }
        }
        prn_set_prefs(&p);
        k68_snprintf(res, rsz, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "PRINT") == 0 && rest[0]) {
        char sum[192]; sum[0] = '\0';
        int rc = prn_write_job(rest, NULL, 0, sum, sizeof(sum));
        k68_snprintf(res, rsz, "%s", sum[0] ? sum : (rc == 0 ? "OK" : "ERR"));
        return rc == 0 ? 0 : 10;
    }
    if (k68_stricmp(verb, "TESTPAGE") == 0) {
        char used[128], sum[192]; used[0] = sum[0] = '\0';
        int rc = prn_print_test_page(NULL, NULL, used, sizeof(used), NULL, sum, sizeof(sum));
        k68_snprintf(res, rsz, "%s", sum[0] ? sum : (used[0] ? used : "OK"));
        return rc == 0 ? 0 : 10;
    }
    if (k68_stricmp(verb, "RESET") == 0) {
        char sum[128]; sum[0] = '\0';
        int rc = prn_reset(sum, sizeof(sum));
        k68_snprintf(res, rsz, "%s", sum[0] ? sum : "OK");
        return rc == 0 ? 0 : 10;
    }
    if (k68_stricmp(verb, "LASTJOB") == 0) {
        char path[128]; path[0] = '\0';
        prn_get_last_job(path, sizeof(path), NULL);
        k68_snprintf(res, rsz, "%s", path[0] ? path : "NONE");
        return 0;
    }
    if (k68_stricmp(verb, "VENDORS") == 0) {
        k68_snprintf(res, rsz, "PDF ESCP2 PS RAW");
        return 0;
    }
    if (k68_stricmp(verb, "VENDOR") == 0 && rest[0]) {
        k68_prn_prefs_t p; prn_get_prefs(&p);
        if (k68_stricmp(rest, "PDF") == 0) p.driver_mode = PRN_DRV_PDF;
        else if (k68_stricmp(rest, "EPSON") == 0 || k68_stricmp(rest, "ESCP2") == 0) p.driver_mode = PRN_DRV_ESCP2;
        else if (k68_stricmp(rest, "PS") == 0 || k68_stricmp(rest, "POSTSCRIPT") == 0) p.driver_mode = PRN_DRV_PS;
        else p.driver_mode = PRN_DRV_RAW;
        prn_set_prefs(&p);
        k68_snprintf(res, rsz, "OK %s", prn_drv_name(p.driver_mode));
        return 0;
    }
    if (k68_stricmp(verb, "PREVIEW") == 0) {
        k68_prn_prefs_t p; prn_get_prefs(&p);
        if (rest[0]) {
            p.preview = (k68_stricmp(rest, "ON") == 0 || k68_stricmp(rest, "1") == 0) ? 1 : 0;
            prn_set_prefs(&p);
        }
        k68_snprintf(res, rsz, "%s", p.preview ? "ON" : "OFF");
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_snprintf(res, rsz, "GET SET PRINT TESTPAGE RESET LASTJOB VENDORS VENDOR PREVIEW HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown PRINTER command: %s", verb);
    return 10;
}

static int dispatch_multiview(const char *cmd, char *res, size_t rsz) {
    char verb[32]; const char *rest;
    rxs_split_cmd(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "OPEN") == 0 && rest[0]) {
        k68_strncpy(g_mv_path, rest, sizeof(g_mv_path));
        g_mv_path[sizeof(g_mv_path) - 1] = '\0';
        if (wb_desktop_is_running()) wb_app_multiview(g_mv_path);
        k68_snprintf(res, rsz, "OK %s", g_mv_path);
        return 0;
    }
    if (k68_stricmp(verb, "CURRENT") == 0 || k68_stricmp(verb, "STATUS") == 0) {
        k68_snprintf(res, rsz, "%s", g_mv_path[0] ? g_mv_path : "NONE");
        return 0;
    }
    if (k68_stricmp(verb, "VERSION") == 0) {
        k68_snprintf(res, rsz, "MultiView 47.3");
        return 0;
    }
    if (k68_stricmp(verb, "QUIT") == 0 || k68_stricmp(verb, "CLOSE") == 0) {
        g_mv_path[0] = '\0';
        k68_snprintf(res, rsz, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_snprintf(res, rsz, "OPEN CURRENT STATUS VERSION QUIT CLOSE HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown MULTIVIEW command: %s", verb);
    return 10;
}

static int dispatch_amigaguide(const char *cmd, char *res, size_t rsz) {
    char verb[32]; const char *rest;
    rxs_split_cmd(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "OPEN") == 0 && rest[0]) {
        k68_strncpy(g_ag_path, rest, sizeof(g_ag_path));
        g_ag_path[sizeof(g_ag_path) - 1] = '\0';
        k68_strcpy(g_ag_node, "MAIN");
        if (wb_desktop_is_running()) wb_app_amigaguide(g_ag_path);
        k68_snprintf(res, rsz, "OK %s", g_ag_node);
        return 0;
    }
    if (k68_stricmp(verb, "LINK") == 0 && rest[0]) {
        k68_strncpy(g_ag_node, rest, sizeof(g_ag_node));
        g_ag_node[sizeof(g_ag_node) - 1] = '\0';
        k68_snprintf(res, rsz, "OK %s", g_ag_node);
        return 0;
    }
    if (k68_stricmp(verb, "CURRENT") == 0 || k68_stricmp(verb, "STATUS") == 0) {
        if (g_ag_path[0]) k68_snprintf(res, rsz, "%s:%s", g_ag_path, g_ag_node[0] ? g_ag_node : "MAIN");
        else k68_snprintf(res, rsz, "NONE");
        return 0;
    }
    if (k68_stricmp(verb, "VERSION") == 0) {
        k68_snprintf(res, rsz, "AmigaGuide 47.3");
        return 0;
    }
    if (k68_stricmp(verb, "QUIT") == 0 || k68_stricmp(verb, "CLOSE") == 0) {
        g_ag_path[0] = '\0';
        g_ag_node[0] = '\0';
        k68_snprintf(res, rsz, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_snprintf(res, rsz, "OPEN LINK CURRENT STATUS VERSION QUIT CLOSE HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown AMIGAGUIDE command: %s", verb);
    return 10;
}

static int te_ensure_buf(void) {
    if (!g_te_buf) {
        g_te_buf = (char *)k68_zalloc(TE_BUF_CAP);
        if (!g_te_buf) return 0;
    }
    return 1;
}

static int dispatch_textedit(const char *cmd, char *res, size_t rsz) {
    if (!te_ensure_buf()) { k68_snprintf(res, rsz, "ERR out of memory"); return 20; }
    char verb[32]; const char *rest;
    rxs_split_cmd(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "NEW") == 0 || k68_stricmp(verb, "CLEAR") == 0) {
        g_te_buf[0] = '\0'; g_te_len = 0; g_te_path[0] = '\0';
        k68_snprintf(res, rsz, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "OPEN") == 0 && rest[0]) {
        uint32_t got = 0;
        if (vfs_read_all(rest, g_te_buf, TE_BUF_CAP - 1, &got) != 0) {
            k68_snprintf(res, rsz, "ERR cannot open %s", rest);
            return 10;
        }
        g_te_buf[got] = '\0';
        g_te_len = (int)got;
        k68_strncpy(g_te_path, rest, sizeof(g_te_path));
        k68_snprintf(res, rsz, "%d", g_te_len);
        return 0;
    }
    if (k68_stricmp(verb, "SAVE") == 0) {
        const char *target = rest[0] ? rest : g_te_path;
        if (!target[0]) { k68_snprintf(res, rsz, "ERR no filename"); return 10; }
        if (vfs_write_all(target, g_te_buf, (uint32_t)g_te_len) != 0) {
            k68_snprintf(res, rsz, "ERR write failed");
            return 10;
        }
        k68_strncpy(g_te_path, target, sizeof(g_te_path));
        k68_snprintf(res, rsz, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "INSERT") == 0 || k68_stricmp(verb, "TEXT") == 0) {
        size_t add = k68_strlen(rest);
        if (g_te_len + (int)add + 2 >= TE_BUF_CAP) add = (size_t)(TE_BUF_CAP - 2 - g_te_len);
        if (add > 0) {
            k68_memcpy(g_te_buf + g_te_len, rest, add);
            g_te_len += (int)add;
        }
        g_te_buf[g_te_len++] = '\n';
        g_te_buf[g_te_len] = '\0';
        k68_snprintf(res, rsz, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "GET") == 0) {
        k68_strncpy(res, g_te_buf, rsz);
        size_t l = k68_strlen(res);
        while (l > 0 && (res[l - 1] == '\n' || res[l - 1] == '\r')) res[--l] = '\0';
        return 0;
    }
    if (k68_stricmp(verb, "GETLINE") == 0) {
        int target = k68_atoi(rest);
        if (target < 1) target = 1;
        int cur = 1;
        const char *p = g_te_buf;
        while (*p && cur < target) {
            if (*p == '\n') cur++;
            p++;
        }
        size_t oi = 0;
        while (*p && *p != '\n' && *p != '\r' && oi + 1 < rsz) res[oi++] = *p++;
        res[oi] = '\0';
        return 0;
    }
    if (k68_stricmp(verb, "LENGTH") == 0) {
        k68_snprintf(res, rsz, "%d", g_te_len);
        return 0;
    }
    if (k68_stricmp(verb, "LINES") == 0 || k68_stricmp(verb, "COUNT") == 0) {
        int lc = 0;
        for (int i = 0; i < g_te_len; i++) if (g_te_buf[i] == '\n') lc++;
        if (g_te_len > 0 && g_te_buf[g_te_len - 1] != '\n') lc++;
        k68_snprintf(res, rsz, "%d", lc);
        return 0;
    }
    if (k68_stricmp(verb, "FIND") == 0 && rest[0]) {
        int line = 1;
        size_t nlen = k68_strlen(rest);
        for (int i = 0; i < g_te_len; i++) {
            if (g_te_buf[i] == '\n') { line++; continue; }
            if (i + (int)nlen <= g_te_len && k68_strnicmp(g_te_buf + i, rest, nlen) == 0) {
                k68_snprintf(res, rsz, "%d", line);
                return 0;
            }
        }
        k68_strcpy(res, "0");
        return 0;
    }
    if (k68_stricmp(verb, "REPLACE") == 0 && rest[0]) {
        char old_s[64];
        const char *new_s;
        rxs_split_cmd(rest, old_s, sizeof(old_s), &new_s);
        size_t olen = k68_strlen(old_s), rlen = k68_strlen(new_s);
        if (olen == 0) { k68_strcpy(res, "0"); return 0; }
        int count = 0;
        for (int i = 0; i + (int)olen <= g_te_len; ) {
            if (k68_strnicmp(g_te_buf + i, old_s, olen) == 0 &&
                g_te_len - (int)olen + (int)rlen < TE_BUF_CAP - 1) {
                int tail = g_te_len - (i + (int)olen);
                if (tail > 0) {
                    char *dst = g_te_buf + i + rlen, *src = g_te_buf + i + olen;
                    if (dst < src) { for (int k = 0; k < tail; k++) dst[k] = src[k]; }
                    else if (dst > src) { for (int k = tail - 1; k >= 0; k--) dst[k] = src[k]; }
                }
                if (rlen > 0) k68_memcpy(g_te_buf + i, new_s, rlen);
                g_te_len = g_te_len - (int)olen + (int)rlen;
                g_te_buf[g_te_len] = '\0';
                i += (int)(rlen ? rlen : 1);
                count++;
            } else {
                i++;
            }
        }
        k68_snprintf(res, rsz, "%d", count);
        return 0;
    }
    if (k68_stricmp(verb, "DELETE") == 0) {
        int target = k68_atoi(rest);
        if (target < 1) { k68_strcpy(res, "ERR bad line"); return 10; }
        int cur = 1, start = 0;
        while (start < g_te_len && cur < target) {
            if (g_te_buf[start] == '\n') cur++;
            start++;
        }
        if (start >= g_te_len) { k68_strcpy(res, "0"); return 0; }
        int end = start;
        while (end < g_te_len && g_te_buf[end] != '\n') end++;
        if (end < g_te_len) end++;
        int tail = g_te_len - end;
        if (tail > 0) {
            char *dst = g_te_buf + start, *src = g_te_buf + end;
            for (int k = 0; k < tail; k++) dst[k] = src[k];
        }
        g_te_len -= (end - start);
        g_te_buf[g_te_len] = '\0';
        k68_strcpy(res, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "SHOW") == 0) {
        if (wb_desktop_is_running()) wb_app_textedit(g_te_path[0] ? g_te_path : NULL);
        k68_strcpy(res, "OK");
        return 0;
    }
    if (k68_stricmp(verb, "VERSION") == 0) {
        k68_snprintf(res, rsz, "TextEdit 47.3");
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_snprintf(res, rsz, "NEW CLEAR OPEN SAVE INSERT TEXT GET GETLINE LENGTH LINES FIND REPLACE DELETE SHOW VERSION HELP");
        return 0;
    }
    k68_snprintf(res, rsz, "ERR unknown TEXTEDIT command: %s", verb);
    return 10;
}

static int dispatch_calculator(const char *cmd, char *res, size_t rsz) {
    char verb[32]; const char *rest;
    rxs_split_cmd(cmd, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "EVAL") == 0 || k68_stricmp(verb, "CALC") == 0) {
        int rc = rx_eval_math_standalone(rest, res, rsz);
        if (rc == 0) k68_strncpy(g_calc_last, res, sizeof(g_calc_last));
        return rc == 0 ? 0 : 10;
    }
    if (k68_stricmp(verb, "RESULT") == 0 || k68_stricmp(verb, "GET") == 0) {
        k68_strncpy(res, g_calc_last, rsz);
        return 0;
    }
    if (k68_stricmp(verb, "CLEAR") == 0) {
        k68_strcpy(g_calc_last, "0");
        k68_snprintf(res, rsz, "0");
        return 0;
    }
    if (k68_stricmp(verb, "VERSION") == 0) {
        k68_snprintf(res, rsz, "Calculator 47.3");
        return 0;
    }
    if (k68_stricmp(verb, "HELP") == 0) {
        k68_snprintf(res, rsz, "EVAL CALC RESULT GET CLEAR VERSION HELP");
        return 0;
    }
    /* Allow bare arithmetic expressions sent directly to CALCULATOR.1 */
    if ((cmd[0] >= '0' && cmd[0] <= '9') || cmd[0] == '-' || cmd[0] == '(' || cmd[0] == '.') {
        int rc = rx_eval_math_standalone(cmd, res, rsz);
        if (rc == 0) k68_strncpy(g_calc_last, res, sizeof(g_calc_last));
        return rc == 0 ? 0 : 10;
    }
    k68_snprintf(res, rsz, "ERR unknown CALCULATOR command: %s", verb);
    return 10;
}

static int dispatch_rexx_port(const char *cmd, char *res, size_t rsz) {
    char trimmed[256];
    rxs_copy_trim(cmd, trimmed, sizeof(trimmed));
    if (!trimmed[0]) return 0;
    /* Check if first token is a .rexx/.rx file path */
    char first[128], rest[128]; rest[0] = '\0';
    const char *sp = k68_strchr(trimmed, ' ');
    if (sp) {
        size_t fl = (size_t)(sp - trimmed); if (fl > 127) fl = 127;
        k68_memcpy(first, trimmed, fl); first[fl] = '\0';
        k68_strncpy(rest, sp + 1, 127);
    } else {
        k68_strncpy(first, trimmed, 127);
    }
    size_t flen = k68_strlen(first);
    int looks_file = (flen > 5 && k68_stricmp(first + flen - 5, ".rexx") == 0) ||
                     (flen > 3 && k68_stricmp(first + flen - 3, ".rx") == 0);
    if (looks_file) {
        return arexx_exec_file(first, rest, res, rsz);
    }
    return arexx_exec_string(trimmed, "", res, rsz);
}

static int find_host_slot_by_name(const char *name) {
    if (!name || !name[0]) return -1;
    for (int i = 0; i < MAX_AREXX_HOSTS; i++) {
        if (g_rx_hosts[i].used && !g_rx_hosts[i].is_async &&
            k68_stricmp(g_rx_hosts[i].name, name) == 0) return i;
    }
    return -1;
}

struct MsgPort *arexx_register_port(const char *name, arexx_port_handler_fn fn, void *user_data) {
    if (!name || !name[0] || !fn) return NULL;
    int existing = find_host_slot_by_name(name);
    if (existing >= 0) {
        g_rx_hosts[existing].fn = fn;
        g_rx_hosts[existing].user_data = user_data;
        return g_rx_hosts[existing].mp;
    }
    int slot = -1;
    for (int i = 0; i < MAX_AREXX_HOSTS; i++) {
        if (!g_rx_hosts[i].used) { slot = i; break; }
    }
    if (slot < 0) return NULL;
    k68_strncpy(g_rx_hosts[slot].name, name, sizeof(g_rx_hosts[slot].name) - 1U);
    g_rx_hosts[slot].name[sizeof(g_rx_hosts[slot].name) - 1U] = '\0';
    g_rx_hosts[slot].mp = exec_create_sys_port(g_rx_hosts[slot].name, 0);
    g_rx_hosts[slot].fn = fn;
    g_rx_hosts[slot].user_data = user_data;
    g_rx_hosts[slot].is_async = 0;
    g_rx_hosts[slot].used = 1;
    return g_rx_hosts[slot].mp;
}

void arexx_unregister_port(const char *name) {
    int slot = find_host_slot_by_name(name);
    if (slot < 0) return;
    if (g_rx_hosts[slot].mp) exec_delete_port(g_rx_hosts[slot].mp);
    k68_memset(&g_rx_hosts[slot], 0, sizeof(g_rx_hosts[slot]));
}

int arexx_register_async_port(struct MsgPort *mp) {
    if (!mp) return 0;
    for (int i = 0; i < MAX_AREXX_HOSTS; i++) {
        if (g_rx_hosts[i].used && g_rx_hosts[i].is_async && g_rx_hosts[i].mp == mp) return 1;
    }
    for (int i = 0; i < MAX_AREXX_HOSTS; i++) {
        if (!g_rx_hosts[i].used) {
            g_rx_hosts[i].used = 1;
            g_rx_hosts[i].is_async = 1;
            g_rx_hosts[i].mp = mp;
            if (mp->mp_Node.ln_Name) {
                k68_strncpy(g_rx_hosts[i].name, mp->mp_Node.ln_Name, sizeof(g_rx_hosts[i].name) - 1U);
            }
            return 1;
        }
    }
    return 0;
}

void arexx_unregister_async_port(struct MsgPort *mp) {
    if (!mp) return;
    for (int i = 0; i < MAX_AREXX_HOSTS; i++) {
        if (g_rx_hosts[i].used && g_rx_hosts[i].is_async && g_rx_hosts[i].mp == mp) {
            k68_memset(&g_rx_hosts[i], 0, sizeof(g_rx_hosts[i]));
            return;
        }
    }
}

int arexx_is_async_port(const struct MsgPort *mp) {
    if (!mp) return 0;
    for (int i = 0; i < MAX_AREXX_HOSTS; i++) {
        if (g_rx_hosts[i].used && g_rx_hosts[i].is_async && g_rx_hosts[i].mp == mp) return 1;
    }
    return 0;
}

int arexx_host_port_count(void) {
    int c = 0;
    for (int i = 0; i < MAX_AREXX_HOSTS; i++) {
        if (g_rx_hosts[i].used) c++;
    }
    return c;
}

static int wrap_workbench(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud; return dispatch_workbench(cmd, res, rsz);
}
static int wrap_printer(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud; return dispatch_printer(cmd, res, rsz);
}
static int wrap_multiview(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud; return dispatch_multiview(cmd, res, rsz);
}
static int wrap_amigaguide(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud; return dispatch_amigaguide(cmd, res, rsz);
}
static int wrap_textedit(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud; return dispatch_textedit(cmd, res, rsz);
}
static int wrap_calculator(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud; return dispatch_calculator(cmd, res, rsz);
}
static int wrap_rexx(const char *pn, const char *cmd, int wr, char *res, size_t rsz, void *ud) {
    (void)pn; (void)wr; (void)ud; return dispatch_rexx_port(cmd, res, rsz);
}
static int wrap_command(const char *pn, const char *cmd, int want_res, char *res, size_t rsz, void *ud) {
    (void)pn; (void)ud;
    int rc;
    if (want_res && res && rsz > 1) {
        size_t cap_len = 0;
        kcon_capture_push(res, rsz, &cap_len, 0);
        rc = dos_run_command_line(cmd);
        kcon_capture_pop();
        if (cap_len >= rsz) cap_len = rsz - 1;
        res[cap_len] = '\0';
        while (cap_len > 0 && (res[cap_len - 1] == '\n' || res[cap_len - 1] == '\r')) {
            res[--cap_len] = '\0';
        }
    } else {
        rc = dos_run_command_line(cmd);
    }
    return rc;
}

static int dispatch_named_port(const char *pname, const char *cmd, int want_res, char *res, size_t rsz) {
    if (res && rsz) res[0] = '\0';
    int slot = find_host_slot_by_name(pname);
    if (slot >= 0 && g_rx_hosts[slot].fn) {
        return g_rx_hosts[slot].fn(pname, cmd, want_res, res, rsz, g_rx_hosts[slot].user_data);
    }
    {
        extern int mui_arexx_dispatch(const char *port_name, const char *cmd, int want_res, char *res, size_t rsz);
        extern int mui_arexx_has_port(const char *port_name);
        if (mui_arexx_has_port(pname)) return mui_arexx_dispatch(pname, cmd, want_res, res, rsz);
    }
    return -1;
}

static int is_resident_host_port(const struct MsgPort *mp) {
    if (!mp || !mp->mp_Node.ln_Name) return 0;
    for (int i = 0; i < MAX_AREXX_HOSTS; i++) {
        if (g_rx_hosts[i].used && !g_rx_hosts[i].is_async) {
            if (mp == g_rx_hosts[i].mp || k68_stricmp(mp->mp_Node.ln_Name, g_rx_hosts[i].name) == 0) return 1;
        }
    }
    {
        extern int mui_arexx_has_port(const char *port_name);
        if (mui_arexx_has_port(mp->mp_Node.ln_Name)) return 1;
    }
    return 0;
}

int arexx_try_dispatch_port_msg(struct MsgPort *mp, struct Message *msg) {
    if (!mp || !msg || g_dispatch_depth >= 4) return 0;
    if (msg->mn_Node.ln_Type == 7 /* NT_REPLYMSG */) return 0;
    if (!is_resident_host_port(mp)) return 0;
    struct RexxMsg *rm = (struct RexxMsg *)msg;
    if (!rxs_IsRexxMsg(rm)) return 0;
    if (!(rm->rm_Action & (RXCOMM | RXFUNC))) return 0;

    /* Pull message from host port queue, execute, populate Result1/Result2, and reply */
    exec_remove(&msg->mn_Node);
    const char *cmd = rm->rm_Args[0] ? (const char *)rm->rm_Args[0] : "";
    int want_res = (rm->rm_Action & RXFF_RESULT) ? 1 : 0;
    char res[RX_VAL_SZ]; res[0] = '\0';

    g_dispatch_depth++;
    int rc = dispatch_named_port(mp->mp_Node.ln_Name, cmd, want_res, res, sizeof(res));
    g_dispatch_depth--;

    rm->rm_Result1 = (LONG)rc;
    rm->rm_Result2 = 0;
    if (want_res && res[0]) {
        STRPTR arg = rxs_CreateArgstring(res, (ULONG)k68_strlen(res));
        rm->rm_Result2 = (LONG)(uintptr_t)arg;
    }
    rm->rm_Node.mn_Node.ln_Type = 7; /* NT_REPLYMSG */
    if (rm->rm_Node.mn_ReplyPort) exec_reply_msg(&rm->rm_Node);
    return 1;
}

int arexx_send_to_port_ex(const char *port_name, const char *cmd, int want_res, char *res_out, size_t rsz) {
    if (res_out && rsz) res_out[0] = '\0';
    if (!port_name || !port_name[0]) return 10;
    struct MsgPort *target = exec_find_port(port_name);
    if (!target && !k68_strchr(port_name, '.')) {
        char alt[48];
        k68_snprintf(alt, sizeof(alt), "%s.1", port_name);
        target = exec_find_port(alt);
    }
    if (!target) return -1;

    struct MsgPort *reply_mp = exec_create_msgport();
    if (!reply_mp) return 20;
    struct RexxMsg *rm = rxs_CreateRexxMsg(reply_mp, "rexx", port_name);
    if (!rm) { exec_delete_msgport(reply_mp); return 20; }
    STRPTR arg0 = rxs_CreateArgstring(cmd ? cmd : "", (ULONG)k68_strlen(cmd ? cmd : ""));
    if (!arg0) { rxs_DeleteRexxMsg(rm); exec_delete_msgport(reply_mp); return 20; }

    rm->rm_Args[0] = arg0;
    rm->rm_Action = RXCOMM | (want_res ? RXFF_RESULT : 0);
    exec_put_msg(target, &rm->rm_Node);

    /* Retrieve replied RexxMsg from reply_mp (synchronous for resident host ports) */
    struct RexxMsg *got = (struct RexxMsg *)exec_get_msg(reply_mp);
    if (!got && arexx_is_async_port(target)) {
        uint64_t t0 = k68_uptime_ms();
        while (!got && (k68_uptime_ms() - t0) < 5000ULL) {
            (void)exec_yield();
            got = (struct RexxMsg *)exec_get_msg(reply_mp);
        }
    }
    int rc = 10;
    if (got) {
        rc = (int)got->rm_Result1;
        if (got->rm_Result2 && want_res) {
            STRPTR res_arg = (STRPTR)(uintptr_t)got->rm_Result2;
            if (res_out && rsz) k68_strncpy(res_out, res_arg, rsz);
            rxs_DeleteArgstring(res_arg);
            got->rm_Result2 = 0;
        } else if (got->rm_Result2) {
            rxs_DeleteArgstring((STRPTR)(uintptr_t)got->rm_Result2);
            got->rm_Result2 = 0;
        }
    } else {
        /* Target exists as a passive user Exec port (not auto-dispatched); remove if still queued */
        exec_remove(&rm->rm_Node.mn_Node);
        rc = 5;
    }

    rxs_ClearRexxMsg(rm, 1);
    rxs_DeleteRexxMsg(rm);
    exec_delete_msgport(reply_mp);
    return rc;
}

int arexx_send_to_port(const char *port_name, const char *cmd, char *reply_out, size_t rsz) {
    return arexx_send_to_port_ex(port_name, cmd, (reply_out && rsz > 0) ? 1 : 0, reply_out, rsz);
}

void arexx_init(void) {
    for (int i = 0; i < g_rx_lib_count; i++) {
        if (g_rx_libs[i].handle) {
            exec_close_library(g_rx_libs[i].handle);
            g_rx_libs[i].handle = NULL;
        }
    }
    k68_memset(g_rx_libs, 0, sizeof(g_rx_libs));
    g_rx_lib_count = 0;
    g_rx_global_trace = 0;
    g_rxs_lock_cnt = 0;
    g_dispatch_depth = 0;
    k68_memset(g_rx_clips, 0, sizeof(g_rx_clips));
    k68_memset(g_rx_hosts, 0, sizeof(g_rx_hosts));
    g_mv_path[0] = g_ag_path[0] = g_ag_node[0] = g_te_path[0] = '\0';
    g_te_len = 0;
    if (g_te_buf) g_te_buf[0] = '\0';
    k68_strcpy(g_calc_last, "0");

    rx_lib_add("rexxsupport.library");
    rx_lib_add("rexxmathlib.library");
    rx_lib_add("rexxdossupport.library");
    rx_lib_add("rexxreqtools.library");

    arexx_register_port("REXX",         wrap_rexx,       NULL);
    arexx_register_port("COMMAND",      wrap_command,    NULL);
    arexx_register_port("WORKBENCH",    wrap_workbench,  NULL);
    arexx_register_port("PRINTER",      wrap_printer,    NULL);
    arexx_register_port("MULTIVIEW.1",  wrap_multiview,  NULL);
    arexx_register_port("AMIGAGUIDE.1", wrap_amigaguide, NULL);
    arexx_register_port("TEXTEDIT.1",   wrap_textedit,   NULL);
    arexx_register_port("CALCULATOR.1", wrap_calculator, NULL);
    arexx_register_system_ports();
}

/* ==================== SYS:Rexxc CLI Tools ==================== */

int rx_cli_rx(const char *args) {
    while (*args == ' ' || *args == '\t') args++;
    if (!*args) { kcon_puts("Usage: RX <script.rexx | \"statements\"> [args]\n"); return 5; }
    char res[RX_VAL_SZ]; res[0] = '\0';

    /* Quoted inline ARexx string */
    if (args[0] == '"' || args[0] == '\'') {
        char q = args[0];
        char clean[512];
        size_t i = 0, j = 1;
        while (args[j] && args[j] != q && i + 1 < sizeof(clean)) {
            clean[i++] = args[j++];
        }
        clean[i] = '\0';
        const char *rest = args[j] == q ? args + j + 1 : args + j;
        while (*rest == ' ') rest++;
        return arexx_exec_string(clean, rest, res, sizeof(res));
    }

    /* Direct inline keyword shorthand */
    if (k68_strnicmp(args, "SAY ", 4) == 0 || k68_strnicmp(args, "OPTIONS ", 8) == 0 ||
        k68_strnicmp(args, "ADDRESS ", 8) == 0 || k68_strnicmp(args, "RETURN ", 7) == 0 ||
        k68_strnicmp(args, "EXIT ", 5) == 0 || k68_strnicmp(args, "PARSE ", 6) == 0 ||
        k68_strnicmp(args, "CALL ", 5) == 0 || k68_strnicmp(args, "DO ", 3) == 0 ||
        k68_strnicmp(args, "IF ", 3) == 0 || k68_strnicmp(args, "SIGNAL ", 7) == 0 ||
        k68_strnicmp(args, "TRACE ", 6) == 0 || k68_strnicmp(args, "NUMERIC ", 8) == 0 ||
        k68_strnicmp(args, "PUSH ", 5) == 0 || k68_strnicmp(args, "QUEUE ", 6) == 0 ||
        k68_strnicmp(args, "PULL ", 5) == 0 || k68_strnicmp(args, "ARG ", 4) == 0 ||
        k68_strnicmp(args, "UPPER ", 6) == 0 || k68_strnicmp(args, "ECHO ", 5) == 0 ||
        k68_strnicmp(args, "SHELL ", 6) == 0) {
        return arexx_exec_string(args, "", res, sizeof(res));
    }

    char path[128], rest[256]; rest[0] = '\0';
    const char *sp = k68_strchr(args, ' ');
    if (sp) {
        size_t pl = (size_t)(sp - args); if (pl > 127) pl = 127;
        k68_memcpy(path, args, pl); path[pl] = '\0';
        rxs_copy_trim(sp + 1, rest, sizeof(rest));
    } else {
        rxs_copy_trim(args, path, sizeof(path));
    }
    return arexx_exec_file(path, rest, res, sizeof(res));
}

static int rx_cli_rxlib_add_parse(const char *name, const char *rest) {
    int prio = 0, offset = -30, ver = 0;
    char tok[32];
    if (rest && rest[0]) {
        rxs_split_cmd(rest, tok, sizeof(tok), &rest);
        if (tok[0]) prio = k68_atoi(tok);
    }
    if (rest && rest[0]) {
        rxs_split_cmd(rest, tok, sizeof(tok), &rest);
        if (tok[0]) offset = k68_atoi(tok);
    }
    if (rest && rest[0]) {
        rxs_split_cmd(rest, tok, sizeof(tok), &rest);
        if (tok[0]) ver = k68_atoi(tok);
    }
    return rx_lib_add_ex(name, prio, offset, ver) ? 0 : 10;
}

int rx_cli_rxlib(const char *args) {
    char trimmed[160];
    rxs_copy_trim(args, trimmed, sizeof(trimmed));
    if (!trimmed[0]) {
        kcon_puts("Resident ARexx Function Libraries:\n");
        for (int i = 0; i < g_rx_lib_count; i++) {
            kcon_printf("  %-24s %4d %5d %3d\n",
                        g_rx_libs[i].name, g_rx_libs[i].priority,
                        g_rx_libs[i].offset, g_rx_libs[i].version);
        }
        return 0;
    }
    char verb[32]; const char *rest;
    rxs_split_cmd(trimmed, verb, sizeof(verb), &rest);
    if (k68_stricmp(verb, "ADD") == 0 && rest[0]) {
        char name[32]; const char *r2;
        rxs_split_cmd(rest, name, sizeof(name), &r2);
        return rx_cli_rxlib_add_parse(name, r2);
    }
    if ((k68_stricmp(verb, "REM") == 0 || k68_stricmp(verb, "DEL") == 0) && rest[0]) {
        char name[32]; const char *r2;
        rxs_split_cmd(rest, name, sizeof(name), &r2);
        return rx_lib_rem(name) ? 0 : 5;
    }
    /* Standard AmigaDOS RXLIB <name> [prio [offset [ver]]] */
    return rx_cli_rxlib_add_parse(verb, rest);
}

int rx_cli_rxset(const char *args) {
    char trimmed[256];
    rxs_copy_trim(args, trimmed, sizeof(trimmed));
    if (!trimmed[0]) {
        for (int i = 0; i < RX_MAX_CLIPS; i++) {
            if (g_rx_clips[i].used) kcon_printf("%s=%s\n", g_rx_clips[i].name, g_rx_clips[i].val);
        }
        return 0;
    }
    char name[32]; const char *rest;
    rxs_split_cmd(trimmed, name, sizeof(name), &rest);
    if (!rest[0]) {
        return rx_clip_del(name) ? 0 : 0;
    }
    /* Strip surrounding quotes if present */
    char val[192];
    size_t rl = k68_strlen(rest);
    if (rl >= 2 && (rest[0] == '"' || rest[0] == '\'') && rest[rl - 1] == rest[0]) {
        size_t cl = rl - 2; if (cl >= sizeof(val)) cl = sizeof(val) - 1;
        k68_memcpy(val, rest + 1, cl); val[cl] = '\0';
    } else {
        k68_strncpy(val, rest, sizeof(val));
    }
    return rx_clip_set(name, val) ? 0 : 10;
}

static int rxc_is_sep(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\0' || c == ';';
}

int rx_cli_rxc(const char *args) {
    char trimmed[128];
    rxs_copy_trim(args, trimmed, sizeof(trimmed));
    if (trimmed[0] && k68_stricmp(trimmed, "CLOSE") != 0 && k68_stricmp(trimmed, "STOP") != 0) {
        /* If passed a script path, validate it exists & check quote/comment-aware DO/SELECT/END balance */
        uint8_t *buf = NULL;
        fs_stat_t st;
        if (vfs_stat(trimmed, &st) == 0 && (st.mode & FS_MODE_IFREG) && st.size < 262144U) {
            buf = (uint8_t *)k68_malloc(st.size + 1U);
            if (buf) {
                uint32_t got = 0;
                if (vfs_read_all(trimmed, buf, st.size, &got) == 0) {
                    buf[got] = '\0';
                    int depth = 0, lines = 1, cdepth = 0;
                    char q = 0;
                    int at_clause = 1;
                    const char *s = (const char *)buf;
                    while (*s) {
                        if (*s == '\n') { lines++; at_clause = 1; s++; continue; }
                        if (cdepth > 0) {
                            if (s[0] == '/' && s[1] == '*') { cdepth++; s += 2; continue; }
                            if (s[0] == '*' && s[1] == '/') { cdepth--; s += 2; continue; }
                            s++; continue;
                        }
                        if (q) {
                            if (*s == q) { if (s[1] == q) { s += 2; continue; } q = 0; }
                            s++; continue;
                        }
                        if (s[0] == '/' && s[1] == '*') { cdepth = 1; s += 2; continue; }
                        if (*s == '\'' || *s == '"') { q = *s++; at_clause = 0; continue; }
                        if (*s == ';') { at_clause = 1; s++; continue; }
                        if (*s == ' ' || *s == '\t' || *s == '\r') { s++; continue; }
                        if (at_clause) {
                            if (k68_strnicmp(s, "DO", 2) == 0 && rxc_is_sep(s[2])) { depth++; s += 2; at_clause = 0; continue; }
                            if (k68_strnicmp(s, "SELECT", 6) == 0 && rxc_is_sep(s[6])) { depth++; s += 6; at_clause = 0; continue; }
                            if (k68_strnicmp(s, "END", 3) == 0 && rxc_is_sep(s[3])) { depth--; s += 3; at_clause = 0; continue; }
                        }
                        if (k68_strnicmp(s, "THEN", 4) == 0 && rxc_is_sep(s[4]) &&
                            (s == (const char *)buf || rxc_is_sep(s[-1]))) {
                            at_clause = 1; s += 4; continue;
                        }
                        if (k68_strnicmp(s, "ELSE", 4) == 0 && rxc_is_sep(s[4]) &&
                            (s == (const char *)buf || rxc_is_sep(s[-1]))) {
                            at_clause = 1; s += 4; continue;
                        }
                        at_clause = 0;
                        s++;
                    }
                    k68_free(buf);
                    if (cdepth != 0) {
                        kcon_printf("RXC: %s: unterminated comment\n", trimmed);
                        return 10;
                    }
                    if (q != 0) {
                        kcon_printf("RXC: %s: unmatched quote\n", trimmed);
                        return 10;
                    }
                    if (depth != 0) {
                        kcon_printf("RXC: %s: unbalanced DO/SELECT/END (delta %d)\n", trimmed, depth);
                        return 10;
                    }
                    kcon_printf("RXC: %s OK (%d lines)\n", trimmed, lines);
                    return 0;
                }
                k68_free(buf);
            }
        }
        kcon_printf("RXC: cannot open '%s'\n", trimmed);
        return 10;
    }
    g_rx_global_trace = 0;
    g_rx_trace_con = 0;
    g_rx_halt = 0;
    kcon_puts("RXC: ARexx resident process signaled close (REXX port idle; restart via RexxMast).\n");
    return 0;
}

int rx_cli_hi(void) {
    g_rx_halt = 1;
    kcon_puts("HI: ARexx halt interrupt requested.\n");
    return 0;
}

int rx_cli_tco(void) {
    g_rx_trace_con = 1;
    kcon_puts("TCO: ARexx global trace console opened.\n");
    return 0;
}

int rx_cli_tcc(void) {
    g_rx_trace_con = 0;
    g_rx_global_trace = 0;
    kcon_puts("TCC: ARexx global trace console closed.\n");
    return 0;
}

int rx_cli_trace(int on) {
    g_rx_global_trace = on ? 1 : 0;
    kcon_printf("ARexx global trace %s\n", on ? "ON" : "OFF");
    return 0;
}

int rx_cli_waitforport(const char *args) {
    char trimmed[128];
    rxs_copy_trim(args, trimmed, sizeof(trimmed));
    if (!trimmed[0]) { kcon_puts("Usage: WaitForPort <portname> [timeout]\n"); return 5; }
    char name[64]; const char *rest;
    rxs_split_cmd(trimmed, name, sizeof(name), &rest);
    if (exec_find_port(name)) return 0;
    int timeout = rest[0] ? k68_atoi(rest) : 10;
    if (timeout > 0) {
        uint32_t start = k68_rtc_now_sec();
        while ((int)(k68_rtc_now_sec() - start) < timeout) {
            if (exec_find_port(name)) return 0;
            int ch = kcon_try_getc();
            if (ch == 0x03) { kcon_puts("***Break\n"); return 5; }
            (void)exec_yield();
        }
    }
    return exec_find_port(name) ? 0 : 5;
}
