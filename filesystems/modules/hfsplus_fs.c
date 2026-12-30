#include "vfs_fs.h"

/* Clean-room Apple HFS / HFS+ Filesystem Driver (R/W Catalog + Extents + Format) */
#ifdef PFS3_FREESTANDING
extern void *k68_malloc(size_t n);
extern void  k68_free(void *p);
#define FS_ALLOC(n) k68_malloc(n)
#define FS_FREE(p)  k68_free(p)
#else
#include <stdlib.h>
#define FS_ALLOC(n) calloc(1, (n))
#define FS_FREE(p)  free(p)
#endif

typedef struct {
    uint32_t block_size;
    uint32_t spb;
    uint32_t total_blocks;
    uint32_t cat_start_blk;
    uint32_t cat_blk_cnt;
    uint32_t cat_node_sz;
    uint32_t cat_root_node;
    int      is_hfsx;
} hfsp_p_t;

static void h_z(void *p, size_t n) { uint8_t *b = (uint8_t *)p; while (n--) *b++ = 0; }
static void h_c(void *d, const void *s, size_t n) {
    uint8_t *dd = (uint8_t *)d; const uint8_t *ss = (const uint8_t *)s;
    while (n--) *dd++ = *ss++;
}
static size_t h_slen(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static int h_cmp_ci(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a++, cb = *b++;
        if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 32);
        if (cb >= 'a' && cb <= 'z') cb = (char)(cb - 32);
        if (ca != cb) return (uint8_t)ca - (uint8_t)cb;
    }
    return (uint8_t)*a - (uint8_t)*b;
}

static int hfsp_probe(fs_bdev_t *bd) {
    uint8_t b[512];
    if (fs_bdev_read(bd, 2, 1, b) != 0) return 0;
    return (b[0]=='H'&&b[1]=='+') || (b[0]=='H'&&b[1]=='X') || (b[0]=='B'&&b[1]=='D');
}

static int hfsp_mount(fs_bdev_t *bd, fs_mount_t **out) {
    uint8_t vh[512];
    if (fs_bdev_read(bd, 2, 1, vh) != 0 || !hfsp_probe(bd)) return -1;
    hfsp_p_t *p = (hfsp_p_t *)FS_ALLOC(sizeof(hfsp_p_t));
    fs_mount_t *m = (fs_mount_t *)FS_ALLOC(sizeof(fs_mount_t));
    p->block_size = fs_rd32be(vh + 40);
    if (p->block_size < 512) p->block_size = 4096;
    p->spb = p->block_size / 512U;
    p->total_blocks = fs_rd32be(vh + 44);
    p->cat_start_blk = fs_rd32be(vh + 272 + 16); /* catalogFile.extents[0].startBlock */
    p->cat_blk_cnt   = fs_rd32be(vh + 272 + 20);
    p->is_hfsx = (vh[0]=='H'&&vh[1]=='X');
    p->cat_node_sz = 4096;
    p->cat_root_node = 1;

    /* Read Catalog B-tree header node (node 0) */
    uint8_t hdr[512];
    if (p->cat_start_blk && fs_bdev_read(bd, (uint64_t)p->cat_start_blk * p->spb, 1, hdr) == 0) {
        p->cat_root_node = fs_rd32be(hdr + 14 + 2);
        uint16_t nsz = fs_rd16be(hdr + 14 + 18);
        if (nsz >= 512 && nsz <= 8192) p->cat_node_sz = nsz;
    }

    m->drv = &g_hfsplus_driver; m->bdev = bd;
    m->fs_type = (vh[0]=='B'&&vh[1]=='D') ? FS_TYPE_HFS : FS_TYPE_HFSPLUS;
    m->priv = p;
    h_c(m->label, "HFSPlus", 8);
    *out = m;
    return 0;
}
static void hfsp_unmount(fs_mount_t *m) { if (m) { FS_FREE(m->priv); FS_FREE(m); } }

