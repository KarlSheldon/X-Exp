/*
 * Clean-room Google Drive Virtual Filesystem (GDRIVE: / GD0: / /mnt/gdrive).
 * Provides an in-kernel cached read/write tree & ordered mutation journal
 * backed by user-space /usr/sbin/gdrived via SYS_AMIGA_LVO ops 16..23.
 */
#include "k68_kernel.h"
#include "gdrive_ipc.h"

extern void wb_desktop_refresh_volumes(void);
extern bool posix_in_user_syscall(void);

typedef struct {
    char     file_id[64];
    char     path[192];
    char     parent[192];
    char     name[128];
    char     mime[64];
    uint32_t size;
    uint32_t mtime;
    uint8_t  is_dir;
    uint8_t  loaded;
    uint8_t *data;
    uint32_t data_cap;
} gd_node_t;

typedef struct {
    uint32_t op;
    uint8_t  is_dir;
    char     file_id[64];
    char     path[192];
    char     new_path[192];
    char     old_parent[192];
} gd_op_t;

typedef struct {
    bool      mounted;
    bool      auto_sync;
    bool      sync_in_progress;
    char      label[36];
    char      email[96];
    char      api_base[192];
    uint64_t  total_bytes;
    uint64_t  used_bytes;
    uint32_t  last_sync_sec;
    gd_node_t *nodes;
    int       node_cnt;
    int       node_cap;
    gd_op_t   *ops;
    int       op_cnt;
    int       op_cap;
    uint32_t  next_ino;
    bool      head_inflight;
    gd_op_t   inflight_op;
} gd_state_t;

static gd_state_t g_gd;

static void gd_split_parent(const char *full, char *parent, size_t psz, char *base, size_t bsz) {
    const char *sl = NULL;
    for (const char *s = full; *s; s++) {
        if (*s == '/') sl = s;
    }
    if (!sl || sl == full) {
        k68_strncpy(parent, "/", psz);
        k68_strncpy(base, (sl == full) ? (full + 1) : full, bsz);
    } else {
        size_t pl = (size_t)(sl - full);
        if (pl >= psz) pl = psz - 1;
        k68_memcpy(parent, full, pl);
        parent[pl] = '\0';
        k68_strncpy(base, sl + 1, bsz);
    }
}

static void gd_norm_path(const char *in, char *out, size_t sz) {
    if (!out || sz == 0) return;
    if (!in || !in[0] || k68_strcmp(in, "/") == 0) {
        k68_strncpy(out, "/", sz);
        return;
    }
    size_t op = 0;
    if (in[0] != '/') out[op++] = '/';
    for (size_t i = 0; in[i] && op + 1 < sz; i++) {
        char ch = (in[i] == '\\') ? '/' : in[i];
        if (ch == '/' && op > 0 && out[op - 1] == '/') continue;
        out[op++] = ch;
    }
    while (op > 1 && out[op - 1] == '/') op--;
    out[op] = '\0';
}

static int gd_find_node(const char *norm_path) {
    if (!norm_path || !g_gd.nodes) return -1;
    for (int i = 0; i < g_gd.node_cnt; i++) {
        if (k68_stricmp(g_gd.nodes[i].path, norm_path) == 0) return i;
    }
    return -1;
}

static const char *gd_parent_id_for_path(const char *norm_path) {
    char par[192], base[128];
    gd_split_parent(norm_path, par, sizeof(par), base, sizeof(base));
    if (k68_strcmp(par, "/") == 0) return "root";
    int idx = gd_find_node(par);
    if (idx >= 0 && g_gd.nodes[idx].file_id[0]) return g_gd.nodes[idx].file_id;
    return "root";
}

static gd_node_t *gd_ensure_node(const char *raw_path, uint8_t is_dir, bool create_parents) {
    char norm[192], par[192], base[128];
    gd_norm_path(raw_path, norm, sizeof(norm));
    if (k68_strcmp(norm, "/") == 0) return NULL;
    gd_split_parent(norm, par, sizeof(par), base, sizeof(base));
    if (create_parents && k68_strcmp(par, "/") != 0 && gd_find_node(par) < 0) {
        (void)gd_ensure_node(par, 1, true);
    }
    int ex = gd_find_node(norm);
    if (ex >= 0) {
        if (!is_dir) g_gd.nodes[ex].is_dir = 0;
        return &g_gd.nodes[ex];
    }
    if (g_gd.node_cnt >= g_gd.node_cap) {
        int nc = g_gd.node_cap ? (g_gd.node_cap * 2) : 32;
        gd_node_t *nn = (gd_node_t *)k68_zalloc((size_t)nc * sizeof(gd_node_t));
        if (!nn) return NULL;
        if (g_gd.nodes) {
            k68_memcpy(nn, g_gd.nodes, (size_t)g_gd.node_cnt * sizeof(gd_node_t));
            k68_free(g_gd.nodes);
        }
        g_gd.nodes = nn;
        g_gd.node_cap = nc;
    }
    gd_node_t *nd = &g_gd.nodes[g_gd.node_cnt++];
    k68_memset(nd, 0, sizeof(*nd));
    k68_strncpy(nd->path, norm, sizeof(nd->path) - 1);
    k68_strncpy(nd->parent, par, sizeof(nd->parent) - 1);
    k68_strncpy(nd->name, base, sizeof(nd->name) - 1);
    nd->is_dir = is_dir;
    nd->mtime = k68_rtc_now_sec();
    return nd;
}

