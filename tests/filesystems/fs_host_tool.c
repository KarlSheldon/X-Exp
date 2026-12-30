#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <io.h>
#else
#include <unistd.h>
#include <dirent.h>
#endif
#include <sys/stat.h>
#include "vfs_fs.h"

static int host_fseek(FILE *fp, uint64_t off, int whence) {
#if defined(_WIN32)
    return _fseeki64(fp, (__int64)off, whence);
#else
    return fseeko(fp, (off_t)off, whence);
#endif
}

static uint64_t host_ftell(FILE *fp) {
#if defined(_WIN32)
    return (uint64_t)_ftelli64(fp);
#else
    return (uint64_t)ftello(fp);
#endif
}

static int host_truncate(FILE *fp, uint64_t sz) {
#if defined(_WIN32)
    return _chsize_s(_fileno(fp), (__int64)sz);
#else
    return ftruncate(fileno(fp), (off_t)sz);
#endif
}

static int host_unlink(const char *p) {
#if defined(_WIN32)
    return _unlink(p);
#else
    return unlink(p);
#endif
}

static const char *host_tmp_dir(void) {
#if defined(_WIN32)
    const char *t = getenv("TEMP");
    return (t && t[0]) ? t : ".";
#else
    return "/tmp";
#endif
}

/* Host CLI & verification harness compiled with exact same filesystems/ sources
 * used inside the 68060 OS!
 * Modes:
 *   fs_host_tool selftest
 *   fs_host_tool mkpfs3 <img_path> <offset_lba> <num_sectors> <label> <src_tree_dir>
 *   fs_host_tool probe <img_path> [offset_lba] [num_sectors]
 *   fs_host_tool test_rw <img_path> <fs_name>
 */

typedef struct { FILE *fp; } file_bdev_ctx_t;

static int fb_read(fs_bdev_t *bd, uint64_t lba, uint32_t count, void *buf) {
    FILE *fp = ((file_bdev_ctx_t *)bd->ctx)->fp;
    if (host_fseek(fp, lba * 512ULL, SEEK_SET) != 0) return -1;
    return fread(buf, 512, count, fp) == count ? 0 : -1;
}
static int fb_write(fs_bdev_t *bd, uint64_t lba, uint32_t count, const void *buf) {
    FILE *fp = ((file_bdev_ctx_t *)bd->ctx)->fp;
    if (host_fseek(fp, lba * 512ULL, SEEK_SET) != 0) return -1;
    int rc = fwrite(buf, 512, count, fp) == count ? 0 : -1;
    fflush(fp);
    return rc;
}
static int fb_flush(fs_bdev_t *bd) { fflush(((file_bdev_ctx_t *)bd->ctx)->fp); return 0; }

static void open_bdev(const char *path, uint64_t part_lba, uint64_t nsec, fs_bdev_t *bd, file_bdev_ctx_t *ctx) {
    FILE *fp = fopen(path, "r+b");
    if (!fp) { perror(path); exit(1); }
    host_fseek(fp, 0, SEEK_END);
    uint64_t fsz = host_ftell(fp);
    ctx->fp = fp;
    memset(bd, 0, sizeof(*bd));
    bd->sector_size = 512;
    bd->part_lba = part_lba;
    bd->total_sectors = nsec ? nsec : ((fsz / 512ULL) - part_lba);
    bd->ctx = ctx;
    bd->read = fb_read;
    bd->write = fb_write;
    bd->flush = fb_flush;
}

static void copy_host_file_to_vfs(fs_mount_t *m, const char *hp, const char *vp, uint32_t mode) {
    FILE *fp = fopen(hp, "rb");
    if (!fp) return;
    if (m->drv->create(m, vp, mode) == 0) {
        static uint8_t chunk[262144];
        uint64_t off = 0;
        for (;;) {
            size_t got = fread(chunk, 1, sizeof(chunk), fp);
            if (got == 0) break;
            uint32_t wr = 0;
            if (m->drv->write_file(m, vp, off, chunk, (uint32_t)got, &wr) != 0 || wr != (uint32_t)got) {
                fprintf(stderr, "error: write failed %s at offset %llu\n", vp, (unsigned long long)off);
                break;
            }
            off += got;
        }
        if (m->drv->chmod) m->drv->chmod(m, vp, mode);
        if (m->drv->set_prot && strncmp(vp, "/S/", 3) == 0) {
            size_t vl = strlen(vp);
            int is_info = 0;
            if (vl > 5) {
                const char *suf = vp + vl - 5;
                if (suf[0] == '.' && (suf[1] == 'i' || suf[1] == 'I') &&
                    (suf[2] == 'n' || suf[2] == 'N') && (suf[3] == 'f' || suf[3] == 'F') &&
                    (suf[4] == 'o' || suf[4] == 'O')) is_info = 1;
            }
            if (!is_info) m->drv->set_prot(m, vp, 0x40U);
        }
    } else {
        fprintf(stderr, "error: create failed %s\n", vp);
    }
    fclose(fp);
}

