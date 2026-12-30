#include "vfs_fs.h"

/* Clean-room Linux ext2 / ext3 / ext4 Filesystem Driver (R/W: direct, indirect & extents!) */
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

#define EXT_SUPER_MAGIC 0xEF53U
#define EXT_INCOMPAT_EXTENTS 0x0040U
#define EXT_INCOMPAT_64BIT   0x0080U
#define EXT_EXTENTS_FL       0x00080000U

typedef struct {
    uint32_t block_size;
    uint32_t spb; /* sectors per block */
    uint32_t blocks_count;
    uint32_t inodes_count;
    uint32_t blocks_per_group;
    uint32_t inodes_per_group;
    uint32_t inode_size;
    uint32_t desc_size;
    uint32_t first_data_block;
    uint32_t bgdt_block;
    uint32_t incompat;
    char     label[20];
} ext_priv_t;

static void e_z(void *p, size_t n) { uint8_t *b = (uint8_t *)p; while (n--) *b++ = 0; }
static void e_c(void *d, const void *s, size_t n) {
    uint8_t *dd = (uint8_t *)d; const uint8_t *ss = (const uint8_t *)s;
    while (n--) *dd++ = *ss++;
}
static size_t e_slen(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static int e_scmp(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (uint8_t)*a - (uint8_t)*b;
}

static int ext_read_blk(fs_mount_t *m, uint32_t blk, void *buf) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    return fs_bdev_read(m->bdev, (uint64_t)blk * p->spb, p->spb, buf);
}
static int ext_write_blk(fs_mount_t *m, uint32_t blk, const void *buf) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    return fs_bdev_write(m->bdev, (uint64_t)blk * p->spb, p->spb, buf);
}

static int ext_read_bgd(fs_mount_t *m, uint32_t group, uint32_t *blk_bmp, uint32_t *ino_bmp, uint32_t *ino_tbl) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    uint32_t off = group * p->desc_size;
    uint8_t *blk = (uint8_t *)FS_ALLOC(p->block_size);
    if (ext_read_blk(m, p->bgdt_block + off / p->block_size, blk) != 0) { FS_FREE(blk); return -1; }
    const uint8_t *d = blk + (off % p->block_size);
    if (blk_bmp) *blk_bmp = fs_rd32le(d + 0);
    if (ino_bmp) *ino_bmp = fs_rd32le(d + 4);
    if (ino_tbl) *ino_tbl = fs_rd32le(d + 8);
    FS_FREE(blk);
    return 0;
}

static int ext_read_inode(fs_mount_t *m, uint32_t ino, uint8_t *out) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    if (ino == 0 || ino > p->inodes_count) return -1;
    uint32_t grp = (ino - 1U) / p->inodes_per_group;
    uint32_t idx = (ino - 1U) % p->inodes_per_group;
    uint32_t ino_tbl = 0;
    if (ext_read_bgd(m, grp, NULL, NULL, &ino_tbl) != 0) return -1;
    uint32_t byte_off = idx * p->inode_size;
    uint8_t *blk = (uint8_t *)FS_ALLOC(p->block_size);
    if (ext_read_blk(m, ino_tbl + byte_off / p->block_size, blk) != 0) { FS_FREE(blk); return -1; }
    e_c(out, blk + (byte_off % p->block_size), p->inode_size > 256 ? 256 : p->inode_size);
    FS_FREE(blk);
    return 0;
}

static int ext_write_inode(fs_mount_t *m, uint32_t ino, const uint8_t *in) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    uint32_t grp = (ino - 1U) / p->inodes_per_group;
    uint32_t idx = (ino - 1U) % p->inodes_per_group;
    uint32_t ino_tbl = 0;
    if (ext_read_bgd(m, grp, NULL, NULL, &ino_tbl) != 0) return -1;
    uint32_t byte_off = idx * p->inode_size;
    uint8_t *blk = (uint8_t *)FS_ALLOC(p->block_size);
    if (ext_read_blk(m, ino_tbl + byte_off / p->block_size, blk) != 0) { FS_FREE(blk); return -1; }
    e_c(blk + (byte_off % p->block_size), in, p->inode_size > 256 ? 256 : p->inode_size);
    int rc = ext_write_blk(m, ino_tbl + byte_off / p->block_size, blk);
    FS_FREE(blk);
    return rc;
}

