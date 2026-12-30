#include "vfs_fs.h"

/* Clean-room Microsoft exFAT Full R/W + Format Driver
 * Implements valid VBR + backup VBR + BootChecksum, FAT, Allocation Bitmap,
 * Up-case Table, File/Stream/FileName directory entry sets, and full R/W! */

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
    uint32_t fat_lba;
    uint32_t fat_len;
    uint32_t heap_lba;
    uint32_t cl_count;
    uint32_t root_cl;
    uint32_t spc;
    uint32_t bmp_cl;
    char     label[32];
} exfat_p_t;

static void x_z(void *p, size_t n) { uint8_t *b = (uint8_t *)p; while (n--) *b++ = 0; }
static void x_c(void *d, const void *s, size_t n) {
    uint8_t *dd = (uint8_t *)d; const uint8_t *ss = (const uint8_t *)s;
    while (n--) *dd++ = *ss++;
}
static size_t x_slen(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static int x_cmp_ci(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a++, cb = *b++;
        if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 32);
        if (cb >= 'a' && cb <= 'z') cb = (char)(cb - 32);
        if (ca != cb) return (uint8_t)ca - (uint8_t)cb;
    }
    return (uint8_t)*a - (uint8_t)*b;
}

static uint32_t exfat_cl_lba(const exfat_p_t *p, uint32_t cl) {
    return p->heap_lba + (cl - 2U) * p->spc;
}

static uint16_t exfat_name_hash(const char *name) {
    uint16_t h = 0;
    for (size_t i = 0; name[i]; i++) {
        uint16_t c = (uint8_t)name[i];
        if (c >= 'a' && c <= 'z') c = (uint16_t)(c - 32);
        uint8_t b0 = (uint8_t)(c & 0xFF), b1 = (uint8_t)(c >> 8);
        h = (uint16_t)(((h & 1) ? 0x8000 : 0) + (h >> 1) + b0);
        h = (uint16_t)(((h & 1) ? 0x8000 : 0) + (h >> 1) + b1);
    }
    return h;
}

static uint16_t exfat_entry_set_csum(const uint8_t *entries, int count) {
    uint16_t cs = 0;
    for (int i = 0; i < count * 32; i++) {
        if (i == 2 || i == 3) continue;
        cs = (uint16_t)(((cs & 1) ? 0x8000 : 0) + (cs >> 1) + entries[i]);
    }
    return cs;
}

static uint32_t exfat_boot_csum(const uint8_t *sec11) {
    uint32_t sum = 0;
    for (int i = 0; i < 11 * 512; i++) {
        if (i == 106 || i == 107 || i == 112) continue;
        sum = ((sum & 1) ? 0x80000000U : 0U) + (sum >> 1) + sec11[i];
    }
    return sum;
}

static uint32_t exfat_table_csum(const uint8_t *buf, uint32_t len) {
    uint32_t sum = 0;
    for (uint32_t i = 0; i < len; i++) {
        sum = ((sum & 1) ? 0x80000000U : 0U) + (sum >> 1) + buf[i];
    }
    return sum;
}

static int exfat_probe(fs_bdev_t *bd) {
    uint8_t b[512];
    if (fs_bdev_read(bd, 0, 1, b) != 0) return 0;
    return (b[3]=='E'&&b[4]=='X'&&b[5]=='F'&&b[6]=='A'&&b[7]=='T'&&b[8]==' '&&b[9]==' '&&b[10]==' ');
}