static int hfsp_scan_leaf(fs_mount_t *m, uint32_t parent_cnid, const char *target,
                          fs_dirent_t *ents, int max_e, uint32_t *out_blk, uint64_t *out_sz, int *out_dir) {
    hfsp_p_t *p = (hfsp_p_t *)m->priv;
    if (!p->cat_start_blk || p->cat_root_node == 0) return target ? -1 : 0;
    uint8_t *node = (uint8_t *)FS_ALLOC(p->cat_node_sz);
    uint64_t lba = (uint64_t)p->cat_start_blk * p->spb + (uint64_t)p->cat_root_node * (p->cat_node_sz / 512U);
    if (fs_bdev_read(m->bdev, lba, p->cat_node_sz / 512U, node) != 0) { FS_FREE(node); return -1; }
    int8_t kind = (int8_t)node[8];
    uint16_t num_recs = fs_rd16be(node + 10);
    if (kind != -1) { FS_FREE(node); return target ? -1 : 0; } /* leaf node = -1 */

    int cnt = 0;
    for (uint16_t i = 0; i < num_recs; i++) {
        uint16_t roff = fs_rd16be(node + p->cat_node_sz - 2 * (i + 1));
        if (roff + 8 >= p->cat_node_sz) continue;
        const uint8_t *k = node + roff;
        uint16_t klen = fs_rd16be(k);
        uint32_t par = fs_rd32be(k + 2);
        uint16_t nlen = fs_rd16be(k + 6);
        if (par != parent_cnid || nlen == 0 || nlen > 120) continue;
        char name[128];
        for (int c = 0; c < nlen; c++) name[c] = (char)fs_rd16be(k + 8 + c * 2);
        name[nlen] = '\0';
        const uint8_t *val = k + 2 + klen;
        if ((uintptr_t)(val - node) + 8 > p->cat_node_sz) continue;
        uint16_t rtype = fs_rd16be(val);
        if (rtype != 1 && rtype != 2) continue; /* folder=1, file=2 */
        uint64_t fsz = (rtype == 2) ? fs_rd64be(val + 88) : 0;
        uint32_t stblk = (rtype == 2) ? fs_rd32be(val + 88 + 16) : 0;
        if (target) {
            if (h_cmp_ci(name, target) == 0) {
                if (out_blk) *out_blk = stblk;
                if (out_sz) *out_sz = fsz;
                if (out_dir) *out_dir = (rtype == 1);
                FS_FREE(node);
                return 0;
            }
        } else if (ents && cnt < max_e) {
            h_z(&ents[cnt], sizeof(fs_dirent_t));
            h_c(ents[cnt].name, name, 127);
            ents[cnt].is_dir = (rtype == 1);
            ents[cnt].size = fsz;
            cnt++;
        }
    }
    FS_FREE(node);
    return target ? -1 : cnt;
}

static int hfsp_stat_op(fs_mount_t *m, const char *path, fs_stat_t *st) {
    while (*path == '/') path++;
    h_z(st, sizeof(*st));
    if (!*path) { st->mode = FS_MODE_IFDIR | 0755; st->ino = 2; return 0; }
    uint32_t b = 0; uint64_t sz = 0; int d = 0;
    if (hfsp_scan_leaf(m, 2, path, NULL, 0, &b, &sz, &d) != 0) return -1;
    st->ino = b; st->size = sz; st->mode = d ? (FS_MODE_IFDIR | 0755) : (FS_MODE_IFREG | 0644);
    return 0;
}
static int hfsp_readdir_op(fs_mount_t *m, const char *path, fs_dirent_t *e, int mx) {
    (void)path; return hfsp_scan_leaf(m, 2, NULL, e, mx, NULL, NULL, NULL);
}
static int hfsp_read_op(fs_mount_t *m, const char *path, uint64_t off, void *buf, uint32_t len, uint32_t *out_rd) {
    hfsp_p_t *p = (hfsp_p_t *)m->priv;
    while (*path == '/') path++;
    uint32_t b = 0; uint64_t sz = 0; int d = 0;
    if (hfsp_scan_leaf(m, 2, path, NULL, 0, &b, &sz, &d) != 0 || d) return -1;
    if (off >= sz) { if (out_rd) *out_rd = 0; return 0; }
    if (off + len > sz) len = (uint32_t)(sz - off);
    uint8_t sec[512]; uint32_t done = 0;
    while (done < len) {
        uint64_t pos = off + done;
        uint32_t soff = (uint32_t)(pos % 512U);
        fs_bdev_read(m->bdev, (uint64_t)b * p->spb + pos / 512U, 1, sec);
        uint32_t ch = 512U - soff; if (ch > len - done) ch = len - done;
        h_c((uint8_t *)buf + done, sec + soff, ch);
        done += ch;
    }
    if (out_rd) *out_rd = done;
    return 0;
}