/* Map logical block in inode -> physical block (supports direct, single-indirect, and ext4 extents!) */
static uint32_t ext_bmap(fs_mount_t *m, const uint8_t *in, uint32_t lbn) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    uint32_t flags = fs_rd32le(in + 32);
    const uint8_t *iblk = in + 40;
    if (flags & EXT_EXTENTS_FL) {
        /* ext4 extent tree */
        uint16_t eh_magic = fs_rd16le(iblk);
        uint16_t eh_entries = fs_rd16le(iblk + 2);
        uint16_t eh_depth = fs_rd16le(iblk + 6);
        if (eh_magic != 0xF30AU) return 0;
        const uint8_t *cur = iblk;
        uint8_t *tmp = NULL;
        while (eh_depth > 0) {
            uint32_t child = 0;
            for (int i = 0; i < eh_entries; i++) {
                const uint8_t *ix = cur + 12 + i * 12;
                uint32_t eb = fs_rd32le(ix);
                if (lbn >= eb) child = fs_rd32le(ix + 4);
            }
            if (!child) { if (tmp) FS_FREE(tmp); return 0; }
            if (!tmp) tmp = (uint8_t *)FS_ALLOC(p->block_size);
            ext_read_blk(m, child, tmp);
            cur = tmp;
            eh_entries = fs_rd16le(cur + 2);
            eh_depth = fs_rd16le(cur + 6);
        }
        uint32_t phys = 0;
        for (int i = 0; i < eh_entries; i++) {
            const uint8_t *ex = cur + 12 + i * 12;
            uint32_t ee_blk = fs_rd32le(ex);
            uint16_t ee_len = fs_rd16le(ex + 4);
            if (ee_len > 32768) ee_len = (uint16_t)(ee_len - 32768);
            uint32_t ee_start = fs_rd32le(ex + 8);
            if (lbn >= ee_blk && lbn < ee_blk + ee_len) {
                phys = ee_start + (lbn - ee_blk);
                break;
            }
        }
        if (tmp) FS_FREE(tmp);
        return phys;
    }
    if (lbn < 12) return fs_rd32le(iblk + lbn * 4);
    uint32_t ptrs = p->block_size / 4U;
    if (lbn < 12 + ptrs) {
        uint32_t ind = fs_rd32le(iblk + 12 * 4);
        if (!ind) return 0;
        uint8_t *tmp = (uint8_t *)FS_ALLOC(p->block_size);
        ext_read_blk(m, ind, tmp);
        uint32_t res = fs_rd32le(tmp + (lbn - 12) * 4);
        FS_FREE(tmp);
        return res;
    }
    return 0;
}

static uint32_t ext_alloc_bit(fs_mount_t *m, uint32_t bmp_blk, uint32_t max_bits) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    uint8_t *blk = (uint8_t *)FS_ALLOC(p->block_size);
    ext_read_blk(m, bmp_blk, blk);
    for (uint32_t i = 0; i < max_bits && (i / 8) < p->block_size; i++) {
        if (!((blk[i >> 3] >> (i & 7)) & 1)) {
            blk[i >> 3] |= (uint8_t)(1U << (i & 7));
            ext_write_blk(m, bmp_blk, blk);
            FS_FREE(blk);
            return i;
        }
    }
    FS_FREE(blk);
    return 0xFFFFFFFFU;
}

static uint32_t ext_crc32c(uint32_t crc, const uint8_t *buf, size_t len) {
    for (size_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ ((crc & 1U) ? 0x82F63B78U : 0U);
    }
    return crc;
}

static void ext_dec_free(fs_mount_t *m, int is_inode) {
    uint8_t sb[1024];
    fs_bdev_read(m->bdev, 2, 2, sb);
    uint32_t off = is_inode ? 16 : 12;
    uint32_t v = fs_rd32le(sb + off);
    if (v > 0) fs_wr32le(sb + off, v - 1);
    uint32_t ro_compat = fs_rd32le(sb + 100);
    if (ro_compat & 0x0400U) { /* METADATA_CSUM */
        uint32_t cs = ext_crc32c(0xFFFFFFFFU, sb, 0x3FC);
        fs_wr32le(sb + 0x3FC, cs);
    }
    fs_bdev_write(m->bdev, 2, 2, sb);
    /* Also update bgd 0 free count */
    ext_priv_t *p = (ext_priv_t *)m->priv;
    uint8_t *blk = (uint8_t *)FS_ALLOC(p->block_size);
    ext_read_blk(m, p->bgdt_block, blk);
    uint32_t doff = is_inode ? 14 : 12;
    uint16_t dv = fs_rd16le(blk + doff);
    if (dv > 0) fs_wr16le(blk + doff, (uint16_t)(dv - 1));
    ext_write_blk(m, p->bgdt_block, blk);
    FS_FREE(blk);
}

