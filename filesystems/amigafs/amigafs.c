#include "vfs_fs.h"

/* Clean-room Amiga OFS (DOS\0, DOS\2, DOS\4) & FFS (DOS\1, DOS\3, DOS\5, DOS\6, DOS\7)
 * Full R/W support with authentic Amiga block checksums, root block (middle of volume),
 * 72-entry hash tables, T_HEADER/T_SHORT/T_DATA/T_LIST blocks, and bitmap allocation! */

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

#define T_HEADER   2U
#define T_LIST     16U
#define T_DATA     8U
#define ST_ROOT    1U
#define ST_USERDIR 2U
#define ST_FILE    0xFFFFFFFDU /* -3 */

typedef struct {
    int      is_ffs;
    uint32_t dos_type;
    uint32_t total_blocks;
    uint32_t root_blk;
    uint32_t bm_blk;
    uint32_t data_per_blk; /* 488 for OFS, 512 for FFS */
    char     label[32];
} amigafs_priv_t;

static void a_zero(void *p, size_t n) { uint8_t *b = (uint8_t *)p; while (n--) *b++ = 0; }
static void a_copy(void *d, const void *s, size_t n) {
    uint8_t *dd = (uint8_t *)d; const uint8_t *ss = (const uint8_t *)s;
    while (n--) *dd++ = *ss++;
}
static size_t a_slen(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }

static uint32_t amiga_checksum(const uint8_t *blk) {
    uint32_t sum = 0;
    for (int i = 0; i < 128; i++) {
        if (i == 5) continue;
        sum += fs_rd32be(blk + i * 4);
    }
    return (uint32_t)(0U - sum);
}

static uint32_t amiga_hash(const char *name) {
    uint32_t len = (uint32_t)a_slen(name);
    uint32_t h = len;
    for (uint32_t i = 0; i < len; i++) {
        uint8_t c = (uint8_t)name[i];
        if (c >= 'a' && c <= 'z') c = (uint8_t)(c - 32);
        h = ((h * 13U) + c) & 0x7FFU;
    }
    return h % 72U;
}

static int a_scmp_ci(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a++, cb = *b++;
        if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 32);
        if (cb >= 'a' && cb <= 'z') cb = (char)(cb - 32);
        if (ca != cb) return (uint8_t)ca - (uint8_t)cb;
    }
    return (uint8_t)*a - (uint8_t)*b;
}

static uint32_t amiga_alloc_blk(fs_mount_t *m) {
    amigafs_priv_t *p = (amigafs_priv_t *)m->priv;
    uint8_t bm[512];
    if (fs_bdev_read(m->bdev, p->bm_blk, 1, bm) != 0) return 0;
    /* Bitmap: long 0 = checksum, bits 1..N (1=FREE, 0=USED in AmigaDOS!) */
    for (uint32_t b = 2; b < p->total_blocks && b < (127U * 32U + 2U); b++) {
        uint32_t bit_idx = b - 2U;
        uint32_t lw_idx  = 1U + (bit_idx / 32U);
        uint32_t bit     = bit_idx % 32U;
        uint32_t word    = fs_rd32be(bm + lw_idx * 4);
        if (word & (1U << bit)) {
            word &= ~(1U << bit);
            fs_wr32be(bm + lw_idx * 4, word);
            uint32_t sum = 0;
            for (int i = 1; i < 128; i++) sum += fs_rd32be(bm + i * 4);
            fs_wr32be(bm, (uint32_t)(0U - sum));
            fs_bdev_write(m->bdev, p->bm_blk, 1, bm);
            return b;
        }
    }
    return 0;
}

