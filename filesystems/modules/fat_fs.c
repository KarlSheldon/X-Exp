#include "vfs_fs.h"

/* Clean-room FAT12 / FAT16 / FAT32 + VFAT Long Filename Driver (Full R/W + Format) */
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
    int      bits;          /* 12, 16, or 32 */
    uint32_t bps;           /* bytes per sector (512) */
    uint32_t spc;           /* sectors per cluster */
    uint32_t rsvd_secs;
    uint32_t num_fats;
    uint32_t fat_secs;
    uint32_t root_entries;
    uint32_t root_dir_lba;  /* FAT12/16 */
    uint32_t root_dir_secs;
    uint32_t root_cluster;  /* FAT32 */
    uint32_t fat_lba;
    uint32_t data_lba;
    uint32_t total_secs;
    uint32_t total_clusters;
    char     label[16];
} fat_priv_t;

static void f_z(void *p, size_t n) { uint8_t *b = (uint8_t *)p; while (n--) *b++ = 0; }
static void f_c(void *d, const void *s, size_t n) {
    uint8_t *dd = (uint8_t *)d; const uint8_t *ss = (const uint8_t *)s;
    while (n--) *dd++ = *ss++;
}
static size_t f_slen(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
static int f_cmp_ci(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a++, cb = *b++;
        if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 32);
        if (cb >= 'a' && cb <= 'z') cb = (char)(cb - 32);
        if (ca != cb) return (uint8_t)ca - (uint8_t)cb;
    }
    return (uint8_t)*a - (uint8_t)*b;
}

static uint32_t fat_cl_lba(const fat_priv_t *p, uint32_t cl) {
    return p->data_lba + (cl - 2U) * p->spc;
}

static uint32_t fat_get_entry(fs_mount_t *m, uint32_t cl) {
    fat_priv_t *p = (fat_priv_t *)m->priv;
    uint8_t sec[512];
    if (p->bits == 32) {
        uint32_t off = cl * 4U;
        fs_bdev_read(m->bdev, p->fat_lba + off / 512U, 1, sec);
        return fs_rd32le(sec + (off % 512U)) & 0x0FFFFFFFU;
    } else if (p->bits == 16) {
        uint32_t off = cl * 2U;
        fs_bdev_read(m->bdev, p->fat_lba + off / 512U, 1, sec);
        return fs_rd16le(sec + (off % 512U));
    } else {
        uint32_t off = cl + (cl / 2U);
        uint32_t s = p->fat_lba + off / 512U;
        uint32_t so = off % 512U;
        fs_bdev_read(m->bdev, s, 1, sec);
        uint16_t lo = sec[so], hi;
        if (so == 511) { uint8_t s2[512]; fs_bdev_read(m->bdev, s + 1, 1, s2); hi = s2[0]; }
        else hi = sec[so + 1];
        uint32_t v = lo | (hi << 8);
        return (cl & 1U) ? (v >> 4) : (v & 0x0FFFU);
    }
}

static void fat_set_entry(fs_mount_t *m, uint32_t cl, uint32_t val) {
    fat_priv_t *p = (fat_priv_t *)m->priv;
    uint8_t sec[512];
    for (uint32_t fi = 0; fi < p->num_fats; fi++) {
        uint32_t base = p->fat_lba + fi * p->fat_secs;
        if (p->bits == 32) {
            uint32_t off = cl * 4U;
            fs_bdev_read(m->bdev, base + off / 512U, 1, sec);
            uint32_t old = fs_rd32le(sec + (off % 512U)) & 0xF0000000U;
            fs_wr32le(sec + (off % 512U), old | (val & 0x0FFFFFFFU));
            fs_bdev_write(m->bdev, base + off / 512U, 1, sec);
        } else if (p->bits == 16) {
            uint32_t off = cl * 2U;
            fs_bdev_read(m->bdev, base + off / 512U, 1, sec);
            fs_wr16le(sec + (off % 512U), (uint16_t)val);
            fs_bdev_write(m->bdev, base + off / 512U, 1, sec);
        } else {
            uint32_t off = cl + (cl / 2U);
            uint32_t s = base + off / 512U, so = off % 512U;
            fs_bdev_read(m->bdev, s, 1, sec);
            if (so < 511) {
                uint16_t w = fs_rd16le(sec + so);
                w = (cl & 1U) ? (uint16_t)((w & 0x000FU) | ((val & 0xFFFU) << 4))
                              : (uint16_t)((w & 0xF000U) | (val & 0xFFFU));
                fs_wr16le(sec + so, w);
                fs_bdev_write(m->bdev, s, 1, sec);
            }
        }
    }
}