static void gd_free_node_data(gd_node_t *nd) {
    if (nd && nd->data) {
        k68_free(nd->data);
        nd->data = NULL;
        nd->data_cap = 0;
    }
}

static void gd_clear_nodes(void) {
    if (g_gd.nodes) {
        for (int i = 0; i < g_gd.node_cnt; i++) {
            gd_free_node_data(&g_gd.nodes[i]);
        }
        k68_free(g_gd.nodes);
        g_gd.nodes = NULL;
    }
    g_gd.node_cnt = 0;
    g_gd.node_cap = 0;
}

static void gd_clear_ops(void) {
    if (g_gd.ops) {
        k68_free(g_gd.ops);
        g_gd.ops = NULL;
    }
    g_gd.op_cnt = 0;
    g_gd.op_cap = 0;
    g_gd.head_inflight = false;
}

static void gd_op_remove_at(int idx) {
    if (idx < 0 || idx >= g_gd.op_cnt) return;
    for (int i = idx; i < g_gd.op_cnt - 1; i++) {
        g_gd.ops[i] = g_gd.ops[i + 1];
    }
    g_gd.op_cnt--;
}

static int gd_enqueue_op(uint32_t op, uint8_t is_dir, const char *file_id,
                         const char *path, const char *new_path, const char *old_parent) {
    if (g_gd.sync_in_progress) return 0;

    /* Coalesce repeated WRITE onto trailing CREATE or WRITE for the same path */
    if (op == GD_OP_WRITE && g_gd.op_cnt > 0) {
        gd_op_t *tail = &g_gd.ops[g_gd.op_cnt - 1];
        if ((tail->op == GD_OP_CREATE || tail->op == GD_OP_WRITE) &&
            k68_stricmp(tail->path, path) == 0) {
            return 0;
        }
    }

    if (g_gd.op_cnt >= g_gd.op_cap) {
        int nc = g_gd.op_cap ? (g_gd.op_cap * 2) : 32;
        gd_op_t *no = (gd_op_t *)k68_zalloc((size_t)nc * sizeof(gd_op_t));
        if (!no) return -12;
        if (g_gd.ops) {
            k68_memcpy(no, g_gd.ops, (size_t)g_gd.op_cnt * sizeof(gd_op_t));
            k68_free(g_gd.ops);
        }
        g_gd.ops = no;
        g_gd.op_cap = nc;
    }
    gd_op_t *e = &g_gd.ops[g_gd.op_cnt++];
    k68_memset(e, 0, sizeof(*e));
    e->op = op;
    e->is_dir = is_dir;
    if (file_id)    k68_strncpy(e->file_id, file_id, sizeof(e->file_id) - 1);
    if (path)       k68_strncpy(e->path, path, sizeof(e->path) - 1);
    if (new_path)   k68_strncpy(e->new_path, new_path, sizeof(e->new_path) - 1);
    if (old_parent) k68_strncpy(e->old_parent, old_parent, sizeof(e->old_parent) - 1);
    return 0;
}

static bool gd_has_prefix_ci(const char *s, const char *pref) {
    size_t pl = k68_strlen(pref);
    return k68_strnicmp(s, pref, pl) == 0 && (s[pl] == '\0' || s[pl] == '/');
}

static void gd_rewrite_prefix(char *dst, size_t dsz, const char *old_pref, const char *new_pref) {
    size_t ol = k68_strlen(old_pref);
    char tmp[192];
    k68_snprintf(tmp, sizeof(tmp), "%s%s", new_pref, dst + ol);
    k68_strncpy(dst, tmp, dsz - 1);
    dst[dsz - 1] = '\0';
}

/* ==================== fs_driver_t Implementation ==================== */
static void gd_drv_unmount(fs_mount_t *m) {
    if (m) k68_free(m);
}