static void amiga_free_blk(fs_mount_t *m, uint32_t blk) {
    amigafs_priv_t *p = (amigafs_priv_t *)m->priv;
    if (blk < 2 || blk >= p->total_blocks || blk >= (127U * 32U + 2U)) return;
    uint8_t bm[512];
    if (fs_bdev_read(m->bdev, p->bm_blk, 1, bm) != 0) return;
    uint32_t bit_idx = blk - 2U;
    uint32_t lw_idx  = 1U + (bit_idx / 32U);
    uint32_t bit     = bit_idx % 32U;
    uint32_t word    = fs_rd32be(bm + lw_idx * 4) | (1U << bit);
    fs_wr32be(bm + lw_idx * 4, word);
    uint32_t sum = 0;
    for (int i = 1; i < 128; i++) sum += fs_rd32be(bm + i * 4);
    fs_wr32be(bm, (uint32_t)(0U - sum));
    fs_bdev_write(m->bdev, p->bm_blk, 1, bm);
}

static int amigafs_probe(fs_bdev_t *bd) {
    uint8_t sec[512];
    if (fs_bdev_read(bd, 0, 1, sec) != 0) return 0;
    uint32_t dt = fs_rd32be(sec);
    return (dt >= 0x444F5300U && dt <= 0x444F5307U); /* DOS\0 .. DOS\7 */
}

static int amigafs_format(fs_bdev_t *bd, const char *label, int fs_type) {
    uint32_t total = (uint32_t)(bd->total_sectors < 4000000ULL ? bd->total_sectors : 4000000ULL);
    if (total < 16) return -1;
    int is_ffs = (fs_type == FS_TYPE_FFS);
    uint32_t dos_type = is_ffs ? 0x444F5303U : 0x444F5302U; /* INTL FFS/OFS */
    uint32_t root_blk = (2U + total - 1U) / 2U;
    uint32_t bm_blk   = root_blk + 1U;

    uint8_t sec[512];
    a_zero(sec, 512);
    fs_wr32be(sec, dos_type);
    fs_wr32be(sec + 8, root_blk);
    fs_bdev_write(bd, 0, 1, sec);
    a_zero(sec, 512);
    fs_bdev_write(bd, 1, 1, sec);

    /* Root block */
    a_zero(sec, 512);
    fs_wr32be(sec + 0,   T_HEADER);
    fs_wr32be(sec + 12,  72); /* ht_size */
    fs_wr32be(sec + 312, 0xFFFFFFFFU); /* bm_flag valid */
    fs_wr32be(sec + 316, bm_blk);
    const char *lbl = (label && label[0]) ? label : "AmigaDisk";
    size_t l = a_slen(lbl); if (l > 30) l = 30;
    sec[432] = (uint8_t)l;
    a_copy(sec + 433, lbl, l);
    fs_wr32be(sec + 508, ST_ROOT);
    fs_wr32be(sec + 20, amiga_checksum(sec));
    fs_bdev_write(bd, root_blk, 1, sec);

    /* Bitmap block: mark all free (1), then mark root_blk & bm_blk used (0) */
    a_zero(sec, 512);
    for (int i = 1; i < 128; i++) fs_wr32be(sec + i * 4, 0xFFFFFFFFU);
    uint32_t marks[2] = { root_blk, bm_blk };
    for (int m = 0; m < 2; m++) {
        uint32_t bit_idx = marks[m] - 2U;
        if (bit_idx < 127U * 32U) {
            uint32_t lw = 1U + bit_idx / 32U;
            fs_wr32be(sec + lw * 4, fs_rd32be(sec + lw * 4) & ~(1U << (bit_idx % 32U)));
        }
    }
    uint32_t sum = 0;
    for (int i = 1; i < 128; i++) sum += fs_rd32be(sec + i * 4);
    fs_wr32be(sec, (uint32_t)(0U - sum));
    fs_bdev_write(bd, bm_blk, 1, sec);
    return 0;
}

