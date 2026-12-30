#include "wb_port.h"
#include "datatypes/datatypes.h"
#include "vfs_fs.h"

#ifndef PFS3_FREESTANDING
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#endif

/* Clean-room Disk Image DataType decoder & extractor (.adf, .adz, .hdf, .iso, .bin/.cue, .img/.ima/.raw).
 * Links into .text (ROM) and host test_workbench_subsystems. Zero VLAs, zero <math.h>, zero static .bss. */

typedef struct {
    const UBYTE *buf;
    ULONG        len;
    ULONG        raw_stride;   /* 0 for normal 512B/2048B images, 2352 for raw Mode1/Mode2 BIN */
    ULONG        raw_data_off; /* 16 (Mode1) or 24 (Mode2 XA) inside 2352B sector */
} di_mem_ctx_t;

static int di_mem_read(fs_bdev_t *bd, uint64_t lba, uint32_t count, void *out) {
    di_mem_ctx_t *c = (di_mem_ctx_t *)bd->ctx;
    UBYTE *dst = (UBYTE *)out;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t s = lba + i;
        if (c->raw_stride == 2352U) {
            uint64_t cd_sec = s >> 2;
            uint32_t sub = (uint32_t)(s & 3U) * 512U;
            uint64_t off = cd_sec * 2352ULL + (uint64_t)c->raw_data_off + (uint64_t)sub;
            if (off + 512ULL > c->len) return -1;
            wb_memcpy(dst + (size_t)i * 512U, c->buf + (size_t)off, 512U);
        } else {
            uint64_t off = s * 512ULL;
            if (off + 512ULL > c->len) {
                if (off < c->len) {
                    size_t avail = (size_t)(c->len - off);
                    wb_memcpy(dst + (size_t)i * 512U, c->buf + (size_t)off, avail);
                    wb_memset(dst + (size_t)i * 512U + avail, 0, 512U - avail);
                } else {
                    return -1;
                }
            } else {
                wb_memcpy(dst + (size_t)i * 512U, c->buf + (size_t)off, 512U);
            }
        }
    }
    return 0;
}

static int di_ext_is(const char *nm, const char *ext) {
    if (!nm) return 0;
    size_t nl = wb_strlen(nm), el = wb_strlen(ext);
    return nl >= el && wb_stricmp(nm + nl - el, ext) == 0;
}

static int di_mkdir_one(const char *path) {
#ifdef PFS3_FREESTANDING
    return vfs_mkdir(path);
#elif defined(_WIN32)
    return _mkdir(path);
#else
    return mkdir(path, 0755);
#endif
}

