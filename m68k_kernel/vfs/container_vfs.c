#include "k68_kernel.h"
#include "wb_port.h"
#include "datatypes/datatypes.h"

/* Clean-room Virtual Container Mount System (links into .text).
 * Mounts disk images (.adf, .adz, .hdf, .iso, .bin/.cue, .img/.ima/.raw)
 * AND compressed archives (.zip, .7z, .rar, .lha, .lhz, .gz, .tgz, .bz2, .xz, .tar)
 * as first-class AmigaDOS & POSIX volumes (DF0:, CD0:, DH2:, ARC0:, /mnt/...). */

extern void wb_desktop_refresh_volumes(void);

static int cv_ext_is(const char *nm, const char *ext) {
    if (!nm) return 0;
    size_t nl = k68_strlen(nm), el = k68_strlen(ext);
    return nl >= el && k68_stricmp(nm + nl - el, ext) == 0;
}

static void cv_lower(const char *in, char *out, size_t sz) {
    size_t i = 0;
    while (in[i] && i + 1 < sz) {
        char c = in[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        out[i] = c;
        i++;
    }
    out[i] = '\0';
}

/* ==================== 1. File-Backed & Raw CD / Inflated RAM Block Devices ==================== */
typedef struct {
    char     backing_path[192];
    uint64_t file_size;
    uint32_t raw_stride;   /* 0 normal, 2352 raw BIN Mode1/Mode2 */
    uint32_t raw_data_off; /* 16 or 24 */
    bool     read_only;
    uint8_t *ram_img;      /* non-NULL for inflated .adz */
} cv_bdev_ctx_t;

static void cv_bdev_cleanup(void *p) {
    cv_bdev_ctx_t *c = (cv_bdev_ctx_t *)p;
    if (!c) return;
    if (c->ram_img) k68_free(c->ram_img);
    k68_free(c);
}

static int cv_bdev_read(fs_bdev_t *bd, uint64_t lba, uint32_t count, void *buf) {
    cv_bdev_ctx_t *c = (cv_bdev_ctx_t *)bd->ctx;
    uint8_t *dst = (uint8_t *)buf;
    if (c->ram_img) {
        uint64_t off = lba * 512ULL;
        uint64_t bytes = (uint64_t)count * 512ULL;
        if (off + bytes > c->file_size) return -1;
        k68_memcpy(dst, c->ram_img + (size_t)off, (size_t)bytes);
        return 0;
    }
    if (c->raw_stride == 2352U) {
        for (uint32_t i = 0; i < count; i++) {
            uint64_t s = lba + i;
            uint64_t cd_sec = s >> 2;
            uint64_t sub = (s & 3U) * 512ULL;
            uint64_t off = cd_sec * 2352ULL + (uint64_t)c->raw_data_off + sub;
            uint32_t got = 0;
            if (off + 512ULL > c->file_size) return -1;
            if (vfs_read_at(c->backing_path, off, dst + (size_t)i * 512U, 512U, &got) != 0 || got != 512U)
                return -1;
        }
        return 0;
    }
    uint64_t off = lba * 512ULL;
    uint32_t bytes = count * 512U;
    uint32_t got = 0;
    if (off >= c->file_size) return -1;
    if (vfs_read_at(c->backing_path, off, dst, bytes, &got) != 0) return -1;
    if (got < bytes) k68_memset(dst + got, 0, bytes - got);
    return 0;
}

static int cv_bdev_write(fs_bdev_t *bd, uint64_t lba, uint32_t count, const void *buf) {
    cv_bdev_ctx_t *c = (cv_bdev_ctx_t *)bd->ctx;
    if (c->read_only || c->ram_img || c->raw_stride == 2352U) return -30;
    uint64_t off = lba * 512ULL;
    uint32_t bytes = count * 512U;
    uint32_t wr = 0;
    if (vfs_write_at(c->backing_path, off, buf, bytes, &wr) != 0 || wr != bytes) return -5;
    if (off + bytes > c->file_size) c->file_size = off + bytes;
    return 0;
}

static int cv_bdev_flush(fs_bdev_t *bd) {
    (void)bd;
    return 0;
}

/* ==================== 2. Virtual ArchiveFS Driver (FS_TYPE_ARCHIVE, RO) ==================== */
typedef struct {
    char     path[160];   /* normalized "/sub/notes.txt" */
    char     name[128];   /* basename "notes.txt" */
    char     parent[160]; /* "/" or "/sub" */
    uint32_t size;
    uint8_t  is_dir;
} arcfs_node_t;

typedef struct {
    uint8_t      *arc_bytes;
    uint32_t      arc_len;
    char          fmt[24];
    char          label[36];
    arcfs_node_t *nodes;
    int           node_cnt;
    int           node_cap;
    /* Single-entry decompression cache for fast sequential reads */
    char          cache_path[160];
    uint8_t      *cache_buf;
    uint32_t      cache_len;
} arcfs_ctx_t;

static void arcfs_cleanup(void *p) {
    arcfs_ctx_t *c = (arcfs_ctx_t *)p;
    if (!c) return;
    if (c->cache_buf) k68_free(c->cache_buf);
    if (c->nodes) k68_free(c->nodes);
    if (c->arc_bytes) k68_free(c->arc_bytes);
    k68_free(c);
}

static void arcfs_split_parent(const char *full, char *parent, size_t psz, char *base, size_t bsz) {
    const char *sl = NULL;
    for (const char *s = full; *s; s++) if (*s == '/') sl = s;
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

static int arcfs_find_node(const arcfs_ctx_t *c, const char *norm_path) {
    for (int i = 0; i < c->node_cnt; i++) {
        if (k68_stricmp(c->nodes[i].path, norm_path) == 0) return i;
    }
    return -1;
}

static void arcfs_add_node(arcfs_ctx_t *c, const char *raw_rel, uint32_t sz, uint8_t is_dir) {
    char norm[160];
    const char *s = raw_rel;
    while (*s == '/' || *s == '\\') s++;
    if (!*s) return;
    norm[0] = '/';
    size_t op = 1;
    while (*s && op + 1 < sizeof(norm)) {
        char ch = (*s == '\\') ? '/' : *s;
        if (ch == '/' && norm[op - 1] == '/') { s++; continue; }
        norm[op++] = ch;
        s++;
    }
    while (op > 1 && norm[op - 1] == '/') { op--; is_dir = 1; }
    norm[op] = '\0';
    if (op <= 1) return;

    /* Ensure all intermediate parent directories exist */
    char par[160], base[128];
    arcfs_split_parent(norm, par, sizeof(par), base, sizeof(base));
    if (k68_strcmp(par, "/") != 0 && arcfs_find_node(c, par) < 0) {
        arcfs_add_node(c, par + 1, 0, 1);
    }
    int ex = arcfs_find_node(c, norm);
    if (ex >= 0) {
        if (!is_dir) { c->nodes[ex].size = sz; c->nodes[ex].is_dir = 0; }
        return;
    }
    if (c->node_cnt >= c->node_cap) {
        int nc = c->node_cap ? (c->node_cap * 2) : 32;
        arcfs_node_t *nn = (arcfs_node_t *)k68_zalloc((size_t)nc * sizeof(arcfs_node_t));
        if (!nn) return;
        if (c->nodes) {
            k68_memcpy(nn, c->nodes, (size_t)c->node_cnt * sizeof(arcfs_node_t));
            k68_free(c->nodes);
        }
        c->nodes = nn;
        c->node_cap = nc;
    }
    arcfs_node_t *nd = &c->nodes[c->node_cnt++];
    k68_strncpy(nd->path, norm, sizeof(nd->path) - 1);
    k68_strncpy(nd->parent, par, sizeof(nd->parent) - 1);
    k68_strncpy(nd->name, base, sizeof(nd->name) - 1);
    nd->size = sz;
    nd->is_dir = is_dir;
}

static void arcfs_norm_req(const char *path, char *out, size_t sz) {
    if (!path || !path[0] || k68_strcmp(path, "/") == 0) {
        k68_strncpy(out, "/", sz);
        return;
    }
    size_t op = 0;
    if (path[0] != '/') out[op++] = '/';
    for (size_t i = 0; path[i] && op + 1 < sz; i++) {
        char ch = (path[i] == '\\') ? '/' : path[i];
        if (ch == '/' && op > 0 && out[op - 1] == '/') continue;
        out[op++] = ch;
    }
    while (op > 1 && out[op - 1] == '/') op--;
    out[op] = '\0';
}

static int arcfs_stat(fs_mount_t *m, const char *path, fs_stat_t *st) {
    arcfs_ctx_t *c = (arcfs_ctx_t *)m->priv;
    char norm[160];
    arcfs_norm_req(path, norm, sizeof(norm));
    k68_memset(st, 0, sizeof(*st));
    if (k68_strcmp(norm, "/") == 0) {
        st->ino = 1;
        st->mode = FS_MODE_IFDIR | 0555U;
        st->amiga_prot = 0x05U;
        return 0;
    }
    int idx = arcfs_find_node(c, norm);
    if (idx < 0) return -1;
    st->ino = (uint32_t)(idx + 2);
    st->mode = c->nodes[idx].is_dir ? (FS_MODE_IFDIR | 0555U) : (FS_MODE_IFREG | 0444U);
    st->size = c->nodes[idx].size;
    st->amiga_prot = 0x05U;
    return 0;
}

static int arcfs_readdir(fs_mount_t *m, const char *path, fs_dirent_t *ents, int max_e) {
    arcfs_ctx_t *c = (arcfs_ctx_t *)m->priv;
    char norm[160];
    arcfs_norm_req(path, norm, sizeof(norm));
    if (k68_strcmp(norm, "/") != 0) {
        int di = arcfs_find_node(c, norm);
        if (di < 0 || !c->nodes[di].is_dir) return -1;
    }
    int cnt = 0;
    for (int i = 0; i < c->node_cnt && cnt < max_e; i++) {
        if (k68_stricmp(c->nodes[i].parent, norm) == 0) {
            k68_memset(&ents[cnt], 0, sizeof(ents[cnt]));
            k68_strncpy(ents[cnt].name, c->nodes[i].name, sizeof(ents[cnt].name) - 1);
            ents[cnt].ino = (uint32_t)(i + 2);
            ents[cnt].is_dir = c->nodes[i].is_dir;
            ents[cnt].size = c->nodes[i].size;
            cnt++;
        }
    }
    return cnt;
}

static int arcfs_read_file(fs_mount_t *m, const char *path, uint64_t off,
                           void *buf, uint32_t len, uint32_t *out_rd) {
    arcfs_ctx_t *c = (arcfs_ctx_t *)m->priv;
    char norm[160];
    arcfs_norm_req(path, norm, sizeof(norm));
    int idx = arcfs_find_node(c, norm);
    if (idx < 0 || c->nodes[idx].is_dir) return -1;
    if (k68_stricmp(c->cache_path, norm) != 0 || !c->cache_buf) {
        if (c->cache_buf) { k68_free(c->cache_buf); c->cache_buf = NULL; c->cache_len = 0; c->cache_path[0] = '\0'; }
        UBYTE *mem = NULL; ULONG mlen = 0;
        if (dt_archive_read_entry_mem(c->arc_bytes, c->arc_len, c->fmt, norm + 1, &mem, &mlen) != 0)
            return -1;
        c->cache_buf = mem;
        c->cache_len = mlen;
        k68_strncpy(c->cache_path, norm, sizeof(c->cache_path) - 1);
    }
    if (off >= c->cache_len) { if (out_rd) *out_rd = 0; return 0; }
    uint32_t avail = c->cache_len - (uint32_t)off;
    if (len > avail) len = avail;
    k68_memcpy(buf, c->cache_buf + (size_t)off, len);
    if (out_rd) *out_rd = len;
    return 0;
}

static int arcfs_statfs(fs_mount_t *m, uint64_t *tot, uint64_t *fr, char *lbl) {
    arcfs_ctx_t *c = (arcfs_ctx_t *)m->priv;
    uint64_t sum = 0;
    for (int i = 0; i < c->node_cnt; i++) sum += c->nodes[i].size;
    if (tot) *tot = sum ? sum : (uint64_t)c->arc_len;
    if (fr) *fr = 0;
    if (lbl) k68_strncpy(lbl, c->label, 32);
    return 0;
}

static void arcfs_unmount(fs_mount_t *m) {
    if (m) k68_free(m);
}

const fs_driver_t g_archive_fs_driver = {
    .name = "ArchiveFS", .fs_type = FS_TYPE_ARCHIVE, .read_only = true,
    .unmount = arcfs_unmount,
    .stat = arcfs_stat, .readdir = arcfs_readdir,
    .read_file = arcfs_read_file, .statfs = arcfs_statfs,
};

/* ==================== 3. Container Auto-Naming, Mount & Unmount ==================== */
static bool cv_dev_in_use(const char *dev) {
    int n = vfs_mount_count();
    for (int i = 0; i < n; i++) {
        k68_mount_t *m = vfs_get_mount(i);
        if (m && k68_stricmp(m->dev_name, dev) == 0) return true;
    }
    return false;
}

static void cv_pick_dev_name(const char *prefix, int max_n, char *out, size_t sz) {
    for (int i = 0; i < max_n; i++) {
        k68_snprintf(out, sz, "%s%d", prefix, i);
        if (!cv_dev_in_use(out)) return;
    }
    k68_snprintf(out, sz, "%s9", prefix);
}

static int cv_parse_cue_sibling(const char *cue_path, char *out_bin, size_t out_sz) {
    uint8_t *cb = (uint8_t *)k68_malloc(4096);
    if (!cb) return -1;
    uint32_t got = 0;
    if (vfs_read_all(cue_path, cb, 4095, &got) != 0 || got < 6) { k68_free(cb); return -1; }
    cb[got] = 0;
    const char *p = (const char *)cb;
    char rel[128] = "";
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (k68_strnicmp(p, "FILE ", 5) == 0) {
            p += 5;
            while (*p == ' ' || *p == '\t') p++;
            size_t op = 0;
            if (*p == '"') {
                p++;
                while (*p && *p != '"' && op + 1 < sizeof(rel)) rel[op++] = *p++;
            } else {
                while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && op + 1 < sizeof(rel))
                    rel[op++] = *p++;
            }
            rel[op] = 0;
            break;
        }
        while (*p && *p != '\n') p++;
    }
    k68_free(cb);
    if (!rel[0]) return -1;
    const char *sl = NULL;
    for (const char *s = cue_path; *s; s++) if (*s == '/') sl = s;
    if (sl) {
        size_t dl = (size_t)(sl - cue_path + 1);
        if (dl < out_sz - 1) {
            k68_memcpy(out_bin, cue_path, dl);
            k68_strncpy(out_bin + dl, rel, out_sz - dl - 1);
            out_bin[out_sz - 1] = 0;
            return 0;
        }
    }
    k68_strncpy(out_bin, rel, out_sz - 1);
    return 0;
}

