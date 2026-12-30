#include "vfs_fs.h"

/* Clean-room Unencrypted APFS (R/W with Fletcher-64 obj_phys_t checksums,
 * encrypted/synthetic NXSB RO fallback), ISO 9660 (RO), and unified FS registry */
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

static void o_z(void *p, size_t n) { uint8_t *b = (uint8_t *)p; while (n--) *b++ = 0; }
static void o_c(void *d, const void *s, size_t n) {
    uint8_t *dd = (uint8_t *)d; const uint8_t *ss = (const uint8_t *)s;
    while (n--) *dd++ = *ss++;
}
static int o_eq(const char *a, const char *b) {
    while (*a && *b) { if (*a++ != *b++) return 0; }
    return *a == *b;
}
static int o_eq_ci(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a++, cb = *b++;
        if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 32);
        if (cb >= 'a' && cb <= 'z') cb = (char)(cb - 32);
        if (ca != cb) return 0;
    }
    return *a == *b;
}
static void o_sncpy(char *d, const char *s, size_t max_n) {
    if (!max_n) return;
    size_t i = 0;
    while (s && s[i] && i + 1 < max_n) { d[i] = s[i]; i++; }
    d[i] = '\0';
}

/* ==================== Clean-Room Unencrypted APFS R/W ==================== */
#define APFS_BSIZE          4096U
#define APFS_SPB            8U       /* 512B sectors per 4 KiB block */
#define APFS_BMAP_OFF       32U
#define APFS_BMAP_MAX_BLKS  ((APFS_BSIZE - APFS_BMAP_OFF) * 8U)

/* obj_phys_t o_type values */
#define APFS_OBJ_NXSB       0x80000001U
#define APFS_OBJ_SPACMAN    0x80000005U
#define APFS_OBJ_OMAP       0x4000000BU
#define APFS_OBJ_BTREE      0x40000002U
#define APFS_OBJ_BTREE_NODE 0x40000003U
#define APFS_OBJ_FS         0x4000000DU

/* Catalog record types */
#define APFS_TYPE_FREE        0U
#define APFS_TYPE_INODE       3U
#define APFS_TYPE_FILE_EXTENT 8U
#define APFS_TYPE_DIR_REC     9U

/* Fixed metadata block addresses created by format */
#define APFS_BLK_NXSB       0U
#define APFS_BLK_SPACMAN    1U
#define APFS_BLK_OMAP       2U
#define APFS_BLK_OMAP_LEAF  3U
#define APFS_BLK_APSB       4U
#define APFS_BLK_CAT_ROOT   5U

#define APFS_OID_APSB       0x400ULL
#define APFS_OID_CAT_ROOT   0x401ULL
#define APFS_ROOT_INO       2ULL
#define APFS_FS_UNENCRYPTED 1ULL

/* Offsets within NXSB / APSB (matching APFS header layout) */
#define NX_MAGIC_OFF        32U
#define NX_BSIZE_OFF        36U
#define NX_BLKCNT_OFF       40U
#define NX_NEXT_OID_OFF     96U
#define NX_NEXT_XID_OFF     104U
#define NX_SPACEMAN_OID_OFF 152U
#define NX_OMAP_OID_OFF     160U
#define NX_FS_OID0_OFF      184U

#define APFS_MAGIC_OFF      32U
#define APFS_FS_IDX_OFF     36U
#define APFS_FS_FLAGS_OFF   64U
#define APFS_ROOT_TYPE_OFF  128U
#define APFS_ROOT_OID_OFF   136U
#define APFS_NEXT_INO_OFF   176U
#define APFS_VOLNAME_OFF    704U

#define APFS_CAT_HDR_SZ     56U
#define APFS_CAT_REC_SZ     160U
#define APFS_CAT_RECS_PER_BLK ((APFS_BSIZE - APFS_CAT_HDR_SZ) / APFS_CAT_REC_SZ) /* 25 */
#define APFS_MAX_CAT_HOPS   512U

/* Record layout inside 160-byte slot:
 *   +0  u64 obj_id
 *   +8  u8  type (0=free, 3=inode, 8=extent, 9=dir_rec)
 *   +9  u8  pad
 *   +10 u16 mode (inode)
 *   +12 u32 len_bytes (extent byte span / block count*4096)
 *   +16 u64 parent_id (inode/dir_rec) or logical_off (extent)
 *   +24 u64 size (inode) or child_id (dir_rec) or phys_blk (extent)
 *   +32 char name[128] (inode/dir_rec) */

typedef struct {
    bool     ro;
    bool     synthetic_ro;
    uint64_t total_blocks;
    uint64_t tracked_blocks;
    uint64_t spaceman_blk;
    uint64_t omap_blk;
    uint64_t apsb_blk;
    uint64_t cat_root_blk;
    uint64_t next_ino;
    uint64_t xid;
    uint8_t  bmap[APFS_BSIZE];
} apfs_p_t;

static uint64_t apfs_fletcher64(const uint8_t *blk) {
    uint64_t sum1 = 0, sum2 = 0;
    for (uint32_t off = 8; off < APFS_BSIZE; off += 4) {
        sum1 += (uint64_t)fs_rd32le(blk + off);
        if (sum1 >= 0xFFFFFFFFULL) sum1 -= 0xFFFFFFFFULL;
        sum2 += sum1;
        if (sum2 >= 0xFFFFFFFFULL) sum2 -= 0xFFFFFFFFULL;
    }
    uint64_t t = sum1 + sum2;
    if (t >= 0xFFFFFFFFULL) t -= 0xFFFFFFFFULL;
    uint64_t c1 = 0xFFFFFFFFULL - t;
    t = sum1 + c1;
    if (t >= 0xFFFFFFFFULL) t -= 0xFFFFFFFFULL;
    uint64_t c2 = 0xFFFFFFFFULL - t;
    return (c1 & 0xFFFFFFFFULL) | ((c2 & 0xFFFFFFFFULL) << 32);
}

static void apfs_seal_obj(uint8_t *blk, uint64_t oid, uint64_t xid, uint32_t otype, uint32_t subtype) {
    fs_wr64le(blk + 8,  oid);
    fs_wr64le(blk + 16, xid);
    fs_wr32le(blk + 24, otype);
    fs_wr32le(blk + 28, subtype);
    fs_wr64le(blk + 0,  apfs_fletcher64(blk));
}

static int apfs_verify_obj(const uint8_t *blk) {
    return fs_rd64le(blk + 0) == apfs_fletcher64(blk);
}

static int apfs_rd_blk(fs_bdev_t *bd, uint64_t blk, uint8_t *buf) {
    return fs_bdev_read(bd, blk << 3, APFS_SPB, buf);
}

static int apfs_wr_blk(fs_bdev_t *bd, uint64_t blk, const uint8_t *buf) {
    return fs_bdev_write(bd, blk << 3, APFS_SPB, buf);
}

static int apfs_omap_lookup(fs_bdev_t *bd, uint64_t omap_blk, uint64_t want_oid, uint64_t *out_paddr) {
    uint8_t om[APFS_BSIZE], leaf[APFS_BSIZE];
    if (apfs_rd_blk(bd, omap_blk, om) != 0 || !apfs_verify_obj(om)) return -1;
    uint64_t tree_blk = fs_rd64le(om + 48);
    if (tree_blk == 0) return -1;
    if (apfs_rd_blk(bd, tree_blk, leaf) != 0 || !apfs_verify_obj(leaf)) return -1;
    uint32_t nkeys = fs_rd32le(leaf + 36);
    if (nkeys > 120U) return -1;
    for (uint32_t i = 0; i < nkeys; i++) {
        const uint8_t *e = leaf + 64U + i * 32U;
        if (fs_rd64le(e) == want_oid) {
            *out_paddr = fs_rd64le(e + 16);
            return 0;
        }
    }
    return -1;
}

static int apfs_bmap_get(const apfs_p_t *p, uint64_t blk) {
    if (blk >= p->tracked_blocks) return 1;
    uint32_t bi = (uint32_t)(blk >> 3);
    return (p->bmap[APFS_BMAP_OFF + bi] >> (blk & 7U)) & 1U;
}

static void apfs_bmap_set(apfs_p_t *p, uint64_t blk, int used) {
    if (blk >= p->tracked_blocks) return;
    uint32_t bi = (uint32_t)(blk >> 3);
    uint8_t mask = (uint8_t)(1U << (blk & 7U));
    if (used) p->bmap[APFS_BMAP_OFF + bi] |= mask;
    else      p->bmap[APFS_BMAP_OFF + bi] &= (uint8_t)~mask;
}

static int apfs_flush_bmap(fs_mount_t *m) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    apfs_seal_obj(p->bmap, p->spaceman_blk, p->xid, APFS_OBJ_SPACMAN, 0);
    return apfs_wr_blk(m->bdev, p->spaceman_blk, p->bmap);
}