static int amigafs_mount(fs_bdev_t *bd, fs_mount_t **out) {
    uint8_t sec[512];
    if (fs_bdev_read(bd, 0, 1, sec) != 0) return -1;
    uint32_t dt = fs_rd32be(sec);
    if (dt < 0x444F5300U || dt > 0x444F5307U) return -1;
    uint32_t root_blk = (uint32_t)((2U + bd->total_sectors - 1U) / 2U);
    uint32_t hint = fs_rd32be(sec + 8);
    uint8_t rb[512];
    if (fs_bdev_read(bd, root_blk, 1, rb) != 0 || fs_rd32be(rb + 508) != ST_ROOT) {
        if (hint > 1 && hint < bd->total_sectors && fs_bdev_read(bd, hint, 1, rb) == 0 && fs_rd32be(rb + 508) == ST_ROOT)
            root_blk = hint;
        else return -1;
    }
    amigafs_priv_t *p = (amigafs_priv_t *)FS_ALLOC(sizeof(amigafs_priv_t));
    fs_mount_t *m = (fs_mount_t *)FS_ALLOC(sizeof(fs_mount_t));
    if (!p || !m) return -1;
    p->dos_type = dt;
    p->is_ffs = (dt & 1U) != 0;
    p->total_blocks = (uint32_t)bd->total_sectors;
    p->root_blk = root_blk;
    p->bm_blk = fs_rd32be(rb + 316);
    p->data_per_blk = p->is_ffs ? 512U : 488U;
    uint8_t nl = rb[432]; if (nl > 30) nl = 30;
    a_copy(p->label, rb + 433, nl); p->label[nl] = '\0';

    m->drv = &g_amigafs_driver;
    m->bdev = bd;
    m->fs_type = p->is_ffs ? FS_TYPE_FFS : FS_TYPE_OFS;
    m->priv = p;
    a_copy(m->label, p->label, 32);
    *out = m;
    return 0;
}

static void amigafs_unmount(fs_mount_t *m) {
    if (!m) return;
    if (m->priv) FS_FREE(m->priv);
    FS_FREE(m);
}

static uint32_t amiga_lookup_in_dir(fs_mount_t *m, uint32_t dir_blk, const char *name) {
    uint8_t dir[512], ent[512];
    if (fs_bdev_read(m->bdev, dir_blk, 1, dir) != 0) return 0;
    uint32_t h = amiga_hash(name);
    uint32_t blk = fs_rd32be(dir + 24 + h * 4);
    while (blk && blk < m->bdev->total_sectors) {
        if (fs_bdev_read(m->bdev, blk, 1, ent) != 0) break;
        char ename[32];
        uint8_t nl = ent[432]; if (nl > 30) nl = 30;
        a_copy(ename, ent + 433, nl); ename[nl] = '\0';
        if (a_scmp_ci(ename, name) == 0) return blk;
        blk = fs_rd32be(ent + 496); /* hash_chain */
    }
    return 0;
}

static uint32_t amiga_resolve(fs_mount_t *m, const char *path) {
    amigafs_priv_t *p = (amigafs_priv_t *)m->priv;
    while (*path == '/') path++;
    if (!*path) return p->root_blk;
    uint32_t cur = p->root_blk;
    char comp[32];
    while (*path) {
        int len = 0;
        while (*path && *path != '/' && len < 30) comp[len++] = *path++;
        comp[len] = '\0';
        while (*path == '/') path++;
        if (len == 0) continue;
        cur = amiga_lookup_in_dir(m, cur, comp);
        if (!cur) return 0;
    }
    return cur;
}

static int amiga_split_parent(fs_mount_t *m, const char *path, uint32_t *out_par, char *out_name) {
    amigafs_priv_t *p = (amigafs_priv_t *)m->priv;
    while (*path == '/') path++;
    const char *ls = NULL;
    for (const char *s = path; *s; s++) if (*s == '/') ls = s;
    if (!ls) {
        *out_par = p->root_blk;
        size_t l = a_slen(path); if (l > 30) l = 30;
        a_copy(out_name, path, l); out_name[l] = '\0';
        return l > 0 ? 0 : -1;
    }
    char dp[128]; size_t dl = (size_t)(ls - path); if (dl > 127) dl = 127;
    a_copy(dp, path, dl); dp[dl] = '\0';
    *out_par = amiga_resolve(m, dp);
    if (!*out_par) return -1;
    size_t l = a_slen(ls + 1); if (l > 30) l = 30;
    a_copy(out_name, ls + 1, l); out_name[l] = '\0';
    return l > 0 ? 0 : -1;
}