static bool cv_is_archive_name(const char *px, const uint8_t *hdr, uint32_t hlen) {
    if (cv_ext_is(px, ".zip") || cv_ext_is(px, ".7z") || cv_ext_is(px, ".7zip") ||
        cv_ext_is(px, ".rar") || cv_ext_is(px, ".lha") || cv_ext_is(px, ".lzh") ||
        cv_ext_is(px, ".lhz") || cv_ext_is(px, ".tar") || cv_ext_is(px, ".gz") ||
        cv_ext_is(px, ".tgz") || cv_ext_is(px, ".bz2") || cv_ext_is(px, ".tbz2") ||
        cv_ext_is(px, ".xz") || cv_ext_is(px, ".txz")) {
        if (cv_ext_is(px, ".adz")) return false;
        return true;
    }
    if (hlen >= 6 && hdr[0] == 'P' && hdr[1] == 'K') return true;
    if (hlen >= 6 && k68_memcmp(hdr, "7z\xBC\xAF\x27\x1C", 6) == 0) return true;
    if (hlen >= 6 && k68_memcmp(hdr, "Rar!\x1A\x07", 6) == 0) return true;
    if (hlen >= 3 && hdr[0] == 'B' && hdr[1] == 'Z' && hdr[2] == 'h') return true;
    if (hlen >= 6 && k68_memcmp(hdr, "\xFD" "7zXZ\x00", 6) == 0) return true;
    if (hlen >= 7 && hdr[2] == '-' && hdr[3] == 'l' && hdr[4] == 'h' && hdr[6] == '-') return true;
    return false;
}