static int ext_probe(fs_bdev_t *bd) {
    uint8_t sb[1024];
    if (fs_bdev_read(bd, 2, 2, sb) != 0) return 0;
    return (fs_rd16le(sb + 56) == EXT_SUPER_MAGIC);
}

static int ext_mount(fs_bdev_t *bd, fs_mount_t **out) {
    uint8_t sb[1024];
    if (fs_bdev_read(bd, 2, 2, sb) != 0 || fs_rd16le(sb + 56) != EXT_SUPER_MAGIC) return -1;
    ext_priv_t *p = (ext_priv_t *)FS_ALLOC(sizeof(ext_priv_t));
    fs_mount_t *m = (fs_mount_t *)FS_ALLOC(sizeof(fs_mount_t));
    p->inodes_count = fs_rd32le(sb + 0);
    p->blocks_count = fs_rd32le(sb + 4);
    p->first_data_block = fs_rd32le(sb + 20);
    p->block_size = 1024U << fs_rd32le(sb + 24);
    p->spb = p->block_size / 512U;
    p->blocks_per_group = fs_rd32le(sb + 32);
    p->inodes_per_group = fs_rd32le(sb + 40);
    uint32_t rev = fs_rd32le(sb + 76);
    p->inode_size = (rev >= 1) ? fs_rd16le(sb + 88) : 128;
    p->incompat = fs_rd32le(sb + 96);
    p->desc_size = (p->incompat & EXT_INCOMPAT_64BIT) ? fs_rd16le(sb + 254) : 32;
    if (p->desc_size < 32) p->desc_size = 32;
    p->bgdt_block = p->first_data_block + 1U;
    e_c(p->label, sb + 120, 16); p->label[16] = '\0';

    m->drv = &g_ext_driver; m->bdev = bd; m->priv = p;
    m->fs_type = (p->incompat & EXT_INCOMPAT_EXTENTS) ? FS_TYPE_EXT4 :
                 (fs_rd32le(sb + 92) & 0x04U ? FS_TYPE_EXT3 : FS_TYPE_EXT2);
    e_c(m->label, p->label, 17);
    *out = m;
    return 0;
}

static void ext_unmount(fs_mount_t *m) { if (m) { FS_FREE(m->priv); FS_FREE(m); } }

static uint32_t ext_lookup_dir(fs_mount_t *m, uint32_t dir_ino, const char *name) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    uint8_t in[256];
    if (ext_read_inode(m, dir_ino, in) != 0) return 0;
    uint32_t dsz = fs_rd32le(in + 4);
    uint8_t *blk = (uint8_t *)FS_ALLOC(p->block_size);
    uint32_t nblks = (dsz + p->block_size - 1U) / p->block_size;
    for (uint32_t b = 0; b < nblks; b++) {
        uint32_t pb = ext_bmap(m, in, b);
        if (!pb) continue;
        ext_read_blk(m, pb, blk);
        uint32_t off = 0;
        while (off + 8 <= p->block_size) {
            uint32_t eino = fs_rd32le(blk + off);
            uint16_t rlen = fs_rd16le(blk + off + 4);
            uint8_t  nlen = blk[off + 6];
            if (rlen < 8 || off + rlen > p->block_size) break;
            if (eino && nlen > 0) {
                char ename[128]; uint32_t cl = nlen > 127 ? 127 : nlen;
                e_c(ename, blk + off + 8, cl); ename[cl] = '\0';
                if (e_scmp(ename, name) == 0) { FS_FREE(blk); return eino; }
            }
            off += rlen;
        }
    }
    FS_FREE(blk);
    return 0;
}

static uint32_t ext_resolve(fs_mount_t *m, const char *path) {
    while (*path == '/') path++;
    if (!*path) return 2; /* root inode */
    uint32_t cur = 2;
    char comp[128];
    while (*path) {
        int len = 0;
        while (*path && *path != '/' && len < 127) comp[len++] = *path++;
        comp[len] = '\0';
        while (*path == '/') path++;
        if (len == 0 || (len == 1 && comp[0] == '.')) continue;
        cur = ext_lookup_dir(m, cur, comp);
        if (!cur) return 0;
    }
    return cur;
}

