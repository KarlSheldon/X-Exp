/* Clean-room Aminet-compatible DOS device handlers.
 * Linked into .text ROM (0x00F80040) to preserve tight .extrom space.
 * Handlers implemented here:
 *   Console aliases : KCON:, KRAW:, VNC:, VCON:, VRAW:, NEWCON:
 *   Null/sink alias : NOP:
 *   Print aliases   : SPOOL:, PS:, PDF:
 *   IPC / Exec      : APIPE:, AWNPIPE:
 *   System / Expert : ID:, MEM:, DEV:, ROOT:
 *   Net / Media     : INET: (via TCP:), HTTPS:, URL:, FTP:, AHI: (via AUDIO:), MIDI:
 */
#include "dos_aminet_handlers.h"
#include "dos_aminet_handlers_ext.h"
#include "k68_net.h"
#include "devices/midi_api.h"

extern void dos_set_ioerr(LONG err);

#define ERR_NO_FREE_STORE    103
#define ERR_OBJECT_NOT_FOUND 205
#define ERR_FILE_PROTECTED   223
#define ERR_READ_PROTECTED   224

#define MODE_READWRITE 1004L
#define MODE_OLDFILE   1005L
#define MODE_NEWFILE   1006L

#define OFFSET_BEGINNING (-1L)
#define OFFSET_CURRENT    0L
#define OFFSET_END        1L

#define EXT_KIND_NONE    0
#define EXT_KIND_APIPE   1
#define EXT_KIND_AWNPIPE 2
#define EXT_KIND_DEV     3
#define EXT_KIND_MEM     4
#define EXT_KIND_ID      5
#define EXT_KIND_URL     6
#define EXT_KIND_FTP     7
#define EXT_KIND_MIDI    8

#define DOS_EXT_MAX      24
#define AWN_MAX_PIPES    4
#define AWN_PIPE_CAP     4096U
#define EXT_SPOOL_CAP    65536U

typedef struct dos_ext_handle {
    int       in_use;
    int       kind;
    LONG      mode;
    uint8_t  *buf;
    uint32_t  len;
    uint32_t  cap;
    int       owns_buf;
    /* MEM: */
    uintptr_t mem_addr;
    uint32_t  mem_len;
    int       mem_ro;
    int       mem_temp;
    /* DEV: */
    fs_bdev_t *bdev;
    uint64_t  part_lba;
    uint64_t  part_secs;
    uint32_t  sec_sz;
    int       dev_ro;
    /* ID: */
    char      id_str[20];
    /* APIPE: */
    char      cmd[192];
    /* AWNPIPE: */
    int       awn_id;
    /* MIDI: */
    uint8_t   midi_state[4];
    int       midi_pos;
    int       in_sysex;
} dos_ext_handle_t;

typedef struct awn_pipe {
    int      in_use;
    char     name[48];
    uint8_t *buf;
    uint32_t rpos;
    uint32_t wpos;
    uint32_t count;
} awn_pipe_t;

static dos_ext_handle_t g_ext[DOS_EXT_MAX];
static awn_pipe_t       g_awn[AWN_MAX_PIPES];
static uint64_t         g_id_counter = 0;

/* ==================== Small Parsing Helpers ==================== */

static int ext_starts_with(const char *s, const char *prefix) {
    return k68_strnicmp(s, prefix, k68_strlen(prefix)) == 0;
}

static uint64_t ext_parse_num(const char *s, const char **end_out) {
    uint64_t val = 0;
    int base = 10;
    while (*s == ' ' || *s == '\t') s++;
    if (s[0] == '$') {
        base = 16; s++;
    } else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16; s += 2;
    } else if (s[0] == '0' && s[1] >= '0' && s[1] <= '7') {
        base = 8; s++;
    }
    while (*s) {
        int d = -1;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (base == 16 && *s >= 'a' && *s <= 'f') d = 10 + (*s - 'a');
        else if (base == 16 && *s >= 'A' && *s <= 'F') d = 10 + (*s - 'A');
        if (d < 0 || d >= base) break;
        val = val * (uint64_t)base + (uint64_t)d;
        s++;
    }
    if (end_out) *end_out = s;
    return val;
}

static int ext_alloc_slot(void) {
    for (int i = 0; i < DOS_EXT_MAX; i++) {
        if (!g_ext[i].in_use) {
            k68_memset(&g_ext[i], 0, sizeof(g_ext[i]));
            g_ext[i].in_use = 1;
            g_ext[i].awn_id = -1;
            return i;
        }
    }
    return -1;
}

static void ext_spool_append(dos_ext_handle_t *h, const uint8_t *src, uint32_t n) {
    if (!h || !src || n == 0) return;
    if (h->len >= EXT_SPOOL_CAP) return;
    if (n > EXT_SPOOL_CAP - h->len) n = EXT_SPOOL_CAP - h->len;
    if (h->len + n > h->cap) {
        uint32_t ncap = h->cap ? h->cap * 2U : 4096U;
        while (ncap < h->len + n && ncap < EXT_SPOOL_CAP) ncap *= 2U;
        if (ncap > EXT_SPOOL_CAP) ncap = EXT_SPOOL_CAP;
        uint8_t *nb = (uint8_t *)exec_alloc_mem(ncap, MEMF_PUBLIC | MEMF_CLEAR);
        if (!nb) return;
        if (h->buf && h->len > 0) k68_memcpy(nb, h->buf, h->len);
        if (h->buf && h->owns_buf) exec_free_mem(h->buf, h->cap);
        h->buf = nb;
        h->cap = ncap;
        h->owns_buf = 1;
    }
    k68_memcpy(h->buf + h->len, src, n);
    h->len += n;
}