static uint32_t fat_eoc(const fat_priv_t *p) {
    return (p->bits == 32) ? 0x0FFFFFF8U : (p->bits == 16 ? 0xFFF8U : 0xFF8U);
}

static uint32_t fat_alloc_cl(fs_mount_t *m) {
    fat_priv_t *p = (fat_priv_t *)m->priv;
    for (uint32_t c = 2; c < p->total_clusters + 2U; c++) {
        if (fat_get_entry(m, c) == 0) {
            fat_set_entry(m, c, (p->bits == 32) ? 0x0FFFFFFFU : (p->bits == 16 ? 0xFFFFU : 0xFFFU));
            if (p->bits == 32) {
                uint8_t fi[512];
                if (fs_bdev_read(m->bdev, 1, 1, fi) == 0 && fs_rd32le(fi) == 0x41615252U) {
                    uint32_t fc = fs_rd32le(fi + 488);
                    if (fc != 0xFFFFFFFFU && fc > 0) {
                        fs_wr32le(fi + 488, fc - 1U);
                        fs_wr32le(fi + 492, c);
                        fs_bdev_write(m->bdev, 1, 1, fi);
                    }
                }
            }
            /* zero cluster */
            uint8_t z[512]; f_z(z, 512);
            for (uint32_t s = 0; s < p->spc; s++) fs_bdev_write(m->bdev, fat_cl_lba(p, c) + s, 1, z);
            return c;
        }
    }
    return 0;
}

static void fat_free_chain(fs_mount_t *m, uint32_t start) {
    fat_priv_t *p = (fat_priv_t *)m->priv;
    uint32_t c = start;
    while (c >= 2 && c < p->total_clusters + 2U) {
        uint32_t nx = fat_get_entry(m, c);
        fat_set_entry(m, c, 0);
        if (nx >= fat_eoc(p)) break;
        c = nx;
    }
}

static void fat_decode_83(const uint8_t *e, char *out) {
    int pos = 0;
    for (int i = 0; i < 8 && e[i] != ' '; i++) out[pos++] = (char)e[i];
    if (e[8] != ' ') {
        out[pos++] = '.';
        for (int i = 8; i < 11 && e[i] != ' '; i++) out[pos++] = (char)e[i];
    }
    out[pos] = '\0';
}

static void fat_encode_83(const char *name, uint8_t out[11]) {
    for (int i = 0; i < 11; i++) out[i] = ' ';
    int i = 0, o = 0;
    while (name[i] && name[i] != '.' && o < 8) {
        char c = name[i++];
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        out[o++] = (uint8_t)c;
    }
    while (name[i] && name[i] != '.') i++;
    if (name[i] == '.') {
        i++; o = 8;
        while (name[i] && o < 11) {
            char c = name[i++];
            if (c >= 'a' && c <= 'z') c = (char)(c - 32);
            out[o++] = (uint8_t)c;
        }
    }
}

static int fat_probe(fs_bdev_t *bd) {
    uint8_t b[512];
    if (fs_bdev_read(bd, 0, 1, b) != 0) return 0;
    if (b[510] != 0x55 || b[511] != 0xAA) return 0;
    /* Reject exFAT / NTFS */
    if (b[3]=='E' && b[4]=='X' && b[5]=='F' && b[6]=='A' && b[7]=='T') return 0;
    if (b[3]=='N' && b[4]=='T' && b[5]=='F' && b[6]=='S') return 0;
    uint16_t bps = fs_rd16le(b + 11);
    return (bps == 512 && b[13] >= 1 && b[16] >= 1 && b[16] <= 2);
}