static uint64_t apfs_alloc_blk(fs_mount_t *m) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    for (uint64_t b = APFS_BLK_CAT_ROOT + 1U; b < p->tracked_blocks; b++) {
        if (!apfs_bmap_get(p, b)) {
            apfs_bmap_set(p, b, 1);
            if (apfs_flush_bmap(m) != 0) return 0;
            return b;
        }
    }
    return 0;
}

static void apfs_free_blk(fs_mount_t *m, uint64_t b) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    if (b <= APFS_BLK_CAT_ROOT || b >= p->tracked_blocks) return;
    apfs_bmap_set(p, b, 0);
}

static int apfs_flush_apsb(fs_mount_t *m) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    uint8_t blk[APFS_BSIZE];
    if (apfs_rd_blk(m->bdev, p->apsb_blk, blk) != 0) return -1;
    fs_wr64le(blk + APFS_NEXT_INO_OFF, p->next_ino);
    apfs_seal_obj(blk, APFS_OID_APSB, p->xid, APFS_OBJ_FS, 0);
    return apfs_wr_blk(m->bdev, p->apsb_blk, blk);
}

static int apfs_save_cat_blk(fs_mount_t *m, uint64_t blk_no, uint8_t *buf) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    uint64_t oid = (blk_no == p->cat_root_blk) ? APFS_OID_CAT_ROOT : blk_no;
    uint32_t nrecs = 0;
    for (uint32_t i = 0; i < APFS_CAT_RECS_PER_BLK; i++) {
        if (buf[APFS_CAT_HDR_SZ + i * APFS_CAT_REC_SZ + 8] != APFS_TYPE_FREE) nrecs++;
    }
    fs_wr32le(buf + 36, nrecs);
    apfs_seal_obj(buf, oid, p->xid, APFS_OBJ_BTREE_NODE, 0);
    return apfs_wr_blk(m->bdev, blk_no, buf);
}

static int apfs_cat_add(fs_mount_t *m, const uint8_t rec[APFS_CAT_REC_SZ]) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    uint8_t *buf = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!buf) return -1;
    uint64_t cur = p->cat_root_blk;
    for (uint32_t hop = 0; hop < APFS_MAX_CAT_HOPS && cur != 0; hop++) {
        if (apfs_rd_blk(m->bdev, cur, buf) != 0) { FS_FREE(buf); return -1; }
        for (uint32_t i = 0; i < APFS_CAT_RECS_PER_BLK; i++) {
            uint8_t *slot = buf + APFS_CAT_HDR_SZ + i * APFS_CAT_REC_SZ;
            if (slot[8] == APFS_TYPE_FREE) {
                o_c(slot, rec, APFS_CAT_REC_SZ);
                int rc = apfs_save_cat_blk(m, cur, buf);
                FS_FREE(buf);
                return rc;
            }
        }
        uint64_t nxt = fs_rd64le(buf + 40);
        if (nxt == 0) {
            uint64_t nb = apfs_alloc_blk(m);
            if (nb == 0) { FS_FREE(buf); return -1; }
            fs_wr64le(buf + 40, nb);
            if (apfs_save_cat_blk(m, cur, buf) != 0) { FS_FREE(buf); return -1; }
            o_z(buf, APFS_BSIZE);
            fs_wr16le(buf + 32, 0x0002U); /* leaf */
            fs_wr16le(buf + 34, 0);
            fs_wr64le(buf + 40, 0);
            fs_wr64le(buf + 48, cur);
            o_c(buf + APFS_CAT_HDR_SZ, rec, APFS_CAT_REC_SZ);
            int rc = apfs_save_cat_blk(m, nb, buf);
            FS_FREE(buf);
            return rc;
        }
        cur = nxt;
    }
    FS_FREE(buf);
    return -1;
}

static int apfs_cat_find_inode(fs_mount_t *m, uint64_t ino, uint64_t *out_blk, uint32_t *out_idx, uint8_t *out_rec) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    uint8_t *buf = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!buf) return -1;
    uint64_t cur = p->cat_root_blk;
    for (uint32_t hop = 0; hop < APFS_MAX_CAT_HOPS && cur != 0; hop++) {
        if (apfs_rd_blk(m->bdev, cur, buf) != 0) { FS_FREE(buf); return -1; }
        for (uint32_t i = 0; i < APFS_CAT_RECS_PER_BLK; i++) {
            const uint8_t *s = buf + APFS_CAT_HDR_SZ + i * APFS_CAT_REC_SZ;
            if (s[8] == APFS_TYPE_INODE && fs_rd64le(s) == ino) {
                if (out_blk) *out_blk = cur;
                if (out_idx) *out_idx = i;
                if (out_rec) o_c(out_rec, s, APFS_CAT_REC_SZ);
                FS_FREE(buf);
                return 0;
            }
        }
        cur = fs_rd64le(buf + 40);
    }
    FS_FREE(buf);
    return -1;
}

static int apfs_cat_find_drec(fs_mount_t *m, uint64_t parent, const char *name,
                              uint64_t *out_blk, uint32_t *out_idx, uint64_t *out_child) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    uint8_t *buf = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!buf) return -1;
    uint64_t cur = p->cat_root_blk;
    for (uint32_t hop = 0; hop < APFS_MAX_CAT_HOPS && cur != 0; hop++) {
        if (apfs_rd_blk(m->bdev, cur, buf) != 0) { FS_FREE(buf); return -1; }
        for (uint32_t i = 0; i < APFS_CAT_RECS_PER_BLK; i++) {
            const uint8_t *s = buf + APFS_CAT_HDR_SZ + i * APFS_CAT_REC_SZ;
            if (s[8] == APFS_TYPE_DIR_REC && fs_rd64le(s + 16) == parent && o_eq((const char *)(s + 32), name)) {
                if (out_blk) *out_blk = cur;
                if (out_idx) *out_idx = i;
                if (out_child) *out_child = fs_rd64le(s + 24);
                FS_FREE(buf);
                return 0;
            }
        }
        cur = fs_rd64le(buf + 40);
    }
    FS_FREE(buf);
    return -1;
}

static int apfs_cat_update_rec(fs_mount_t *m, uint64_t blk_no, uint32_t idx, const uint8_t rec[APFS_CAT_REC_SZ]) {
    uint8_t *buf = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!buf) return -1;
    if (apfs_rd_blk(m->bdev, blk_no, buf) != 0) { FS_FREE(buf); return -1; }
    o_c(buf + APFS_CAT_HDR_SZ + idx * APFS_CAT_REC_SZ, rec, APFS_CAT_REC_SZ);
    int rc = apfs_save_cat_blk(m, blk_no, buf);
    FS_FREE(buf);
    return rc;
}

static int apfs_split_path(const char *path, char parts[16][128], int *out_n) {
    int n = 0;
    const char *p = path ? path : "";
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        if (n >= 16) return -1;
        int i = 0;
        while (*p && *p != '/' && i < 127) parts[n][i++] = *p++;
        parts[n][i] = '\0';
        if (o_eq(parts[n], ".")) continue;
        if (o_eq(parts[n], "..")) { if (n > 0) n--; continue; }
        n++;
    }
    *out_n = n;
    return 0;
}

static int apfs_resolve_path(fs_mount_t *m, const char *path, uint64_t *out_ino, uint64_t *out_parent, char *out_leaf) {
    char parts[16][128];
    int n = 0;
    if (apfs_split_path(path, parts, &n) != 0) return -1;
    if (n == 0) {
        if (out_ino) *out_ino = APFS_ROOT_INO;
        if (out_parent) *out_parent = 1ULL;
        if (out_leaf) out_leaf[0] = '\0';
        return 0;
    }
    uint64_t cur = APFS_ROOT_INO;
    for (int i = 0; i < n; i++) {
        if (i + 1 == n && out_parent) *out_parent = cur;
        if (i + 1 == n && out_leaf) o_sncpy(out_leaf, parts[i], 128);
        uint64_t ch = 0;
        if (apfs_cat_find_drec(m, cur, parts[i], NULL, NULL, &ch) != 0) {
            if (i + 1 == n && out_ino == NULL) return 0; /* resolving parent only */
            return -1;
        }
        cur = ch;
    }
    if (out_ino) *out_ino = cur;
    return 0;
}

static int apfs_create_entry(fs_mount_t *m, const char *path, uint32_t mode, uint64_t *out_ino) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    if (p->ro) return -1;
    uint64_t parent = 0;
    char leaf[128];
    if (apfs_resolve_path(m, path, NULL, &parent, leaf) != 0 || !leaf[0]) return -1;
    uint64_t existing = 0;
    if (apfs_cat_find_drec(m, parent, leaf, NULL, NULL, &existing) == 0) {
        if (out_ino) *out_ino = existing;
        return 0;
    }
    uint64_t ino = p->next_ino++;
    uint8_t rec[APFS_CAT_REC_SZ];
    o_z(rec, sizeof(rec));
    fs_wr64le(rec + 0,  ino);
    rec[8] = APFS_TYPE_INODE;
    fs_wr16le(rec + 10, (uint16_t)(mode & 0xFFFFU));
    fs_wr64le(rec + 16, parent);
    fs_wr64le(rec + 24, 0);
    o_sncpy((char *)(rec + 32), leaf, 128);
    if (apfs_cat_add(m, rec) != 0) return -1;

    o_z(rec, sizeof(rec));
    fs_wr64le(rec + 0,  parent);
    rec[8] = APFS_TYPE_DIR_REC;
    fs_wr16le(rec + 10, (uint16_t)((mode & FS_MODE_IFDIR) ? 4 : 8));
    fs_wr64le(rec + 16, parent);
    fs_wr64le(rec + 24, ino);
    o_sncpy((char *)(rec + 32), leaf, 128);
    if (apfs_cat_add(m, rec) != 0) return -1;
    if (apfs_flush_apsb(m) != 0) return -1;
    if (out_ino) *out_ino = ino;
    return 0;
}