/* ==================== Classification & DosList Hooks ==================== */

int dos_ext_is_nonfs(const char *name) {
    if (!name) return 0;
    static const char *const k_nonfs[] = {
        "KCON:", "KRAW:", "VNC:", "VCON:", "VRAW:", "NEWCON:",
        "APIPE:", "AWNPIPE:", "DEV:", "MEM:", "ID:", "NOP:",
        "INET:", "HTTPS:", "URL:", "FTP:", "SSL:", "TLS:", "NET:", "AHI:", "MIDI:",
        "SPOOL:", "PS:", "PDF:", NULL
    };
    for (int i = 0; k_nonfs[i]; i++) {
        if (ext_starts_with(name, k_nonfs[i])) return 1;
    }
    return dos_ext2_is_nonfs(name);
}

int dos_ext_device_class(const char *dev) {
    if (!dev || !dev[0]) return 0;
    if (k68_stricmp(dev, "NOP") == 0) return 1;
    if (k68_stricmp(dev, "KCON") == 0 || k68_stricmp(dev, "KRAW") == 0 ||
        k68_stricmp(dev, "VNC") == 0  || k68_stricmp(dev, "VCON") == 0 ||
        k68_stricmp(dev, "VRAW") == 0 || k68_stricmp(dev, "NEWCON") == 0) {
        return 2;
    }
    static const char *const k_fs[] = {
        "APIPE", "AWNPIPE", "DEV", "MEM", "ID",
        "INET", "HTTPS", "URL", "FTP", "SSL", "TLS", "NET", "AHI", "MIDI",
        "SPOOL", "PS", "PDF", "ROOT", "FIFO", "ZERO", "RANDOM", "CLIP", "AUDIO", "TCP", "HTTP",
        NULL
    };
    for (int i = 0; k_fs[i]; i++) {
        if (k68_stricmp(dev, k_fs[i]) == 0) return 3;
    }
    return dos_ext2_device_class(dev);
}

void dos_ext_push_doslist(void (*push_fn)(const char *name, LONG type, APTR task, BPTR startup),
                          int (*has_fn)(const char *name),
                          APTR con_t, APTR fs_t) {
    if (!push_fn || !has_fn) return;
    static const struct { const char *name; int cls; } k_ext_devs[] = {
        { "KCON", 2 }, { "KRAW", 2 }, { "VNC", 2 }, { "VCON", 2 }, { "VRAW", 2 }, { "NEWCON", 2 },
        { "NOP", 1 },
        { "APIPE", 3 }, { "AWNPIPE", 3 }, { "DEV", 3 }, { "MEM", 3 }, { "ID", 3 },
        { "INET", 3 }, { "HTTPS", 3 }, { "URL", 3 }, { "FTP", 3 }, { "SSL", 3 }, { "TLS", 3 }, { "NET", 3 },
        { "AHI", 3 }, { "MIDI", 3 }, { "SPOOL", 3 }, { "PS", 3 }, { "PDF", 3 },
        { "ROOT", 3 }, { "FIFO", 3 }, { "ZERO", 3 }, { "RANDOM", 3 },
        { "CLIP", 3 }, { "AUDIO", 3 }, { "TCP", 3 }, { "HTTP", 3 },
        { NULL, 0 }
    };
    for (int i = 0; k_ext_devs[i].name; i++) {
        if (!has_fn(k_ext_devs[i].name)) {
            APTR t = (k_ext_devs[i].cls == 1) ? NULL : ((k_ext_devs[i].cls == 2) ? con_t : fs_t);
            push_fn(k_ext_devs[i].name, 0L, t, 0);
        }
    }
    dos_ext2_push_doslist(push_fn, has_fn, con_t, fs_t);
}

/* ==================== ROOT: Virtual Directory ==================== */

int dos_ext_is_root_path(const char *name) {
    if (!name) return 0;
    return (k68_stricmp(name, "ROOT:") == 0 || k68_stricmp(name, "ROOT:/") == 0);
}

int dos_ext_is_vdir_path(const char *name) {
    if (dos_ext_is_root_path(name)) return 1;
    return dos_ext2_is_vdir_path(name);
}

int dos_ext_vdir_fill_entries(const char *path, fs_dirent_t *ents, int max_ents) {
    if (dos_ext_is_root_path(path)) return dos_ext_root_fill_entries(ents, max_ents);
    return dos_ext2_vdir_fill_entries(path, ents, max_ents);
}

static int ext_has_dirent(const fs_dirent_t *ents, int n, const char *name) {
    for (int i = 0; i < n; i++) {
        if (k68_stricmp(ents[i].name, name) == 0) return 1;
    }
    return 0;
}

static void ext_push_root_ent(fs_dirent_t *ents, int *cnt, int max_ents, const char *raw_name) {
    if (!raw_name || !raw_name[0] || *cnt >= max_ents) return;
    char nm[32];
    size_t nl = k68_strlen(raw_name);
    if (nl > 0 && raw_name[nl - 1] == ':') nl--;
    if (nl == 0) return;
    if (nl >= sizeof(nm)) nl = sizeof(nm) - 1;
    k68_memcpy(nm, raw_name, nl);
    nm[nl] = '\0';
    if (ext_has_dirent(ents, *cnt, nm)) return;
    fs_dirent_t *e = &ents[(*cnt)++];
    k68_memset(e, 0, sizeof(*e));
    k68_strncpy(e->name, nm, sizeof(e->name) - 1);
    e->is_dir = 1;
    e->ino = (uint32_t)(*cnt);
}

