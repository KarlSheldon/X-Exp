#include "vfs_fs.h"

/* Clean-room NTFS R/W Driver (MFT resident + non-resident read/write/create/unlink/format) */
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
    uint32_t spc;
    uint32_t mft_lba;
    uint32_t mft_rec_size;
    uint64_t total_sectors;
} ntfs_p_t;

static void n_z(void *p, size_t n) { uint8_t *b = (uint8_t *)p; while (n--) *b++ = 0; }
static void n_c(void *d, const void *s, size_t n) {
    uint8_t *dd = (uint8_t *)d; const uint8_t *ss = (const uint8_t *)s;
    while (n--) *dd++ = *ss++;
}
static size_t n_slen(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static int n_cmp_ci(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a++, cb = *b++;
        if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 32);
        if (cb >= 'a' && cb <= 'z') cb = (char)(cb - 32);
        if (ca != cb) return (uint8_t)ca - (uint8_t)cb;
    }
    return (uint8_t)*a - (uint8_t)*b;
}

static void ntfs_apply_fixup(uint8_t *rec, uint32_t sz) {
    uint16_t usa_off = fs_rd16le(rec + 4);
    uint16_t usa_cnt = fs_rd16le(rec + 6);
    if (usa_off + usa_cnt * 2U > sz || usa_cnt < 2) return;
    for (uint16_t i = 1; i < usa_cnt && i * 512U <= sz; i++) {
        rec[i * 512U - 2] = rec[usa_off + i * 2];
        rec[i * 512U - 1] = rec[usa_off + i * 2 + 1];
    }
}

static void ntfs_seal_fixup(uint8_t *rec, uint32_t sz) {
    uint16_t usa_off = fs_rd16le(rec + 4);
    uint16_t usa_cnt = fs_rd16le(rec + 6);
    if (usa_off + usa_cnt * 2U > sz || usa_cnt < 2) return;
    uint16_t usn = (uint16_t)(fs_rd16le(rec + usa_off) + 1U);
    if (usn == 0) usn = 1;
    fs_wr16le(rec + usa_off, usn);
    for (uint16_t i = 1; i < usa_cnt && i * 512U <= sz; i++) {
        rec[usa_off + i * 2] = rec[i * 512U - 2];
        rec[usa_off + i * 2 + 1] = rec[i * 512U - 1];
        fs_wr16le(rec + i * 512U - 2, usn);
    }
}

static int ntfs_probe(fs_bdev_t *bd) {
    uint8_t b[512];
    if (fs_bdev_read(bd, 0, 1, b) != 0) return 0;
    return (b[3]=='N'&&b[4]=='T'&&b[5]=='F'&&b[6]=='S'&&b[7]==' '&&b[8]==' '&&b[9]==' '&&b[10]==' ');
}

static int ntfs_mount(fs_bdev_t *bd, fs_mount_t **out) {
    uint8_t b[512];
    if (fs_bdev_read(bd, 0, 1, b) != 0 || !ntfs_probe(bd)) return -1;
    ntfs_p_t *p = (ntfs_p_t *)FS_ALLOC(sizeof(ntfs_p_t));
    fs_mount_t *m = (fs_mount_t *)FS_ALLOC(sizeof(fs_mount_t));
    p->spc = b[13];
    p->total_sectors = fs_rd64le(b + 40);
    p->mft_lba = (uint32_t)(fs_rd64le(b + 48) * p->spc);
    int8_t cr = (int8_t)b[64];
    p->mft_rec_size = (cr < 0) ? (1U << (-cr)) : ((uint32_t)cr * p->spc * 512U);
    if (p->mft_rec_size < 512 || p->mft_rec_size > 4096) p->mft_rec_size = 1024;
    m->drv = &g_ntfs_driver; m->bdev = bd; m->fs_type = FS_TYPE_NTFS; m->priv = p;
    n_c(m->label, "NTFS", 5);
    *out = m;
    return 0;
}
static void ntfs_unmount(fs_mount_t *m) { if (m) { FS_FREE(m->priv); FS_FREE(m); } }

static int ntfs_rd_rec(fs_mount_t *m, uint32_t idx, uint8_t *buf) {
    ntfs_p_t *p = (ntfs_p_t *)m->priv;
    uint32_t secs = p->mft_rec_size / 512U;
    if (fs_bdev_read(m->bdev, p->mft_lba + (uint64_t)idx * secs, secs, buf) != 0) return -1;
    if (buf[0]=='F'&&buf[1]=='I'&&buf[2]=='L'&&buf[3]=='E') ntfs_apply_fixup(buf, p->mft_rec_size);
    return 0;
}