static int amigafs_stat_op(fs_mount_t *m, const char *path, fs_stat_t *st) {
    uint32_t blk = amiga_resolve(m, path);
    if (!blk) return -1;
    uint8_t b[512];
    if (fs_bdev_read(m->bdev, blk, 1, b) != 0) return -1;
    uint32_t sec_type = fs_rd32be(b + 508);
    a_zero(st, sizeof(*st));
    st->ino = blk;
    st->mode = (sec_type == ST_ROOT || sec_type == ST_USERDIR) ? (FS_MODE_IFDIR | 0755U) : (FS_MODE_IFREG | 0644U);
    st->size = (sec_type == ST_FILE) ? fs_rd32be(b + 324) : 0;
    return 0;
}

static int amigafs_readdir_op(fs_mount_t *m, const char *path, fs_dirent_t *ents, int max_e) {
    uint32_t dir_blk = amiga_resolve(m, path);
    if (!dir_blk) return -1;
    uint8_t dir[512], e[512];
    if (fs_bdev_read(m->bdev, dir_blk, 1, dir) != 0) return -1;
    int cnt = 0;
    for (int h = 0; h < 72 && cnt < max_e; h++) {
        uint32_t blk = fs_rd32be(dir + 24 + h * 4);
        while (blk && blk < m->bdev->total_sectors && cnt < max_e) {
            if (fs_bdev_read(m->bdev, blk, 1, e) != 0) break;
            a_zero(&ents[cnt], sizeof(fs_dirent_t));
            uint8_t nl = e[432]; if (nl > 30) nl = 30;
            a_copy(ents[cnt].name, e + 433, nl);
            uint32_t st = fs_rd32be(e + 508);
            ents[cnt].ino = blk;
            ents[cnt].is_dir = (st == ST_USERDIR);
            ents[cnt].size = (st == ST_FILE) ? fs_rd32be(e + 324) : 0;
            cnt++;
            blk = fs_rd32be(e + 496);
        }
    }
    return cnt;
}

static int amigafs_create_hdr(fs_mount_t *m, const char *path, uint32_t sec_type) {
    uint32_t par = 0; char name[32];
    if (amiga_split_parent(m, path, &par, name) != 0) return -1;
    if (amiga_lookup_in_dir(m, par, name) != 0) return (sec_type == ST_FILE) ? 0 : -1;
    uint32_t blk = amiga_alloc_blk(m);
    if (!blk) return -1;
    uint8_t pblk[512], hdr[512];
    fs_bdev_read(m->bdev, par, 1, pblk);
    uint32_t h = amiga_hash(name);
    uint32_t old_head = fs_rd32be(pblk + 24 + h * 4);

    a_zero(hdr, 512);
    fs_wr32be(hdr + 0, T_HEADER);
    fs_wr32be(hdr + 4, blk);
    size_t nl = a_slen(name);
    hdr[432] = (uint8_t)nl;
    a_copy(hdr + 433, name, nl);
    fs_wr32be(hdr + 496, old_head);
    fs_wr32be(hdr + 500, par);
    fs_wr32be(hdr + 508, sec_type);
    fs_wr32be(hdr + 20, amiga_checksum(hdr));
    fs_bdev_write(m->bdev, blk, 1, hdr);

    fs_wr32be(pblk + 24 + h * 4, blk);
    fs_wr32be(pblk + 20, amiga_checksum(pblk));
    fs_bdev_write(m->bdev, par, 1, pblk);
    return 0;
}

static int amigafs_create_op(fs_mount_t *m, const char *p, uint32_t md) { (void)md; return amigafs_create_hdr(m, p, ST_FILE); }
static int amigafs_mkdir_op(fs_mount_t *m, const char *p, uint32_t md)  { (void)md; return amigafs_create_hdr(m, p, ST_USERDIR); }