static int gd_drv_stat(fs_mount_t *m, const char *path, fs_stat_t *st) {
    (void)m;
    if (!g_gd.mounted || !st) return -2;
    char norm[192];
    gd_norm_path(path, norm, sizeof(norm));
    k68_memset(st, 0, sizeof(*st));
    if (k68_strcmp(norm, "/") == 0) {
        st->ino = 1;
        st->mode = FS_MODE_IFDIR | 0755U;
        st->mtime = g_gd.last_sync_sec ? g_gd.last_sync_sec : k68_rtc_now_sec();
        return 0;
    }
    int idx = gd_find_node(norm);
    if (idx < 0) return -2;
    gd_node_t *nd = &g_gd.nodes[idx];
    st->ino = (uint32_t)(idx + 2);
    st->mode = nd->is_dir ? (FS_MODE_IFDIR | 0755U) : (FS_MODE_IFREG | 0644U);
    st->size = nd->size;
    st->mtime = nd->mtime;
    return 0;
}

static int gd_drv_stat_exact(fs_mount_t *m, const char *path, fs_stat_t *st, bool follow_last) {
    (void)follow_last;
    return gd_drv_stat(m, path, st);
}

static int gd_drv_readdir(fs_mount_t *m, const char *path, fs_dirent_t *ents, int max_e) {
    (void)m;
    if (!g_gd.mounted || !ents || max_e <= 0) return -2;
    char norm[192];
    gd_norm_path(path, norm, sizeof(norm));
    if (k68_strcmp(norm, "/") != 0) {
        int di = gd_find_node(norm);
        if (di < 0 || !g_gd.nodes[di].is_dir) return -2;
    }
    int cnt = 0;
    for (int i = 0; i < g_gd.node_cnt && cnt < max_e; i++) {
        if (k68_stricmp(g_gd.nodes[i].parent, norm) == 0) {
            k68_memset(&ents[cnt], 0, sizeof(ents[cnt]));
            k68_strncpy(ents[cnt].name, g_gd.nodes[i].name, sizeof(ents[cnt].name) - 1);
            ents[cnt].ino = (uint32_t)(i + 2);
            ents[cnt].is_dir = g_gd.nodes[i].is_dir;
            ents[cnt].size = g_gd.nodes[i].size;
            cnt++;
        }
    }
    return cnt;
}

static int gd_drv_read_file(fs_mount_t *m, const char *path, uint64_t off,
                            void *buf, uint32_t len, uint32_t *out_read) {
    (void)m;
    if (out_read) *out_read = 0;
    if (!g_gd.mounted) return -2;
    char norm[192];
    gd_norm_path(path, norm, sizeof(norm));
    int idx = gd_find_node(norm);
    if (idx < 0 || g_gd.nodes[idx].is_dir) return -2;
    gd_node_t *nd = &g_gd.nodes[idx];

    if (!nd->loaded && nd->size > 0 && nd->file_id[0] &&
        !g_gd.sync_in_progress && !posix_in_user_syscall()) {
        char cmd_args[240];
        k68_snprintf(cmd_args, sizeof(cmd_args), "--fetch \"%s\"", norm);
        g_gd.sync_in_progress = true;
        (void)exec_any_binary("/usr/sbin/gdrived", cmd_args);
        g_gd.sync_in_progress = false;
        idx = gd_find_node(norm);
        if (idx < 0) return -2;
        nd = &g_gd.nodes[idx];
    }

    if (off >= nd->size || len == 0 || !nd->data) return 0;
    uint32_t avail = nd->size - (uint32_t)off;
    uint32_t take = (len < avail) ? len : avail;
    k68_memcpy(buf, nd->data + (uint32_t)off, take);
    if (out_read) *out_read = take;
    return 0;
}

static int gd_ensure_capacity(gd_node_t *nd, uint32_t need) {
    if (need > GD_MAX_PAYLOAD_BYTES) return -27; /* EFBIG */
    if (need <= nd->data_cap) return 0;
    uint32_t nc = nd->data_cap ? nd->data_cap : 1024U;
    while (nc < need) {
        if (nc >= GD_MAX_PAYLOAD_BYTES / 2U) { nc = GD_MAX_PAYLOAD_BYTES; break; }
        nc *= 2U;
    }
    uint8_t *nb = (uint8_t *)k68_zalloc(nc);
    if (!nb) return -12;
    if (nd->data && nd->size > 0) {
        uint32_t cp = (nd->size < nc) ? nd->size : nc;
        k68_memcpy(nb, nd->data, cp);
    }
    if (nd->data) k68_free(nd->data);
    nd->data = nb;
    nd->data_cap = nc;
    return 0;
}

static int gd_drv_create(fs_mount_t *m, const char *path, uint32_t mode);