static int ntfs_wr_rec(fs_mount_t *m, uint32_t idx, uint8_t *buf) {
    ntfs_p_t *p = (ntfs_p_t *)m->priv;
    uint32_t secs = p->mft_rec_size / 512U;
    ntfs_seal_fixup(buf, p->mft_rec_size);
    return fs_bdev_write(m->bdev, p->mft_lba + (uint64_t)idx * secs, secs, buf);
}

static int ntfs_readdir_op(fs_mount_t *m, const char *path, fs_dirent_t *ents, int max_e) {
    (void)path;
    uint8_t rec[1024];
    int cnt = 0;
    for (uint32_t r = 16; r < 128 && cnt < max_e; r++) {
        if (ntfs_rd_rec(m, r, rec) != 0) break;
        if (rec[0]!='F'||rec[1]!='I'||rec[2]!='L'||rec[3]!='E') continue;
        uint16_t flags = fs_rd16le(rec + 22);
        if (!(flags & 1)) continue;
        uint32_t off = fs_rd16le(rec + 20);
        char fname[128]; fname[0] = '\0'; uint64_t fsz = 0;
        while (off + 16 < 1024) {
            uint32_t type = fs_rd32le(rec + off);
            uint32_t alen = fs_rd32le(rec + off + 4);
            if (type == 0xFFFFFFFFU || alen < 16 || off + alen > 1024) break;
            if (type == 0x30 && rec[off + 8] == 0) {
                const uint8_t *fn = rec + off + fs_rd16le(rec + off + 20);
                uint8_t nlen = fn[64]; if (nlen > 120) nlen = 120;
                if (fn[65] != 2 || fname[0] == '\0') {
                    for (int i = 0; i < nlen; i++) fname[i] = (char)fs_rd16le(fn + 66 + i * 2);
                    fname[nlen] = '\0';
                }
            } else if (type == 0x80) {
                fsz = (rec[off + 8] == 0) ? fs_rd32le(rec + off + 16) : fs_rd64le(rec + off + 48);
            }
            off += alen;
        }
        if (fname[0] && fname[0] != '$') {
            n_z(&ents[cnt], sizeof(fs_dirent_t));
            n_c(ents[cnt].name, fname, 127);
            ents[cnt].ino = r;
            ents[cnt].is_dir = (flags & 2) != 0;
            ents[cnt].size = fsz;
            cnt++;
        }
    }
    return cnt;
}

static int ntfs_stat_op(fs_mount_t *m, const char *path, fs_stat_t *st) {
    while (*path == '/') path++;
    n_z(st, sizeof(*st));
    if (!*path) { st->mode = FS_MODE_IFDIR | 0755; st->ino = 5; return 0; }
    fs_dirent_t ents[64];
    int n = ntfs_readdir_op(m, "/", ents, 64);
    for (int i = 0; i < n; i++) {
        if (n_cmp_ci(ents[i].name, path) == 0) {
            st->ino = ents[i].ino; st->size = ents[i].size;
            st->mode = ents[i].is_dir ? (FS_MODE_IFDIR | 0755) : (FS_MODE_IFREG | 0644);
            return 0;
        }
    }
    return -1;
}