static int apfs_find_extent_blk(fs_mount_t *m, uint64_t ino, uint64_t log_off, uint64_t *out_pblk) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    uint8_t *buf = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!buf) return -1;
    uint64_t cur = p->cat_root_blk;
    for (uint32_t hop = 0; hop < APFS_MAX_CAT_HOPS && cur != 0; hop++) {
        if (apfs_rd_blk(m->bdev, cur, buf) != 0) { FS_FREE(buf); return -1; }
        for (uint32_t i = 0; i < APFS_CAT_RECS_PER_BLK; i++) {
            const uint8_t *s = buf + APFS_CAT_HDR_SZ + i * APFS_CAT_REC_SZ;
            if (s[8] == APFS_TYPE_FILE_EXTENT && fs_rd64le(s) == ino) {
                uint64_t start = fs_rd64le(s + 16);
                uint64_t elen  = fs_rd32le(s + 12);
                if (log_off >= start && log_off < start + elen) {
                    uint64_t rel = (log_off - start) >> 12;
                    *out_pblk = fs_rd64le(s + 24) + rel;
                    FS_FREE(buf);
                    return 0;
                }
            }
        }
        cur = fs_rd64le(buf + 40);
    }
    FS_FREE(buf);
    return -1;
}

static int apfs_ensure_blk(fs_mount_t *m, uint64_t ino, uint64_t log_blk_idx, uint64_t *out_pblk) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    uint64_t log_off = log_blk_idx << 12;
    if (apfs_find_extent_blk(m, ino, log_off, out_pblk) == 0) return 0;

    uint64_t nb = apfs_alloc_blk(m);
    if (nb == 0) return -1;
    uint8_t *zblk = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!zblk) return -1;
    o_z(zblk, APFS_BSIZE);
    if (apfs_wr_blk(m->bdev, nb, zblk) != 0) { FS_FREE(zblk); return -1; }

    /* Try coalescing onto an adjacent extent for this inode */
    uint64_t cur = p->cat_root_blk;
    for (uint32_t hop = 0; hop < APFS_MAX_CAT_HOPS && cur != 0; hop++) {
        if (apfs_rd_blk(m->bdev, cur, zblk) != 0) { FS_FREE(zblk); return -1; }
        for (uint32_t i = 0; i < APFS_CAT_RECS_PER_BLK; i++) {
            uint8_t *s = zblk + APFS_CAT_HDR_SZ + i * APFS_CAT_REC_SZ;
            if (s[8] == APFS_TYPE_FILE_EXTENT && fs_rd64le(s) == ino) {
                uint64_t start = fs_rd64le(s + 16);
                uint32_t elen  = fs_rd32le(s + 12);
                uint64_t pblk  = fs_rd64le(s + 24);
                uint64_t nblks = (uint64_t)(elen >> 12);
                if (start + elen == log_off && pblk + nblks == nb) {
                    fs_wr32le(s + 12, elen + APFS_BSIZE);
                    int rc = apfs_save_cat_blk(m, cur, zblk);
                    FS_FREE(zblk);
                    if (rc != 0) return -1;
                    *out_pblk = nb;
                    return 0;
                }
            }
        }
        cur = fs_rd64le(zblk + 40);
    }
    FS_FREE(zblk);

    uint8_t rec[APFS_CAT_REC_SZ];
    o_z(rec, sizeof(rec));
    fs_wr64le(rec + 0,  ino);
    rec[8] = APFS_TYPE_FILE_EXTENT;
    fs_wr32le(rec + 12, APFS_BSIZE);
    fs_wr64le(rec + 16, log_off);
    fs_wr64le(rec + 24, nb);
    if (apfs_cat_add(m, rec) != 0) return -1;
    *out_pblk = nb;
    return 0;
}

static int apfs_free_extents_from(fs_mount_t *m, uint64_t ino, uint64_t from_off) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    uint8_t *buf = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!buf) return -1;
    int dirty_bmap = 0;
    uint64_t cur = p->cat_root_blk;
    for (uint32_t hop = 0; hop < APFS_MAX_CAT_HOPS && cur != 0; hop++) {
        if (apfs_rd_blk(m->bdev, cur, buf) != 0) { FS_FREE(buf); return -1; }
        int dirty = 0;
        for (uint32_t i = 0; i < APFS_CAT_RECS_PER_BLK; i++) {
            uint8_t *s = buf + APFS_CAT_HDR_SZ + i * APFS_CAT_REC_SZ;
            if (s[8] != APFS_TYPE_FILE_EXTENT || fs_rd64le(s) != ino) continue;
            uint64_t start = fs_rd64le(s + 16);
            uint32_t elen  = fs_rd32le(s + 12);
            uint64_t pblk  = fs_rd64le(s + 24);
            uint64_t nblks = (uint64_t)(elen >> 12);
            if (start >= from_off) {
                for (uint64_t k = 0; k < nblks; k++) apfs_free_blk(m, pblk + k);
                o_z(s, APFS_CAT_REC_SZ);
                dirty = 1; dirty_bmap = 1;
            } else if (start + elen > from_off) {
                uint64_t keep_blks = (from_off - start + APFS_BSIZE - 1U) >> 12;
                for (uint64_t k = keep_blks; k < nblks; k++) apfs_free_blk(m, pblk + k);
                fs_wr32le(s + 12, (uint32_t)(keep_blks << 12));
                dirty = 1; dirty_bmap = 1;
            }
        }
        if (dirty && apfs_save_cat_blk(m, cur, buf) != 0) { FS_FREE(buf); return -1; }
        cur = fs_rd64le(buf + 40);
    }
    FS_FREE(buf);
    if (dirty_bmap) return apfs_flush_bmap(m);
    return 0;
}

static int apfs_probe(fs_bdev_t *bd) {
    uint8_t b[512];
    if (fs_bdev_read(bd, 0, 1, b) != 0) return 0;
    return (b[NX_MAGIC_OFF]=='N' && b[NX_MAGIC_OFF+1]=='X' &&
            b[NX_MAGIC_OFF+2]=='S' && b[NX_MAGIC_OFF+3]=='B');
}