static int gd_drv_write_file(fs_mount_t *m, const char *path, uint64_t off,
                             const void *buf, uint32_t len, uint32_t *out_written) {
    (void)m;
    if (out_written) *out_written = 0;
    if (!g_gd.mounted) return -2;
    char norm[192];
    gd_norm_path(path, norm, sizeof(norm));
    int idx = gd_find_node(norm);
    if (idx < 0) {
        int crc = gd_drv_create(m, norm, 0644U);
        if (crc != 0) return crc;
        idx = gd_find_node(norm);
        if (idx < 0) return -2;
    }
    gd_node_t *nd = &g_gd.nodes[idx];
    if (nd->is_dir) return -21;
    if (off > GD_MAX_PAYLOAD_BYTES || len > GD_MAX_PAYLOAD_BYTES - (uint32_t)off) return -27;
    uint32_t end = (uint32_t)off + len;
    if (end > 0) {
        int rc = gd_ensure_capacity(nd, end);
        if (rc != 0) return rc;
        if (len > 0 && buf) k68_memcpy(nd->data + (uint32_t)off, buf, len);
    }
    if (end > nd->size) nd->size = end;
    nd->loaded = 1;
    nd->mtime = k68_rtc_now_sec();
    if (out_written) *out_written = len;
    (void)gd_enqueue_op(GD_OP_WRITE, 0, nd->file_id, norm, NULL, NULL);
    return 0;
}

static int gd_drv_create(fs_mount_t *m, const char *path, uint32_t mode) {
    (void)m; (void)mode;
    if (!g_gd.mounted) return -2;
    char norm[192], par[192], base[128];
    gd_norm_path(path, norm, sizeof(norm));
    if (k68_strcmp(norm, "/") == 0) return -17;
    gd_split_parent(norm, par, sizeof(par), base, sizeof(base));
    if (k68_strcmp(par, "/") != 0) {
        int pi = gd_find_node(par);
        if (pi < 0 || !g_gd.nodes[pi].is_dir) return -2;
    }
    if (gd_find_node(norm) >= 0) return -17;
    gd_node_t *nd = gd_ensure_node(norm, 0, false);
    if (!nd) return -12;
    nd->size = 0;
    nd->loaded = 1;
    k68_strcpy(nd->mime, "application/octet-stream");
    (void)gd_enqueue_op(GD_OP_CREATE, 0, "", norm, NULL, NULL);
    return 0;
}

static int gd_drv_mkdir(fs_mount_t *m, const char *path, uint32_t mode) {
    (void)m; (void)mode;
    if (!g_gd.mounted) return -2;
    char norm[192], par[192], base[128];
    gd_norm_path(path, norm, sizeof(norm));
    if (k68_strcmp(norm, "/") == 0) return -17;
    gd_split_parent(norm, par, sizeof(par), base, sizeof(base));
    if (k68_strcmp(par, "/") != 0) {
        int pi = gd_find_node(par);
        if (pi < 0 || !g_gd.nodes[pi].is_dir) return -2;
    }
    if (gd_find_node(norm) >= 0) return -17;
    gd_node_t *nd = gd_ensure_node(norm, 1, false);
    if (!nd) return -12;
    nd->loaded = 1;
    k68_strcpy(nd->mime, "application/vnd.google-apps.folder");
    (void)gd_enqueue_op(GD_OP_MKDIR, 1, "", norm, NULL, NULL);
    return 0;
}

static void gd_cancel_unpushed_for_path(const char *norm) {
    for (int i = g_gd.op_cnt - 1; i >= 0; i--) {
        if (k68_stricmp(g_gd.ops[i].path, norm) == 0 && g_gd.ops[i].op != GD_OP_DELETE) {
            gd_op_remove_at(i);
        }
    }
}

static int gd_drv_unlink(fs_mount_t *m, const char *path) {
    (void)m;
    if (!g_gd.mounted) return -2;
    char norm[192];
    gd_norm_path(path, norm, sizeof(norm));
    int idx = gd_find_node(norm);
    if (idx < 0) return -2;
    if (g_gd.nodes[idx].is_dir) return -21;

    char fid[64];
    k68_strncpy(fid, g_gd.nodes[idx].file_id, sizeof(fid) - 1);
    fid[sizeof(fid) - 1] = '\0';
    gd_free_node_data(&g_gd.nodes[idx]);
    for (int i = idx; i < g_gd.node_cnt - 1; i++) g_gd.nodes[i] = g_gd.nodes[i + 1];
    g_gd.node_cnt--;

    gd_cancel_unpushed_for_path(norm);
    if (fid[0]) {
        (void)gd_enqueue_op(GD_OP_DELETE, 0, fid, norm, NULL, NULL);
    }
    return 0;
}