int dos_ext_root_fill_entries(fs_dirent_t *ents, int max_ents) {
    if (!ents || max_ents <= 0) return 0;
    int n = 0;
    int mc = vfs_mount_count();
    for (int i = 0; i < mc && n < max_ents; i++) {
        char dev[24], mp[40];
        const char *fsn = NULL;
        if (vfs_get_mount_info(i, dev, mp, &fsn) == 0) {
            ext_push_root_ent(ents, &n, max_ents, dev);
        }
    }
    ext_push_root_ent(ents, &n, max_ents, "RAM");
    int ac = vfs_assign_count();
    for (int i = 0; i < ac && n < max_ents; i++) {
        k68_assign_t one;
        if (vfs_assign_get(i, &one) == 0) {
            ext_push_root_ent(ents, &n, max_ents, one.name);
        }
    }
    return n;
}

/* ==================== AWNPIPE: Ring Buffer ==================== */

static int awn_find_or_alloc(const char *name) {
    int free_idx = -1;
    for (int i = 0; i < AWN_MAX_PIPES; i++) {
        if (g_awn[i].in_use && k68_stricmp(g_awn[i].name, name) == 0) return i;
        if (!g_awn[i].in_use && free_idx < 0) free_idx = i;
    }
    if (free_idx < 0) return -1;
    uint8_t *buf = (uint8_t *)exec_alloc_mem(AWN_PIPE_CAP, MEMF_PUBLIC | MEMF_CLEAR);
    if (!buf) return -1;
    k68_memset(&g_awn[free_idx], 0, sizeof(g_awn[free_idx]));
    g_awn[free_idx].in_use = 1;
    k68_strncpy(g_awn[free_idx].name, name, sizeof(g_awn[free_idx].name) - 1);
    g_awn[free_idx].buf = buf;
    return free_idx;
}

static void awn_push_bytes(int id, const uint8_t *src, uint32_t len) {
    if (id < 0 || id >= AWN_MAX_PIPES || !g_awn[id].buf) return;
    awn_pipe_t *p = &g_awn[id];
    for (uint32_t i = 0; i < len && p->count < AWN_PIPE_CAP; i++) {
        p->buf[p->wpos] = src[i];
        p->wpos = (p->wpos + 1U) % AWN_PIPE_CAP;
        p->count++;
    }
}

/* ==================== MEM: Bounds Validation ==================== */

static int mem_region_valid(uint32_t start, uint32_t len, int *is_ro_out) {
    static const struct { uint32_t lo; uint32_t hi; int ro; } k_regions[] = {
        { 0x00E00000U, 0x01000000U, 1 }, /* Kickstart ExtROM + ROM (check before low RAM) */
        { 0x00100000U, 0x10000000U, 0 }, /* Kernel / Low RAM */
        { 0x80000000U, 0x90000000U, 0 }, /* HighMem bank window */
        { 0xD0000000U, 0xE0000000U, 0 }, /* Exec / Hunk RAM */
    };
    if (len == 0) return 0;
    uint32_t end = start + len;
    if (end < start) return 0;
    for (int i = 0; i < 4; i++) {
        if (start >= k_regions[i].lo && end <= k_regions[i].hi) {
            if (is_ro_out) *is_ro_out = k_regions[i].ro;
            return 1;
        }
    }
    return 0;
}

/* ==================== FTP: Minimal Passive RETR ==================== */

static int ftp_read_line(int s, char *buf, uint32_t cap) {
    uint32_t i = 0;
    while (i + 1 < cap) {
        char c = 0;
        int r = bsd_recv(s, &c, 1, 0);
        if (r <= 0) break;
        buf[i++] = c;
        if (c == '\n') break;
    }
    buf[i] = '\0';
    return (int)i;
}

static int ftp_read_reply(int s, char *last_line, uint32_t cap) {
    int code = 0;
    for (int guard = 0; guard < 16; guard++) {
        if (ftp_read_line(s, last_line, cap) <= 0) return -1;
        if (last_line[0] >= '0' && last_line[0] <= '9' &&
            last_line[1] >= '0' && last_line[1] <= '9' &&
            last_line[2] >= '0' && last_line[2] <= '9') {
            code = (last_line[0] - '0') * 100 + (last_line[1] - '0') * 10 + (last_line[2] - '0');
            if (last_line[3] == ' ') return code;
        }
    }
    return code;
}

static void ftp_send_cmd(int s, const char *cmd) {
    (void)bsd_send(s, cmd, (uint32_t)k68_strlen(cmd), 0);
}