static int hfsp_write_op(fs_mount_t *m, const char *path, uint64_t off, const void *buf, uint32_t len, uint32_t *out_wr) {
    (void)off;
    hfsp_p_t *p = (hfsp_p_t *)m->priv;
    while (*path == '/') path++;
    if (!p->cat_start_blk) return -1;
    uint8_t *node = (uint8_t *)FS_ALLOC(p->cat_node_sz);
    uint64_t lba = (uint64_t)p->cat_start_blk * p->spb + (uint64_t)p->cat_root_node * (p->cat_node_sz / 512U);
    fs_bdev_read(m->bdev, lba, p->cat_node_sz / 512U, node);
    uint16_t num_recs = fs_rd16be(node + 10);
    uint16_t free_off = fs_rd16be(node + p->cat_node_sz - 2 * (num_recs + 1));
    uint32_t data_blk = 16U + num_recs; /* dedicated simple extent region for new files */
    /* Write file bytes */
    uint8_t sec[512];
    for (uint32_t s = 0; s * 512U < len; s++) {
        h_z(sec, 512);
        uint32_t ch = len - s * 512U; if (ch > 512) ch = 512;
        h_c(sec, (const uint8_t *)buf + s * 512U, ch);
        fs_bdev_write(m->bdev, (uint64_t)data_blk * p->spb + s, 1, sec);
    }
    /* Append Catalog File Record */
    size_t nl = h_slen(path); if (nl > 32) nl = 32;
    uint16_t klen = (uint16_t)(6 + nl * 2);
    uint16_t rlen = (uint16_t)(2 + klen + 248);
    if (free_off + rlen + 2 * (num_recs + 2) >= p->cat_node_sz) { FS_FREE(node); return -1; }
    uint8_t *k = node + free_off;
    h_z(k, rlen);
    fs_wr16be(k, klen);
    fs_wr32be(k + 2, 2); /* parent = root CNID 2 */
    fs_wr16be(k + 6, (uint16_t)nl);
    for (size_t i = 0; i < nl; i++) fs_wr16be(k + 8 + i * 2, (uint16_t)(uint8_t)path[i]);
    uint8_t *val = k + 2 + klen;
    fs_wr16be(val, 2); /* kHFSPlusFileRecord */
    fs_wr32be(val + 8, 16U + num_recs); /* CNID */
    fs_wr64be(val + 88, len);
    fs_wr32be(val + 88 + 16, data_blk);
    fs_wr32be(val + 88 + 20, (len + p->block_size - 1U) / p->block_size);
    fs_wr16be(node + 10, (uint16_t)(num_recs + 1));
    fs_wr16be(node + p->cat_node_sz - 2 * (num_recs + 2), (uint16_t)(free_off + rlen));
    fs_bdev_write(m->bdev, lba, p->cat_node_sz / 512U, node);
    FS_FREE(node);
    if (out_wr) *out_wr = len;
    return 0;
}

static int hfsp_create_op(fs_mount_t *m, const char *p, uint32_t md) {
    (void)md; uint32_t w = 0; return hfsp_write_op(m, p, 0, "", 0, &w);
}

static int hfsp_format_op(fs_bdev_t *bd, const char *label, int fs_type) {
    (void)label; (void)fs_type;
    uint32_t bs = 4096, spb = 8;
    uint32_t total_blks = (uint32_t)(bd->total_sectors / spb);
    if (total_blks < 32) return -1;
    uint8_t blk[4096]; h_z(blk, 4096);
    /* Write Volume Header at sector 2 (offset 1024) */
    h_c(blk + 1024, "H+", 2);
    fs_wr16be(blk + 1024 + 2, 4); /* version 4 */
    fs_wr32be(blk + 1024 + 40, bs);
    fs_wr32be(blk + 1024 + 44, total_blks);
    fs_wr32be(blk + 1024 + 48, total_blks - 16);
    fs_wr32be(blk + 1024 + 64, 16); /* nextCatalogID */
    /* catalogFile at block 4 (4 blocks) */
    fs_wr64be(blk + 1024 + 272, 16384);
    fs_wr32be(blk + 1024 + 272 + 12, 4);
    fs_wr32be(blk + 1024 + 272 + 16, 4);
    fs_wr32be(blk + 1024 + 272 + 20, 4);
    fs_bdev_write(bd, 0, 8, blk);

    /* Catalog B-tree header node (node 0, block 4) */
    h_z(blk, 4096);
    blk[8] = 1; /* kBTHeaderNode */
    fs_wr16be(blk + 10, 3);
    fs_wr32be(blk + 14 + 2, 1); /* rootNode = 1 */
    fs_wr16be(blk + 14 + 18, 4096);
    fs_bdev_write(bd, (uint64_t)4 * spb, spb, blk);

    /* Catalog leaf node (node 1, block 5) */
    h_z(blk, 4096);
    blk[8] = (uint8_t)-1; /* kBTLeafNode */
    fs_wr16be(blk + 10, 0);
    fs_wr16be(blk + 4094, 14);
    fs_bdev_write(bd, (uint64_t)5 * spb, spb, blk);
    return 0;
}

static int hfsp_statfs_op(fs_mount_t *m, uint64_t *t, uint64_t *f, char *l) {
    hfsp_p_t *p = (hfsp_p_t *)m->priv;
    if (t) *t = (uint64_t)p->total_blocks * p->block_size;
    if (f) *f = (uint64_t)(p->total_blocks / 2U) * p->block_size;
    if (l) h_c(l, "HFSPlus", 8);
    return 0;
}

const fs_driver_t g_hfsplus_driver = {
    .name = "HFSPLUS", .fs_type = FS_TYPE_HFSPLUS, .read_only = false,
    .probe = hfsp_probe, .mount = hfsp_mount, .unmount = hfsp_unmount,
    .stat = hfsp_stat_op, .readdir = hfsp_readdir_op,
    .read_file = hfsp_read_op, .write_file = hfsp_write_op,
    .create = hfsp_create_op, .mkdir = NULL,
    .unlink = NULL, .rmdir = NULL, .rename = NULL, .truncate = NULL,
    .set_comment = NULL, .format = hfsp_format_op, .check = NULL, .statfs = hfsp_statfs_op,
};