static int apfs_format(fs_bdev_t *bd, const char *label, int fs_type) {
    (void)fs_type;
    uint64_t total_blks = bd->total_sectors >> 3;
    if (total_blks < 16ULL) return -1;
    uint64_t tracked = (total_blks < APFS_BMAP_MAX_BLKS) ? total_blks : APFS_BMAP_MAX_BLKS;

    uint8_t *blk = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!blk) return -1;

    /* Block 0: NXSB Container Superblock */
    o_z(blk, APFS_BSIZE);
    o_c(blk + NX_MAGIC_OFF, "NXSB", 4);
    fs_wr32le(blk + NX_BSIZE_OFF, APFS_BSIZE);
    fs_wr64le(blk + NX_BLKCNT_OFF, total_blks);
    fs_wr64le(blk + NX_NEXT_OID_OFF, 0x402ULL);
    fs_wr64le(blk + NX_NEXT_XID_OFF, 2ULL);
    fs_wr64le(blk + NX_SPACEMAN_OID_OFF, (uint64_t)APFS_BLK_SPACMAN);
    fs_wr64le(blk + NX_OMAP_OID_OFF, (uint64_t)APFS_BLK_OMAP);
    fs_wr64le(blk + NX_FS_OID0_OFF, APFS_OID_APSB);
    apfs_seal_obj(blk, 1ULL, 1ULL, APFS_OBJ_NXSB, 0);
    if (apfs_wr_blk(bd, APFS_BLK_NXSB, blk) != 0) { FS_FREE(blk); return -1; }

    /* Block 1: Space Manager allocation bitmap (blocks 0..5 used) */
    o_z(blk, APFS_BSIZE);
    blk[APFS_BMAP_OFF] = 0x3FU; /* bits 0..5 */
    for (uint64_t b = tracked; b < APFS_BMAP_MAX_BLKS; b++) {
        blk[APFS_BMAP_OFF + (b >> 3)] |= (uint8_t)(1U << (b & 7U));
    }
    apfs_seal_obj(blk, (uint64_t)APFS_BLK_SPACMAN, 1ULL, APFS_OBJ_SPACMAN, 0);
    if (apfs_wr_blk(bd, APFS_BLK_SPACMAN, blk) != 0) { FS_FREE(blk); return -1; }

    /* Block 2: Container Omap header */
    o_z(blk, APFS_BSIZE);
    fs_wr32le(blk + 40, APFS_OBJ_BTREE_NODE);
    fs_wr64le(blk + 48, (uint64_t)APFS_BLK_OMAP_LEAF);
    apfs_seal_obj(blk, (uint64_t)APFS_BLK_OMAP, 1ULL, APFS_OBJ_OMAP, 0);
    if (apfs_wr_blk(bd, APFS_BLK_OMAP, blk) != 0) { FS_FREE(blk); return -1; }

    /* Block 3: Container Omap leaf (0x400 -> 4 APSB, 0x401 -> 5 Catalog root) */
    o_z(blk, APFS_BSIZE);
    fs_wr16le(blk + 32, 0x0003U); /* root | leaf */
    fs_wr32le(blk + 36, 2U);
    fs_wr64le(blk + 64,  APFS_OID_APSB);     fs_wr64le(blk + 72,  1ULL);
    fs_wr64le(blk + 80,  APFS_BLK_APSB);     fs_wr32le(blk + 88,  0); fs_wr32le(blk + 92, APFS_BSIZE);
    fs_wr64le(blk + 96,  APFS_OID_CAT_ROOT); fs_wr64le(blk + 104, 1ULL);
    fs_wr64le(blk + 112, APFS_BLK_CAT_ROOT); fs_wr32le(blk + 120, 0); fs_wr32le(blk + 124, APFS_BSIZE);
    apfs_seal_obj(blk, (uint64_t)APFS_BLK_OMAP_LEAF, 1ULL, APFS_OBJ_BTREE_NODE, 0);
    if (apfs_wr_blk(bd, APFS_BLK_OMAP_LEAF, blk) != 0) { FS_FREE(blk); return -1; }

    /* Block 4: APSB Volume Superblock (unencrypted) */
    o_z(blk, APFS_BSIZE);
    o_c(blk + APFS_MAGIC_OFF, "APSB", 4);
    fs_wr32le(blk + APFS_FS_IDX_OFF, 0);
    fs_wr64le(blk + APFS_FS_FLAGS_OFF, APFS_FS_UNENCRYPTED);
    fs_wr32le(blk + APFS_ROOT_TYPE_OFF, APFS_OBJ_BTREE);
    fs_wr64le(blk + APFS_ROOT_OID_OFF, APFS_OID_CAT_ROOT);
    fs_wr64le(blk + APFS_NEXT_INO_OFF, 16ULL);
    o_sncpy((char *)(blk + APFS_VOLNAME_OFF), (label && label[0]) ? label : "AmigaAPFS", 256);
    apfs_seal_obj(blk, APFS_OID_APSB, 1ULL, APFS_OBJ_FS, 0);
    if (apfs_wr_blk(bd, APFS_BLK_APSB, blk) != 0) { FS_FREE(blk); return -1; }

    /* Block 5: Catalog root leaf seeded with root directory inode (ino=2) */
    o_z(blk, APFS_BSIZE);
    fs_wr16le(blk + 32, 0x0003U); /* root | leaf */
    fs_wr32le(blk + 36, 1U);
    uint8_t *r0 = blk + APFS_CAT_HDR_SZ;
    fs_wr64le(r0 + 0,  APFS_ROOT_INO);
    r0[8] = APFS_TYPE_INODE;
    fs_wr16le(r0 + 10, (uint16_t)(FS_MODE_IFDIR | 0755U));
    fs_wr64le(r0 + 16, 1ULL);
    apfs_seal_obj(blk, APFS_OID_CAT_ROOT, 1ULL, APFS_OBJ_BTREE_NODE, 0);
    int rc = apfs_wr_blk(bd, APFS_BLK_CAT_ROOT, blk);
    FS_FREE(blk);
    return rc;
}

static int apfs_mount(fs_bdev_t *bd, fs_mount_t **out) {
    if (!apfs_probe(bd)) return -1;
    uint8_t *blk = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!blk) return -1;
    if (apfs_rd_blk(bd, APFS_BLK_NXSB, blk) != 0) { FS_FREE(blk); return -1; }

    fs_mount_t *m = (fs_mount_t *)FS_ALLOC(sizeof(fs_mount_t));
    apfs_p_t *p = (apfs_p_t *)FS_ALLOC(sizeof(apfs_p_t));
    if (!m || !p) { FS_FREE(blk); FS_FREE(m); FS_FREE(p); return -1; }
    o_z(m, sizeof(*m)); o_z(p, sizeof(*p));
    m->drv = &g_apfs_driver; m->bdev = bd; m->fs_type = FS_TYPE_APFS; m->priv = p;

    uint32_t bsz = fs_rd32le(blk + NX_BSIZE_OFF);
    uint64_t omap_oid = fs_rd64le(blk + NX_OMAP_OID_OFF);
    uint64_t sm_oid = fs_rd64le(blk + NX_SPACEMAN_OID_OFF);
    uint64_t fs_oid = fs_rd64le(blk + NX_FS_OID0_OFF);

    /* Bare synthetic NXSB header -> graceful RO fallback */
    if (bsz == 0 && omap_oid == 0 && sm_oid == 0) {
        p->ro = true;
        p->synthetic_ro = true;
        o_sncpy(m->label, "APFS_RO", sizeof(m->label));
        FS_FREE(blk);
        *out = m;
        return 0;
    }

    if (bsz != APFS_BSIZE || !apfs_verify_obj(blk)) {
        FS_FREE(blk); FS_FREE(p); FS_FREE(m);
        return -1;
    }
    p->total_blocks = fs_rd64le(blk + NX_BLKCNT_OFF);
    p->tracked_blocks = (p->total_blocks < APFS_BMAP_MAX_BLKS) ? p->total_blocks : APFS_BMAP_MAX_BLKS;
    p->spaceman_blk = sm_oid;
    p->omap_blk = omap_oid;
    p->xid = fs_rd64le(blk + NX_NEXT_XID_OFF);
    if (p->xid == 0) p->xid = 1ULL;

    uint64_t apsb_blk = 0;
    if (apfs_omap_lookup(bd, omap_oid, fs_oid ? fs_oid : APFS_OID_APSB, &apsb_blk) != 0 ||
        apfs_rd_blk(bd, apsb_blk, blk) != 0 || !apfs_verify_obj(blk) ||
        !(blk[APFS_MAGIC_OFF]=='A' && blk[APFS_MAGIC_OFF+1]=='P' &&
          blk[APFS_MAGIC_OFF+2]=='S' && blk[APFS_MAGIC_OFF+3]=='B')) {
        /* Valid NXSB container without readable APSB -> RO fallback */
        p->ro = true;
        p->synthetic_ro = true;
        o_sncpy(m->label, "APFS_RO", sizeof(m->label));
        FS_FREE(blk);
        *out = m;
        return 0;
    }
    p->apsb_blk = apsb_blk;
    uint64_t fs_flags = fs_rd64le(blk + APFS_FS_FLAGS_OFF);
    uint64_t cat_oid  = fs_rd64le(blk + APFS_ROOT_OID_OFF);
    p->next_ino = fs_rd64le(blk + APFS_NEXT_INO_OFF);
    if (p->next_ino < 16ULL) p->next_ino = 16ULL;
    const char *vn = (const char *)(blk + APFS_VOLNAME_OFF);
    o_sncpy(m->label, vn[0] ? vn : ((fs_flags & APFS_FS_UNENCRYPTED) ? "AmigaAPFS" : "APFS_ENC"), sizeof(m->label));

    if (apfs_omap_lookup(bd, omap_oid, cat_oid, &p->cat_root_blk) != 0) {
        FS_FREE(blk); FS_FREE(p); FS_FREE(m);
        return -1;
    }
    if (apfs_rd_blk(bd, p->spaceman_blk, p->bmap) != 0 || !apfs_verify_obj(p->bmap)) {
        FS_FREE(blk); FS_FREE(p); FS_FREE(m);
        return -1;
    }
    p->ro = ((fs_flags & APFS_FS_UNENCRYPTED) == 0);
    FS_FREE(blk);
    *out = m;
    return 0;
}

static void apfs_unmount(fs_mount_t *m) {
    if (!m) return;
    if (m->priv) FS_FREE(m->priv);
    FS_FREE(m);
}

static int apfs_stat_op(fs_mount_t *m, const char *path, fs_stat_t *st) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    o_z(st, sizeof(*st));
    if (p->synthetic_ro) { st->mode = FS_MODE_IFDIR | 0555U; return 0; }
    uint64_t ino = 0;
    if (apfs_resolve_path(m, path, &ino, NULL, NULL) != 0) return -1;
    uint8_t rec[APFS_CAT_REC_SZ];
    if (apfs_cat_find_inode(m, ino, NULL, NULL, rec) != 0) return -1;
    st->ino = (uint32_t)ino;
    st->mode = fs_rd16le(rec + 10);
    st->size = fs_rd64le(rec + 24);
    return 0;
}