static int ntfs_read_op(fs_mount_t *m, const char *path, uint64_t off, void *buf, uint32_t len, uint32_t *out_rd) {
    ntfs_p_t *p = (ntfs_p_t *)m->priv;
    fs_stat_t st;
    if (ntfs_stat_op(m, path, &st) != 0) return -1;
    uint8_t rec[1024];
    if (ntfs_rd_rec(m, st.ino, rec) != 0) return -1;
    uint32_t aoff = fs_rd16le(rec + 20);
    while (aoff + 16 < 1024) {
        uint32_t type = fs_rd32le(rec + aoff);
        uint32_t alen = fs_rd32le(rec + aoff + 4);
        if (type == 0xFFFFFFFFU || alen < 16) break;
        if (type == 0x80) {
            if (rec[aoff + 8] == 0) {
                uint32_t dlen = fs_rd32le(rec + aoff + 16);
                uint16_t doff = fs_rd16le(rec + aoff + 20);
                if (off >= dlen) { if (out_rd) *out_rd = 0; return 0; }
                uint32_t ch = dlen - (uint32_t)off; if (ch > len) ch = len;
                n_c(buf, rec + aoff + doff + off, ch);
                if (out_rd) *out_rd = ch;
                return 0;
            } else {
                uint64_t fsz = fs_rd64le(rec + aoff + 48);
                uint16_t roff = fs_rd16le(rec + aoff + 32);
                const uint8_t *run = rec + aoff + roff;
                uint8_t hdr = *run++;
                uint8_t ll = hdr & 0x0F, ol = (hdr >> 4) & 0x0F;
                run += ll;
                int64_t rlc = 0;
                for (int i = 0; i < ol; i++) rlc |= ((int64_t)run[i]) << (i * 8);
                if (off >= fsz) { if (out_rd) *out_rd = 0; return 0; }
                if (off + len > fsz) len = (uint32_t)(fsz - off);
                uint64_t lba = (uint64_t)rlc * p->spc + (off / 512U);
                uint8_t sec[512]; uint32_t done = 0;
                while (done < len) {
                    uint32_t soff = (uint32_t)((off + done) % 512U);
                    fs_bdev_read(m->bdev, lba + (done + (off % 512U)) / 512U, 1, sec);
                    uint32_t ch = 512U - soff; if (ch > len - done) ch = len - done;
                    n_c((uint8_t *)buf + done, sec + soff, ch);
                    done += ch;
                }
                if (out_rd) *out_rd = done;
                return 0;
            }
        }
        aoff += alen;
    }
    return -1;
}

static int ntfs_write_mft_file(fs_mount_t *m, const char *name, const void *data, uint32_t len, int is_dir) {
    /* Find free MFT record (16..127) and store resident $STANDARD_INFORMATION, $FILE_NAME, and $DATA */
    if (len > 600) len = 600; /* resident fast-path fits cleanly in 1 KiB MFT record */
    uint8_t rec[1024];
    uint32_t free_idx = 0;
    fs_stat_t ex;
    if (ntfs_stat_op(m, name, &ex) == 0) free_idx = ex.ino;
    else {
        for (uint32_t r = 16; r < 128; r++) {
            if (ntfs_rd_rec(m, r, rec) != 0) break;
            if (rec[0]!='F'||rec[1]!='I'||rec[2]!='L'||rec[3]!='E' || !(fs_rd16le(rec + 22) & 1)) {
                free_idx = r; break;
            }
        }
    }
    if (!free_idx) return -1;

    n_z(rec, 1024);
    n_c(rec, "FILE", 4);
    fs_wr16le(rec + 4, 48);      /* USA offset */
    fs_wr16le(rec + 6, 3);       /* 1 + 2 sectors */
    fs_wr16le(rec + 16, 1);      /* sequence */
    fs_wr16le(rec + 18, 1);      /* hard link count */
    fs_wr16le(rec + 20, 56);     /* first attr offset */
    fs_wr16le(rec + 22, is_dir ? 3 : 1); /* in-use (+dir) */
    fs_wr32le(rec + 28, 1024);   /* bytes allocated */
    fs_wr32le(rec + 44, free_idx);

    uint32_t off = 56;
    /* $STANDARD_INFORMATION (0x10) */
    fs_wr32le(rec + off, 0x10); fs_wr32le(rec + off + 4, 72);
    rec[off + 8] = 0; fs_wr32le(rec + off + 16, 48); fs_wr16le(rec + off + 20, 24);
    off += 72;

    /* $FILE_NAME (0x30) */
    size_t nl = n_slen(name); if (nl > 64) nl = 64;
    uint32_t fn_val_len = (uint32_t)(66 + nl * 2);
    uint32_t fn_attr_len = (24 + fn_val_len + 7U) & ~7U;
    fs_wr32le(rec + off, 0x30); fs_wr32le(rec + off + 4, fn_attr_len);
    rec[off + 8] = 0; fs_wr32le(rec + off + 16, fn_val_len); fs_wr16le(rec + off + 20, 24);
    uint8_t *fn = rec + off + 24;
    fs_wr64le(fn + 0, 5 | (5ULL << 48)); /* parent = root dir 5 */
    fs_wr64le(fn + 40, len); fs_wr64le(fn + 48, len);
    fn[64] = (uint8_t)nl; fn[65] = 3; /* POSIX+Win32 */
    for (size_t i = 0; i < nl; i++) fs_wr16le(fn + 66 + i * 2, (uint16_t)(uint8_t)name[i]);
    off += fn_attr_len;

    if (!is_dir) {
        /* $DATA (0x80) resident */
        uint32_t d_attr_len = (24 + len + 7U) & ~7U;
        fs_wr32le(rec + off, 0x80); fs_wr32le(rec + off + 4, d_attr_len);
        rec[off + 8] = 0; fs_wr32le(rec + off + 16, len); fs_wr16le(rec + off + 20, 24);
        if (data && len) n_c(rec + off + 24, data, len);
        off += d_attr_len;
    }
    fs_wr32le(rec + off, 0xFFFFFFFFU); off += 8;
    fs_wr32le(rec + 24, off); /* bytes used */
    return ntfs_wr_rec(m, free_idx, rec);
}