static int gd_drv_rmdir(fs_mount_t *m, const char *path) {
    (void)m;
    if (!g_gd.mounted) return -2;
    char norm[192];
    gd_norm_path(path, norm, sizeof(norm));
    if (k68_strcmp(norm, "/") == 0) return -16;
    int idx = gd_find_node(norm);
    if (idx < 0) return -2;
    if (!g_gd.nodes[idx].is_dir) return -20;
    for (int i = 0; i < g_gd.node_cnt; i++) {
        if (k68_stricmp(g_gd.nodes[i].parent, norm) == 0) return -39; /* ENOTEMPTY */
    }

    char fid[64];
    k68_strncpy(fid, g_gd.nodes[idx].file_id, sizeof(fid) - 1);
    fid[sizeof(fid) - 1] = '\0';
    for (int i = idx; i < g_gd.node_cnt - 1; i++) g_gd.nodes[i] = g_gd.nodes[i + 1];
    g_gd.node_cnt--;

    gd_cancel_unpushed_for_path(norm);
    if (fid[0]) {
        (void)gd_enqueue_op(GD_OP_DELETE, 1, fid, norm, NULL, NULL);
    }
    return 0;
}

static int gd_drv_rename(fs_mount_t *m, const char *oldp, const char *newp) {
    (void)m;
    if (!g_gd.mounted) return -2;
    char onorm[192], nnorm[192], npar[192], nbase[128];
    gd_norm_path(oldp, onorm, sizeof(onorm));
    gd_norm_path(newp, nnorm, sizeof(nnorm));
    int idx = gd_find_node(onorm);
    if (idx < 0) return -2;
    if (k68_stricmp(onorm, nnorm) == 0) return 0;

    gd_split_parent(nnorm, npar, sizeof(npar), nbase, sizeof(nbase));
    if (k68_strcmp(npar, "/") != 0) {
        int pi = gd_find_node(npar);
        if (pi < 0 || !g_gd.nodes[pi].is_dir) return -2;
    }

    /* Replace existing target file if present */
    int ex = gd_find_node(nnorm);
    if (ex >= 0) {
        if (g_gd.nodes[ex].is_dir) return -21;
        (void)gd_drv_unlink(m, nnorm);
        idx = gd_find_node(onorm);
        if (idx < 0) return -2;
    }

    gd_node_t *nd = &g_gd.nodes[idx];
    uint8_t was_dir = nd->is_dir;
    char fid[64], old_par[192];
    k68_strncpy(fid, nd->file_id, sizeof(fid) - 1);
    fid[sizeof(fid) - 1] = '\0';
    k68_strncpy(old_par, nd->parent, sizeof(old_par) - 1);
    old_par[sizeof(old_par) - 1] = '\0';

    k68_strncpy(nd->path, nnorm, sizeof(nd->path) - 1);
    k68_strncpy(nd->parent, npar, sizeof(nd->parent) - 1);
    k68_strncpy(nd->name, nbase, sizeof(nd->name) - 1);
    nd->mtime = k68_rtc_now_sec();

    if (was_dir) {
        for (int i = 0; i < g_gd.node_cnt; i++) {
            if (i == idx) continue;
            if (gd_has_prefix_ci(g_gd.nodes[i].path, onorm)) {
                gd_rewrite_prefix(g_gd.nodes[i].path, sizeof(g_gd.nodes[i].path), onorm, nnorm);
                char dp[192], db[128];
                gd_split_parent(g_gd.nodes[i].path, dp, sizeof(dp), db, sizeof(db));
                k68_strncpy(g_gd.nodes[i].parent, dp, sizeof(g_gd.nodes[i].parent) - 1);
            }
        }
    }

    /* Update any un-pushed ops referencing old path (e.g., CREATE followed by RENAME before sync) */
    bool rewrote_create = false;
    for (int i = 0; i < g_gd.op_cnt; i++) {
        if (gd_has_prefix_ci(g_gd.ops[i].path, onorm)) {
            if (!fid[0] && k68_stricmp(g_gd.ops[i].path, onorm) == 0 &&
                (g_gd.ops[i].op == GD_OP_CREATE || g_gd.ops[i].op == GD_OP_MKDIR)) {
                rewrote_create = true;
            }
            gd_rewrite_prefix(g_gd.ops[i].path, sizeof(g_gd.ops[i].path), onorm, nnorm);
        }
        if (g_gd.ops[i].new_path[0] && gd_has_prefix_ci(g_gd.ops[i].new_path, onorm)) {
            gd_rewrite_prefix(g_gd.ops[i].new_path, sizeof(g_gd.ops[i].new_path), onorm, nnorm);
        }
    }

    if (fid[0] && !rewrote_create) {
        (void)gd_enqueue_op(GD_OP_RENAME, was_dir, fid, onorm, nnorm, old_par);
    }
    return 0;
}