static int ftp_fetch_file(const char *spec, uint8_t **buf_out, uint32_t *len_out, uint32_t *cap_out) {
    char user[40], pass[48], host[96], path[128];
    k68_strcpy(user, "anonymous");
    k68_strcpy(pass, "aix@localhost");
    uint16_t port = 21;

    const char *p = spec;
    if (p[0] == '/' && p[1] == '/') p += 2;
    /* Optional user:pass@ */
    const char *at = NULL;
    const char *sl = NULL;
    for (const char *q = p; *q; q++) {
        if (*q == '/' && !sl) { sl = q; break; }
        if (*q == '@') at = q;
    }
    if (at) {
        const char *col = NULL;
        for (const char *q = p; q < at; q++) { if (*q == ':') { col = q; break; } }
        if (col) {
            size_t ul = (size_t)(col - p); if (ul >= sizeof(user)) ul = sizeof(user) - 1;
            k68_memcpy(user, p, ul); user[ul] = '\0';
            size_t pl = (size_t)(at - (col + 1)); if (pl >= sizeof(pass)) pl = sizeof(pass) - 1;
            k68_memcpy(pass, col + 1, pl); pass[pl] = '\0';
        } else {
            size_t ul = (size_t)(at - p); if (ul >= sizeof(user)) ul = sizeof(user) - 1;
            k68_memcpy(user, p, ul); user[ul] = '\0';
        }
        p = at + 1;
    }
    size_t hi = 0;
    while (*p && *p != '/' && *p != ':' && hi + 1 < sizeof(host)) host[hi++] = *p++;
    host[hi] = '\0';
    if (*p == ':') {
        p++;
        uint64_t pv = ext_parse_num(p, &p);
        if (pv > 0 && pv <= 65535U) port = (uint16_t)pv;
    }
    if (*p == '/') k68_strncpy(path, p, sizeof(path) - 1);
    else k68_strcpy(path, "/");
    if (!host[0]) return -1;

    uint32_t ip_be = 0;
    if (net_dns_resolve(host, &ip_be) != 0) return -1;
    int ctrl = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
    if (ctrl < 0) return -1;
    k68_sockaddr_in_t sa;
    k68_memset(&sa, 0, sizeof(sa));
    sa.sin_family = K68_AF_INET;
    sa.sin_port = (uint16_t)(((port & 0xFFU) << 8) | ((port >> 8) & 0xFFU));
    sa.sin_addr = ip_be;
    if (bsd_connect(ctrl, &sa, sizeof(sa)) != 0) { bsd_close_socket(ctrl); return -1; }

    char rbuf[256], cmd[192];
    if (ftp_read_reply(ctrl, rbuf, sizeof(rbuf)) < 200) { bsd_close_socket(ctrl); return -1; }
    k68_snprintf(cmd, sizeof(cmd), "USER %s\r\n", user); ftp_send_cmd(ctrl, cmd);
    int code = ftp_read_reply(ctrl, rbuf, sizeof(rbuf));
    if (code >= 300 && code < 400) {
        k68_snprintf(cmd, sizeof(cmd), "PASS %s\r\n", pass); ftp_send_cmd(ctrl, cmd);
        code = ftp_read_reply(ctrl, rbuf, sizeof(rbuf));
    }
    if (code >= 400 || code < 0) { bsd_close_socket(ctrl); return -1; }
    ftp_send_cmd(ctrl, "TYPE I\r\n"); (void)ftp_read_reply(ctrl, rbuf, sizeof(rbuf));
    ftp_send_cmd(ctrl, "PASV\r\n");
    if (ftp_read_reply(ctrl, rbuf, sizeof(rbuf)) != 227) { bsd_close_socket(ctrl); return -1; }

    const char *lp = k68_strchr(rbuf, '(');
    if (!lp) { bsd_close_socket(ctrl); return -1; }
    unsigned int hv[6]; k68_memset(hv, 0, sizeof(hv));
    const char *qp = lp + 1;
    for (int i = 0; i < 6; i++) {
        hv[i] = (unsigned int)ext_parse_num(qp, &qp);
        if (*qp == ',') qp++;
    }
    uint32_t data_ip = ((uint32_t)(hv[0] & 0xFF) << 24) | ((uint32_t)(hv[1] & 0xFF) << 16) |
                       ((uint32_t)(hv[2] & 0xFF) << 8)  | (uint32_t)(hv[3] & 0xFF);
    uint16_t data_port = (uint16_t)(((hv[4] & 0xFF) << 8) | (hv[5] & 0xFF));

    int ds = bsd_socket(K68_AF_INET, K68_SOCK_STREAM, K68_IPPROTO_TCP);
    if (ds < 0) { bsd_close_socket(ctrl); return -1; }
    k68_memset(&sa, 0, sizeof(sa));
    sa.sin_family = K68_AF_INET;
    sa.sin_port = (uint16_t)(((data_port & 0xFFU) << 8) | ((data_port >> 8) & 0xFFU));
    sa.sin_addr = data_ip;
    if (bsd_connect(ds, &sa, sizeof(sa)) != 0) {
        bsd_close_socket(ds); bsd_close_socket(ctrl); return -1;
    }
    k68_snprintf(cmd, sizeof(cmd), "RETR %s\r\n", path); ftp_send_cmd(ctrl, cmd);
    code = ftp_read_reply(ctrl, rbuf, sizeof(rbuf));
    if (code < 100 || code >= 300) {
        bsd_close_socket(ds); bsd_close_socket(ctrl); return -1;
    }

    uint8_t *out = (uint8_t *)exec_alloc_mem(EXT_SPOOL_CAP, MEMF_PUBLIC | MEMF_CLEAR);
    if (!out) { bsd_close_socket(ds); bsd_close_socket(ctrl); return -1; }
    uint32_t tot = 0;
    while (tot < EXT_SPOOL_CAP) {
        int r = bsd_recv(ds, out + tot, EXT_SPOOL_CAP - tot, 0);
        if (r <= 0) break;
        tot += (uint32_t)r;
    }
    bsd_close_socket(ds);
    ftp_send_cmd(ctrl, "QUIT\r\n");
    bsd_close_socket(ctrl);
    *buf_out = out;
    *len_out = tot;
    *cap_out = EXT_SPOOL_CAP;
    return 0;
}

/* ==================== Core Open / Read / Write / Seek / Close ==================== */