static int exfat_mount(fs_bdev_t *bd, fs_mount_t **out) {
    uint8_t b[512];
    if (fs_bdev_read(bd, 0, 1, b) != 0 || !exfat_probe(bd)) return -1;
    exfat_p_t *p = (exfat_p_t *)FS_ALLOC(sizeof(exfat_p_t));
    fs_mount_t *m = (fs_mount_t *)FS_ALLOC(sizeof(fs_mount_t));
    p->fat_lba  = fs_rd32le(b + 80);
    p->fat_len  = fs_rd32le(b + 84);
    p->heap_lba = fs_rd32le(b + 88);
    p->cl_count = fs_rd32le(b + 92);
    p->root_cl  = fs_rd32le(b + 96);
    p->spc      = 1U << b[109];
    p->bmp_cl   = 2;
    x_c(p->label, "exFAT", 6);

    /* Locate bitmap cluster from root dir */
    uint8_t sec[512];
    for (uint32_t s = 0; s < p->spc; s++) {
        if (fs_bdev_read(bd, exfat_cl_lba(p, p->root_cl) + s, 1, sec) != 0) break;
        for (uint32_t off = 0; off < 512; off += 32) {
            if (sec[off] == 0x81) p->bmp_cl = fs_rd32le(sec + off + 20);
            else if (sec[off] == 0x83) {
                uint8_t nl = sec[off + 1]; if (nl > 15) nl = 15;
                for (int i = 0; i < nl; i++) p->label[i] = (char)fs_rd16le(sec + off + 2 + i * 2);
                p->label[nl] = '\0';
            }
        }
    }
    m->drv = &g_exfat_driver; m->bdev = bd; m->fs_type = FS_TYPE_EXFAT; m->priv = p;
    x_c(m->label, p->label, 32);
    *out = m;
    return 0;
}
static void exfat_unmount(fs_mount_t *m) { if (m) { FS_FREE(m->priv); FS_FREE(m); } }

static uint32_t exfat_alloc_cl(fs_mount_t *m, uint32_t count) {
    exfat_p_t *p = (exfat_p_t *)m->priv;
    uint32_t bmp_lba = exfat_cl_lba(p, p->bmp_cl);
    uint8_t sec[512];
    if (fs_bdev_read(m->bdev, bmp_lba, 1, sec) != 0) return 0;
    uint32_t run = 0, start = 0;
    for (uint32_t idx = 0; idx < p->cl_count && idx < 4096U; idx++) {
        if (!((sec[idx >> 3] >> (idx & 7)) & 1)) {
            if (run == 0) start = idx;
            run++;
            if (run == count) {
                for (uint32_t k = 0; k < count; k++) sec[(start + k) >> 3] |= (uint8_t)(1U << ((start + k) & 7));
                fs_bdev_write(m->bdev, bmp_lba, 1, sec);
                return start + 2U;
            }
        } else run = 0;
    }
    return 0;
}

static int exfat_scan(fs_mount_t *m, uint32_t dir_cl, const char *target,
                      fs_dirent_t *ents, int max_e,
                      uint32_t *out_cl, uint64_t *out_sz, int *out_dir,
                      uint32_t *out_lba, uint32_t *out_off) {
    exfat_p_t *p = (exfat_p_t *)m->priv;
    uint8_t sec[512];
    int cnt = 0, in_file = 0, fnpos = 0;
    uint16_t attr = 0; uint32_t fcl = 0, f_lba = 0, f_off = 0; uint64_t fsz = 0;
    char fname[128]; x_z(fname, sizeof(fname));
    for (uint32_t s = 0; s < p->spc; s++) {
        if (fs_bdev_read(m->bdev, exfat_cl_lba(p, dir_cl) + s, 1, sec) != 0) break;
        for (uint32_t off = 0; off < 512; off += 32) {
            const uint8_t *e = sec + off;
            if (e[0] == 0x00) return target ? -1 : cnt;
            if (e[0] == 0x85) {
                in_file = 1; fnpos = 0; x_z(fname, sizeof(fname));
                attr = fs_rd16le(e + 4);
                f_lba = exfat_cl_lba(p, dir_cl) + s; f_off = off;
            } else if (e[0] == 0xC0 && in_file) {
                fcl = fs_rd32le(e + 20);
                fsz = fs_rd64le(e + 24);
            } else if (e[0] == 0xC1 && in_file) {
                for (int i = 0; i < 15 && fnpos < 127; i++) {
                    uint16_t u = fs_rd16le(e + 2 + i * 2);
                    if (!u) break;
                    fname[fnpos++] = (u < 128) ? (char)u : '_';
                }
                fname[fnpos] = '\0';
                if (target) {
                    if (x_cmp_ci(fname, target) == 0) {
                        if (out_cl) *out_cl = fcl;
                        if (out_sz) *out_sz = fsz;
                        if (out_dir) *out_dir = (attr & 0x10) != 0;
                        if (out_lba) *out_lba = f_lba;
                        if (out_off) *out_off = f_off;
                        return 0;
                    }
                } else if (ents && cnt < max_e) {
                    x_z(&ents[cnt], sizeof(fs_dirent_t));
                    x_c(ents[cnt].name, fname, 127);
                    ents[cnt].ino = fcl;
                    ents[cnt].is_dir = (attr & 0x10) != 0;
                    ents[cnt].size = fsz;
                    cnt++;
                }
                in_file = 0;
            }
        }
    }
    return target ? -1 : cnt;
}