static int gd_drv_truncate(fs_mount_t *m, const char *path, uint64_t size) {
    (void)m;
    if (!g_gd.mounted) return -2;
    char norm[192];
    gd_norm_path(path, norm, sizeof(norm));
    int idx = gd_find_node(norm);
    if (idx < 0 || g_gd.nodes[idx].is_dir) return -2;
    if (size > GD_MAX_PAYLOAD_BYTES) return -27;
    gd_node_t *nd = &g_gd.nodes[idx];
    uint32_t ns = (uint32_t)size;
    if (ns > nd->size) {
        int rc = gd_ensure_capacity(nd, ns);
        if (rc != 0) return rc;
        k68_memset(nd->data + nd->size, 0, ns - nd->size);
    }
    nd->size = ns;
    nd->loaded = 1;
    nd->mtime = k68_rtc_now_sec();
    (void)gd_enqueue_op(GD_OP_WRITE, 0, nd->file_id, norm, NULL, NULL);
    return 0;
}

static int gd_drv_chmod(fs_mount_t *m, const char *path, uint32_t mode) {
    (void)m; (void)path; (void)mode;
    return g_gd.mounted ? 0 : -2;
}

static int gd_drv_set_mtime(fs_mount_t *m, const char *path, uint64_t mtime) {
    (void)m;
    if (!g_gd.mounted) return -2;
    char norm[192];
    gd_norm_path(path, norm, sizeof(norm));
    int idx = gd_find_node(norm);
    if (idx < 0) return -2;
    g_gd.nodes[idx].mtime = (uint32_t)mtime;
    return 0;
}

static int gd_drv_statfs(fs_mount_t *m, uint64_t *total_bytes, uint64_t *free_bytes, char *label_out) {
    (void)m;
    if (!g_gd.mounted) return -2;
    uint64_t tot = g_gd.total_bytes ? g_gd.total_bytes : (15ULL * 1024ULL * 1024ULL * 1024ULL);
    uint64_t fr = (tot > g_gd.used_bytes) ? (tot - g_gd.used_bytes) : 0ULL;
    if (total_bytes) *total_bytes = tot;
    if (free_bytes)  *free_bytes  = fr;
    if (label_out)   k68_strncpy(label_out, g_gd.label[0] ? g_gd.label : "GoogleDrive", 35);
    return 0;
}

const fs_driver_t g_gdrive_driver = {
    "GDRIVE",
    FS_TYPE_GDRIVE,
    false,
    NULL,
    NULL,
    gd_drv_unmount,
    gd_drv_stat,
    gd_drv_readdir,
    gd_drv_read_file,
    gd_drv_write_file,
    gd_drv_create,
    gd_drv_mkdir,
    gd_drv_unlink,
    gd_drv_rmdir,
    gd_drv_rename,
    gd_drv_truncate,
    NULL,
    NULL,
    NULL,
    gd_drv_stat,
    gd_drv_chmod,
    NULL,
    NULL,
    NULL,
    gd_drv_statfs,
    gd_drv_set_mtime,
    NULL,
    NULL,
    gd_drv_stat_exact
};

static void gd_virt_cleanup(void *ctx) {
    (void)ctx;
}

/* ==================== Public Kernel / IPC API ==================== */
int gdrive_vfs_mount(const gdrive_ipc_mount_t *req) {
    const char *lbl = (req && req->label[0]) ? req->label : "GoogleDrive";
    if (!g_gd.mounted) {
        k68_mount_t *slot = vfs_alloc_mount_slot();
        if (!slot) return -28;
        fs_mount_t *fm = (fs_mount_t *)k68_zalloc(sizeof(fs_mount_t));
        if (!fm) return -12;
        fm->drv = &g_gdrive_driver;
        fm->fs_type = FS_TYPE_GDRIVE;
        k68_strncpy(fm->label, lbl, sizeof(fm->label) - 1);

        slot->mnt = fm;
        k68_strcpy(slot->dev_name, "GDRIVE");
        k68_strcpy(slot->mount_path, "/mnt/gdrive");
        k68_strcpy(slot->disk_name, "cloud");
        k68_strcpy(slot->backing_path, "gdrive://drive/v3");
        slot->is_virtual = true;
        slot->virt_ctx = &g_gd;
        slot->virt_cleanup = gd_virt_cleanup;
        slot->buffers = 64;
        vfs_commit_mount_slot(slot);
        (void)vfs_assign_set("GD0", "/mnt/gdrive", NULL);
        g_gd.mounted = true;
    } else {
        for (int i = 0; i < vfs_mount_count(); i++) {
            k68_mount_t *mt = vfs_get_mount(i);
            if (mt && k68_stricmp(mt->dev_name, "GDRIVE") == 0 && mt->mnt) {
                k68_strncpy(mt->mnt->label, lbl, sizeof(mt->mnt->label) - 1);
                break;
            }
        }
    }

    k68_strncpy(g_gd.label, lbl, sizeof(g_gd.label) - 1);
    if (req) {
        k68_strncpy(g_gd.email, req->email, sizeof(g_gd.email) - 1);
        k68_strncpy(g_gd.api_base, req->api_base, sizeof(g_gd.api_base) - 1);
        g_gd.total_bytes = ((uint64_t)req->total_hi << 32) | (uint64_t)req->total_lo;
        g_gd.used_bytes  = ((uint64_t)req->used_hi << 32)  | (uint64_t)req->used_lo;
        g_gd.auto_sync   = (req->auto_sync != 0);
    }
    g_gd.last_sync_sec = k68_rtc_now_sec();
    wb_desktop_refresh_volumes();
    return 0;
}