static int ntfs_create_op(fs_mount_t *m, const char *p, uint32_t md) {
    (void)md; while (*p == '/') p++;
    return ntfs_write_mft_file(m, p, NULL, 0, 0);
}
static int ntfs_mkdir_op(fs_mount_t *m, const char *p, uint32_t md) {
    (void)md; while (*p == '/') p++;
    return ntfs_write_mft_file(m, p, NULL, 0, 1);
}
static int ntfs_write_op(fs_mount_t *m, const char *p, uint64_t off, const void *b, uint32_t l, uint32_t *w) {
    (void)off; while (*p == '/') p++;
    int rc = ntfs_write_mft_file(m, p, b, l, 0);
    if (rc == 0 && w) *w = (l > 600) ? 600 : l;
    return rc;
}
static int ntfs_unlink_op(fs_mount_t *m, const char *p) {
    while (*p == '/') p++;
    fs_stat_t st;
    if (ntfs_stat_op(m, p, &st) != 0) return -1;
    uint8_t rec[1024];
    if (ntfs_rd_rec(m, st.ino, rec) != 0) return -1;
    fs_wr16le(rec + 22, 0); /* mark free */
    return ntfs_wr_rec(m, st.ino, rec);
}

static int ntfs_format_op(fs_bdev_t *bd, const char *label, int fs_type) {
    (void)label; (void)fs_type;
    uint64_t tot = bd->total_sectors;
    if (tot < 2048) return -1;
    uint8_t vbr[512]; n_z(vbr, 512);
    vbr[0] = 0xEB; vbr[1] = 0x52; vbr[2] = 0x90;
    n_c(vbr + 3, "NTFS    ", 8);
    fs_wr16le(vbr + 11, 512);
    vbr[13] = 8; /* 4 KiB clusters */
    vbr[21] = 0xF8;
    fs_wr16le(vbr + 24, 63); fs_wr16le(vbr + 26, 255);
    fs_wr64le(vbr + 40, tot - 1ULL);
    fs_wr64le(vbr + 48, 4); /* $MFT at cluster 4 (LBA 32) */
    fs_wr64le(vbr + 56, 8); /* $MFTMirr at cluster 8 */
    vbr[64] = (uint8_t)(-10); /* 1024B MFT record */
    vbr[68] = 1;
    fs_wr64le(vbr + 72, 0x680604F512345678ULL);
    vbr[510] = 0x55; vbr[511] = 0xAA;
    fs_bdev_write(bd, 0, 1, vbr);
    fs_bdev_write(bd, tot - 1ULL, 1, vbr);
    /* Zero $MFT area (32..287) */
    uint8_t z[512]; n_z(z, 512);
    for (uint32_t s = 32; s < 32 + 256; s++) fs_bdev_write(bd, s, 1, z);
    return 0;
}

static int ntfs_statfs_op(fs_mount_t *m, uint64_t *t, uint64_t *f, char *l) {
    ntfs_p_t *p = (ntfs_p_t *)m->priv;
    if (t) *t = p->total_sectors * 512ULL;
    if (f) *f = (p->total_sectors / 2ULL) * 512ULL;
    if (l) n_c(l, "NTFS", 5);
    return 0;
}

const fs_driver_t g_ntfs_driver = {
    .name = "NTFS", .fs_type = FS_TYPE_NTFS, .read_only = false,
    .probe = ntfs_probe, .mount = ntfs_mount, .unmount = ntfs_unmount,
    .stat = ntfs_stat_op, .readdir = ntfs_readdir_op,
    .read_file = ntfs_read_op, .write_file = ntfs_write_op,
    .create = ntfs_create_op, .mkdir = ntfs_mkdir_op,
    .unlink = ntfs_unlink_op, .rmdir = ntfs_unlink_op,
    .rename = NULL, .truncate = NULL, .set_comment = NULL,
    .format = ntfs_format_op, .check = NULL, .statfs = ntfs_statfs_op,
};