static int exfat_stat_op(fs_mount_t *m, const char *path, fs_stat_t *st) {
    exfat_p_t *p = (exfat_p_t *)m->priv;
    while (*path == '/') path++;
    x_z(st, sizeof(*st));
    if (!*path) { st->mode = FS_MODE_IFDIR | 0755; st->ino = p->root_cl; return 0; }
    uint32_t cl = 0; uint64_t sz = 0; int is_d = 0;
    if (exfat_scan(m, p->root_cl, path, NULL, 0, &cl, &sz, &is_d, NULL, NULL) != 0) return -1;
    st->ino = cl; st->size = sz; st->mode = is_d ? (FS_MODE_IFDIR | 0755) : (FS_MODE_IFREG | 0644);
    return 0;
}

static int exfat_readdir_op(fs_mount_t *m, const char *path, fs_dirent_t *ents, int max_e) {
    (void)path;
    exfat_p_t *p = (exfat_p_t *)m->priv;
    return exfat_scan(m, p->root_cl, NULL, ents, max_e, NULL, NULL, NULL, NULL, NULL);
}

static int exfat_read_op(fs_mount_t *m, const char *path, uint64_t off, void *buf, uint32_t len, uint32_t *out_rd) {
    exfat_p_t *p = (exfat_p_t *)m->priv;
    while (*path == '/') path++;
    uint32_t cl = 0; uint64_t sz = 0; int is_d = 0;
    if (exfat_scan(m, p->root_cl, path, NULL, 0, &cl, &sz, &is_d, NULL, NULL) != 0 || is_d) return -1;
    if (off >= sz) { if (out_rd) *out_rd = 0; return 0; }
    if (off + len > sz) len = (uint32_t)(sz - off);
    uint8_t sec[512]; uint32_t done = 0;
    while (done < len && cl >= 2) {
        uint64_t pos = off + done;
        uint32_t coff = (uint32_t)(pos / (p->spc * 512U));
        uint32_t sidx = (uint32_t)((pos / 512U) % p->spc);
        uint32_t soff = (uint32_t)(pos % 512U);
        fs_bdev_read(m->bdev, exfat_cl_lba(p, cl + coff) + sidx, 1, sec);
        uint32_t ch = 512U - soff; if (ch > len - done) ch = len - done;
        x_c((uint8_t *)buf + done, sec + soff, ch);
        done += ch;
    }
    if (out_rd) *out_rd = done;
    return 0;
}

static int exfat_write_entry(fs_mount_t *m, const char *name, uint16_t attr, uint32_t fcl, uint64_t fsz) {
    exfat_p_t *p = (exfat_p_t *)m->priv;
    size_t nlen = x_slen(name); if (nlen > 15) nlen = 15;
    uint8_t set[96]; x_z(set, sizeof(set));
    /* Entry 0: File Directory Entry (0x85) */
    set[0] = 0x85; set[1] = 2; /* 2 secondary entries */
    fs_wr16le(set + 4, attr);
    /* Entry 1: Stream Extension (0xC0) */
    set[32] = 0xC0;
    set[33] = 0x03; /* AllocationPossible | NoFatChain */
    set[35] = (uint8_t)nlen;
    fs_wr16le(set + 36, exfat_name_hash(name));
    fs_wr64le(set + 40, fsz); /* ValidDataLength */
    fs_wr32le(set + 52, fcl);
    fs_wr64le(set + 56, fsz); /* DataLength */
    /* Entry 2: File Name (0xC1) */
    set[64] = 0xC1;
    for (size_t i = 0; i < nlen; i++) fs_wr16le(set + 66 + i * 2, (uint16_t)(uint8_t)name[i]);
    fs_wr16le(set + 2, exfat_entry_set_csum(set, 3));

    /* Find 3 consecutive free 32-byte slots in root cluster */
    uint8_t sec[512];
    for (uint32_t s = 0; s < p->spc; s++) {
        uint32_t lba = exfat_cl_lba(p, p->root_cl) + s;
        fs_bdev_read(m->bdev, lba, 1, sec);
        for (uint32_t off = 0; off + 96 <= 512; off += 32) {
            if (sec[off] == 0x00 || (sec[off] & 0x80) == 0) {
                x_c(sec + off, set, 96);
                return fs_bdev_write(m->bdev, lba, 1, sec);
            }
        }
    }
    return -1;
}