static int apfs_readdir_op(fs_mount_t *m, const char *path, fs_dirent_t *ents, int max_e) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    if (p->synthetic_ro) return 0;
    uint64_t dir_ino = 0;
    if (apfs_resolve_path(m, path, &dir_ino, NULL, NULL) != 0) return -1;
    uint8_t *buf = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!buf) return -1;
    int cnt = 0;
    uint64_t cur = p->cat_root_blk;
    for (uint32_t hop = 0; hop < APFS_MAX_CAT_HOPS && cur != 0 && cnt < max_e; hop++) {
        if (apfs_rd_blk(m->bdev, cur, buf) != 0) { FS_FREE(buf); return -1; }
        for (uint32_t i = 0; i < APFS_CAT_RECS_PER_BLK && cnt < max_e; i++) {
            const uint8_t *s = buf + APFS_CAT_HDR_SZ + i * APFS_CAT_REC_SZ;
            if (s[8] == APFS_TYPE_DIR_REC && fs_rd64le(s + 16) == dir_ino) {
                uint64_t ch_ino = fs_rd64le(s + 24);
                uint8_t irec[APFS_CAT_REC_SZ];
                o_z(&ents[cnt], sizeof(fs_dirent_t));
                o_sncpy(ents[cnt].name, (const char *)(s + 32), 128);
                ents[cnt].ino = (uint32_t)ch_ino;
                ents[cnt].is_dir = (fs_rd16le(s + 10) == 4);
                if (apfs_cat_find_inode(m, ch_ino, NULL, NULL, irec) == 0) {
                    ents[cnt].is_dir = ((fs_rd16le(irec + 10) & FS_MODE_IFMT) == FS_MODE_IFDIR);
                    ents[cnt].size = fs_rd64le(irec + 24);
                }
                cnt++;
            }
        }
        cur = fs_rd64le(buf + 40);
    }
    FS_FREE(buf);
    return cnt;
}

static int apfs_create_op(fs_mount_t *m, const char *path, uint32_t mode) {
    uint32_t fmode = (mode & 07777U) ? (mode & 07777U) : 0644U;
    return apfs_create_entry(m, path, FS_MODE_IFREG | fmode, NULL);
}

static int apfs_mkdir_op(fs_mount_t *m, const char *path, uint32_t mode) {
    uint32_t dmode = (mode & 07777U) ? (mode & 07777U) : 0755U;
    return apfs_create_entry(m, path, FS_MODE_IFDIR | dmode, NULL);
}

static int apfs_read_file_op(fs_mount_t *m, const char *path, uint64_t off, void *buf, uint32_t len, uint32_t *out_rd) {
    if (out_rd) *out_rd = 0;
    apfs_p_t *p = (apfs_p_t *)m->priv;
    if (p->synthetic_ro) return -1;
    uint64_t ino = 0;
    if (apfs_resolve_path(m, path, &ino, NULL, NULL) != 0) return -1;
    uint8_t irec[APFS_CAT_REC_SZ];
    if (apfs_cat_find_inode(m, ino, NULL, NULL, irec) != 0) return -1;
    uint64_t fsz = fs_rd64le(irec + 24);
    if (off >= fsz || len == 0) return 0;
    uint32_t want = len;
    if (off + want > fsz) want = (uint32_t)(fsz - off);

    uint8_t *blk = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!blk) return -1;
    uint32_t done = 0;
    uint8_t *dst = (uint8_t *)buf;
    while (done < want) {
        uint64_t cur_off = off + done;
        uint64_t lbi = cur_off >> 12;
        uint32_t boff = (uint32_t)(cur_off & (APFS_BSIZE - 1U));
        uint32_t ch = APFS_BSIZE - boff;
        if (ch > want - done) ch = want - done;
        uint64_t pblk = 0;
        if (apfs_find_extent_blk(m, ino, lbi << 12, &pblk) != 0) {
            o_z(dst + done, ch);
        } else {
            if (apfs_rd_blk(m->bdev, pblk, blk) != 0) { FS_FREE(blk); return -1; }
            o_c(dst + done, blk + boff, ch);
        }
        done += ch;
    }
    FS_FREE(blk);
    if (out_rd) *out_rd = done;
    return 0;
}

static int apfs_write_file_op(fs_mount_t *m, const char *path, uint64_t off, const void *buf, uint32_t len, uint32_t *out_wr) {
    if (out_wr) *out_wr = 0;
    apfs_p_t *p = (apfs_p_t *)m->priv;
    if (p->ro) return -1;
    uint64_t ino = 0;
    if (apfs_resolve_path(m, path, &ino, NULL, NULL) != 0) {
        if (apfs_create_entry(m, path, FS_MODE_IFREG | 0644U, &ino) != 0) return -1;
    }
    uint64_t iblk = 0; uint32_t iidx = 0;
    uint8_t irec[APFS_CAT_REC_SZ];
    if (apfs_cat_find_inode(m, ino, &iblk, &iidx, irec) != 0) return -1;
    if ((fs_rd16le(irec + 10) & FS_MODE_IFMT) == FS_MODE_IFDIR) return -1;

    uint8_t *blk = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!blk) return -1;
    uint32_t done = 0;
    const uint8_t *src = (const uint8_t *)buf;
    while (done < len) {
        uint64_t cur_off = off + done;
        uint64_t lbi = cur_off >> 12;
        uint32_t boff = (uint32_t)(cur_off & (APFS_BSIZE - 1U));
        uint32_t ch = APFS_BSIZE - boff;
        if (ch > len - done) ch = len - done;
        uint64_t pblk = 0;
        if (apfs_ensure_blk(m, ino, lbi, &pblk) != 0) { FS_FREE(blk); return -1; }
        if (ch < APFS_BSIZE) {
            if (apfs_rd_blk(m->bdev, pblk, blk) != 0) { FS_FREE(blk); return -1; }
        }
        o_c(blk + boff, src + done, ch);
        if (apfs_wr_blk(m->bdev, pblk, blk) != 0) { FS_FREE(blk); return -1; }
        done += ch;
    }
    FS_FREE(blk);

    uint64_t old_sz = fs_rd64le(irec + 24);
    if (off + done > old_sz) {
        fs_wr64le(irec + 24, off + done);
        if (apfs_cat_update_rec(m, iblk, iidx, irec) != 0) return -1;
    }
    if (out_wr) *out_wr = done;
    return 0;
}

static int apfs_truncate_op(fs_mount_t *m, const char *path, uint64_t size) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    if (p->ro) return -1;
    uint64_t ino = 0;
    if (apfs_resolve_path(m, path, &ino, NULL, NULL) != 0) return -1;
    uint64_t iblk = 0; uint32_t iidx = 0;
    uint8_t irec[APFS_CAT_REC_SZ];
    if (apfs_cat_find_inode(m, ino, &iblk, &iidx, irec) != 0) return -1;
    uint64_t old_sz = fs_rd64le(irec + 24);
    if (size < old_sz) {
        uint64_t from_off = (size + APFS_BSIZE - 1U) & ~(uint64_t)(APFS_BSIZE - 1U);
        if (apfs_free_extents_from(m, ino, from_off) != 0) return -1;
        uint32_t tail = (uint32_t)(size & (APFS_BSIZE - 1U));
        if (tail > 0) {
            uint64_t pblk = 0;
            if (apfs_find_extent_blk(m, ino, size & ~(uint64_t)(APFS_BSIZE - 1U), &pblk) == 0) {
                uint8_t *blk = (uint8_t *)FS_ALLOC(APFS_BSIZE);
                if (blk && apfs_rd_blk(m->bdev, pblk, blk) == 0) {
                    o_z(blk + tail, APFS_BSIZE - tail);
                    apfs_wr_blk(m->bdev, pblk, blk);
                }
                FS_FREE(blk);
            }
        }
    }
    fs_wr64le(irec + 24, size);
    return apfs_cat_update_rec(m, iblk, iidx, irec);
}

static int apfs_remove_common(fs_mount_t *m, const char *path, int want_dir) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    if (p->ro) return -1;
    uint64_t ino = 0, parent = 0;
    char leaf[128];
    if (apfs_resolve_path(m, path, &ino, &parent, leaf) != 0 || ino == APFS_ROOT_INO) return -1;
    uint64_t iblk = 0, dblk = 0; uint32_t iidx = 0, didx = 0;
    uint8_t irec[APFS_CAT_REC_SZ];
    if (apfs_cat_find_inode(m, ino, &iblk, &iidx, irec) != 0) return -1;
    int is_dir = ((fs_rd16le(irec + 10) & FS_MODE_IFMT) == FS_MODE_IFDIR);
    if (is_dir != want_dir) return -1;
    if (want_dir) {
        fs_dirent_t tmp[1];
        if (apfs_readdir_op(m, path, tmp, 1) > 0) return -1; /* not empty */
    } else {
        if (apfs_free_extents_from(m, ino, 0) != 0) return -1;
    }
    if (apfs_cat_find_drec(m, parent, leaf, &dblk, &didx, NULL) != 0) return -1;
    uint8_t zrec[APFS_CAT_REC_SZ]; o_z(zrec, sizeof(zrec));
    if (apfs_cat_update_rec(m, dblk, didx, zrec) != 0) return -1;
    return apfs_cat_update_rec(m, iblk, iidx, zrec);
}