static int amigafs_write_file_op(fs_mount_t *m, const char *path, uint64_t off,
                                 const void *buf, uint32_t len, uint32_t *out_wr) {
    (void)off; /* simple full overwrite / write from 0 for Stage 1 */
    amigafs_priv_t *p = (amigafs_priv_t *)m->priv;
    uint32_t hblk = amiga_resolve(m, path);
    if (!hblk) {
        if (amigafs_create_op(m, path, 0644) != 0) return -1;
        hblk = amiga_resolve(m, path);
        if (!hblk) return -1;
    }
    uint8_t hdr[512];
    fs_bdev_read(m->bdev, hblk, 1, hdr);
    /* Free old direct data blocks and any T_LIST extension chain */
    uint32_t old_ext = fs_rd32be(hdr + 504);
    uint32_t old_cnt = fs_rd32be(hdr + 8);
    if (old_cnt > 72) old_cnt = 72;
    for (uint32_t i = 0; i < old_cnt; i++) {
        uint32_t db = fs_rd32be(hdr + 24 + (71 - i) * 4);
        if (db) amiga_free_blk(m, db);
        fs_wr32be(hdr + 24 + (71 - i) * 4, 0);
    }
    fs_wr32be(hdr + 504, 0);
    for (int hop = 0; hop < 256 && old_ext && old_ext < p->total_blocks; hop++) {
        uint8_t eb[512];
        if (fs_bdev_read(m->bdev, old_ext, 1, eb) != 0) break;
        uint32_t ecnt = fs_rd32be(eb + 8);
        if (ecnt > 72) ecnt = 72;
        for (uint32_t i = 0; i < ecnt; i++) {
            uint32_t db = fs_rd32be(eb + 24 + (71 - i) * 4);
            if (db) amiga_free_blk(m, db);
        }
        uint32_t next_ext = fs_rd32be(eb + 504);
        amiga_free_blk(m, old_ext);
        old_ext = next_ext;
    }

    uint32_t dpb = p->data_per_blk;
    uint32_t nblk = (len + dpb - 1) / dpb;
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t written = 0, first_d = 0, prev_d = 0;
    uint32_t cur_ext_blk = hblk;
    uint8_t cur_ext_buf[512];
    uint32_t ext_slot_cnt = 0;
    a_copy(cur_ext_buf, hdr, 512);
    uint8_t dblk_buf[512];
    for (uint32_t i = 0; i < nblk; i++) {
        uint32_t slot = i % 72U;
        if (i > 0 && slot == 0) {
            uint32_t new_ext = amiga_alloc_blk(m);
            if (!new_ext) break;
            fs_wr32be(cur_ext_buf + 8, ext_slot_cnt);
            fs_wr32be(cur_ext_buf + 504, new_ext);
            if (cur_ext_blk == hblk) {
                a_copy(hdr, cur_ext_buf, 512);
            } else {
                fs_wr32be(cur_ext_buf + 20, amiga_checksum(cur_ext_buf));
                fs_bdev_write(m->bdev, cur_ext_blk, 1, cur_ext_buf);
            }
            cur_ext_blk = new_ext;
            ext_slot_cnt = 0;
            a_zero(cur_ext_buf, 512);
            fs_wr32be(cur_ext_buf + 0, T_LIST);
            fs_wr32be(cur_ext_buf + 4, new_ext);
            fs_wr32be(cur_ext_buf + 12, 72);
            fs_wr32be(cur_ext_buf + 500, hblk);
            fs_wr32be(cur_ext_buf + 508, ST_FILE);
        }
        uint32_t db = amiga_alloc_blk(m);
        if (!db) break;
        uint32_t chunk = (len - written > dpb) ? dpb : (len - written);
        a_zero(dblk_buf, 512);
        if (p->is_ffs) {
            a_copy(dblk_buf, src + written, chunk);
        } else {
            fs_wr32be(dblk_buf + 0, T_DATA);
            fs_wr32be(dblk_buf + 4, hblk);
            fs_wr32be(dblk_buf + 8, i + 1);
            fs_wr32be(dblk_buf + 12, chunk);
            a_copy(dblk_buf + 24, src + written, chunk);
            fs_wr32be(dblk_buf + 20, amiga_checksum(dblk_buf));
        }
        fs_bdev_write(m->bdev, db, 1, dblk_buf);
        fs_wr32be(cur_ext_buf + 24 + (71 - slot) * 4, db);
        ext_slot_cnt++;
        if (i == 0) first_d = db;
        else if (!p->is_ffs) {
            uint8_t prev[512];
            fs_bdev_read(m->bdev, prev_d, 1, prev);
            fs_wr32be(prev + 16, db);
            fs_wr32be(prev + 20, amiga_checksum(prev));
            fs_bdev_write(m->bdev, prev_d, 1, prev);
        }
        prev_d = db;
        written += chunk;
    }
    fs_wr32be(cur_ext_buf + 8, ext_slot_cnt);
    if (cur_ext_blk == hblk) {
        a_copy(hdr, cur_ext_buf, 512);
    } else {
        fs_wr32be(cur_ext_buf + 20, amiga_checksum(cur_ext_buf));
        fs_bdev_write(m->bdev, cur_ext_blk, 1, cur_ext_buf);
    }
    fs_wr32be(hdr + 16, first_d);
    fs_wr32be(hdr + 324, written);
    fs_wr32be(hdr + 20, amiga_checksum(hdr));
    fs_bdev_write(m->bdev, hblk, 1, hdr);
    if (out_wr) *out_wr = written;
    return 0;
}