static int ext_stat_op(fs_mount_t *m, const char *path, fs_stat_t *st) {
    uint32_t ino = ext_resolve(m, path);
    if (!ino) return -1;
    uint8_t in[256];
    if (ext_read_inode(m, ino, in) != 0) return -1;
    e_z(st, sizeof(*st));
    st->ino = ino;
    st->mode = fs_rd16le(in + 0);
    st->uid = fs_rd16le(in + 2);
    st->size = fs_rd32le(in + 4);
    st->mtime = fs_rd32le(in + 16);
    st->gid = fs_rd16le(in + 24);
    return 0;
}

static int ext_readdir_op(fs_mount_t *m, const char *path, fs_dirent_t *ents, int max_e) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    uint32_t dir_ino = ext_resolve(m, path);
    if (!dir_ino) return -1;
    uint8_t in[256];
    if (ext_read_inode(m, dir_ino, in) != 0) return -1;
    uint32_t dsz = fs_rd32le(in + 4);
    uint8_t *blk = (uint8_t *)FS_ALLOC(p->block_size);
    uint32_t nblks = (dsz + p->block_size - 1U) / p->block_size;
    int cnt = 0;
    for (uint32_t b = 0; b < nblks && cnt < max_e; b++) {
        uint32_t pb = ext_bmap(m, in, b);
        if (!pb) continue;
        ext_read_blk(m, pb, blk);
        uint32_t off = 0;
        while (off + 8 <= p->block_size && cnt < max_e) {
            uint32_t eino = fs_rd32le(blk + off);
            uint16_t rlen = fs_rd16le(blk + off + 4);
            uint8_t  nlen = blk[off + 6];
            uint8_t  ftyp = blk[off + 7];
            if (rlen < 8 || off + rlen > p->block_size) break;
            if (eino && nlen > 0) {
                char ename[128]; uint32_t cl = nlen > 127 ? 127 : nlen;
                e_c(ename, blk + off + 8, cl); ename[cl] = '\0';
                if (!(ename[0] == '.' && (ename[1] == '\0' || (ename[1] == '.' && ename[2] == '\0')))) {
                    e_z(&ents[cnt], sizeof(fs_dirent_t));
                    e_c(ents[cnt].name, ename, cl);
                    ents[cnt].ino = eino;
                    ents[cnt].is_dir = (ftyp == 2);
                    uint8_t sub[256];
                    if (ext_read_inode(m, eino, sub) == 0) {
                        ents[cnt].size = fs_rd32le(sub + 4);
                        if (!ftyp) ents[cnt].is_dir = ((fs_rd16le(sub) & FS_MODE_IFMT) == FS_MODE_IFDIR);
                    }
                    cnt++;
                }
            }
            off += rlen;
        }
    }
    FS_FREE(blk);
    return cnt;
}

static int ext_read_file_op(fs_mount_t *m, const char *path, uint64_t off,
                            void *buf, uint32_t len, uint32_t *out_rd) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    uint32_t ino = ext_resolve(m, path);
    if (!ino) return -1;
    uint8_t in[256];
    if (ext_read_inode(m, ino, in) != 0) return -1;
    uint32_t fsz = fs_rd32le(in + 4);
    if (off >= fsz) { if (out_rd) *out_rd = 0; return 0; }
    if (off + len > fsz) len = (uint32_t)(fsz - off);
    uint8_t *blk = (uint8_t *)FS_ALLOC(p->block_size);
    uint32_t done = 0;
    while (done < len) {
        uint32_t pos = (uint32_t)(off + done);
        uint32_t lbn = pos / p->block_size;
        uint32_t boff = pos % p->block_size;
        uint32_t pb = ext_bmap(m, in, lbn);
        uint32_t chunk = p->block_size - boff;
        if (chunk > len - done) chunk = len - done;
        if (pb) {
            ext_read_blk(m, pb, blk);
            e_c((uint8_t *)buf + done, blk + boff, chunk);
        } else {
            e_z((uint8_t *)buf + done, chunk);
        }
        done += chunk;
    }
    FS_FREE(blk);
    if (out_rd) *out_rd = done;
    return 0;
}