static int apfs_unlink_op(fs_mount_t *m, const char *path) { return apfs_remove_common(m, path, 0); }
static int apfs_rmdir_op(fs_mount_t *m, const char *path)  { return apfs_remove_common(m, path, 1); }

static int apfs_rename_op(fs_mount_t *m, const char *oldp, const char *newp) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    if (p->ro) return -1;
    uint64_t ino = 0, old_par = 0, new_par = 0;
    char old_leaf[128], new_leaf[128];
    if (apfs_resolve_path(m, oldp, &ino, &old_par, old_leaf) != 0 || ino == APFS_ROOT_INO) return -1;
    if (apfs_resolve_path(m, newp, NULL, &new_par, new_leaf) != 0 || !new_leaf[0]) return -1;
    uint64_t dblk = 0, iblk = 0; uint32_t didx = 0, iidx = 0;
    uint8_t irec[APFS_CAT_REC_SZ];
    if (apfs_cat_find_drec(m, old_par, old_leaf, &dblk, &didx, NULL) != 0) return -1;
    if (apfs_cat_find_inode(m, ino, &iblk, &iidx, irec) != 0) return -1;

    /* Remove conflicting destination file if present */
    uint64_t dst_ino = 0;
    if (apfs_cat_find_drec(m, new_par, new_leaf, NULL, NULL, &dst_ino) == 0 && dst_ino != ino) {
        if (apfs_unlink_op(m, newp) != 0) return -1;
    }

    uint8_t drec[APFS_CAT_REC_SZ]; o_z(drec, sizeof(drec));
    fs_wr64le(drec + 0,  new_par);
    drec[8] = APFS_TYPE_DIR_REC;
    fs_wr16le(drec + 10, (uint16_t)(((fs_rd16le(irec + 10) & FS_MODE_IFMT) == FS_MODE_IFDIR) ? 4 : 8));
    fs_wr64le(drec + 16, new_par);
    fs_wr64le(drec + 24, ino);
    o_sncpy((char *)(drec + 32), new_leaf, 128);
    if (apfs_cat_update_rec(m, dblk, didx, drec) != 0) return -1;

    fs_wr64le(irec + 16, new_par);
    o_sncpy((char *)(irec + 32), new_leaf, 128);
    return apfs_cat_update_rec(m, iblk, iidx, irec);
}

static int apfs_chmod_op(fs_mount_t *m, const char *path, uint32_t mode) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    if (p->ro) return -1;
    uint64_t ino = 0;
    if (apfs_resolve_path(m, path, &ino, NULL, NULL) != 0) return -1;
    uint64_t iblk = 0; uint32_t iidx = 0;
    uint8_t irec[APFS_CAT_REC_SZ];
    if (apfs_cat_find_inode(m, ino, &iblk, &iidx, irec) != 0) return -1;
    uint16_t cur = fs_rd16le(irec + 10);
    fs_wr16le(irec + 10, (uint16_t)((cur & FS_MODE_IFMT) | (mode & 07777U)));
    return apfs_cat_update_rec(m, iblk, iidx, irec);
}

static int apfs_statfs_op(fs_mount_t *m, uint64_t *t, uint64_t *f, char *l) {
    apfs_p_t *p = (apfs_p_t *)m->priv;
    if (p->synthetic_ro) {
        if (t) *t = m->bdev->total_sectors * 512ULL;
        if (f) *f = 0;
        if (l) o_sncpy(l, m->label, 32);
        return 0;
    }
    uint64_t free_blks = 0;
    for (uint64_t b = 0; b < p->tracked_blocks; b++) {
        if (!apfs_bmap_get(p, b)) free_blks++;
    }
    if (t) *t = p->total_blocks << 12;
    if (f) *f = free_blks << 12;
    if (l) o_sncpy(l, m->label, 32);
    return 0;
}

static int apfs_check_op(fs_bdev_t *bd) {
    if (!apfs_probe(bd)) return -1;
    uint8_t *blk = (uint8_t *)FS_ALLOC(APFS_BSIZE);
    if (!blk) return -1;
    if (apfs_rd_blk(bd, APFS_BLK_NXSB, blk) != 0) { FS_FREE(blk); return -1; }
    uint32_t bsz = fs_rd32le(blk + NX_BSIZE_OFF);
    uint64_t sm  = fs_rd64le(blk + NX_SPACEMAN_OID_OFF);
    uint64_t om  = fs_rd64le(blk + NX_OMAP_OID_OFF);
    uint64_t fs_oid = fs_rd64le(blk + NX_FS_OID0_OFF);
    if (bsz == 0 && sm == 0 && om == 0) { FS_FREE(blk); return 0; } /* synthetic RO stub */
    if (bsz != APFS_BSIZE || !apfs_verify_obj(blk)) { FS_FREE(blk); return -1; }

    /* Verify SpaceMan, Omap header/leaf, APSB, and Catalog chain Fletcher-64 */
    if (apfs_rd_blk(bd, sm, blk) != 0 || !apfs_verify_obj(blk)) { FS_FREE(blk); return -1; }
    if (apfs_rd_blk(bd, om, blk) != 0 || !apfs_verify_obj(blk)) { FS_FREE(blk); return -1; }
    uint64_t om_leaf = fs_rd64le(blk + 48);
    if (apfs_rd_blk(bd, om_leaf, blk) != 0 || !apfs_verify_obj(blk)) { FS_FREE(blk); return -1; }

    uint64_t apsb_blk = 0, cat_blk = 0;
    if (apfs_omap_lookup(bd, om, fs_oid ? fs_oid : APFS_OID_APSB, &apsb_blk) != 0) { FS_FREE(blk); return -1; }
    if (apfs_rd_blk(bd, apsb_blk, blk) != 0 || !apfs_verify_obj(blk) ||
        !(blk[APFS_MAGIC_OFF]=='A' && blk[APFS_MAGIC_OFF+1]=='P' &&
          blk[APFS_MAGIC_OFF+2]=='S' && blk[APFS_MAGIC_OFF+3]=='B')) {
        FS_FREE(blk); return -1;
    }
    uint64_t cat_oid = fs_rd64le(blk + APFS_ROOT_OID_OFF);
    if (apfs_omap_lookup(bd, om, cat_oid, &cat_blk) != 0) { FS_FREE(blk); return -1; }

    uint64_t cur = cat_blk;
    for (uint32_t hop = 0; hop < APFS_MAX_CAT_HOPS && cur != 0; hop++) {
        if (apfs_rd_blk(bd, cur, blk) != 0 || !apfs_verify_obj(blk)) { FS_FREE(blk); return -1; }
        cur = fs_rd64le(blk + 40);
    }
    FS_FREE(blk);
    return (cur == 0) ? 0 : -1;
}

const fs_driver_t g_apfs_driver = {
    .name = "APFS", .fs_type = FS_TYPE_APFS, .read_only = false,
    .probe = apfs_probe, .mount = apfs_mount, .unmount = apfs_unmount,
    .stat = apfs_stat_op, .readdir = apfs_readdir_op,
    .read_file = apfs_read_file_op, .write_file = apfs_write_file_op,
    .create = apfs_create_op, .mkdir = apfs_mkdir_op,
    .unlink = apfs_unlink_op, .rmdir = apfs_rmdir_op,
    .rename = apfs_rename_op, .truncate = apfs_truncate_op,
    .chmod = apfs_chmod_op, .format = apfs_format,
    .check = apfs_check_op, .statfs = apfs_statfs_op,
};

/* ==================== Clean-Room ISO 9660 + Joliet + Rock Ridge (RO) ==================== */
typedef struct {
    uint32_t block_size;
    uint32_t vol_blocks;
    uint32_t root_lba;
    uint32_t root_len;
    int      joliet;
    char     label[36];
} iso_priv_t;

typedef struct {
    uint32_t lba;
    uint32_t len;
    uint32_t mode;
    uint8_t  is_dir;
    char     name[128];
} iso_entry_t;

static int iso_read_lba(fs_bdev_t *bd, uint32_t block_size, uint32_t lba, uint8_t *buf2k) {
    uint32_t bs = (block_size >= 512 && (block_size % 512) == 0) ? block_size : 2048U;
    uint32_t spb = bs / 512U;
    return fs_bdev_read(bd, (uint64_t)lba * spb, spb, buf2k);
}

static void iso_trim_spaces(char *s) {
    size_t n = 0;
    while (s[n]) n++;
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = '\0';
}