static int fat_mount(fs_bdev_t *bd, fs_mount_t **out) {
    uint8_t b[512];
    if (fs_bdev_read(bd, 0, 1, b) != 0 || !fat_probe(bd)) return -1;
    fat_priv_t *p = (fat_priv_t *)FS_ALLOC(sizeof(fat_priv_t));
    fs_mount_t *m = (fs_mount_t *)FS_ALLOC(sizeof(fs_mount_t));
    p->bps = fs_rd16le(b + 11);
    p->spc = b[13];
    p->rsvd_secs = fs_rd16le(b + 14);
    p->num_fats  = b[16];
    p->root_entries = fs_rd16le(b + 17);
    uint32_t tot16 = fs_rd16le(b + 19);
    p->total_secs = tot16 ? tot16 : fs_rd32le(b + 32);
    uint32_t fsz16 = fs_rd16le(b + 22);
    p->fat_secs = fsz16 ? fsz16 : fs_rd32le(b + 36);
    p->fat_lba = p->rsvd_secs;
    p->root_dir_lba = p->fat_lba + p->num_fats * p->fat_secs;
    p->root_dir_secs = ((p->root_entries * 32U) + (p->bps - 1U)) / p->bps;
    p->data_lba = p->root_dir_lba + p->root_dir_secs;
    p->total_clusters = (p->total_secs - p->data_lba) / p->spc;
    if (p->root_entries == 0 && fsz16 == 0 && p->fat_secs != 0) { p->bits = 32; m->fs_type = FS_TYPE_FAT32; }
    else if (p->total_clusters < 4085) { p->bits = 12; m->fs_type = FS_TYPE_FAT12; }
    else if (p->total_clusters < 65525) { p->bits = 16; m->fs_type = FS_TYPE_FAT16; }
    else { p->bits = 32; m->fs_type = FS_TYPE_FAT32; }
    if (p->bits == 32) {
        p->root_cluster = fs_rd32le(b + 44);
        f_c(p->label, b + 71, 11);
    } else {
        f_c(p->label, b + 43, 11);
    }
    p->label[11] = '\0';
    for (int i = 10; i >= 0 && p->label[i] == ' '; i--) p->label[i] = '\0';

    m->drv = &g_fat_driver; m->bdev = bd; m->priv = p;
    f_c(m->label, p->label, 12);
    *out = m;
    return 0;
}

static void fat_unmount(fs_mount_t *m) { if (m) { FS_FREE(m->priv); FS_FREE(m); } }

/* Iterate directory entries (supports both FAT12/16 fixed root & FAT32/subdir clusters + VFAT LFN) */
typedef struct {
    char     name[128];
    uint8_t  attr;
    uint32_t first_cl;
    uint32_t size;
    uint32_t ent_lba;
    uint32_t ent_off;
} fat_found_t;

static void lfn_capture(char *lfn, const uint8_t *e) {
    int ord = e[0] & 0x1F;
    if (ord < 1 || ord > 9) return;
    int base = (ord - 1) * 13;
    const int offs[13] = {1,3,5,7,9,14,16,18,20,22,24,28,30};
    for (int i = 0; i < 13 && base + i < 127; i++) {
        uint16_t u = fs_rd16le(e + offs[i]);
        if (u == 0x0000 || u == 0xFFFF) { lfn[base + i] = '\0'; break; }
        lfn[base + i] = (u < 128) ? (char)u : '_';
    }
}