int gdrive_vfs_unmount(void) {
    if (!g_gd.mounted) return 0;
    g_gd.mounted = false;
    for (int i = 0; i < vfs_mount_count(); i++) {
        k68_mount_t *mt = vfs_get_mount(i);
        if (mt && k68_stricmp(mt->dev_name, "GDRIVE") == 0) {
            (void)vfs_remove_mount_slot(i);
            break;
        }
    }
    (void)vfs_assign_remove("GD0");
    gd_clear_ops();
    gd_clear_nodes();
    g_gd.email[0] = '\0';
    g_gd.api_base[0] = '\0';
    g_gd.total_bytes = 0;
    g_gd.used_bytes = 0;
    wb_desktop_refresh_volumes();
    return 0;
}

void gdrive_vfs_clear_tree(void) {
    gd_clear_ops();
    gd_clear_nodes();
}

int gdrive_vfs_put_node(const gdrive_ipc_node_t *in, const uint8_t *payload, uint32_t plen) {
    if (!in || !in->path[0]) return -22;
    gd_node_t *nd = gd_ensure_node(in->path, in->is_dir ? 1 : 0, true);
    if (!nd) return -12;
    if (in->file_id[0]) k68_strncpy(nd->file_id, in->file_id, sizeof(nd->file_id) - 1);
    if (in->mime[0])    k68_strncpy(nd->mime, in->mime, sizeof(nd->mime) - 1);
    nd->size = in->size;
    if (in->mtime) nd->mtime = in->mtime;
    nd->is_dir = in->is_dir ? 1 : 0;
    if (in->loaded) {
        gd_free_node_data(nd);
        if (plen > 0 && payload) {
            if (plen > GD_MAX_PAYLOAD_BYTES) return -27;
            uint8_t *buf = (uint8_t *)k68_malloc(plen);
            if (!buf) return -12;
            k68_memcpy(buf, payload, plen);
            nd->data = buf;
            nd->data_cap = plen;
            nd->size = plen;
        }
        nd->loaded = 1;
    }
    return 0;
}

int gdrive_vfs_pop_op(gdrive_ipc_op_t *out, uint8_t *data_out, uint32_t data_cap, uint32_t *out_len) {
    if (out_len) *out_len = 0;
    if (!out) return -22;
    uint32_t saved_va = out->data_va;
    uint32_t saved_cap = out->data_cap;
    k68_memset(out, 0, sizeof(*out));
    out->data_va = saved_va;
    out->data_cap = saved_cap;
    if (g_gd.op_cnt <= 0) return 0; /* 0 = queue empty */

    gd_op_t *e = &g_gd.ops[0];
    out->op = e->op;
    out->is_dir = e->is_dir;
    k68_strncpy(out->path, e->path, sizeof(out->path) - 1);
    k68_strncpy(out->new_path, e->new_path, sizeof(out->new_path) - 1);

    int idx = gd_find_node(e->path);
    if (e->op == GD_OP_RENAME && e->new_path[0]) {
        idx = gd_find_node(e->new_path);
    }
    if (e->file_id[0]) {
        k68_strncpy(out->file_id, e->file_id, sizeof(out->file_id) - 1);
    } else if (idx >= 0 && g_gd.nodes[idx].file_id[0]) {
        k68_strncpy(out->file_id, g_gd.nodes[idx].file_id, sizeof(out->file_id) - 1);
    }

    if (e->op == GD_OP_RENAME) {
        const char *op_id = "root";
        if (e->old_parent[0] && k68_strcmp(e->old_parent, "/") != 0) {
            int pi = gd_find_node(e->old_parent);
            if (pi >= 0 && g_gd.nodes[pi].file_id[0]) op_id = g_gd.nodes[pi].file_id;
        }
        k68_strncpy(out->parent_id, op_id, sizeof(out->parent_id) - 1);
        k68_strncpy(out->new_parent_id, gd_parent_id_for_path(e->new_path), sizeof(out->new_parent_id) - 1);
    } else {
        k68_strncpy(out->parent_id, gd_parent_id_for_path(e->path), sizeof(out->parent_id) - 1);
    }

    if ((e->op == GD_OP_CREATE || e->op == GD_OP_WRITE) && idx >= 0 && !g_gd.nodes[idx].is_dir) {
        out->size = g_gd.nodes[idx].size;
        if (g_gd.nodes[idx].data && g_gd.nodes[idx].size > 0 && data_out) {
            uint32_t cp = (g_gd.nodes[idx].size < data_cap) ? g_gd.nodes[idx].size : data_cap;
            k68_memcpy(data_out, g_gd.nodes[idx].data, cp);
            out->data_len = cp;
            if (out_len) *out_len = cp;
        }
    }

    g_gd.inflight_op = *e;
    g_gd.head_inflight = true;
    return 1; /* 1 = op populated */
}