static void iso_decode_ucs2(const uint8_t *src, size_t nbytes, char *dst, size_t dst_sz) {
    size_t o = 0;
    for (size_t i = 0; i + 1 < nbytes && o + 1 < dst_sz; i += 2) {
        uint16_t ch = fs_rd16be(src + i);
        if (ch == 0) break;
        if (ch < 0x80) dst[o++] = (char)ch;
        else if (ch < 0x800 && o + 2 < dst_sz) {
            dst[o++] = (char)(0xC0 | (ch >> 6));
            dst[o++] = (char)(0x80 | (ch & 0x3F));
        } else {
            dst[o++] = '?';
        }
    }
    dst[o] = '\0';
}

static void iso_strip_ver(char *name) {
    size_t n = 0;
    while (name[n]) {
        if (name[n] == ';') { name[n] = '\0'; break; }
        n++;
    }
    while (n > 0 && name[n - 1] == '.') name[--n] = '\0';
}

static int iso_parse_record(const uint8_t *rec, int rec_len, int joliet, iso_entry_t *out, int *out_dot_kind) {
    if (rec_len < 34) return -1;
    uint8_t id_len = rec[32];
    if (33 + id_len > rec_len) return -1;
    o_z(out, sizeof(*out));
    out->lba = fs_rd32le(rec + 2);
    out->len = fs_rd32le(rec + 10);
    out->is_dir = (rec[25] & 0x02U) ? 1 : 0;
    out->mode = out->is_dir ? (FS_MODE_IFDIR | 0555U) : (FS_MODE_IFREG | 0444U);
    if (out_dot_kind) *out_dot_kind = 0;
    if (id_len == 1 && (rec[33] == 0x00 || rec[33] == 0x01)) {
        if (out_dot_kind) *out_dot_kind = (rec[33] == 0x00) ? 1 : 2;
        out->name[0] = '.';
        if (rec[33] == 0x01) { out->name[1] = '.'; out->name[2] = '\0'; }
        else out->name[1] = '\0';
        return 0;
    }
    if (joliet) {
        iso_decode_ucs2(rec + 33, id_len, out->name, sizeof(out->name));
        iso_strip_ver(out->name);
    } else {
        char rr_name[128];
        size_t rr_len = 0;
        int su_off = 33 + id_len + (((id_len & 1U) == 0U) ? 1 : 0);
        while (su_off + 4 <= rec_len) {
            uint8_t s0 = rec[su_off], s1 = rec[su_off + 1];
            uint8_t sl = rec[su_off + 2];
            if (sl < 4 || su_off + sl > rec_len) break;
            if (s0 == 'N' && s1 == 'M' && sl >= 5) {
                uint8_t nflags = rec[su_off + 4];
                if (!(nflags & 0x06U)) {
                    for (int k = 5; k < sl && rr_len + 1 < sizeof(rr_name); k++)
                        rr_name[rr_len++] = (char)rec[su_off + k];
                }
            } else if (s0 == 'P' && s1 == 'X' && sl >= 12) {
                uint32_t pm = fs_rd32le(rec + su_off + 4);
                if (pm) out->mode = pm;
            }
            su_off += sl;
        }
        if (rr_len > 0) {
            rr_name[rr_len] = '\0';
            o_sncpy(out->name, rr_name, sizeof(out->name));
        } else {
            size_t cn = (id_len < sizeof(out->name) - 1) ? id_len : (sizeof(out->name) - 1);
            o_c(out->name, rec + 33, cn);
            out->name[cn] = '\0';
            iso_strip_ver(out->name);
        }
    }
    return 0;
}

static int iso_probe(fs_bdev_t *bd) {
    uint8_t b[512];
    for (uint32_t vb = 16; vb < 32; vb++) {
        if (fs_bdev_read(bd, (uint64_t)vb * 4U, 1, b) != 0) return 0;
        if (b[1] != 'C' || b[2] != 'D' || b[3] != '0' || b[4] != '0' || b[5] != '1') return 0;
        if (b[0] == 1) return 1;
        if (b[0] == 255) return 0;
    }
    return 0;
}

static int iso_mount(fs_bdev_t *bd, fs_mount_t **out) {
    uint8_t *vd = (uint8_t *)FS_ALLOC(2048);
    if (!vd) return -1;
    int got_pvd = 0, got_svd = 0;
    iso_priv_t *p = (iso_priv_t *)FS_ALLOC(sizeof(iso_priv_t));
    if (!p) { FS_FREE(vd); return -1; }
    p->block_size = 2048U;

    for (uint32_t vb = 16; vb < 32; vb++) {
        if (iso_read_lba(bd, 2048U, vb, vd) != 0) break;
        if (vd[1] != 'C' || vd[2] != 'D' || vd[3] != '0' || vd[4] != '0' || vd[5] != '1') break;
        if (vd[0] == 1 && !got_pvd) {
            got_pvd = 1;
            if (!got_svd) {
                uint16_t bs = fs_rd16le(vd + 128);
                if (bs == 512 || bs == 1024 || bs == 2048) p->block_size = bs;
                p->vol_blocks = fs_rd32le(vd + 80);
                p->root_lba = fs_rd32le(vd + 156 + 2);
                p->root_len = fs_rd32le(vd + 156 + 10);
                o_c(p->label, vd + 40, 32);
                p->label[32] = '\0';
                iso_trim_spaces(p->label);
            }
        } else if (vd[0] == 2 && !got_svd) {
            if (vd[88] == '%' && vd[89] == '/' && (vd[90] == '@' || vd[90] == 'C' || vd[90] == 'E')) {
                got_svd = 1;
                p->joliet = 1;
                uint16_t bs = fs_rd16le(vd + 128);
                if (bs == 512 || bs == 1024 || bs == 2048) p->block_size = bs;
                p->vol_blocks = fs_rd32le(vd + 80);
                p->root_lba = fs_rd32le(vd + 156 + 2);
                p->root_len = fs_rd32le(vd + 156 + 10);
                iso_decode_ucs2(vd + 40, 32, p->label, sizeof(p->label));
                iso_trim_spaces(p->label);
            }
        } else if (vd[0] == 255) {
            break;
        }
    }
    FS_FREE(vd);
    if (!got_pvd && !got_svd) { FS_FREE(p); return -1; }
    if (!p->label[0]) o_sncpy(p->label, "CDROM", sizeof(p->label));
    fs_mount_t *m = (fs_mount_t *)FS_ALLOC(sizeof(fs_mount_t));
    if (!m) { FS_FREE(p); return -1; }
    m->drv = &g_iso9660_driver;
    m->bdev = bd;
    m->fs_type = FS_TYPE_ISO9660;
    m->priv = p;
    o_sncpy(m->label, p->label, sizeof(m->label));
    *out = m;
    return 0;
}

static void iso_unmount(fs_mount_t *m) {
    if (!m) return;
    if (m->priv) FS_FREE(m->priv);
    FS_FREE(m);
}

static int iso_find_in_dir(fs_mount_t *m, uint32_t dir_lba, uint32_t dir_len,
                           const char *want, iso_entry_t *out) {
    iso_priv_t *p = (iso_priv_t *)m->priv;
    uint32_t bs = p->block_size;
    uint8_t *blk = (uint8_t *)FS_ALLOC(bs < 2048U ? 2048U : bs);
    if (!blk) return -1;
    uint32_t off = 0;
    while (off < dir_len) {
        uint32_t cur_blk = dir_lba + (off / bs);
        if (iso_read_lba(m->bdev, bs, cur_blk, blk) != 0) break;
        uint32_t pos = off % bs;
        while (pos < bs && off < dir_len) {
            uint8_t rlen = blk[pos];
            if (rlen == 0) {
                uint32_t adv = bs - pos;
                off += adv;
                break;
            }
            if (pos + rlen > bs) {
                off += bs - pos;
                break;
            }
            iso_entry_t ent;
            int dk = 0;
            if (iso_parse_record(blk + pos, rlen, p->joliet, &ent, &dk) == 0 && dk == 0) {
                if (o_eq_ci(ent.name, want)) {
                    *out = ent;
                    FS_FREE(blk);
                    return 0;
                }
            }
            pos += rlen;
            off += rlen;
        }
    }
    FS_FREE(blk);
    return -1;
}

static int iso_resolve(fs_mount_t *m, const char *path, iso_entry_t *out) {
    iso_priv_t *p = (iso_priv_t *)m->priv;
    o_z(out, sizeof(*out));
    out->lba = p->root_lba;
    out->len = p->root_len;
    out->is_dir = 1;
    out->mode = FS_MODE_IFDIR | 0555U;
    o_sncpy(out->name, "/", sizeof(out->name));
    if (!path || !path[0]) return 0;
    const char *s = path;
    while (*s == '/') s++;
    if (!*s) return 0;
    while (*s) {
        char comp[128];
        size_t cl = 0;
        while (*s && *s != '/' && cl + 1 < sizeof(comp)) comp[cl++] = *s++;
        comp[cl] = '\0';
        while (*s == '/') s++;
        if (o_eq(comp, ".")) continue;
        if (!out->is_dir) return -1;
        iso_entry_t next;
        if (iso_find_in_dir(m, out->lba, out->len, comp, &next) != 0) return -1;
        *out = next;
    }
    return 0;
}