static void di_ensure_parents(const char *full) {
    char tmp[256];
    wb_strncpy(tmp, full, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = 0;
    for (size_t i = 0; tmp[i]; i++) {
        if (tmp[i] == '/' && i > 0 && tmp[i - 1] != ':') {
            tmp[i] = 0;
            di_mkdir_one(tmp);
            tmp[i] = '/';
        }
    }
}

static int di_detect_raw_cd(const UBYTE *d, ULONG len, ULONG *out_data_off) {
    static const UBYTE sync[12] = { 0,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0 };
    if (len < 2352U * 17U) return 0;
    if (wb_memcmp(d, sync, 12) != 0) return 0;
    UBYTE mode = d[15];
    ULONG doff = (mode == 2) ? 24U : 16U;
    if (wb_memcmp(d + 16U * 2352U + doff + 1U, "CD001", 5) == 0) {
        if (out_data_off) *out_data_off = doff;
        return 1;
    }
    if (wb_memcmp(d + 16U * 2352U + 16U + 1U, "CD001", 5) == 0) {
        if (out_data_off) *out_data_off = 16U;
        return 1;
    }
    if (wb_memcmp(d + 16U * 2352U + 24U + 1U, "CD001", 5) == 0) {
        if (out_data_off) *out_data_off = 24U;
        return 1;
    }
    return 0;
}

static void di_enum_add(dt_object_t *out, int *cap, const char *rel, ULONG sz, BOOL is_dir) {
    if (!out || out->arc_count >= 256) return;
    if (out->arc_count >= *cap) {
        int nc = *cap ? (*cap * 2) : 32;
        if (nc > 256) nc = 256;
        dt_arc_entry_t *ne = (dt_arc_entry_t *)wb_zalloc((size_t)nc * sizeof(dt_arc_entry_t));
        if (!ne) return;
        if (out->arc_entries) {
            wb_memcpy(ne, out->arc_entries, (size_t)out->arc_count * sizeof(dt_arc_entry_t));
            wb_free(out->arc_entries);
        }
        out->arc_entries = ne;
        *cap = nc;
    }
    dt_arc_entry_t *e = &out->arc_entries[out->arc_count++];
    wb_strncpy(e->name, rel, sizeof(e->name) - 1);
    e->uncomp_size = sz;
    e->comp_size = sz;
    e->is_dir = is_dir ? 1 : 0;
    out->arc_total_uncomp += sz;
    out->arc_total_comp += sz;
}

static void di_walk_fs(fs_mount_t *mnt, const char *dir_path, int depth,
                       dt_object_t *out, int *cap, const char *dest_dir, int *extracted) {
    if (depth > 6 || !mnt || !mnt->drv || !mnt->drv->readdir) return;
    fs_dirent_t *ents = (fs_dirent_t *)wb_zalloc(64U * sizeof(fs_dirent_t));
    if (!ents) return;
    int n = mnt->drv->readdir(mnt, dir_path, ents, 64);
    for (int i = 0; i < n; i++) {
        if (!ents[i].name[0] || wb_strcmp(ents[i].name, ".") == 0 || wb_strcmp(ents[i].name, "..") == 0)
            continue;
        char child[192];
        if (wb_strcmp(dir_path, "/") == 0)
            wb_snprintf(child, sizeof(child), "/%s", ents[i].name);
        else
            wb_snprintf(child, sizeof(child), "%s/%s", dir_path, ents[i].name);
        const char *rel = (child[0] == '/') ? (child + 1) : child;

        if (out) di_enum_add(out, cap, rel, (ULONG)ents[i].size, ents[i].is_dir != 0);

        if (dest_dir && dest_dir[0]) {
            char dstp[256];
            size_t dl = wb_strlen(dest_dir);
            if (dl > 0 && (dest_dir[dl - 1] == '/' || dest_dir[dl - 1] == ':'))
                wb_snprintf(dstp, sizeof(dstp), "%s%s", dest_dir, rel);
            else
                wb_snprintf(dstp, sizeof(dstp), "%s/%s", dest_dir, rel);
            if (ents[i].is_dir) {
                di_ensure_parents(dstp);
                di_mkdir_one(dstp);
            } else if (mnt->drv->read_file && ents[i].size <= 8U * 1024U * 1024U) {
                UBYTE *fbuf = (UBYTE *)wb_malloc(ents[i].size ? (size_t)ents[i].size : 1);
                if (fbuf) {
                    uint32_t got = 0;
                    if (mnt->drv->read_file(mnt, child, 0, fbuf, (uint32_t)ents[i].size, &got) == 0) {
                        di_ensure_parents(dstp);
                        if (wb_file_write_all(dstp, fbuf, got) == 0 && extracted) (*extracted)++;
                    }
                    wb_free(fbuf);
                }
            }
        }
        if (ents[i].is_dir) {
            di_walk_fs(mnt, child, depth + 1, out, cap, dest_dir, extracted);
        }
    }
    wb_free(ents);
}

static int di_open_and_walk(const UBYTE *d, ULONG len, const char *filename,
                            dt_object_t *out, const char *dest_dir, int *extracted) {
    if (!d || len < 512) return -1;
    UBYTE *inflated = NULL;
    const UBYTE *img = d;
    ULONG img_len = len;
    const char *fmt = "IMG";
    ULONG sec_sz = 512U;
    ULONG raw_stride = 0, raw_doff = 0;

    if (len >= 18 && d[0] == 0x1F && d[1] == 0x8B) {
        ULONG ilen = 0;
        if (dt_gzip_decompress(d, len, &inflated, &ilen, NULL, 0) != 0 || ilen < 512) {
            if (inflated) wb_free(inflated);
            return -1;
        }
        img = inflated; img_len = ilen;
        fmt = "ADZ";
    } else if (di_detect_raw_cd(d, len, &raw_doff)) {
        fmt = "BIN/CUE";
        sec_sz = 2352U;
        raw_stride = 2352U;
    } else if (len >= 17U * 2048U && wb_memcmp(d + 16U * 2048U + 1U, "CD001", 5) == 0) {
        fmt = "ISO";
        sec_sz = 2048U;
    } else if (wb_memcmp(d, "DOS", 3) == 0 && d[3] <= 7) {
        fmt = (len == 901120U || len == 1802240U || di_ext_is(filename, ".adf")) ? "ADF" : "HDF";
    } else if (wb_memcmp(d, "PFS", 3) == 0 && d[3] <= 3) {
        fmt = (len == 901120U || len == 1802240U || di_ext_is(filename, ".adf")) ? "ADF" : "HDF";
    } else {
        BOOL has_rdb = FALSE;
        for (ULONG s = 0; s < 16 && (s + 1U) * 512U <= len; s++) {
            if (wb_memcmp(d + s * 512U, "RDSK", 4) == 0) { has_rdb = TRUE; break; }
        }
        if (has_rdb || di_ext_is(filename, ".hdf")) fmt = "HDF";
        else if (di_ext_is(filename, ".adf")) fmt = "ADF";
        else if (di_ext_is(filename, ".iso")) { fmt = "ISO"; sec_sz = 2048U; }
        else fmt = "IMG";
    }

    di_mem_ctx_t ctx;
    ctx.buf = img;
    ctx.len = img_len;
    ctx.raw_stride = raw_stride;
    ctx.raw_data_off = raw_doff;

    fs_bdev_t bd;
    wb_memset(&bd, 0, sizeof(bd));
    bd.sector_size = 512U;
    bd.total_sectors = (raw_stride == 2352U) ? ((uint64_t)(img_len / 2352U) * 4ULL) : (uint64_t)(img_len / 512U);
    bd.part_lba = 0;
    bd.ctx = &ctx;
    bd.read = di_mem_read;

    part_table_t *pt = (part_table_t *)wb_zalloc(sizeof(part_table_t));
    int nparts = 0;
    const fs_driver_t *drv = NULL;
    if (pt && part_read(&bd, pt) == 0 && pt->count > 0) {
        nparts = pt->count;
        for (int i = 0; i < pt->count; i++) {
            fs_bdev_t pbd = bd;
            pbd.part_lba = pt->entries[i].start_lba;
            pbd.total_sectors = pt->entries[i].num_sectors;
            const fs_driver_t *pd = fs_probe_bdev(&pbd);
            if (pd) {
                bd = pbd;
                drv = pd;
                break;
            }
        }
    }
    if (pt) wb_free(pt);
    if (!drv) drv = fs_probe_bdev(&bd);
    if (!drv || !drv->mount) {
        if (inflated) wb_free(inflated);
        return -1;
    }

    fs_mount_t *mnt = NULL;
    if (drv->mount(&bd, &mnt) != 0 || !mnt) {
        if (inflated) wb_free(inflated);
        return -1;
    }

    const char *fsname = fs_name_from_type(mnt->fs_type);
    if (mnt->fs_type == FS_TYPE_FFS && wb_memcmp(img + (size_t)bd.part_lba * 512U, "DOS", 3) == 0) {
        fsname = ((img[(size_t)bd.part_lba * 512U + 3U] & 1U) == 0) ? "OFS" : "FFS";
    }

    if (out) {
        out->dt_GroupID = GID_DISKIMAGE;
        wb_strncpy(out->disk_format, fmt, sizeof(out->disk_format) - 1);
        wb_strncpy(out->arc_format, fmt, sizeof(out->arc_format) - 1);
        wb_strncpy(out->disk_fs, fsname, sizeof(out->disk_fs) - 1);
        wb_strncpy(out->disk_label, mnt->label[0] ? mnt->label : fmt, sizeof(out->disk_label) - 1);
        out->disk_sectors = (raw_stride == 2352U) ? (img_len / 2352U) : (img_len / sec_sz);
        out->disk_sector_size = sec_sz;
        out->disk_partitions = nparts;
    }
    if (dest_dir && dest_dir[0]) di_mkdir_one(dest_dir);
    if (extracted) *extracted = 0;

    int cap = 0;
    di_walk_fs(mnt, "/", 0, out, &cap, dest_dir, extracted);

    if (out) {
        char *txt = (char *)wb_zalloc(512);
        if (txt) {
            wb_snprintf(txt, 512,
                        "Disk Image: %s\nFormat: %s  Filesystem: %s  Label: %s\n"
                        "Size: %lu bytes  Sectors: %lu x %luB  Partitions: %d\nEntries: %d\n",
                        filename ? filename : "(memory)", fmt, fsname, out->disk_label,
                        (unsigned long)img_len, (unsigned long)out->disk_sectors,
                        (unsigned long)sec_sz, nparts, out->arc_count);
            out->text_buf = txt;
            out->text_len = (ULONG)wb_strlen(txt);
        }
    }

    if (drv->unmount) drv->unmount(mnt);
    if (inflated) wb_free(inflated);
    return 0;
}

int dt_decode_diskimage(const UBYTE *d, ULONG len, const char *filename, dt_object_t *out) {
    return di_open_and_walk(d, len, filename, out, NULL, NULL);
}

int dt_diskimage_extract_all(const UBYTE *d, ULONG len, const char *filename, const char *dest_dir, int *out_files) {
    int rc = di_open_and_walk(d, len, filename, NULL, dest_dir, out_files);
    if (rc == 0) return 0;
    return dt_retro_disk_extract(d, len, filename, dest_dir, out_files);
}