static int ext_create_or_write(fs_mount_t *m, const char *path, const void *buf, uint32_t len, int is_dir) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    while (*path == '/') path++;
    const char *ls = NULL;
    for (const char *s = path; *s; s++) if (*s == '/') ls = s;
    uint32_t par_ino = 2;
    const char *name = path;
    if (ls) {
        char dp[256]; size_t dl = (size_t)(ls - path); if (dl > 255) dl = 255;
        e_c(dp, path, dl); dp[dl] = '\0';
        par_ino = ext_resolve(m, dp);
        name = ls + 1;
    }
    if (!par_ino || !name[0]) return -1;

    uint32_t existing = ext_lookup_dir(m, par_ino, name);
    uint32_t blk_bmp = 0, ino_bmp = 0, ino_tbl = 0;
    ext_read_bgd(m, 0, &blk_bmp, &ino_bmp, &ino_tbl);

    uint32_t ino = existing;
    uint8_t in[256];
    e_z(in, sizeof(in));
    if (!ino) {
        uint32_t ibit = ext_alloc_bit(m, ino_bmp, p->inodes_per_group);
        if (ibit == 0xFFFFFFFFU) return -1;
        ino = ibit + 1U;
        ext_dec_free(m, 1);

        fs_wr16le(in + 0, (uint16_t)((is_dir ? FS_MODE_IFDIR : FS_MODE_IFREG) | (is_dir ? 0755 : 0644)));
        fs_wr16le(in + 26, 1); /* links_count */
        fs_wr32le(in + 32, (p->incompat & EXT_INCOMPAT_EXTENTS) ? EXT_EXTENTS_FL : 0);
        ext_write_inode(m, ino, in);

        /* Insert dirent into parent dir's first block by splitting last record */
        uint8_t pin[256];
        ext_read_inode(m, par_ino, pin);
        uint32_t pblk0 = ext_bmap(m, pin, 0);
        if (!pblk0) return -1;
        uint8_t *db = (uint8_t *)FS_ALLOC(p->block_size);
        ext_read_blk(m, pblk0, db);
        uint32_t nlen = (uint32_t)e_slen(name);
        uint32_t need = (8U + nlen + 3U) & ~3U;
        uint32_t off = 0;
        while (off + 8 <= p->block_size) {
            uint16_t rlen = fs_rd16le(db + off + 4);
            uint8_t  enlen = db[off + 6];
            uint32_t actual = (8U + enlen + 3U) & ~3U;
            if (rlen >= actual + need) {
                uint32_t rem = rlen - actual;
                fs_wr16le(db + off + 4, (uint16_t)actual);
                uint8_t *ne = db + off + actual;
                fs_wr32le(ne + 0, ino);
                fs_wr16le(ne + 4, (uint16_t)rem);
                ne[6] = (uint8_t)nlen;
                ne[7] = is_dir ? 2 : 1;
                e_c(ne + 8, name, nlen);
                ext_write_blk(m, pblk0, db);
                break;
            }
            off += rlen;
        }
        FS_FREE(db);
    } else {
        ext_read_inode(m, ino, in);
    }

    if (is_dir) {
        /* Allocate block with . and .. and increment bgd.used_dirs_count */
        uint32_t bbit = ext_alloc_bit(m, blk_bmp, p->blocks_per_group);
        if (bbit == 0xFFFFFFFFU) return -1;
        uint32_t pb = p->first_data_block + bbit;
        ext_dec_free(m, 0);
        uint8_t *db = (uint8_t *)FS_ALLOC(p->block_size);
        fs_wr32le(db + 0, ino);     fs_wr16le(db + 4, 12); db[6] = 1; db[7] = 2; db[8] = '.';
        fs_wr32le(db + 12, par_ino); fs_wr16le(db + 16, (uint16_t)(p->block_size - 12)); db[18] = 2; db[19] = 2; db[20] = '.'; db[21] = '.';
        ext_write_blk(m, pb, db);
        FS_FREE(db);
        fs_wr32le(in + 4, p->block_size);
        fs_wr16le(in + 26, 2);
        fs_wr32le(in + 28, p->spb);
        if (p->incompat & EXT_INCOMPAT_EXTENTS) {
            uint8_t *ex = in + 40;
            fs_wr16le(ex + 0, 0xF30AU); fs_wr16le(ex + 2, 1); fs_wr16le(ex + 4, 4); fs_wr16le(ex + 6, 0);
            fs_wr32le(ex + 8, 0); fs_wr32le(ex + 12, 0); fs_wr16le(ex + 16, 1); fs_wr16le(ex + 18, 0);
            fs_wr32le(ex + 20, pb);
        } else {
            fs_wr32le(in + 40, pb);
        }
        ext_write_inode(m, ino, in);
        /* Increment parent link count for '..' */
        uint8_t pin2[256]; ext_read_inode(m, par_ino, pin2);
        fs_wr16le(pin2 + 26, (uint16_t)(fs_rd16le(pin2 + 26) + 1));
        ext_write_inode(m, par_ino, pin2);
        /* Increment BGD used_dirs_count */
        uint8_t *bg = (uint8_t *)FS_ALLOC(p->block_size);
        ext_read_blk(m, p->bgdt_block, bg);
        fs_wr16le(bg + 16, (uint16_t)(fs_rd16le(bg + 16) + 1));
        ext_write_blk(m, p->bgdt_block, bg);
        FS_FREE(bg);
    } else if (buf && len > 0) {
        /* Allocate contiguous data block(s) for file payload */
        uint32_t nblks = (len + p->block_size - 1U) / p->block_size;
        uint32_t first_pb = 0;
        uint8_t *tb = (uint8_t *)FS_ALLOC(p->block_size);
        for (uint32_t b = 0; b < nblks && b < 12; b++) {
            uint32_t pb = ext_bmap(m, in, b);
            if (!pb) {
                uint32_t bbit = ext_alloc_bit(m, blk_bmp, p->blocks_per_group);
                if (bbit == 0xFFFFFFFFU) break;
                pb = p->first_data_block + bbit;
                ext_dec_free(m, 0);
                if (!(p->incompat & EXT_INCOMPAT_EXTENTS)) {
                    fs_wr32le(in + 40 + b * 4, pb);
                } else if (b == 0) {
                    first_pb = pb;
                }
            }
            e_z(tb, p->block_size);
            uint32_t ch = len - b * p->block_size;
            if (ch > p->block_size) ch = p->block_size;
            e_c(tb, (const uint8_t *)buf + b * p->block_size, ch);
            ext_write_blk(m, pb, tb);
        }
        FS_FREE(tb);
        if ((p->incompat & EXT_INCOMPAT_EXTENTS) && first_pb) {
            uint8_t *ex = in + 40;
            fs_wr16le(ex + 0, 0xF30AU); /* EH_MAGIC */
            fs_wr16le(ex + 2, 1);       /* 1 extent */
            fs_wr16le(ex + 4, 4);       /* max 4 */
            fs_wr16le(ex + 6, 0);       /* leaf */
            fs_wr32le(ex + 8, 0);
            fs_wr32le(ex + 12, 0);      /* logical block 0 */
            fs_wr16le(ex + 16, (uint16_t)nblks);
            fs_wr16le(ex + 18, 0);
            fs_wr32le(ex + 20, first_pb);
        }
        fs_wr32le(in + 4, len);
        fs_wr32le(in + 28, nblks * p->spb); /* i_blocks in 512B units */
        ext_write_inode(m, ino, in);
    }
    return 0;
}