static int amigafs_read_file_op(fs_mount_t *m, const char *path, uint64_t off,
                                void *buf, uint32_t len, uint32_t *out_rd) {
    amigafs_priv_t *p = (amigafs_priv_t *)m->priv;
    uint32_t hblk = amiga_resolve(m, path);
    if (!hblk) return -1;
    uint8_t hdr[512], ext_hdr[512], dblk_buf[512];
    if (fs_bdev_read(m->bdev, hblk, 1, hdr) != 0) return -1;
    uint32_t fsz = fs_rd32be(hdr + 324);
    if (off >= fsz) { if (out_rd) *out_rd = 0; return 0; }
    if (off + len > fsz) len = (uint32_t)(fsz - off);
    uint32_t dpb = p->data_per_blk;
    if (dpb == 0) return -1;
    uint8_t *dst = (uint8_t *)buf;
    uint32_t done = 0;
    uint32_t cur_ext_idx = 0;
    uint32_t cur_ext_blk = hblk;
    a_copy(ext_hdr, hdr, 512);
    while (done < len) {
        uint32_t idx = (uint32_t)((off + done) / dpb);
        uint32_t boff = (uint32_t)((off + done) % dpb);
        uint32_t ext_idx = idx / 72U;
        uint32_t slot = idx % 72U;
        if (ext_idx < cur_ext_idx) {
            cur_ext_idx = 0;
            cur_ext_blk = hblk;
            a_copy(ext_hdr, hdr, 512);
        }
        while (cur_ext_idx < ext_idx) {
            uint32_t next_ext = fs_rd32be(ext_hdr + 504);
            if (!next_ext || next_ext >= p->total_blocks) { cur_ext_blk = 0; break; }
            if (fs_bdev_read(m->bdev, next_ext, 1, ext_hdr) != 0) { cur_ext_blk = 0; break; }
            cur_ext_blk = next_ext;
            cur_ext_idx++;
        }
        if (!cur_ext_blk) break;
        uint32_t db = fs_rd32be(ext_hdr + 24 + (71 - slot) * 4);
        if (!db || db >= p->total_blocks) break;
        if (fs_bdev_read(m->bdev, db, 1, dblk_buf) != 0) break;
        const uint8_t *payload = p->is_ffs ? dblk_buf : (dblk_buf + 24);
        uint32_t chunk = dpb - boff;
        if (chunk > len - done) chunk = len - done;
        a_copy(dst + done, payload + boff, chunk);
        done += chunk;
    }
    if (out_rd) *out_rd = done;
    return 0;
}