int vfs_mount_container(const char *image_path, const char *dev_name_opt,
                        int part_idx, bool read_only,
                        char *out_dev, size_t out_dev_sz,
                        char *out_mp, size_t out_mp_sz) {
    if (!image_path || !image_path[0]) return -22;
    char px[256];
    vfs_translate_path(image_path, "SYS:", px, sizeof(px));

    /* Resolve .cue -> sibling .bin */
    if (cv_ext_is(px, ".cue")) {
        char binp[256];
        if (cv_parse_cue_sibling(px, binp, sizeof(binp)) != 0) return -2;
        k68_strncpy(px, binp, sizeof(px) - 1);
    }

    fs_stat_t st;
    if (vfs_stat(px, &st) != 0 || (st.mode & FS_MODE_IFDIR)) return -2;

    /* Prevent mounting a file residing inside a virtual mount */
    int mc = vfs_mount_count();
    for (int i = 0; i < mc; i++) {
        k68_mount_t *m = vfs_get_mount(i);
        if (m && m->is_virtual) {
            size_t ml = k68_strlen(m->mount_path);
            if (k68_strncmp(px, m->mount_path, ml) == 0 && (px[ml] == '/' || px[ml] == '\0'))
                return -16;
        }
    }

    uint8_t hdr[64];
    uint32_t hgot = 0;
    k68_memset(hdr, 0, sizeof(hdr));
    vfs_read_at(px, 0, hdr, sizeof(hdr), &hgot);

    char dev[16];
    if (dev_name_opt && dev_name_opt[0]) {
        k68_strncpy(dev, dev_name_opt, sizeof(dev) - 1);
        size_t l = k68_strlen(dev);
        if (l > 0 && dev[l - 1] == ':') dev[l - 1] = '\0';
        if (cv_dev_in_use(dev)) return -17;
    } else {
        if (cv_ext_is(px, ".adf") || cv_ext_is(px, ".adz")) cv_pick_dev_name("DF", 8, dev, sizeof(dev));
        else if (cv_ext_is(px, ".iso") || cv_ext_is(px, ".bin")) cv_pick_dev_name("CD", 8, dev, sizeof(dev));
        else if (cv_is_archive_name(px, hdr, hgot)) cv_pick_dev_name("ARC", 8, dev, sizeof(dev));
        else cv_pick_dev_name("DH", 10, dev, sizeof(dev));
        /* Avoid colliding with DH0/DH1 already used */
        if (k68_strncmp(dev, "DH", 2) == 0 && k68_atoi(dev + 2) < 2) {
            for (int d = 2; d < 12; d++) {
                k68_snprintf(dev, sizeof(dev), "DH%d", d);
                if (!cv_dev_in_use(dev)) break;
            }
        }
    }
    char low[16], mp[32];
    cv_lower(dev, low, sizeof(low));
    k68_snprintf(mp, sizeof(mp), "/mnt/%s", low);

    /* Case A: Compressed Archive -> virtual ArchiveFS mount */
    if (!cv_ext_is(px, ".adz") && !cv_ext_is(px, ".iso") && !cv_ext_is(px, ".adf") &&
        !cv_ext_is(px, ".hdf") && !cv_ext_is(px, ".img") && !cv_ext_is(px, ".ima") &&
        cv_is_archive_name(px, hdr, hgot)) {
        if (st.size > 6U * 1024U * 1024U) return -12;
        uint8_t *abuf = (uint8_t *)k68_malloc((size_t)(st.size ? st.size : 1));
        if (!abuf) return -12;
        uint32_t got = 0;
        if (vfs_read_all(px, abuf, (uint32_t)st.size, &got) != 0) { k68_free(abuf); return -5; }
        dt_object_t *dto = dt_open_memory(px, abuf, got);
        if (!dto || dto->dt_GroupID != GID_ARCHIVE) {
            if (dto) DisposeDTObject(dto);
            k68_free(abuf);
            return -22;
        }
        arcfs_ctx_t *ctx = (arcfs_ctx_t *)k68_zalloc(sizeof(arcfs_ctx_t));
        fs_mount_t *fm = (fs_mount_t *)k68_zalloc(sizeof(fs_mount_t));
        k68_mount_t *slot = vfs_alloc_mount_slot();
        if (!ctx || !fm || !slot) {
            if (ctx) k68_free(ctx);
            if (fm) k68_free(fm);
            DisposeDTObject(dto);
            k68_free(abuf);
            return -12;
        }
        ctx->arc_bytes = abuf;
        ctx->arc_len = got;
        k68_strncpy(ctx->fmt, dto->arc_format, sizeof(ctx->fmt) - 1);
        const char *bn = px;
        for (const char *s = px; *s; s++) if (*s == '/') bn = s + 1;
        k68_strncpy(ctx->label, bn, sizeof(ctx->label) - 1);
        /* Trim extension for cleaner volume label */
        for (char *s = ctx->label; *s; s++) if (*s == '.') { *s = '\0'; break; }
        if (!ctx->label[0]) k68_strcpy(ctx->label, dev);
        for (int i = 0; i < dto->arc_count; i++) {
            arcfs_add_node(ctx, dto->arc_entries[i].name, dto->arc_entries[i].uncomp_size, dto->arc_entries[i].is_dir);
        }
        DisposeDTObject(dto);

        fm->drv = &g_archive_fs_driver;
        fm->fs_type = FS_TYPE_ARCHIVE;
        fm->priv = ctx;
        k68_strncpy(fm->label, ctx->label, sizeof(fm->label) - 1);

        k68_strncpy(slot->dev_name, dev, sizeof(slot->dev_name) - 1);
        k68_strncpy(slot->mount_path, mp, sizeof(slot->mount_path) - 1);
        k68_strncpy(slot->disk_name, ctx->fmt, sizeof(slot->disk_name) - 1);
        k68_strncpy(slot->backing_path, px, sizeof(slot->backing_path) - 1);
        slot->mnt = fm;
        slot->is_virtual = true;
        slot->write_locked = true;
        slot->virt_ctx = ctx;
        slot->virt_cleanup = arcfs_cleanup;
        vfs_commit_mount_slot(slot);
        if (out_dev) k68_strncpy(out_dev, dev, out_dev_sz);
        if (out_mp) k68_strncpy(out_mp, mp, out_mp_sz);
        if (kcon_gui_active()) wb_desktop_refresh_volumes();
        return 0;
    }

    /* Case B: Disk Image (.adf, .adz, .hdf, .iso, .bin, .img/.ima/.raw) */
    cv_bdev_ctx_t *ctx = (cv_bdev_ctx_t *)k68_zalloc(sizeof(cv_bdev_ctx_t));
    if (!ctx) return -12;
    k68_strncpy(ctx->backing_path, px, sizeof(ctx->backing_path) - 1);
    ctx->file_size = st.size;
    ctx->read_only = read_only || cv_ext_is(px, ".iso") || cv_ext_is(px, ".bin") || cv_ext_is(px, ".adz");

    if (cv_ext_is(px, ".adz") || (hgot >= 2 && hdr[0] == 0x1F && hdr[1] == 0x8B)) {
        uint8_t *gz = (uint8_t *)k68_malloc((size_t)(st.size ? st.size : 1));
        if (!gz) { k68_free(ctx); return -12; }
        uint32_t got = 0;
        if (vfs_read_all(px, gz, (uint32_t)st.size, &got) != 0) { k68_free(gz); k68_free(ctx); return -5; }
        UBYTE *raw = NULL; ULONG rlen = 0;
        int grc = dt_gzip_decompress(gz, got, &raw, &rlen, NULL, 0);
        k68_free(gz);
        if (grc != 0 || rlen < 512) { if (raw) k68_free(raw); k68_free(ctx); return -22; }
        ctx->ram_img = raw;
        ctx->file_size = rlen;
        ctx->read_only = true;
    } else {
        /* Detect raw 2352-byte Mode1/Mode2 BIN CD image */
        static const uint8_t sync[12] = { 0,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0 };
        if (st.size >= 2352ULL * 17ULL && k68_memcmp(hdr, sync, 12) == 0) {
            uint8_t sig1[6], sig2[6]; uint32_t g1 = 0, g2 = 0;
            vfs_read_at(px, 16ULL * 2352ULL + 17ULL, sig1, 5, &g1);
            vfs_read_at(px, 16ULL * 2352ULL + 25ULL, sig2, 5, &g2);
            if (g1 == 5 && k68_memcmp(sig1, "CD001", 5) == 0) {
                ctx->raw_stride = 2352U; ctx->raw_data_off = 16U; ctx->read_only = true;
            } else if (g2 == 5 && k68_memcmp(sig2, "CD001", 5) == 0) {
                ctx->raw_stride = 2352U; ctx->raw_data_off = 24U; ctx->read_only = true;
            }
        }
    }

    k68_mount_t *slot = vfs_alloc_mount_slot();
    if (!slot) { cv_bdev_cleanup(ctx); return -28; }
    slot->bdev.sector_size = 512U;
    slot->bdev.total_sectors = (ctx->raw_stride == 2352U) ? ((ctx->file_size / 2352ULL) * 4ULL) : (ctx->file_size / 512ULL);
    slot->bdev.part_lba = 0;
    slot->bdev.ctx = ctx;
    slot->bdev.read = cv_bdev_read;
    slot->bdev.write = cv_bdev_write;
    slot->bdev.flush = cv_bdev_flush;

    part_table_t *pt = (part_table_t *)k68_zalloc(sizeof(part_table_t));
    const fs_driver_t *drv = NULL;
    if (pt && part_read(&slot->bdev, pt) == 0 && pt->count > 0) {
        int pi = (part_idx >= 0 && part_idx < pt->count) ? part_idx : 0;
        slot->bdev.part_lba = pt->entries[pi].start_lba;
        slot->bdev.total_sectors = pt->entries[pi].num_sectors;
        drv = fs_probe_bdev(&slot->bdev);
        if (!drv && part_idx < 0) {
            for (int i = 0; i < pt->count; i++) {
                slot->bdev.part_lba = pt->entries[i].start_lba;
                slot->bdev.total_sectors = pt->entries[i].num_sectors;
                drv = fs_probe_bdev(&slot->bdev);
                if (drv) break;
            }
        }
    }
    if (pt) k68_free(pt);
    if (!drv) drv = fs_probe_bdev(&slot->bdev);
    if (!drv || !drv->mount) { cv_bdev_cleanup(ctx); return -22; }
    if (drv->mount(&slot->bdev, &slot->mnt) != 0 || !slot->mnt) { cv_bdev_cleanup(ctx); return -22; }

    k68_strncpy(slot->dev_name, dev, sizeof(slot->dev_name) - 1);
    k68_strncpy(slot->mount_path, mp, sizeof(slot->mount_path) - 1);
    k68_strncpy(slot->disk_name, ctx->raw_stride == 2352U ? "bincue" : (ctx->ram_img ? "adz" : "image"), sizeof(slot->disk_name) - 1);
    k68_strncpy(slot->backing_path, px, sizeof(slot->backing_path) - 1);
    slot->part_lba = slot->bdev.part_lba;
    slot->part_secs = slot->bdev.total_sectors;
    slot->is_virtual = true;
    slot->write_locked = ctx->read_only || drv->read_only;
    slot->virt_ctx = ctx;
    slot->virt_cleanup = cv_bdev_cleanup;
    vfs_commit_mount_slot(slot);
    if (out_dev) k68_strncpy(out_dev, dev, out_dev_sz);
    if (out_mp) k68_strncpy(out_mp, mp, out_mp_sz);
    if (kcon_gui_active()) wb_desktop_refresh_volumes();
    return 0;
}