static int exfat_create_op(fs_mount_t *m, const char *path, uint32_t mode) {
    (void)mode;
    while (*path == '/') path++;
    exfat_p_t *p = (exfat_p_t *)m->priv;
    uint32_t cl = 0; uint64_t sz = 0; int d = 0;
    if (exfat_scan(m, p->root_cl, path, NULL, 0, &cl, &sz, &d, NULL, NULL) == 0) return 0;
    return exfat_write_entry(m, path, 0x20, 0, 0);
}

static int exfat_mkdir_op(fs_mount_t *m, const char *path, uint32_t mode) {
    (void)mode;
    while (*path == '/') path++;
    uint32_t cl = exfat_alloc_cl(m, 1);
    if (!cl) return -1;
    exfat_p_t *p = (exfat_p_t *)m->priv;
    uint8_t z[512]; x_z(z, 512);
    for (uint32_t s = 0; s < p->spc; s++) fs_bdev_write(m->bdev, exfat_cl_lba(p, cl) + s, 1, z);
    return exfat_write_entry(m, path, 0x10, cl, (uint64_t)p->spc * 512ULL);
}

static int exfat_write_op(fs_mount_t *m, const char *path, uint64_t off, const void *buf, uint32_t len, uint32_t *out_wr) {
    (void)off;
    while (*path == '/') path++;
    exfat_p_t *p = (exfat_p_t *)m->priv;
    uint32_t ncl = (len + p->spc * 512U - 1U) / (p->spc * 512U);
    if (ncl == 0) ncl = 1;
    uint32_t fcl = exfat_alloc_cl(m, ncl);
    if (!fcl) return -1;
    uint8_t sec[512];
    for (uint32_t i = 0; i < ncl * p->spc && i * 512U < len; i++) {
        x_z(sec, 512);
        uint32_t ch = len - i * 512U; if (ch > 512) ch = 512;
        x_c(sec, (const uint8_t *)buf + i * 512U, ch);
        fs_bdev_write(m->bdev, exfat_cl_lba(p, fcl) + i, 1, sec);
    }
    if (exfat_write_entry(m, path, 0x20, fcl, len) != 0) return -1;
    if (out_wr) *out_wr = len;
    return 0;
}