int dos_ext_open(const char *name, LONG mode,
                 int *is_con_out, int *is_raw_out,
                 int *is_nil_out, int *is_prt_out,
                 uint64_t *size_out) {
    if (!name || !name[0]) return -1;
    if (size_out) *size_out = 0;

    /* Fast-path console aliases (KingCON / ViNCEd / NewCon) */
    if (ext_starts_with(name, "KCON:") || ext_starts_with(name, "VNC:") ||
        ext_starts_with(name, "VCON:") || ext_starts_with(name, "NEWCON:")) {
        if (is_con_out) *is_con_out = 1;
        if (is_raw_out) *is_raw_out = 0;
        return -2;
    }
    if (ext_starts_with(name, "KRAW:") || ext_starts_with(name, "VRAW:")) {
        if (is_con_out) *is_con_out = 1;
        if (is_raw_out) *is_raw_out = 1;
        return -2;
    }
    if (ext_starts_with(name, "NOP:")) {
        if (is_nil_out) *is_nil_out = 1;
        return -2;
    }
    if (ext_starts_with(name, "SPOOL:") || ext_starts_with(name, "PS:") || ext_starts_with(name, "PDF:")) {
        if (is_prt_out) *is_prt_out = 1;
        return -2;
    }

    /* ID-Handler: monotonic 16-digit decimal unique ID */
    if (ext_starts_with(name, "ID:")) {
        int id = ext_alloc_slot();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        dos_ext_handle_t *h = &g_ext[id];
        h->kind = EXT_KIND_ID;
        h->mode = mode;
        uint64_t v = ++g_id_counter;
        for (int i = 15; i >= 0; i--) {
            h->id_str[i] = (char)('0' + (v % 10U));
            v /= 10U;
        }
        h->id_str[16] = '\0';
        h->len = 16U;
        if (size_out) *size_out = 16U;
        dos_set_ioerr(0);
        return id;
    }

    /* MEM-Handler: MEM:<LENGTH>[/<START>] */
    if (ext_starts_with(name, "MEM:")) {
        const char *p = name + 4;
        uint64_t len64 = ext_parse_num(p, &p);
        if (len64 == 0 || len64 > 16U * 1024U * 1024U) {
            dos_set_ioerr(ERR_OBJECT_NOT_FOUND);
            return -3;
        }
        int id = ext_alloc_slot();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        dos_ext_handle_t *h = &g_ext[id];
        h->kind = EXT_KIND_MEM;
        h->mode = mode;
        if (*p == '/') {
            p++;
            uint64_t addr64 = ext_parse_num(p, &p);
            int ro = 0;
            if (addr64 > 0xFFFFFFFFULL || !mem_region_valid((uint32_t)addr64, (uint32_t)len64, &ro)) {
                h->in_use = 0;
                dos_set_ioerr(ERR_READ_PROTECTED);
                return -3;
            }
            h->mem_addr = (uintptr_t)(uint32_t)addr64;
            h->mem_len = (uint32_t)len64;
            h->mem_ro = ro;
            h->mem_temp = 0;
        } else {
            uint32_t tlen = (uint32_t)((len64 > 262144U) ? 262144U : len64);
            uint8_t *tbuf = (uint8_t *)exec_alloc_mem(tlen, MEMF_PUBLIC | MEMF_CLEAR);
            if (!tbuf) { h->in_use = 0; dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
            h->buf = tbuf;
            h->cap = tlen;
            h->len = tlen;
            h->owns_buf = 1;
            h->mem_addr = (uintptr_t)tbuf;
            h->mem_len = tlen;
            h->mem_ro = 0;
            h->mem_temp = 1;
        }
        if (size_out) *size_out = h->mem_len;
        dos_set_ioerr(0);
        return id;
    }

    /* DEV-Handler: DEV:<volume> or DEV:<device>/<unit> */
    if (ext_starts_with(name, "DEV:")) {
        const char *spec = name + 4;
        if (!spec[0]) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3; }
        fs_bdev_t *bdev = NULL;
        uint64_t plba = 0, psecs = 0;
        uint32_t secsz = 512U;
        int ro = 0;

        char dev_nm[32];
        size_t di = 0;
        while (spec[di] && spec[di] != '/' && spec[di] != ':' && di + 1 < sizeof(dev_nm)) {
            dev_nm[di] = spec[di]; di++;
        }
        dev_nm[di] = '\0';

        /* 1. Try matching mounted volume (e.g. DH0, DF0, DH1) */
        int mc = vfs_mount_count();
        for (int i = 0; i < mc; i++) {
            k68_mount_t *m = vfs_get_mount(i);
            if (!m || !m->bdev.read) continue;
            if (k68_stricmp(m->dev_name, dev_nm) == 0) {
                bdev = &m->bdev;
                plba = m->part_lba;
                psecs = m->part_secs ? m->part_secs : m->bdev.total_sectors;
                secsz = m->bdev.sector_size ? m->bdev.sector_size : 512U;
                if (k68_strnicmp(dev_nm, "DH", 2) == 0) ro = 1;
                break;
            }
        }
        /* 2. Try Exec device/unit syntax (e.g. scsi.device/0, trackdisk.device/0) */
        if (!bdev && spec[di] == '/') {
            int unit = (int)ext_parse_num(spec + di + 1, NULL);
            k68_disk_t *dk = k68_blk_get(unit);
            if (dk && dk->bdev.read) {
                bdev = &dk->bdev;
                plba = 0;
                psecs = dk->total_sectors;
                secsz = dk->sector_size ? dk->sector_size : 512U;
                if (k68_strnicmp(dev_nm, "scsi", 4) == 0 || k68_strnicmp(dev_nm, "ata", 3) == 0) ro = 1;
            }
        }
        if (!bdev || psecs == 0 || secsz == 0 || secsz > 4096U) {
            dos_set_ioerr(ERR_OBJECT_NOT_FOUND);
            return -3;
        }
        int id = ext_alloc_slot();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        dos_ext_handle_t *h = &g_ext[id];
        h->kind = EXT_KIND_DEV;
        h->mode = mode;
        h->bdev = bdev;
        h->part_lba = plba;
        h->part_secs = psecs;
        h->sec_sz = secsz;
        h->dev_ro = ro;
        if (size_out) *size_out = psecs * (uint64_t)secsz;
        dos_set_ioerr(0);
        return id;
    }

    /* APIPE-Handler: command execution pipe */
    if (ext_starts_with(name, "APIPE:")) {
        const char *cmd = name + 6;
        while (*cmd == ' ' || *cmd == '\t') cmd++;
        if (!cmd[0]) { dos_set_ioerr(ERR_OBJECT_NOT_FOUND); return -3; }
        int id = ext_alloc_slot();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        dos_ext_handle_t *h = &g_ext[id];
        h->kind = EXT_KIND_APIPE;
        h->mode = mode;
        k68_strncpy(h->cmd, cmd, sizeof(h->cmd) - 1);
        if (mode == MODE_OLDFILE || mode == MODE_READWRITE) {
            uint8_t *cbuf = (uint8_t *)exec_alloc_mem(EXT_SPOOL_CAP, MEMF_PUBLIC | MEMF_CLEAR);
            if (!cbuf) { h->in_use = 0; dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
            size_t cap_len = 0;
            kcon_capture_push((char *)cbuf, EXT_SPOOL_CAP - 1U, &cap_len, 0);
            (void)dos_run_command_line(h->cmd);
            kcon_capture_pop();
            h->buf = cbuf;
            h->cap = EXT_SPOOL_CAP;
            h->len = (uint32_t)cap_len;
            h->owns_buf = 1;
            if (size_out) *size_out = h->len;
        }
        dos_set_ioerr(0);
        return id;
    }

    /* AWNPIPE-Handler: named bidirectional pipe + ARexx GUI directive ack */
    if (ext_starts_with(name, "AWNPIPE:")) {
        char pname[48];
        const char *raw = name + 8;
        size_t pi = 0;
        while (*raw && *raw != '/' && pi + 1 < sizeof(pname)) pname[pi++] = *raw++;
        pname[pi] = '\0';
        if (!pname[0]) k68_strcpy(pname, "default");
        int aid = awn_find_or_alloc(pname);
        if (aid < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        int id = ext_alloc_slot();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        dos_ext_handle_t *h = &g_ext[id];
        h->kind = EXT_KIND_AWNPIPE;
        h->mode = mode;
        h->awn_id = aid;
        dos_set_ioerr(0);
        return id;
    }

    /* HTTPS: / SSL: / TLS: / URL: handler */
    if (ext_starts_with(name, "HTTPS:") || ext_starts_with(name, "SSL:") ||
        ext_starts_with(name, "TLS:")   || ext_starts_with(name, "URL:")) {
        char url[224];
        if (ext_starts_with(name, "URL:")) {
            const char *u = name + 4;
            if (ext_starts_with(u, "http://") || ext_starts_with(u, "https://")) {
                k68_strncpy(url, u, sizeof(url) - 1);
            } else {
                k68_snprintf(url, sizeof(url), "http://%s", u);
            }
        } else {
            const char *hp = ext_starts_with(name, "HTTPS:") ? (name + 6) : (name + 4);
            if (hp[0] == '/' && hp[1] == '/') hp += 2;
            k68_snprintf(url, sizeof(url), "https://%s", hp);
        }
        uint8_t *buf = (uint8_t *)exec_alloc_mem(EXT_SPOOL_CAP, MEMF_PUBLIC | MEMF_CLEAR);
        if (!buf) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        uint32_t got_len = 0;
        int status = 0;
        int rc = net_http_get(url, (char *)buf, EXT_SPOOL_CAP - 1U, &got_len, &status);
        if (rc != 0 || got_len == 0U) {
            exec_free_mem(buf, EXT_SPOOL_CAP);
            dos_set_ioerr(ERR_OBJECT_NOT_FOUND);
            return -3;
        }
        int id = ext_alloc_slot();
        if (id < 0) { exec_free_mem(buf, EXT_SPOOL_CAP); dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        dos_ext_handle_t *h = &g_ext[id];
        h->kind = EXT_KIND_URL;
        h->mode = mode;
        h->buf = buf;
        h->cap = EXT_SPOOL_CAP;
        h->len = got_len;
        h->owns_buf = 1;
        if (size_out) *size_out = got_len;
        dos_set_ioerr(0);
        return id;
    }

    /* FTP: passive RETR handler */
    if (ext_starts_with(name, "FTP:")) {
        uint8_t *buf = NULL;
        uint32_t len = 0, cap = 0;
        if (ftp_fetch_file(name + 4, &buf, &len, &cap) != 0) {
            dos_set_ioerr(ERR_OBJECT_NOT_FOUND);
            return -3;
        }
        int id = ext_alloc_slot();
        if (id < 0) { exec_free_mem(buf, cap); dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        dos_ext_handle_t *h = &g_ext[id];
        h->kind = EXT_KIND_FTP;
        h->mode = mode;
        h->buf = buf;
        h->cap = cap;
        h->len = len;
        h->owns_buf = 1;
        if (size_out) *size_out = len;
        dos_set_ioerr(0);
        return id;
    }

    /* MIDI: stream handler */
    if (ext_starts_with(name, "MIDI:")) {
        int id = ext_alloc_slot();
        if (id < 0) { dos_set_ioerr(ERR_NO_FREE_STORE); return -3; }
        dos_ext_handle_t *h = &g_ext[id];
        h->kind = EXT_KIND_MIDI;
        h->mode = mode;
        dos_set_ioerr(0);
        return id;
    }

    /* Wave 2 Aminet handlers in .extrom (returned as ext_id 100+) */
    {
        int id2 = dos_ext2_open(name, mode, is_con_out, is_raw_out, is_nil_out, is_prt_out, size_out);
        if (id2 >= 0) return 100 + id2;
        return id2;
    }
}

LONG dos_ext_read(int ext_id, void *buf, LONG len, uint64_t *pos, int *eof) {
    if (ext_id >= 100) return dos_ext2_read(ext_id - 100, buf, len, pos, eof);
    if (ext_id < 0 || ext_id >= DOS_EXT_MAX || !g_ext[ext_id].in_use || !buf || len < 0) {
        dos_set_ioerr(ERR_OBJECT_NOT_FOUND);
        return -1;
    }
    if (len == 0) return 0;
    dos_ext_handle_t *h = &g_ext[ext_id];
    uint8_t *dst = (uint8_t *)buf;

    switch (h->kind) {
        case EXT_KIND_ID: {
            if (*pos >= h->len) { *eof = 1; return 0; }
            uint32_t avail = h->len - (uint32_t)*pos;
            uint32_t take = ((uint32_t)len < avail) ? (uint32_t)len : avail;
            k68_memcpy(dst, h->id_str + (uint32_t)*pos, take);
            *pos += take;
            if (*pos >= h->len) *eof = 1;
            dos_set_ioerr(0);
            return (LONG)take;
        }
        case EXT_KIND_MEM: {
            if (*pos >= h->mem_len) { *eof = 1; return 0; }
            uint32_t avail = h->mem_len - (uint32_t)*pos;
            uint32_t take = ((uint32_t)len < avail) ? (uint32_t)len : avail;
            k68_memcpy(dst, (const void *)(h->mem_addr + (uintptr_t)*pos), take);
            *pos += take;
            if (*pos >= h->mem_len) *eof = 1;
            dos_set_ioerr(0);
            return (LONG)take;
        }
        case EXT_KIND_DEV: {
            uint64_t total = h->part_secs * (uint64_t)h->sec_sz;
            if (*pos >= total || !h->bdev || !h->bdev->read) { *eof = 1; return 0; }
            uint64_t rem = total - *pos;
            uint32_t want = ((uint64_t)len < rem) ? (uint32_t)len : (uint32_t)rem;
            uint32_t done = 0;
            uint8_t sec[4096];
            while (done < want) {
                uint64_t cur = *pos + done;
                uint64_t lba = h->part_lba + (cur / h->sec_sz);
                uint32_t off = (uint32_t)(cur % h->sec_sz);
                if (h->bdev->read(h->bdev, lba, 1, sec) != 0) {
                    dos_set_ioerr(ERR_READ_PROTECTED);
                    return (done > 0) ? (LONG)done : -1;
                }
                uint32_t chunk = h->sec_sz - off;
                if (chunk > want - done) chunk = want - done;
                k68_memcpy(dst + done, sec + off, chunk);
                done += chunk;
            }
            *pos += done;
            dos_set_ioerr(0);
            return (LONG)done;
        }
        case EXT_KIND_APIPE:
        case EXT_KIND_URL:
        case EXT_KIND_FTP: {
            if (!h->buf || *pos >= h->len) { *eof = 1; return 0; }
            uint32_t avail = h->len - (uint32_t)*pos;
            uint32_t take = ((uint32_t)len < avail) ? (uint32_t)len : avail;
            k68_memcpy(dst, h->buf + (uint32_t)*pos, take);
            *pos += take;
            if (*pos >= h->len) *eof = 1;
            dos_set_ioerr(0);
            return (LONG)take;
        }
        case EXT_KIND_AWNPIPE: {
            if (h->awn_id < 0 || h->awn_id >= AWN_MAX_PIPES || !g_awn[h->awn_id].buf) {
                *eof = 1; return 0;
            }
            awn_pipe_t *p = &g_awn[h->awn_id];
            LONG got = 0;
            while (got < len && p->count > 0) {
                dst[got++] = p->buf[p->rpos];
                p->rpos = (p->rpos + 1U) % AWN_PIPE_CAP;
                p->count--;
            }
            dos_set_ioerr(0);
            return got;
        }
        case EXT_KIND_MIDI:
            *eof = 1;
            return 0;
        default:
            return -1;
    }
}

LONG dos_ext_write(int ext_id, const void *buf, LONG len, uint64_t *pos) {
    if (ext_id >= 100) return dos_ext2_write(ext_id - 100, buf, len, pos);
    if (ext_id < 0 || ext_id >= DOS_EXT_MAX || !g_ext[ext_id].in_use || !buf || len < 0) {
        dos_set_ioerr(ERR_OBJECT_NOT_FOUND);
        return -1;
    }
    if (len == 0) return 0;
    dos_ext_handle_t *h = &g_ext[ext_id];
    const uint8_t *src = (const uint8_t *)buf;

    switch (h->kind) {
        case EXT_KIND_ID:
        case EXT_KIND_URL:
        case EXT_KIND_FTP:
            dos_set_ioerr(ERR_FILE_PROTECTED);
            return -1;
        case EXT_KIND_MEM: {
            if (h->mem_ro) { dos_set_ioerr(ERR_FILE_PROTECTED); return -1; }
            if (*pos >= h->mem_len) return 0;
            uint32_t avail = h->mem_len - (uint32_t)*pos;
            uint32_t take = ((uint32_t)len < avail) ? (uint32_t)len : avail;
            k68_memcpy((void *)(h->mem_addr + (uintptr_t)*pos), src, take);
            *pos += take;
            dos_set_ioerr(0);
            return (LONG)take;
        }
        case EXT_KIND_DEV: {
            if (h->dev_ro || !h->bdev || !h->bdev->write) {
                dos_set_ioerr(ERR_FILE_PROTECTED);
                return -1;
            }
            uint64_t total = h->part_secs * (uint64_t)h->sec_sz;
            if (*pos >= total) return 0;
            uint64_t rem = total - *pos;
            uint32_t want = ((uint64_t)len < rem) ? (uint32_t)len : (uint32_t)rem;
            uint32_t done = 0;
            uint8_t sec[4096];
            while (done < want) {
                uint64_t cur = *pos + done;
                uint64_t lba = h->part_lba + (cur / h->sec_sz);
                uint32_t off = (uint32_t)(cur % h->sec_sz);
                uint32_t chunk = h->sec_sz - off;
                if (chunk > want - done) chunk = want - done;
                if (chunk < h->sec_sz && h->bdev->read) {
                    if (h->bdev->read(h->bdev, lba, 1, sec) != 0) break;
                }
                k68_memcpy(sec + off, src + done, chunk);
                if (h->bdev->write(h->bdev, lba, 1, sec) != 0) {
                    dos_set_ioerr(ERR_FILE_PROTECTED);
                    return (done > 0) ? (LONG)done : -1;
                }
                done += chunk;
            }
            *pos += done;
            dos_set_ioerr(0);
            return (LONG)done;
        }
        case EXT_KIND_APIPE:
            ext_spool_append(h, src, (uint32_t)len);
            dos_set_ioerr(0);
            return len;
        case EXT_KIND_AWNPIPE: {
            if (h->awn_id < 0) return -1;
            /* Acknowledge common AWNPipe GUI directives with "ok\n" */
            static const char *const k_dirs[] = {
                "title", "defg", "open", "close", "modify", "ca ", "layout", "button", "gadget", "menu", NULL
            };
            char head[16];
            size_t hl = ((size_t)len < sizeof(head) - 1) ? (size_t)len : (sizeof(head) - 1);
            k68_memcpy(head, src, hl);
            head[hl] = '\0';
            int is_dir = 0;
            for (int i = 0; k_dirs[i]; i++) {
                if (ext_starts_with(head, k_dirs[i])) { is_dir = 1; break; }
            }
            if (is_dir) {
                awn_push_bytes(h->awn_id, (const uint8_t *)"ok\n", 3U);
            } else {
                awn_push_bytes(h->awn_id, src, (uint32_t)len);
            }
            dos_set_ioerr(0);
            return len;
        }
        case EXT_KIND_MIDI: {
            for (LONG i = 0; i < len; i++) {
                uint8_t b = src[i];
                if (b == 0xF0U) { h->in_sysex = 1; continue; }
                if (b == 0xF7U) {
                    if (h->in_sysex) { midi_send_test_sysex(0U); h->in_sysex = 0; }
                    continue;
                }
                if (h->in_sysex) continue;
                if (b & 0x80U) {
                    h->midi_state[0] = b;
                    h->midi_pos = 1;
                } else if (h->midi_pos > 0 && h->midi_pos < 3) {
                    h->midi_state[h->midi_pos++] = b;
                    if (h->midi_pos == 3) {
                        uint8_t st = h->midi_state[0];
                        if ((st & 0xF0U) == 0x90U && h->midi_state[2] > 0) {
                            midi_send_test_note(0U, (uint8_t)(st & 0x0FU), h->midi_state[1], h->midi_state[2]);
                        }
                        h->midi_pos = 1; /* running status */
                    }
                }
            }
            dos_set_ioerr(0);
            return len;
        }
        default:
            return -1;
    }
}

LONG dos_ext_seek(int ext_id, LONG offset, LONG mode, uint64_t *pos, uint64_t size) {
    if (ext_id >= 100) return dos_ext2_seek(ext_id - 100, offset, mode, pos, size);
    if (ext_id < 0 || ext_id >= DOS_EXT_MAX || !g_ext[ext_id].in_use) {
        dos_set_ioerr(ERR_OBJECT_NOT_FOUND);
        return -1;
    }
    dos_ext_handle_t *h = &g_ext[ext_id];
    if (h->kind == EXT_KIND_AWNPIPE || h->kind == EXT_KIND_MIDI) return 0;
    LONG old = (LONG)*pos;
    int64_t np = (int64_t)*pos;
    if (mode == OFFSET_BEGINNING) np = offset;
    else if (mode == OFFSET_CURRENT) np = (int64_t)*pos + offset;
    else if (mode == OFFSET_END) np = (int64_t)size + offset;
    if (np < 0) np = 0;
    if ((uint64_t)np > size) np = (int64_t)size;
    *pos = (uint64_t)np;
    dos_set_ioerr(0);
    return old;
}

void dos_ext_close(int ext_id) {
    if (ext_id >= 100) { dos_ext2_close(ext_id - 100); return; }
    if (ext_id < 0 || ext_id >= DOS_EXT_MAX || !g_ext[ext_id].in_use) return;
    dos_ext_handle_t *h = &g_ext[ext_id];
    if (h->kind == EXT_KIND_APIPE && h->mode == MODE_NEWFILE && h->cmd[0]) {
        size_t dummy = 0;
        kcon_capture_push(NULL, 0, &dummy, 1);
        (void)dos_run_command_line(h->cmd);
        kcon_capture_pop();
    }
    if (h->buf && h->owns_buf && h->cap > 0) {
        exec_free_mem(h->buf, h->cap);
    }
    k68_memset(h, 0, sizeof(*h));
}