static int iso_stat_op(fs_mount_t *m, const char *path, fs_stat_t *st) {
    if (!m || !st) return -1;
    iso_entry_t ent;
    if (iso_resolve(m, path, &ent) != 0) return -1;
    o_z(st, sizeof(*st));
    st->ino = ent.lba ? ent.lba : 1U;
    st->mode = ent.mode;
    st->size = ent.len;
    st->amiga_prot = 0x05U; /* RWED: read/execute (not writable/deletable on RO ISO) */
    return 0;
}

static int iso_readdir_op(fs_mount_t *m, const char *path, fs_dirent_t *entries, int max_entries) {
    if (!m || !entries || max_entries <= 0) return -1;
    iso_entry_t dir;
    if (iso_resolve(m, path, &dir) != 0 || !dir.is_dir) return -1;
    iso_priv_t *p = (iso_priv_t *)m->priv;
    uint32_t bs = p->block_size;
    uint8_t *blk = (uint8_t *)FS_ALLOC(bs < 2048U ? 2048U : bs);
    if (!blk) return -1;
    int cnt = 0;
    uint32_t off = 0;
    while (off < dir.len && cnt < max_entries) {
        uint32_t cur_blk = dir.lba + (off / bs);
        if (iso_read_lba(m->bdev, bs, cur_blk, blk) != 0) break;
        uint32_t pos = off % bs;
        while (pos < bs && off < dir.len && cnt < max_entries) {
            uint8_t rlen = blk[pos];
            if (rlen == 0) {
                off += bs - pos;
                break;
            }
            if (pos + rlen > bs) {
                off += bs - pos;
                break;
            }
            iso_entry_t ent;
            int dk = 0;
            if (iso_parse_record(blk + pos, rlen, p->joliet, &ent, &dk) == 0 && dk == 0) {
                o_z(&entries[cnt], sizeof(entries[cnt]));
                o_sncpy(entries[cnt].name, ent.name, sizeof(entries[cnt].name));
                entries[cnt].ino = ent.lba ? ent.lba : 1U;
                entries[cnt].is_dir = ent.is_dir;
                entries[cnt].size = ent.len;
                cnt++;
            }
            pos += rlen;
            off += rlen;
        }
    }
    FS_FREE(blk);
    return cnt;
}

static int iso_read_file_op(fs_mount_t *m, const char *path, uint64_t off,
                            void *buf, uint32_t len, uint32_t *out_rd) {
    if (!m || !buf) return -1;
    iso_entry_t ent;
    if (iso_resolve(m, path, &ent) != 0 || ent.is_dir) return -1;
    if (off >= ent.len) { if (out_rd) *out_rd = 0; return 0; }
    if (off + len > ent.len) len = (uint32_t)(ent.len - off);
    iso_priv_t *p = (iso_priv_t *)m->priv;
    uint32_t bs = p->block_size;
    uint8_t *blk = (uint8_t *)FS_ALLOC(bs < 2048U ? 2048U : bs);
    if (!blk) return -1;
    uint8_t *dst = (uint8_t *)buf;
    uint32_t done = 0;
    while (done < len) {
        uint64_t cur = off + done;
        uint32_t lba = ent.lba + (uint32_t)(cur / bs);
        uint32_t boff = (uint32_t)(cur % bs);
        if (iso_read_lba(m->bdev, bs, lba, blk) != 0) break;
        uint32_t chunk = bs - boff;
        if (chunk > len - done) chunk = len - done;
        o_c(dst + done, blk + boff, chunk);
        done += chunk;
    }
    FS_FREE(blk);
    if (out_rd) *out_rd = done;
    return 0;
}

static int iso_statfs_op(fs_mount_t *m, uint64_t *tot, uint64_t *fr, char *lbl) {
    if (!m || !m->priv) return -1;
    iso_priv_t *p = (iso_priv_t *)m->priv;
    if (tot) *tot = (uint64_t)p->vol_blocks * (uint64_t)p->block_size;
    if (fr) *fr = 0;
    if (lbl) o_sncpy(lbl, p->label, 32);
    return 0;
}

const fs_driver_t g_iso9660_driver = {
    .name = "ISO9660", .fs_type = FS_TYPE_ISO9660, .read_only = true,
    .probe = iso_probe, .mount = iso_mount, .unmount = iso_unmount,
    .stat = iso_stat_op, .readdir = iso_readdir_op,
    .read_file = iso_read_file_op, .statfs = iso_statfs_op,
};

static const fs_driver_t *g_all_drivers[] = {
    &g_pfs3_driver, &g_amigafs_driver, &g_fat_driver, &g_exfat_driver,
    &g_ext_driver, &g_ntfs_driver, &g_hfsplus_driver, &g_apfs_driver,
    &g_iso9660_driver, NULL
};

const fs_driver_t *fs_probe_bdev(fs_bdev_t *bd) {
    for (int i = 0; g_all_drivers[i]; i++) {
        if (g_all_drivers[i]->probe && g_all_drivers[i]->probe(bd)) return g_all_drivers[i];
    }
    return NULL;
}

int fs_type_from_name(const char *n) {
    if (!n) return FS_TYPE_UNKNOWN;
    if (o_eq_ci(n, "PFS3") || o_eq_ci(n, "PFS")) return FS_TYPE_PFS3;
    if (o_eq_ci(n, "OFS")) return FS_TYPE_OFS;
    if (o_eq_ci(n, "FFS")) return FS_TYPE_FFS;
    if (o_eq_ci(n, "FAT12")) return FS_TYPE_FAT12;
    if (o_eq_ci(n, "FAT16")) return FS_TYPE_FAT16;
    if (o_eq_ci(n, "FAT32") || o_eq_ci(n, "FAT")) return FS_TYPE_FAT32;
    if (o_eq_ci(n, "EXFAT")) return FS_TYPE_EXFAT;
    if (o_eq_ci(n, "EXT2")) return FS_TYPE_EXT2;
    if (o_eq_ci(n, "EXT3")) return FS_TYPE_EXT3;
    if (o_eq_ci(n, "EXT4")) return FS_TYPE_EXT4;
    if (o_eq_ci(n, "NTFS")) return FS_TYPE_NTFS;
    if (o_eq_ci(n, "HFS")) return FS_TYPE_HFS;
    if (o_eq_ci(n, "HFSPLUS") || o_eq_ci(n, "HFS+")) return FS_TYPE_HFSPLUS;
    if (o_eq_ci(n, "APFS")) return FS_TYPE_APFS;
    if (o_eq_ci(n, "ISO9660")) return FS_TYPE_ISO9660;
    if (o_eq_ci(n, "ARCHIVE")) return FS_TYPE_ARCHIVE;
    if (o_eq_ci(n, "GDRIVE")) return FS_TYPE_GDRIVE;
    return FS_TYPE_UNKNOWN;
}

const char *fs_name_from_type(int t) {
    switch (t) {
        case FS_TYPE_PFS3:    return "PFS3";
        case FS_TYPE_OFS:     return "OFS";
        case FS_TYPE_FFS:     return "FFS";
        case FS_TYPE_FAT12:   return "FAT12";
        case FS_TYPE_FAT16:   return "FAT16";
        case FS_TYPE_FAT32:   return "FAT32";
        case FS_TYPE_EXFAT:   return "exFAT";
        case FS_TYPE_EXT2:    return "ext2";
        case FS_TYPE_EXT3:    return "ext3";
        case FS_TYPE_EXT4:    return "ext4";
        case FS_TYPE_NTFS:    return "NTFS";
        case FS_TYPE_HFS:     return "HFS";
        case FS_TYPE_HFSPLUS: return "HFS+";
        case FS_TYPE_APFS:    return "APFS";
        case FS_TYPE_ISO9660: return "ISO9660";
        case FS_TYPE_ARCHIVE: return "ARCHIVE";
        case FS_TYPE_GDRIVE:  return "GDRIVE";
        default:              return "Unknown";
    }
}

const fs_driver_t *fs_find_driver_by_name(const char *n) {
    int t = fs_type_from_name(n);
    if (t == FS_TYPE_PFS3) return &g_pfs3_driver;
    if (t == FS_TYPE_OFS || t == FS_TYPE_FFS) return &g_amigafs_driver;
    if (t == FS_TYPE_FAT12 || t == FS_TYPE_FAT16 || t == FS_TYPE_FAT32) return &g_fat_driver;
    if (t == FS_TYPE_EXFAT) return &g_exfat_driver;
    if (t == FS_TYPE_EXT2 || t == FS_TYPE_EXT3 || t == FS_TYPE_EXT4) return &g_ext_driver;
    if (t == FS_TYPE_NTFS) return &g_ntfs_driver;
    if (t == FS_TYPE_HFS || t == FS_TYPE_HFSPLUS) return &g_hfsplus_driver;
    if (t == FS_TYPE_APFS) return &g_apfs_driver;
    if (t == FS_TYPE_ISO9660) return &g_iso9660_driver;
    return NULL;
}