static int fat_scan_dir(fs_mount_t *m, uint32_t dir_cl, const char *target,
                        fat_found_t *found, fs_dirent_t *list, int max_list) {
    fat_priv_t *p = (fat_priv_t *)m->priv;
    int is_fixed_root = (dir_cl == 0 && p->bits != 32);
    uint32_t cur_cl = (dir_cl == 0) ? p->root_cluster : dir_cl;
    uint32_t sec_idx = 0;
    uint8_t sec[512];
    char lfn[128]; f_z(lfn, sizeof(lfn));
    int count = 0, has_lfn = 0;

    for (;;) {
        uint32_t lba;
        if (is_fixed_root) {
            if (sec_idx >= p->root_dir_secs) break;
            lba = p->root_dir_lba + sec_idx;
        } else {
            if (cur_cl < 2 || cur_cl >= fat_eoc(p)) break;
            lba = fat_cl_lba(p, cur_cl) + sec_idx;
        }
        if (fs_bdev_read(m->bdev, lba, 1, sec) != 0) break;
        for (uint32_t off = 0; off < 512; off += 32) {
            const uint8_t *e = sec + off;
            if (e[0] == 0x00) return target ? -1 : count;
            if (e[0] == 0xE5) { has_lfn = 0; f_z(lfn, sizeof(lfn)); continue; }
            if (e[11] == 0x0F) { lfn_capture(lfn, e); has_lfn = 1; continue; }
            if (e[11] & 0x08) { has_lfn = 0; f_z(lfn, sizeof(lfn)); continue; } /* vol label */
            char name[128];
            if (has_lfn && lfn[0]) { f_c(name, lfn, 128); }
            else fat_decode_83(e, name);
            has_lfn = 0; f_z(lfn, sizeof(lfn));
            uint32_t cl = ((uint32_t)fs_rd16le(e + 20) << 16) | fs_rd16le(e + 26);
            uint32_t sz = fs_rd32le(e + 28);
            if (target) {
                if (f_cmp_ci(name, target) == 0) {
                    f_c(found->name, name, 128);
                    found->attr = e[11];
                    found->first_cl = cl;
                    found->size = sz;
                    found->ent_lba = lba;
                    found->ent_off = off;
                    return 0;
                }
            } else if (list && count < max_list) {
                if (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'))) continue;
                f_z(&list[count], sizeof(fs_dirent_t));
                f_c(list[count].name, name, 127);
                list[count].ino = cl;
                list[count].is_dir = (e[11] & 0x10) != 0;
                list[count].size = sz;
                count++;
            }
        }
        sec_idx++;
        if (!is_fixed_root && sec_idx >= p->spc) {
            sec_idx = 0;
            cur_cl = fat_get_entry(m, cur_cl);
        }
    }
    return target ? -1 : count;
}

static int fat_resolve(fs_mount_t *m, const char *path, fat_found_t *out, int *is_root) {
    while (*path == '/') path++;
    if (!*path) {
        if (is_root) *is_root = 1;
        f_z(out, sizeof(*out));
        out->attr = 0x10; out->first_cl = 0;
        return 0;
    }
    if (is_root) *is_root = 0;
    uint32_t dir_cl = 0;
    char comp[128];
    while (*path) {
        int len = 0;
        while (*path && *path != '/' && len < 127) comp[len++] = *path++;
        comp[len] = '\0';
        while (*path == '/') path++;
        if (fat_scan_dir(m, dir_cl, comp, out, NULL, 0) != 0) return -1;
        dir_cl = out->first_cl;
    }
    return 0;
}

static int fat_stat_op(fs_mount_t *m, const char *path, fs_stat_t *st) {
    fat_found_t f; int r = 0;
    if (fat_resolve(m, path, &f, &r) != 0) return -1;
    f_z(st, sizeof(*st));
    st->ino = f.first_cl;
    st->mode = (f.attr & 0x10) ? (FS_MODE_IFDIR | 0755U) : (FS_MODE_IFREG | 0644U);
    st->size = f.size;
    return 0;
}

static int fat_readdir_op(fs_mount_t *m, const char *path, fs_dirent_t *ents, int max_e) {
    fat_found_t f; int r = 0;
    if (fat_resolve(m, path, &f, &r) != 0) return -1;
    if (!(f.attr & 0x10)) return -1;
    return fat_scan_dir(m, r ? 0 : f.first_cl, NULL, NULL, ents, max_e);
}

static int fat_read_file_op(fs_mount_t *m, const char *path, uint64_t off,
                            void *buf, uint32_t len, uint32_t *out_rd) {
    fat_priv_t *p = (fat_priv_t *)m->priv;
    fat_found_t f; int r = 0;
    if (fat_resolve(m, path, &f, &r) != 0 || (f.attr & 0x10)) return -1;
    if (off >= f.size) { if (out_rd) *out_rd = 0; return 0; }
    if (off + len > f.size) len = (uint32_t)(f.size - off);
    uint32_t cl = f.first_cl, cl_sz = p->spc * 512U;
    uint32_t skip = (uint32_t)(off / cl_sz);
    while (skip-- && cl >= 2 && cl < fat_eoc(p)) cl = fat_get_entry(m, cl);
    uint32_t pos = (uint32_t)(off % cl_sz), done = 0;
    uint8_t sec[512];
    while (done < len && cl >= 2 && cl < fat_eoc(p)) {
        uint32_t sidx = pos / 512U, soff = pos % 512U;
        fs_bdev_read(m->bdev, fat_cl_lba(p, cl) + sidx, 1, sec);
        uint32_t chunk = 512U - soff;
        if (chunk > len - done) chunk = len - done;
        f_c((uint8_t *)buf + done, sec + soff, chunk);
        done += chunk; pos += chunk;
        if (pos >= cl_sz) { pos = 0; cl = fat_get_entry(m, cl); }
    }
    if (out_rd) *out_rd = done;
    return 0;
}

static int fat_split_parent(fs_mount_t *m, const char *path, uint32_t *out_cl, char *out_name) {
    while (*path == '/') path++;
    const char *ls = NULL;
    for (const char *s = path; *s; s++) if (*s == '/') ls = s;
    if (!ls) {
        *out_cl = 0;
        size_t l = f_slen(path); if (l > 127) l = 127;
        f_c(out_name, path, l); out_name[l] = '\0';
        return l > 0 ? 0 : -1;
    }
    char dp[256]; size_t dl = (size_t)(ls - path); if (dl > 255) dl = 255;
    f_c(dp, path, dl); dp[dl] = '\0';
    fat_found_t f; int r = 0;
    if (fat_resolve(m, dp, &f, &r) != 0 || !(f.attr & 0x10)) return -1;
    *out_cl = r ? 0 : f.first_cl;
    size_t l = f_slen(ls + 1); if (l > 127) l = 127;
    f_c(out_name, ls + 1, l); out_name[l] = '\0';
    return l > 0 ? 0 : -1;
}

static uint8_t fat_lfn_checksum(const uint8_t alias[11]) {
    uint8_t sum = 0;
    for (int i = 0; i < 11; i++) {
        sum = (uint8_t)(((sum & 1U) ? 0x80U : 0U) + (sum >> 1) + alias[i]);
    }
    return sum;
}

static int fat_needs_lfn(const char *name) {
    if (!name || !name[0]) return 0;
    int base_len = 0, ext_len = 0, seen_dot = 0;
    for (const char *s = name; *s; s++) {
        char c = *s;
        if (c == '.') {
            if (seen_dot) return 1;
            seen_dot = 1;
            continue;
        }
        if ((c >= 'a' && c <= 'z') || c == ' ' || c == '+' || c == ',' || c == ';' || c == '=' || c == '[' || c == ']') {
            return 1;
        }
        if (!seen_dot) {
            base_len++;
            if (base_len > 8) return 1;
        } else {
            ext_len++;
            if (ext_len > 3) return 1;
        }
    }
    if (base_len == 0) return 1;
    return 0;
}

static void fat_build_lfn_entry(uint8_t *e, const char *name, size_t nlen, int ord, int is_last, uint8_t cksum) {
    f_z(e, 32);
    e[0] = (uint8_t)(ord | (is_last ? 0x40 : 0));
    e[11] = 0x0F;
    e[12] = 0x00;
    e[13] = cksum;
    e[26] = 0x00; e[27] = 0x00;
    const int offs[13] = {1,3,5,7,9,14,16,18,20,22,24,28,30};
    size_t base = (size_t)(ord - 1) * 13U;
    for (int i = 0; i < 13; i++) {
        size_t pos = base + (size_t)i;
        uint16_t u;
        if (pos < nlen) u = (uint16_t)(uint8_t)name[pos];
        else if (pos == nlen) u = 0x0000;
        else u = 0xFFFF;
        fs_wr16le(e + offs[i], u);
    }
}

static int fat_add_dirent(fs_mount_t *m, uint32_t dir_cl, const char *name, uint8_t attr, uint32_t first_cl, uint32_t sz, fat_found_t *out) {
    fat_priv_t *p = (fat_priv_t *)m->priv;
    int is_fixed_root = (dir_cl == 0 && p->bits != 32);
    uint32_t cur_cl = (dir_cl == 0) ? p->root_cluster : dir_cl;
    uint32_t sec_idx = 0;
    uint8_t sec[512];

    size_t nlen = f_slen(name);
    if (nlen > 127) nlen = 127;
    int need_lfn = fat_needs_lfn(name);
    int n_lfn = need_lfn ? (int)((nlen + 12U) / 13U) : 0;
    if (n_lfn > 10) n_lfn = 10;
    int slots_needed = n_lfn + 1;

    uint32_t slot_lba[12];
    uint32_t slot_off[12];
    int run = 0;

    uint8_t alias[11];
    fat_encode_83(name, alias);
    uint8_t cksum = fat_lfn_checksum(alias);

    for (;;) {
        uint32_t lba = is_fixed_root ? (p->root_dir_lba + sec_idx) : (fat_cl_lba(p, cur_cl) + sec_idx);
        if (is_fixed_root && sec_idx >= p->root_dir_secs) return -1;
        if (fs_bdev_read(m->bdev, lba, 1, sec) != 0) return -1;
        for (uint32_t off = 0; off < 512; off += 32) {
            if (sec[off] == 0x00 || sec[off] == 0xE5) {
                slot_lba[run] = lba;
                slot_off[run] = off;
                run++;
                if (run == slots_needed) {
                    /* Write LFN entries in reverse order (last chunk first) */
                    for (int li = 0; li < n_lfn; li++) {
                        int ord = n_lfn - li;
                        uint8_t lbuf[512];
                        if (fs_bdev_read(m->bdev, slot_lba[li], 1, lbuf) != 0) return -1;
                        fat_build_lfn_entry(lbuf + slot_off[li], name, nlen, ord, (li == 0), cksum);
                        if (fs_bdev_write(m->bdev, slot_lba[li], 1, lbuf) != 0) return -1;
                    }
                    /* Write 8.3 short entry in final slot */
                    uint32_t e_lba = slot_lba[n_lfn];
                    uint32_t e_off = slot_off[n_lfn];
                    if (fs_bdev_read(m->bdev, e_lba, 1, sec) != 0) return -1;
                    uint8_t *e = sec + e_off;
                    f_z(e, 32);
                    f_c(e, alias, 11);
                    e[11] = attr;
                    fs_wr16le(e + 20, (uint16_t)(first_cl >> 16));
                    fs_wr16le(e + 26, (uint16_t)(first_cl & 0xFFFF));
                    fs_wr32le(e + 28, sz);
                    if (fs_bdev_write(m->bdev, e_lba, 1, sec) != 0) return -1;
                    if (out) {
                        f_z(out, sizeof(*out));
                        f_c(out->name, name, nlen);
                        out->name[nlen] = '\0';
                        out->attr = attr; out->first_cl = first_cl; out->size = sz;
                        out->ent_lba = e_lba; out->ent_off = e_off;
                    }
                    return 0;
                }
            } else {
                run = 0;
            }
        }
        sec_idx++;
        if (!is_fixed_root && sec_idx >= p->spc) {
            sec_idx = 0;
            uint32_t nx = fat_get_entry(m, cur_cl);
            if (nx >= fat_eoc(p)) {
                nx = fat_alloc_cl(m);
                if (!nx) return -1;
                fat_set_entry(m, cur_cl, nx);
                /* Zero newly allocated directory cluster so trailing entries are 0x00 */
                uint8_t z[512]; f_z(z, 512);
                for (uint32_t zs = 0; zs < p->spc; zs++) {
                    fs_bdev_write(m->bdev, fat_cl_lba(p, nx) + zs, 1, z);
                }
            }
            cur_cl = nx;
        }
    }
}

static int fat_create_op(fs_mount_t *m, const char *path, uint32_t mode) {
    (void)mode;
    uint32_t par = 0; char name[128];
    if (fat_split_parent(m, path, &par, name) != 0) return -1;
    fat_found_t f;
    if (fat_scan_dir(m, par, name, &f, NULL, 0) == 0) return 0;
    return fat_add_dirent(m, par, name, 0x20, 0, 0, NULL);
}

static int fat_mkdir_op(fs_mount_t *m, const char *path, uint32_t mode) {
    (void)mode;
    uint32_t par = 0; char name[128];
    if (fat_split_parent(m, path, &par, name) != 0) return -1;
    uint32_t cl = fat_alloc_cl(m);
    if (!cl) return -1;
    fat_priv_t *p = (fat_priv_t *)m->priv;
    uint8_t sec[512]; f_z(sec, 512);
    f_c(sec, ".          ", 11); sec[11] = 0x10;
    fs_wr16le(sec + 20, (uint16_t)(cl >> 16)); fs_wr16le(sec + 26, (uint16_t)cl);
    f_c(sec + 32, "..         ", 11); sec[32 + 11] = 0x10;
    uint32_t pcl = (par == p->root_cluster && p->bits == 32) ? 0 : par;
    fs_wr16le(sec + 32 + 20, (uint16_t)(pcl >> 16)); fs_wr16le(sec + 32 + 26, (uint16_t)pcl);
    fs_bdev_write(m->bdev, fat_cl_lba(p, cl), 1, sec);
    return fat_add_dirent(m, par, name, 0x10, cl, 0, NULL);
}

static int fat_write_file_op(fs_mount_t *m, const char *path, uint64_t off,
                             const void *buf, uint32_t len, uint32_t *out_wr) {
    (void)off;
    fat_priv_t *p = (fat_priv_t *)m->priv;
    fat_found_t f; int r = 0;
    if (fat_resolve(m, path, &f, &r) != 0) {
        if (fat_create_op(m, path, 0644) != 0) return -1;
        if (fat_resolve(m, path, &f, &r) != 0) return -1;
    }
    if (f.first_cl) fat_free_chain(m, f.first_cl);
    uint32_t cl_sz = p->spc * 512U;
    uint32_t first_cl = 0, prev_cl = 0, done = 0;
    while (done < len) {
        uint32_t cl = fat_alloc_cl(m);
        if (!cl) break;
        if (!first_cl) first_cl = cl;
        else fat_set_entry(m, prev_cl, cl);
        uint32_t cwrite = len - done;
        if (cwrite > cl_sz) cwrite = cl_sz;
        uint8_t sec[512];
        for (uint32_t s = 0; s < p->spc && s * 512U < cwrite; s++) {
            f_z(sec, 512);
            uint32_t ch = cwrite - s * 512U; if (ch > 512) ch = 512;
            f_c(sec, (const uint8_t *)buf + done + s * 512U, ch);
            fs_bdev_write(m->bdev, fat_cl_lba(p, cl) + s, 1, sec);
        }
        prev_cl = cl; done += cwrite;
    }
    uint8_t sec[512];
    fs_bdev_read(m->bdev, f.ent_lba, 1, sec);
    uint8_t *e = sec + f.ent_off;
    fs_wr16le(e + 20, (uint16_t)(first_cl >> 16));
    fs_wr16le(e + 26, (uint16_t)(first_cl & 0xFFFF));
    fs_wr32le(e + 28, done);
    fs_bdev_write(m->bdev, f.ent_lba, 1, sec);
    if (out_wr) *out_wr = done;
    return 0;
}

static int fat_unlink_op(fs_mount_t *m, const char *path) {
    fat_found_t f; int r = 0;
    if (fat_resolve(m, path, &f, &r) != 0 || r) return -1;
    if (f.first_cl) fat_free_chain(m, f.first_cl);
    uint8_t sec[512];
    fs_bdev_read(m->bdev, f.ent_lba, 1, sec);
    sec[f.ent_off] = 0xE5;
    fs_bdev_write(m->bdev, f.ent_lba, 1, sec);
    return 0;
}

static int fat_format_op(fs_bdev_t *bd, const char *label, int fs_type) {
    uint32_t total = (uint32_t)bd->total_sectors;
    int is32 = (fs_type == FS_TYPE_FAT32) || (fs_type != FS_TYPE_FAT12 && fs_type != FS_TYPE_FAT16 && total >= 65536);
    int is12 = (fs_type == FS_TYPE_FAT12) || (total < 8400 && fs_type != FS_TYPE_FAT16 && !is32);
    uint32_t spc = is32 ? 1U : (total < 4096 ? 1U : 4U);
    uint32_t rsvd = is32 ? 32U : 1U;
    uint32_t root_ent = is32 ? 0U : 512U;
    uint32_t root_secs = (root_ent * 32U) / 512U;
    uint32_t est_cl = (total - rsvd - root_secs) / spc;
    uint32_t fat_secs = is32 ? ((est_cl * 4U + 511U) / 512U) : (is12 ? ((est_cl * 3U / 2U + 511U) / 512U) : ((est_cl * 2U + 511U) / 512U));
    if (fat_secs == 0) fat_secs = 1;

    uint8_t b[512]; f_z(b, 512);
    b[0] = 0xEB; b[1] = 0x58; b[2] = 0x90;
    f_c(b + 3, "MSDOS5.0", 8);
    fs_wr16le(b + 11, 512);
    b[13] = (uint8_t)spc;
    fs_wr16le(b + 14, (uint16_t)rsvd);
    b[16] = 2;
    fs_wr16le(b + 17, (uint16_t)root_ent);
    if (total < 65536) fs_wr16le(b + 19, (uint16_t)total);
    else fs_wr32le(b + 32, total);
    b[21] = 0xF8;
    if (!is32) fs_wr16le(b + 22, (uint16_t)fat_secs);
    fs_wr16le(b + 24, 63); fs_wr16le(b + 26, 255);
    const char *lbl = (label && label[0]) ? label : "NO NAME";
    if (is32) {
        fs_wr32le(b + 36, fat_secs);
        fs_wr32le(b + 44, 2); /* root cluster */
        fs_wr16le(b + 48, 1); /* FSInfo */
        fs_wr16le(b + 50, 6); /* backup boot */
        b[66] = 0x29;
        f_c(b + 71, "           ", 11);
        for (int i = 0; i < 11 && lbl[i]; i++) b[71 + i] = (uint8_t)lbl[i];
        f_c(b + 82, "FAT32   ", 8);
    } else {
        b[38] = 0x29;
        f_c(b + 43, "           ", 11);
        for (int i = 0; i < 11 && lbl[i]; i++) b[43 + i] = (uint8_t)lbl[i];
        f_c(b + 54, is12 ? "FAT12   " : "FAT16   ", 8);
    }
    b[510] = 0x55; b[511] = 0xAA;
    fs_bdev_write(bd, 0, 1, b);
    if (is32) {
        fs_bdev_write(bd, 6, 1, b);
        uint8_t fsinfo[512]; f_z(fsinfo, 512);
        fs_wr32le(fsinfo, 0x41615252U);
        fs_wr32le(fsinfo + 484, 0x61417272U);
        fs_wr32le(fsinfo + 488, 0xFFFFFFFFU);
        fs_wr32le(fsinfo + 492, 3);
        fsinfo[510] = 0x55; fsinfo[511] = 0xAA;
        fs_bdev_write(bd, 1, 1, fsinfo);
        fs_bdev_write(bd, 7, 1, fsinfo);
    }
    /* Zero FATs + root dir */
    uint8_t z[512]; f_z(z, 512);
    for (uint32_t s = 0; s < fat_secs * 2U + root_secs + (is32 ? spc : 0); s++) {
        fs_bdev_write(bd, rsvd + s, 1, z);
    }
    /* Compute exact cluster count for FSInfo & write root volume label entry */
    if (is32) {
        uint32_t data_lba = rsvd + fat_secs * 2U;
        uint32_t exact_cl = (total - data_lba) / spc;
        uint8_t fsinfo[512]; f_z(fsinfo, 512);
        fs_wr32le(fsinfo, 0x41615252U);
        fs_wr32le(fsinfo + 484, 0x61417272U);
        fs_wr32le(fsinfo + 488, exact_cl - 1U);
        fs_wr32le(fsinfo + 492, 3);
        fsinfo[510] = 0x55; fsinfo[511] = 0xAA;
        fs_bdev_write(bd, 1, 1, fsinfo);
        fs_bdev_write(bd, 7, 1, fsinfo);

        f_z(z, 512);
        f_c(z, "           ", 11);
        for (int i = 0; i < 11 && lbl[i]; i++) z[i] = (uint8_t)lbl[i];
        z[11] = 0x08; /* ATTR_VOLUME_ID */
        fs_bdev_write(bd, data_lba, 1, z);
    }
    /* Initialize FAT entries 0,1 (+2 for FAT32 root) */
    for (uint32_t fi = 0; fi < 2; fi++) {
        f_z(z, 512);
        if (is32) {
            fs_wr32le(z, 0x0FFFFFF8U);
            fs_wr32le(z + 4, 0x0FFFFFFFU);
            fs_wr32le(z + 8, 0x0FFFFFFFU);
        } else if (is12) {
            z[0] = 0xF8; z[1] = 0xFF; z[2] = 0xFF;
        } else {
            fs_wr16le(z, 0xFFF8U);
            fs_wr16le(z + 2, 0xFFFFU);
        }
        fs_bdev_write(bd, rsvd + fi * fat_secs, 1, z);
    }
    return 0;
}

static int fat_statfs_op(fs_mount_t *m, uint64_t *tot, uint64_t *fr, char *lbl) {
    fat_priv_t *p = (fat_priv_t *)m->priv;
    if (tot) *tot = (uint64_t)p->total_clusters * p->spc * 512ULL;
    if (fr)  *fr  = (uint64_t)(p->total_clusters / 2U) * p->spc * 512ULL;
    if (lbl) f_c(lbl, p->label, 12);
    return 0;
}

const fs_driver_t g_fat_driver = {
    .name = "FAT32", .fs_type = FS_TYPE_FAT32, .read_only = false,
    .probe = fat_probe, .mount = fat_mount, .unmount = fat_unmount,
    .stat = fat_stat_op, .readdir = fat_readdir_op,
    .read_file = fat_read_file_op, .write_file = fat_write_file_op,
    .create = fat_create_op, .mkdir = fat_mkdir_op,
    .unlink = fat_unlink_op, .rmdir = fat_unlink_op,
    .rename = NULL, .truncate = NULL, .set_comment = NULL,
    .format = fat_format_op, .check = NULL, .statfs = fat_statfs_op,
};