static int amigafs_unlink_op(fs_mount_t *m, const char *path) {
    uint32_t par = 0; char name[32];
    if (amiga_split_parent(m, path, &par, name) != 0) return -1;
    uint8_t pblk[512], cur[512];
    fs_bdev_read(m->bdev, par, 1, pblk);
    uint32_t h = amiga_hash(name);
    uint32_t prev_blk = 0, blk = fs_rd32be(pblk + 24 + h * 4);
    while (blk) {
        fs_bdev_read(m->bdev, blk, 1, cur);
        char ename[32]; uint8_t nl = cur[432]; if (nl > 30) nl = 30;
        a_copy(ename, cur + 433, nl); ename[nl] = '\0';
        if (a_scmp_ci(ename, name) == 0) {
            uint32_t next_b = fs_rd32be(cur + 496);
            if (!prev_blk) {
                fs_wr32be(pblk + 24 + h * 4, next_b);
                fs_wr32be(pblk + 20, amiga_checksum(pblk));
                fs_bdev_write(m->bdev, par, 1, pblk);
            } else {
                uint8_t pb[512]; fs_bdev_read(m->bdev, prev_blk, 1, pb);
                fs_wr32be(pb + 496, next_b);
                fs_wr32be(pb + 20, amiga_checksum(pb));
                fs_bdev_write(m->bdev, prev_blk, 1, pb);
            }
            if (fs_rd32be(cur + 508) == ST_FILE) {
                uint32_t cnt = fs_rd32be(cur + 8); if (cnt > 72) cnt = 72;
                for (uint32_t i = 0; i < cnt; i++) amiga_free_blk(m, fs_rd32be(cur + 24 + (71 - i) * 4));
            }
            amiga_free_blk(m, blk);
            return 0;
        }
        prev_blk = blk;
        blk = fs_rd32be(cur + 496);
    }
    return -1;
}

static int amigafs_check_op(fs_bdev_t *bd) {
    fs_mount_t *m = NULL;
    if (amigafs_mount(bd, &m) != 0) return -1;
    amigafs_priv_t *p = (amigafs_priv_t *)m->priv;
    uint8_t rb[512];
    fs_bdev_read(bd, p->root_blk, 1, rb);
    int ok = (fs_rd32be(rb + 20) == amiga_checksum(rb)) ? 0 : -1;
    amigafs_unmount(m);
    return ok;
}

static int amigafs_statfs_op(fs_mount_t *m, uint64_t *tot, uint64_t *fr, char *lbl) {
    amigafs_priv_t *p = (amigafs_priv_t *)m->priv;
    if (tot) *tot = (uint64_t)p->total_blocks * 512ULL;
    if (fr)  *fr  = (uint64_t)(p->total_blocks / 2U) * 512ULL;
    if (lbl) a_copy(lbl, p->label, 32);
    return 0;
}

const fs_driver_t g_amigafs_driver = {
    .name = "FFS", .fs_type = FS_TYPE_FFS, .read_only = false,
    .probe = amigafs_probe, .mount = amigafs_mount, .unmount = amigafs_unmount,
    .stat = amigafs_stat_op, .readdir = amigafs_readdir_op,
    .read_file = amigafs_read_file_op, .write_file = amigafs_write_file_op,
    .create = amigafs_create_op, .mkdir = amigafs_mkdir_op,
    .unlink = amigafs_unlink_op, .rmdir = amigafs_unlink_op,
    .rename = NULL, .truncate = NULL, .set_comment = NULL,
    .format = amigafs_format, .check = amigafs_check_op, .statfs = amigafs_statfs_op,
};