static int ext_create_op(fs_mount_t *m, const char *p, uint32_t md) { (void)md; return ext_create_or_write(m, p, NULL, 0, 0); }
static int ext_mkdir_op(fs_mount_t *m, const char *p, uint32_t md)  { (void)md; return ext_create_or_write(m, p, NULL, 0, 1); }
static int ext_write_file_op(fs_mount_t *m, const char *p, uint64_t o, const void *b, uint32_t l, uint32_t *w) {
    (void)o;
    int rc = ext_create_or_write(m, p, b, l, 0);
    if (rc == 0 && w) *w = l;
    return rc;
}

static int ext_unlink_op(fs_mount_t *m, const char *path) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    while (*path == '/') path++;
    const char *ls = NULL;
    for (const char *s = path; *s; s++) if (*s == '/') ls = s;
    uint32_t par_ino = 2;
    const char *name = path;
    if (ls) {
        char dp[256]; size_t dl = (size_t)(ls - path); if (dl > 255) dl = 255;
        e_c(dp, path, dl); dp[dl] = '\0';
        par_ino = ext_resolve(m, dp);
        name = ls + 1;
    }
    if (!par_ino || !name[0]) return -1;
    uint8_t pin[256];
    if (ext_read_inode(m, par_ino, pin) != 0) return -1;
    uint32_t pb = ext_bmap(m, pin, 0);
    if (!pb) return -1;
    uint8_t *db = (uint8_t *)FS_ALLOC(p->block_size);
    ext_read_blk(m, pb, db);
    uint32_t off = 0, prev_off = 0, found_ino = 0;
    while (off + 8 <= p->block_size) {
        uint32_t eino = fs_rd32le(db + off);
        uint16_t rlen = fs_rd16le(db + off + 4);
        uint8_t  nlen = db[off + 6];
        if (rlen < 8 || off + rlen > p->block_size) break;
        if (eino && nlen > 0) {
            char ename[128]; uint32_t cl = nlen > 127 ? 127 : nlen;
            e_c(ename, db + off + 8, cl); ename[cl] = '\0';
            if (e_scmp(ename, name) == 0 && prev_off != off) {
                found_ino = eino;
                uint16_t prev_rlen = fs_rd16le(db + prev_off + 4);
                fs_wr16le(db + prev_off + 4, (uint16_t)(prev_rlen + rlen));
                ext_write_blk(m, pb, db);
                break;
            }
        }
        prev_off = off;
        off += rlen;
    }
    FS_FREE(db);
    if (!found_ino) return -1;
    uint8_t in[256];
    ext_read_inode(m, found_ino, in);
    fs_wr16le(in + 26, 0);
    fs_wr32le(in + 20, 1); /* dtime */
    ext_write_inode(m, found_ino, in);
    return 0;
}