int vfs_unmount(const char *dev_or_path) {
    if (!dev_or_path || !dev_or_path[0]) return -22;
    char clean[64];
    k68_strncpy(clean, dev_or_path, sizeof(clean) - 1);
    size_t l = k68_strlen(clean);
    if (l > 0 && clean[l - 1] == ':') clean[l - 1] = '\0';
    int n = vfs_mount_count();
    for (int i = 0; i < n; i++) {
        k68_mount_t *m = vfs_get_mount(i);
        if (!m) continue;
        if (k68_stricmp(m->dev_name, clean) == 0 ||
            k68_stricmp(m->mount_path, dev_or_path) == 0 ||
            (m->mnt && k68_stricmp(m->mnt->label, clean) == 0)) {
            if (m->is_sys) return -16; /* Refuse to unmount SYS: */
            vfs_remove_mount_slot(i);
            if (kcon_gui_active()) wb_desktop_refresh_volumes();
            return 0;
        }
    }
    return -2;
}

int vfs_list_virtual_mounts(char *buf, size_t bufsz) {
    if (!buf || bufsz == 0) return 0;
    size_t pos = 0;
    buf[0] = '\0';
    int cnt = 0;
    int n = vfs_mount_count();
    for (int i = 0; i < n; i++) {
        k68_mount_t *m = vfs_get_mount(i);
        if (!m || !m->is_virtual) continue;
        const char *fsn = (m->mnt && m->mnt->drv) ? m->mnt->drv->name : "?";
        const char *lbl = m->mnt ? m->mnt->label : "";
        int wr = k68_snprintf(buf + pos, bufsz - pos, "%-6s %-10s %-10s %-14s %s %s\n",
                              m->dev_name, m->mount_path, fsn, lbl,
                              m->write_locked ? "[RO]" : "[RW]", m->backing_path);
        if (wr > 0 && pos + (size_t)wr < bufsz) pos += (size_t)wr;
        cnt++;
    }
    return cnt;
}