static void import_dir_rec(fs_mount_t *m, const char *host_dir, const char *vfs_dir) {
#if defined(_WIN32)
    char pattern[2048];
    snprintf(pattern, sizeof(pattern), "%s\\*", host_dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        char hp[2048], vp[1024];
        snprintf(hp, sizeof(hp), "%s\\%s", host_dir, fd.cFileName);
        if (strcmp(vfs_dir, "/") == 0) snprintf(vp, sizeof(vp), "/%s", fd.cFileName);
        else snprintf(vp, sizeof(vp), "%s/%s", vfs_dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            m->drv->mkdir(m, vp, 0755U);
            if (m->drv->chmod) m->drv->chmod(m, vp, 0755U);
            import_dir_rec(m, hp, vp);
        } else {
            copy_host_file_to_vfs(m, hp, vp, 0644U);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(host_dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char hp[2048], vp[1024];
        snprintf(hp, sizeof(hp), "%s/%s", host_dir, de->d_name);
        if (strcmp(vfs_dir, "/") == 0) snprintf(vp, sizeof(vp), "/%s", de->d_name);
        else snprintf(vp, sizeof(vp), "%s/%s", vfs_dir, de->d_name);
        struct stat st;
        if (lstat(hp, &st) != 0) continue;
        if (S_ISLNK(st.st_mode)) {
            char target[512];
            ssize_t tl = readlink(hp, target, sizeof(target) - 1);
            if (tl >= 0) {
                target[tl] = '\0';
                if (m->drv->symlink && m->drv->symlink(m, target, vp) != 0) {
                    fprintf(stderr, "warn: symlink failed %s -> %s\n", vp, target);
                }
            }
        } else if (S_ISDIR(st.st_mode)) {
            uint32_t mode = (uint32_t)(st.st_mode & 07777U);
            m->drv->mkdir(m, vp, mode);
            if (m->drv->chmod) m->drv->chmod(m, vp, mode);
            import_dir_rec(m, hp, vp);
        } else if (S_ISREG(st.st_mode)) {
            copy_host_file_to_vfs(m, hp, vp, (uint32_t)(st.st_mode & 07777U));
        }
    }
    closedir(d);
#endif
}

static int run_part_selftest(void) {
    const char *schemes[] = { "GPT", "MBR", "RDB" };
    const char *tdir = host_tmp_dir();
    int vals[] = { PART_SCHEME_GPT, PART_SCHEME_MBR, PART_SCHEME_RDB };
    for (int i = 0; i < 3; i++) {
        char path[256];
        snprintf(path, sizeof(path), "%s/test_part_%s.img", tdir, schemes[i]);
        FILE *fp = fopen(path, "w+b");
        if (!fp || host_truncate(fp, 16ULL * 1024ULL * 1024ULL) != 0) { if (fp) fclose(fp); return 1; }
        fclose(fp);
        fs_bdev_t bd; file_bdev_ctx_t ctx;
        open_bdev(path, 0, 0, &bd, &ctx);
        part_table_t pt, rt;
        memset(&pt, 0, sizeof(pt));
        pt.scheme = vals[i];
        pt.count = 2;
        strcpy(pt.entries[0].name, "ESP");
        pt.entries[0].start_lba = 2048; pt.entries[0].num_sectors = 8192;
        pt.entries[0].role = PART_ROLE_ESP; pt.entries[0].mbr_type = 0xEF;
        pt.entries[0].dos_type = 0x50465303U;
        strcpy(pt.entries[1].name, "DH0");
        pt.entries[1].start_lba = 10240; pt.entries[1].num_sectors = 16384;
        pt.entries[1].role = PART_ROLE_SYS; pt.entries[1].mbr_type = 0x76;
        pt.entries[1].dos_type = 0x50465303U;
        if (part_write(&bd, &pt) != 0 || part_read(&bd, &rt) != 0 || rt.scheme != vals[i] || rt.count != 2) {
            fprintf(stderr, "FAIL partition round-trip %s\n", schemes[i]);
            fclose(ctx.fp);
            host_unlink(path);
            return 1;
        }
        fclose(ctx.fp);
        host_unlink(path);
        printf("PASS partition scheme %s (%d entries)\n", schemes[i], rt.count);
    }

    /* APFS unencrypted R/W + persistence + encrypted RO enforcement */
    {
        char ap[256];
        snprintf(ap, sizeof(ap), "%s/test_apfs_rw.img", tdir);
        FILE *fp = fopen(ap, "w+b");
        if (!fp || host_truncate(fp, 8ULL * 1024ULL * 1024ULL) != 0) { if (fp) fclose(fp); return 1; }
        fclose(fp);
        fs_bdev_t bd; file_bdev_ctx_t ctx;
        open_bdev(ap, 0, 0, &bd, &ctx);
        if (g_apfs_driver.format(&bd, "AmigaAPFS", FS_TYPE_APFS) != 0) { fprintf(stderr, "FAIL APFS format\n"); return 1; }
        fs_mount_t *m = NULL;
        if (g_apfs_driver.mount(&bd, &m) != 0) { fprintf(stderr, "FAIL APFS mount\n"); return 1; }
        uint32_t wr = 0, rd = 0; char buf[128]; memset(buf, 0, sizeof(buf));
        const char *msg = "Clean-room APFS R/W OK!\n";
        if (g_apfs_driver.mkdir(m, "/docs", 0755) != 0 ||
            g_apfs_driver.create(m, "/docs/note.txt", 0644) != 0 ||
            g_apfs_driver.write_file(m, "/docs/note.txt", 0, msg, (uint32_t)strlen(msg), &wr) != 0 ||
            wr != (uint32_t)strlen(msg) ||
            g_apfs_driver.rename(m, "/docs/note.txt", "/docs/readme.txt") != 0 ||
            g_apfs_driver.truncate(m, "/docs/readme.txt", 10) != 0) {
            fprintf(stderr, "FAIL APFS mutations\n"); return 1;
        }
        g_apfs_driver.unmount(m);
        if (g_apfs_driver.check(&bd) != 0) { fprintf(stderr, "FAIL APFS check\n"); return 1; }
        if (g_apfs_driver.mount(&bd, &m) != 0 ||
            g_apfs_driver.read_file(m, "/docs/readme.txt", 0, buf, sizeof(buf), &rd) != 0 ||
            rd != 10 || memcmp(buf, msg, 10) != 0) {
            fprintf(stderr, "FAIL APFS remount verify\n"); return 1;
        }
        if (g_apfs_driver.unlink(m, "/docs/readme.txt") != 0 ||
            g_apfs_driver.rmdir(m, "/docs") != 0) {
            fprintf(stderr, "FAIL APFS unlink/rmdir\n"); return 1;
        }
        g_apfs_driver.unmount(m);
        /* Flip APSB apfs_fs_flags=0 (encrypted) + recompute Fletcher-64 -> verify RO enforcement */
        uint8_t ablk[4096];
        if (fs_bdev_read(&bd, 4ULL * 8ULL, 8, ablk) != 0) return 1;
        fs_wr64le(ablk + 64, 0ULL);
        uint64_t s1 = 0, s2 = 0;
        for (uint32_t o = 8; o < 4096; o += 4) {
            s1 += fs_rd32le(ablk + o); if (s1 >= 0xFFFFFFFFULL) s1 -= 0xFFFFFFFFULL;
            s2 += s1; if (s2 >= 0xFFFFFFFFULL) s2 -= 0xFFFFFFFFULL;
        }
        uint64_t t = s1 + s2; if (t >= 0xFFFFFFFFULL) t -= 0xFFFFFFFFULL;
        uint64_t c1 = 0xFFFFFFFFULL - t;
        t = s1 + c1; if (t >= 0xFFFFFFFFULL) t -= 0xFFFFFFFFULL;
        uint64_t c2 = 0xFFFFFFFFULL - t;
        fs_wr64le(ablk, (c1 & 0xFFFFFFFFULL) | ((c2 & 0xFFFFFFFFULL) << 32));
        if (fs_bdev_write(&bd, 4ULL * 8ULL, 8, ablk) != 0) return 1;
        if (g_apfs_driver.mount(&bd, &m) != 0) { fprintf(stderr, "FAIL encrypted APFS mount\n"); return 1; }
        if (g_apfs_driver.write_file(m, "/blocked.txt", 0, "X", 1, &wr) == 0) {
            fprintf(stderr, "FAIL encrypted APFS allowed write!\n"); return 1;
        }
        g_apfs_driver.unmount(m);
        fclose(ctx.fp);
        host_unlink(ap);
        printf("PASS APFS unencrypted R/W + encrypted RO enforcement\n");
    }
    return 0;
}

static int run_rw_test(const char *path, const char *fs_name, int mode) {
    /* mode: 0 = R/W existing, 1 = format + R/W, -1 = read-only check (verify write rejected) */
    fs_bdev_t bd; file_bdev_ctx_t ctx;
    open_bdev(path, 0, 0, &bd, &ctx);
    int fstype = fs_type_from_name(fs_name);
    const fs_driver_t *drv = fs_find_driver_by_name(fs_name);
    if (!drv) { fprintf(stderr, "Unknown FS %s\n", fs_name); return 1; }
    if (mode == 1 && drv->format) {
        if (drv->format(&bd, "TESTVOL", fstype) != 0) {
            fprintf(stderr, "FAIL format %s\n", fs_name); return 1;
        }
    }
    if (!drv->probe(&bd)) { fprintf(stderr, "FAIL probe %s\n", fs_name); return 1; }
    fs_mount_t *m = NULL;
    if (drv->mount(&bd, &m) != 0) { fprintf(stderr, "FAIL mount %s\n", fs_name); return 1; }
    if (mode == -1) {
        uint32_t wr = 0;
        if (drv->write_file && drv->write_file(m, "/ro_fail.txt", 0, "X", 1, &wr) == 0) {
            fprintf(stderr, "FAIL %s RO mode allowed write\n", fs_name); return 1;
        }
    } else if (!drv->read_only && drv->write_file) {
        const char *payload = "Hello from AmigaOS68k clean-room VFS on 68060!\n";
        uint32_t wr = 0, rd = 0;
        char buf[128]; memset(buf, 0, sizeof(buf));
        if (drv->mkdir) drv->mkdir(m, "/docs", 0755);
        if (drv->write_file(m, "/hello.txt", 0, payload, (uint32_t)strlen(payload), &wr) != 0 || wr != strlen(payload)) {
            fprintf(stderr, "FAIL write %s\n", fs_name); return 1;
        }
        if (drv->read_file(m, "/hello.txt", 0, buf, sizeof(buf), &rd) != 0 || strcmp(buf, payload) != 0) {
            fprintf(stderr, "FAIL read verify %s (got '%s')\n", fs_name, buf); return 1;
        }
        if (drv->set_comment) drv->set_comment(m, "/hello.txt", "AmigaOS68k PFS3 filenote OK");
        fs_dirent_t ents[32];
        int n = drv->readdir(m, "/", ents, 32);
        if (n < 1) { fprintf(stderr, "FAIL readdir %s\n", fs_name); return 1; }
    }
    if (drv->check && drv->check(&bd) != 0) {
        fprintf(stderr, "FAIL check %s\n", fs_name); return 1;
    }
    drv->unmount(m);
    fclose(ctx.fp);
    printf("PASS filesystem %s (%s)\n", fs_name, (mode == -1 || drv->read_only) ? "RO" : "R/W");
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) return 1;
    if (strcmp(argv[1], "selftest") == 0) return run_part_selftest();
    if (strcmp(argv[1], "test_rw") == 0 && argc >= 4) {
        int mode = 0;
        if (argc >= 5 && strcmp(argv[4], "fmt") == 0) mode = 1;
        else if (argc >= 5 && strcmp(argv[4], "ro") == 0) mode = -1;
        return run_rw_test(argv[2], argv[3], mode);
    }
    if (strcmp(argv[1], "mkpfs3") == 0 && argc >= 7) {
        fs_bdev_t bd; file_bdev_ctx_t ctx;
        uint64_t off = strtoull(argv[3], NULL, 0);
        uint64_t nsec = strtoull(argv[4], NULL, 0);
        open_bdev(argv[2], off, nsec, &bd, &ctx);
        if (g_pfs3_driver.format(&bd, argv[5], FS_TYPE_PFS3) != 0) { fprintf(stderr, "mkpfs3 format failed\n"); return 1; }
        fs_mount_t *m = NULL;
        if (g_pfs3_driver.mount(&bd, &m) != 0) { fprintf(stderr, "mkpfs3 mount failed\n"); return 1; }
        if (g_pfs3_driver.set_defer_flush) g_pfs3_driver.set_defer_flush(m, 1);
        import_dir_rec(m, argv[6], "/");
        if (g_pfs3_driver.set_defer_flush) g_pfs3_driver.set_defer_flush(m, 0);
        g_pfs3_driver.unmount(m);
        if (g_pfs3_driver.check(&bd) != 0) { fprintf(stderr, "mkpfs3 check failed\n"); return 1; }
        fclose(ctx.fp);
        printf("mkpfs3 OK: %s @ LBA %llu (%llu secs) label=%s\n", argv[2], (unsigned long long)off, (unsigned long long)nsec, argv[5]);
        return 0;
    }
    return 1;
}