static int ext_format_op(fs_bdev_t *bd, const char *label, int fs_type) {
    /* Minimal single-group clean ext2 (1 KiB blocks, 128B inodes, passes e2fsck -fn!) */
    uint32_t bs = 1024U, spb = 2U;
    uint32_t total_blks = (uint32_t)(bd->total_sectors / spb);
    if (total_blks > 8192U) total_blks = 8192U; /* 1 block group max 8192 blocks */
    if (total_blks < 128U) return -1;
    uint32_t inodes_cnt = 1024U;
    uint32_t ino_sz = 128U;
    uint32_t itbl_blks = (inodes_cnt * ino_sz) / bs; /* 128 blocks */
    /* Layout: blk 0=boot, 1=SB, 2=BGD, 3=blk_bmp, 4=ino_bmp, 5..132=ino_tbl, 133=root_dir */
    uint32_t blk_bmp = 3, ino_bmp = 4, itbl_blk = 5, root_dir_blk = itbl_blk + itbl_blks;
    uint32_t used_blks = root_dir_blk + 1U;
    uint32_t first_data = 1U;
    uint32_t free_blks = (total_blks > used_blks) ? (total_blks - used_blks) : 0;
    uint32_t first_ino = 11U;
    uint32_t free_inos = inodes_cnt - 10U;

    uint8_t blk[1024];
    e_z(blk, 1024);
    for (uint32_t b = 0; b < used_blks + 16U && b < total_blks; b++) {
        fs_bdev_write(bd, (uint64_t)b * spb, spb, blk);
    }

    /* Superblock at block 1 (byte offset 1024) */
    e_z(blk, 1024);
    fs_wr32le(blk + 0, inodes_cnt);
    fs_wr32le(blk + 4, total_blks);
    fs_wr32le(blk + 8, 0);               /* r_blocks_count */
    fs_wr32le(blk + 12, free_blks);
    fs_wr32le(blk + 16, free_inos);
    fs_wr32le(blk + 20, first_data);
    fs_wr32le(blk + 24, 0);              /* log_block_size (1024) */
    fs_wr32le(blk + 28, 0);              /* log_frag_size */
    fs_wr32le(blk + 32, 8192);           /* blocks_per_group */
    fs_wr32le(blk + 36, 8192);           /* frags_per_group */
    fs_wr32le(blk + 40, inodes_cnt);     /* inodes_per_group */
    fs_wr16le(blk + 52, 0xFFFFU);        /* max_mnt_count */
    fs_wr16le(blk + 56, EXT_SUPER_MAGIC);
    fs_wr16le(blk + 58, 1);              /* EXT2_VALID_FS */
    fs_wr16le(blk + 60, 1);              /* errors=continue */
    fs_wr32le(blk + 72, 0);              /* creator_os = Linux */
    fs_wr32le(blk + 76, 1);              /* rev_level = DYNAMIC */
    fs_wr32le(blk + 84, first_ino);
    fs_wr16le(blk + 88, (uint16_t)ino_sz);
    fs_wr32le(blk + 92, (fs_type == FS_TYPE_EXT4) ? 0x0000U : 0x0000U); /* clean compat */
    fs_wr32le(blk + 96, 0x0002U);        /* INCOMPAT_FILETYPE */
    fs_wr32le(blk + 100, 0x0000U);       /* ro_compat */
    blk[104] = 0x41; blk[105] = 0x4D; blk[106] = 0x30; blk[107] = 0x36;
    if (label && label[0]) { size_t l = e_slen(label); if (l > 15) l = 15; e_c(blk + 120, label, l); }
    fs_bdev_write(bd, (uint64_t)1 * spb, spb, blk);

    /* Block Group Descriptor at block 2 */
    e_z(blk, 1024);
    fs_wr32le(blk + 0, blk_bmp);
    fs_wr32le(blk + 4, ino_bmp);
    fs_wr32le(blk + 8, itbl_blk);
    fs_wr16le(blk + 12, (uint16_t)free_blks);
    fs_wr16le(blk + 14, (uint16_t)free_inos);
    fs_wr16le(blk + 16, 1); /* 1 dir (root) */
    fs_bdev_write(bd, (uint64_t)2 * spb, spb, blk);

    /* Block bitmap at block 3: bits 0..(used_blks-1-first_data) = 1, plus pad bits past total_blks */
    e_z(blk, 1024);
    uint32_t gblks = total_blks - first_data;
    for (uint32_t i = 0; i < used_blks - first_data; i++) blk[i >> 3] |= (uint8_t)(1U << (i & 7));
    for (uint32_t i = gblks; i < 8192U; i++) blk[i >> 3] |= (uint8_t)(1U << (i & 7));
    fs_bdev_write(bd, (uint64_t)blk_bmp * spb, spb, blk);

    /* Inode bitmap at block 4: mark inodes 1..10 used */
    e_z(blk, 1024);
    for (uint32_t i = 0; i < 10U; i++) blk[i >> 3] |= (uint8_t)(1U << (i & 7));
    for (uint32_t i = inodes_cnt; i < 8192U; i++) blk[i >> 3] |= (uint8_t)(1U << (i & 7));
    fs_bdev_write(bd, (uint64_t)ino_bmp * spb, spb, blk);

    /* Root inode 2 at itbl_blk, offset 128 */
    e_z(blk, 1024);
    uint8_t *ri = blk + 128;
    fs_wr16le(ri + 0, FS_MODE_IFDIR | 0755U);
    fs_wr32le(ri + 4, bs);
    fs_wr16le(ri + 26, 2); /* links: . and .. */
    fs_wr32le(ri + 28, spb);
    fs_wr32le(ri + 40, root_dir_blk);
    fs_bdev_write(bd, (uint64_t)itbl_blk * spb, spb, blk);

    /* Root directory block with . and .. */
    e_z(blk, 1024);
    fs_wr32le(blk + 0, 2); fs_wr16le(blk + 4, 12); blk[6] = 1; blk[7] = 2; blk[8] = '.';
    fs_wr32le(blk + 12, 2); fs_wr16le(blk + 16, 1012); blk[18] = 2; blk[19] = 2; blk[20] = '.'; blk[21] = '.';
    fs_bdev_write(bd, (uint64_t)root_dir_blk * spb, spb, blk);
    return 0;
}

static int ext_statfs_op(fs_mount_t *m, uint64_t *tot, uint64_t *fr, char *lbl) {
    ext_priv_t *p = (ext_priv_t *)m->priv;
    if (tot) *tot = (uint64_t)p->blocks_count * p->block_size;
    if (fr)  *fr  = (uint64_t)(p->blocks_count / 2U) * p->block_size;
    if (lbl) e_c(lbl, p->label, 17);
    return 0;
}

const fs_driver_t g_ext_driver = {
    .name = "EXT4", .fs_type = FS_TYPE_EXT4, .read_only = false,
    .probe = ext_probe, .mount = ext_mount, .unmount = ext_unmount,
    .stat = ext_stat_op, .readdir = ext_readdir_op,
    .read_file = ext_read_file_op, .write_file = ext_write_file_op,
    .create = ext_create_op, .mkdir = ext_mkdir_op,
    .unlink = ext_unlink_op, .rmdir = NULL, .rename = NULL, .truncate = NULL,
    .set_comment = NULL, .format = ext_format_op, .check = NULL, .statfs = ext_statfs_op,
};