int gdrive_vfs_ack_op(const gdrive_ipc_ack_t *ack) {
    if (!ack) return -22;
    if (ack->ok && ack->assigned_id[0] && ack->path[0]) {
        char norm[192];
        gd_norm_path(ack->path, norm, sizeof(norm));
        int idx = gd_find_node(norm);
        if (idx >= 0) {
            k68_strncpy(g_gd.nodes[idx].file_id, ack->assigned_id, sizeof(g_gd.nodes[idx].file_id) - 1);
        }
    }
    if (g_gd.head_inflight && g_gd.op_cnt > 0) {
        gd_op_remove_at(0);
        g_gd.head_inflight = false;
    } else if (ack->path[0] && g_gd.op_cnt > 0) {
        for (int i = 0; i < g_gd.op_cnt; i++) {
            if (k68_stricmp(g_gd.ops[i].path, ack->path) == 0) {
                gd_op_remove_at(i);
                break;
            }
        }
    }
    if (ack->ok) g_gd.last_sync_sec = k68_rtc_now_sec();
    return 0;
}

void gdrive_vfs_get_status(gdrive_ipc_status_t *out) {
    if (!out) return;
    k68_memset(out, 0, sizeof(*out));
    out->mounted       = g_gd.mounted ? 1U : 0U;
    out->node_cnt      = (uint32_t)g_gd.node_cnt;
    out->pending_ops   = (uint32_t)g_gd.op_cnt;
    out->auto_sync     = g_gd.auto_sync ? 1U : 0U;
    out->total_hi      = (uint32_t)(g_gd.total_bytes >> 32);
    out->total_lo      = (uint32_t)(g_gd.total_bytes & 0xFFFFFFFFULL);
    out->used_hi       = (uint32_t)(g_gd.used_bytes >> 32);
    out->used_lo       = (uint32_t)(g_gd.used_bytes & 0xFFFFFFFFULL);
    out->last_sync_sec = g_gd.last_sync_sec;
    k68_strncpy(out->label, g_gd.label, sizeof(out->label) - 1);
    k68_strncpy(out->email, g_gd.email, sizeof(out->email) - 1);
    k68_strncpy(out->api_base, g_gd.api_base, sizeof(out->api_base) - 1);
}

void gdrive_vfs_set_quota(const gdrive_ipc_quota_t *q) {
    if (!q) return;
    g_gd.total_bytes = ((uint64_t)q->total_hi << 32) | (uint64_t)q->total_lo;
    g_gd.used_bytes  = ((uint64_t)q->used_hi << 32)  | (uint64_t)q->used_lo;
    g_gd.last_sync_sec = k68_rtc_now_sec();
}

void gdrive_vfs_set_auto_sync(bool on) {
    g_gd.auto_sync = on;
}

bool gdrive_vfs_is_mounted(void) {
    return g_gd.mounted;
}

int gdrive_vfs_pending_ops(void) {
    return g_gd.op_cnt;
}

void gdrive_vfs_auto_sync_if_dirty(void) {
    if (!g_gd.mounted || !g_gd.auto_sync || g_gd.sync_in_progress ||
        g_gd.op_cnt <= 0 || posix_in_user_syscall()) {
        return;
    }
    g_gd.sync_in_progress = true;
    (void)exec_any_binary("/usr/sbin/gdrived", "--sync --quiet");
    g_gd.sync_in_progress = false;
}