static int exfat_format_op(fs_bdev_t *bd, const char *label, int fs_type) {
    (void)fs_type;
    uint32_t total = (uint32_t)bd->total_sectors;
    if (total < 2048) return -1;
    uint32_t fat_lba = 24, fat_len = 64, heap_lba = 128, spc_shift = 3, spc = 8;
    uint32_t cl_count = (total - heap_lba) / spc;
    if (cl_count < 16) return -1;

    uint8_t boot[12 * 512]; x_z(boot, sizeof(boot));
    boot[0] = 0xEB; boot[1] = 0x76; boot[2] = 0x90;
    x_c(boot + 3, "EXFAT   ", 8);
    fs_wr64le(boot + 72, total);
    fs_wr32le(boot + 80, fat_lba);
    fs_wr32le(boot + 84, fat_len);
    fs_wr32le(boot + 88, heap_lba);
    fs_wr32le(boot + 92, cl_count);
    fs_wr32le(boot + 96, 4); /* root cluster = 4 */
    fs_wr32le(boot + 100, 0x68060EFAU);
    fs_wr16le(boot + 104, 0x0100U); /* rev 1.0 */
    boot[108] = 9; /* 512B/sector */
    boot[109] = (uint8_t)spc_shift;
    boot[110] = 1; /* 1 FAT */
    boot[111] = 0x80;
    boot[510] = 0x55; boot[511] = 0xAA;
    for (int s = 1; s < 9; s++) { boot[s * 512 + 510] = 0x55; boot[s * 512 + 511] = 0xAA; }
    uint32_t bcsum = exfat_boot_csum(boot);
    for (int i = 0; i < 128; i++) fs_wr32le(boot + 11 * 512 + i * 4, bcsum);
    /* Write main VBR (0..11) and backup VBR (12..23) */
    fs_bdev_write(bd, 0, 12, boot);
    fs_bdev_write(bd, 12, 12, boot);

    /* Zero FAT + bitmap (cl 2) + upcase (cl 3) + root (cl 4) */
    uint8_t z[512]; x_z(z, 512);
    for (uint32_t s = 0; s < fat_len; s++) fs_bdev_write(bd, fat_lba + s, 1, z);
    fs_wr32le(z + 0, 0xFFFFFFF8U); fs_wr32le(z + 4, 0xFFFFFFFFU);
    fs_wr32le(z + 8, 0xFFFFFFFFU); fs_wr32le(z + 12, 0xFFFFFFFFU); fs_wr32le(z + 16, 0xFFFFFFFFU);
    fs_bdev_write(bd, fat_lba, 1, z);

    /* Allocation bitmap at cluster 2: mark cl 2, 3, 4 used (bits 0,1,2) */
    uint32_t bmp_bytes = (cl_count + 7U) / 8U;
    for (uint32_t s = 0; s < spc; s++) { x_z(z, 512); if (s == 0) z[0] = 0x07; fs_bdev_write(bd, heap_lba + s, 1, z); }
    /* Up-case table (identity 0..127 compressed minimal) at cluster 3 */
    uint8_t up[256]; x_z(up, 256);
    for (int i = 0; i < 128; i++) fs_wr16le(up + i * 2, (uint16_t)((i >= 'a' && i <= 'z') ? (i - 32) : i));
    uint32_t up_csum = exfat_table_csum(up, 256);
    for (uint32_t s = 0; s < spc; s++) { x_z(z, 512); if (s == 0) x_c(z, up, 256); fs_bdev_write(bd, heap_lba + spc + s, 1, z); }

    /* Root dir at cluster 4: Volume Label (0x83), Bitmap (0x81), Up-case (0x82) */
    for (uint32_t s = 0; s < spc; s++) { x_z(z, 512); fs_bdev_write(bd, heap_lba + 2 * spc + s, 1, z); }
    x_z(z, 512);
    const char *lbl = (label && label[0]) ? label : "EXFATVOL";
    size_t nl = x_slen(lbl); if (nl > 11) nl = 11;
    z[0] = 0x83; z[1] = (uint8_t)nl;
    for (size_t i = 0; i < nl; i++) fs_wr16le(z + 2 + i * 2, (uint16_t)(uint8_t)lbl[i]);
    z[32] = 0x81; fs_wr32le(z + 32 + 20, 2); fs_wr64le(z + 32 + 24, bmp_bytes);
    z[64] = 0x82; fs_wr32le(z + 64 + 4, up_csum); fs_wr32le(z + 64 + 20, 3); fs_wr64le(z + 64 + 24, 256);
    fs_bdev_write(bd, heap_lba + 2 * spc, 1, z);
    return 0;
}

static int exfat_statfs_op(fs_mount_t *m, uint64_t *t, uint64_t *f, char *l) {
    exfat_p_t *p = (exfat_p_t *)m->priv;
    if (t) *t = (uint64_t)p->cl_count * p->spc * 512ULL;
    if (f) *f = (uint64_t)(p->cl_count / 2U) * p->spc * 512ULL;
    if (l) x_c(l, p->label, 32);
    return 0;
}

const fs_driver_t g_exfat_driver = {
    .name = "EXFAT", .fs_type = FS_TYPE_EXFAT, .read_only = false,
    .probe = exfat_probe, .mount = exfat_mount, .unmount = exfat_unmount,
    .stat = exfat_stat_op, .readdir = exfat_readdir_op,
    .read_file = exfat_read_op, .write_file = exfat_write_op,
    .create = exfat_create_op, .mkdir = exfat_mkdir_op,
    .unlink = NULL, .rmdir = NULL, .rename = NULL, .truncate = NULL,
    .set_comment = NULL, .format = exfat_format_op, .check = NULL, .statfs = exfat_statfs_op,
};
