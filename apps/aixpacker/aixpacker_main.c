#include "aixpacker.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fnmatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef enum aix_tool {
    TOOL_AIXPACKER = 0,
    TOOL_LHA,
    TOOL_LHZ,
    TOOL_ZIP,
    TOOL_UNZIP,
    TOOL_7ZIP,
    TOOL_RAR,
    TOOL_UNRAR,
    TOOL_DMS,
    TOOL_PP20,
    TOOL_XPK
} aix_tool_t;

typedef enum aix_cmd {
    CMD_NONE = 0,
    CMD_ADD,
    CMD_EXTRACT,
    CMD_EXTRACT_FLAT,
    CMD_LIST,
    CMD_TEST,
    CMD_DELETE,
    CMD_INFO,
    CMD_PACK,
    CMD_UNPACK,
    CMD_HELP,
    CMD_VERSION,
    CMD_FORMATS
} aix_cmd_t;

static aix_tool_t tool_from_name(const char *s) {
    const char *bn = aix_basename(s);
    if (aix_strcasecmp(bn, "lha") == 0 || aix_strcasecmp(bn, "lzh") == 0) return TOOL_LHA;
    if (aix_strcasecmp(bn, "lhz") == 0) return TOOL_LHZ;
    if (aix_strcasecmp(bn, "zip") == 0) return TOOL_ZIP;
    if (aix_strcasecmp(bn, "unzip") == 0) return TOOL_UNZIP;
    if (aix_strcasecmp(bn, "7zip") == 0 || aix_strcasecmp(bn, "7z") == 0 || aix_strcasecmp(bn, "un7z") == 0) return TOOL_7ZIP;
    if (aix_strcasecmp(bn, "rar") == 0) return TOOL_RAR;
    if (aix_strcasecmp(bn, "unrar") == 0) return TOOL_UNRAR;
    if (aix_strcasecmp(bn, "dms") == 0) return TOOL_DMS;
    if (aix_strcasecmp(bn, "powerpacker") == 0 || aix_strcasecmp(bn, "pp") == 0 || aix_strcasecmp(bn, "pp20") == 0) return TOOL_PP20;
    if (aix_strcasecmp(bn, "xpk") == 0) return TOOL_XPK;
    return TOOL_AIXPACKER;
}

static aix_fmt_t default_fmt_for_tool(aix_tool_t t) {
    switch (t) {
        case TOOL_LHA:   return FMT_LHA;
        case TOOL_LHZ:   return FMT_LHZ;
        case TOOL_ZIP:
        case TOOL_UNZIP: return FMT_ZIP;
        case TOOL_7ZIP:  return FMT_7Z;
        case TOOL_RAR:
        case TOOL_UNRAR: return FMT_RAR;
        case TOOL_DMS:   return FMT_DMS;
        case TOOL_PP20:  return FMT_PP20;
        case TOOL_XPK:   return FMT_XPK;
        default:         return FMT_ZIP;
    }
}

/* Map AmigaDOS logical assigns (SYS:, RAM:, DH0:, DH1:) to POSIX paths when present. */
static void map_amiga_path(const char *in, char *out, size_t cap) {
    if (!in || !out || cap < 2) return;
    static const struct { const char *vol; const char *posix; } map[] = {
        { "SYS:",  "/sys" },
        { "DH0:",  "/sys" },
        { "RAM:",  "/ram" },
        { "T:",    "/ram/T" },
        { "DH1:",  "/mnt/dh1" },
        { "WORK:", "/mnt/dh1" },
        { "C:",    "/usr/bin" },
        { "S:",    "/sys/S" },
        { "L:",    "/sys/L" },
        { "LIBS:", "/sys/Libs" },
        { NULL, NULL }
    };
    const char *colon = strchr(in, ':');
    if (colon && colon > in && !strchr(in, '/')) {
        size_t vl = (size_t)(colon - in + 1);
        for (int i = 0; map[i].vol; i++) {
            if (strlen(map[i].vol) == vl && aix_strncasecmp(in, map[i].vol, vl) == 0) {
                struct stat st;
                if (stat(map[i].posix, &st) == 0) {
                    const char *rest = colon + 1;
                    while (*rest == '/') rest++;
                    if (*rest) snprintf(out, cap, "%s/%s", map[i].posix, rest);
                    else snprintf(out, cap, "%s", map[i].posix);
                    return;
                }
            }
        }
    }
    /* Also handle "VOL:sub/path" where slash appears after colon */
    if (colon && colon > in) {
        const char *slash = strchr(in, '/');
        if (!slash || slash > colon) {
            size_t vl = (size_t)(colon - in + 1);
            for (int i = 0; map[i].vol; i++) {
                if (strlen(map[i].vol) == vl && aix_strncasecmp(in, map[i].vol, vl) == 0) {
                    struct stat st;
                    if (stat(map[i].posix, &st) == 0) {
                        const char *rest = colon + 1;
                        while (*rest == '/') rest++;
                        if (*rest) snprintf(out, cap, "%s/%s", map[i].posix, rest);
                        else snprintf(out, cap, "%s", map[i].posix);
                        return;
                    }
                }
            }
        }
    }
    strncpy(out, in, cap - 1);
    out[cap - 1] = '\0';
}

/* ==================== Recursive item collection ==================== */

typedef struct item_list {
    aix_item_t *items;
    int         count;
    int         cap;
} item_list_t;

static int item_list_add(item_list_t *list, const char *name, const char *fs_path, bool is_dir, uint32_t mode, uint32_t mtime) {
    if (list->count >= list->cap) {
        int ncap = list->cap ? list->cap * 2 : 32;
        aix_item_t *ni = (aix_item_t *)realloc(list->items, (size_t)ncap * sizeof(aix_item_t));
        if (!ni) return -1;
        list->items = ni;
        list->cap = ncap;
    }
    aix_item_t *it = &list->items[list->count];
    memset(it, 0, sizeof(*it));
    it->name = strdup(name);
    if (!it->name) return -1;
    it->is_dir = is_dir;
    it->mode = mode;
    it->mtime = mtime;
    if (!is_dir) {
        size_t flen = 0;
        uint8_t *fd = aix_read_file(fs_path, &flen);
        if (!fd) {
            free(it->name);
            fprintf(stderr, "AmI x64 Packer: cannot read '%s'\n", fs_path);
            return -1;
        }
        it->data = fd;
        it->len = flen;
    }
    list->count++;
    return 0;
}

static void item_list_free(item_list_t *list) {
    for (int i = 0; i < list->count; i++) {
        free(list->items[i].name);
        free(list->items[i].data);
    }
    free(list->items);
    memset(list, 0, sizeof(*list));
}

static int collect_path(item_list_t *list, const char *fs_path, const char *arc_name, bool recurse) {
    struct stat st;
    if (stat(fs_path, &st) != 0) {
        fprintf(stderr, "AmI x64 Packer: '%s': %s\n", fs_path, strerror(errno));
        return -1;
    }
    char clean[512];
    if (!aix_sanitize_rel(arc_name, clean, sizeof(clean), false)) {
        strncpy(clean, aix_basename(fs_path), sizeof(clean) - 1);
        clean[sizeof(clean) - 1] = '\0';
    }
    if (S_ISDIR(st.st_mode)) {
        if (!recurse) {
            fprintf(stderr, "AmI x64 Packer: skipping directory '%s' (use -r)\n", fs_path);
            return 0;
        }
        if (item_list_add(list, clean, fs_path, true, (uint32_t)st.st_mode, (uint32_t)st.st_mtime) != 0) return -1;
        DIR *dir = opendir(fs_path);
        if (!dir) return -1;
        struct dirent *de;
        while ((de = readdir(dir)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
            char sub_fs[1024], sub_arc[1024];
            snprintf(sub_fs, sizeof(sub_fs), "%s/%s", fs_path, de->d_name);
            snprintf(sub_arc, sizeof(sub_arc), "%s/%s", clean, de->d_name);
            if (collect_path(list, sub_fs, sub_arc, true) != 0) {
                closedir(dir);
                return -1;
            }
        }
        closedir(dir);
        return 0;
    }
    return item_list_add(list, clean, fs_path, false, (uint32_t)st.st_mode, (uint32_t)st.st_mtime);
}

static int remove_tree(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    if (S_ISDIR(st.st_mode)) {
        DIR *dir = opendir(path);
        if (dir) {
            struct dirent *de;
            while ((de = readdir(dir)) != NULL) {
                if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
                char sub[1024];
                snprintf(sub, sizeof(sub), "%s/%s", path, de->d_name);
                remove_tree(sub);
            }
            closedir(dir);
        }
        return rmdir(path);
    }
    return unlink(path);
}

static int collect_dir_contents(item_list_t *list, const char *root, const char *rel,
                                char **excl, int nexcl) {
    char dir_path[1024];
    if (rel && rel[0]) snprintf(dir_path, sizeof(dir_path), "%s/%s", root, rel);
    else snprintf(dir_path, sizeof(dir_path), "%s", root);
    DIR *dir = opendir(dir_path);
    if (!dir) return -1;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char sub_fs[1400], sub_rel[640];
        snprintf(sub_fs, sizeof(sub_fs), "%s/%s", dir_path, de->d_name);
        if (rel && rel[0]) snprintf(sub_rel, sizeof(sub_rel), "%s/%s", rel, de->d_name);
        else snprintf(sub_rel, sizeof(sub_rel), "%s", de->d_name);

        bool skip = false;
        for (int i = 0; i < nexcl; i++) {
            if (fnmatch(excl[i], sub_rel, 0) == 0 || fnmatch(excl[i], de->d_name, 0) == 0) {
                skip = true;
                break;
            }
        }
        if (skip) continue;

        struct stat st;
        if (stat(sub_fs, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (item_list_add(list, sub_rel, sub_fs, true, (uint32_t)st.st_mode, (uint32_t)st.st_mtime) != 0) {
                closedir(dir); return -1;
            }
            if (collect_dir_contents(list, root, sub_rel, excl, nexcl) != 0) {
                closedir(dir); return -1;
            }
        } else {
            if (item_list_add(list, sub_rel, sub_fs, false, (uint32_t)st.st_mode, (uint32_t)st.st_mtime) != 0) {
                closedir(dir); return -1;
            }
        }
    }
    closedir(dir);
    return 0;
}

/* ==================== Help & info ==================== */

static void print_formats(void) {
    printf("AmI x64 Packer %s supported archive & compression formats:\n", AIXPACKER_VERSION);
    printf("  zip          ZIP (Store, DEFLATE, CRC-32)                 [read/write/list/test/del]\n");
    printf("  7z / 7zip    7-Zip (Copy, Deflate, BCJ, LZMA, LZMA2)      [read/write/list/test/del]\n");
    printf("  lha / lzh    Amiga LHA/LZH (-lh0- Store, -lh5- LZSS+Huff) [read/write/list/test/del]\n");
    printf("  lhz          Amiga LHZ (LHA alias, -lh5- compression)     [read/write/list/test/del]\n");
    printf("  rar          RAR5 (Store read/write; RAR5LZ list/info)    [read/write/list/test/del]\n");
    printf("  tar          POSIX USTAR + GNU LongName                   [read/write/list/test/del]\n");
    printf("  tar.gz/tgz   TAR + gzip                                   [read/write/list/test/del]\n");
    printf("  tar.bz2/tbz2 TAR + bzip2                                  [read/write/list/test/del]\n");
    printf("  tar.xz/txz   TAR + xz/LZMA2                               [read/write/list/test/del]\n");
    printf("  tar.zst/tzst TAR + Zstandard                              [read/write/list/test/del]\n");
    printf("  gz / bz2     gzip / bzip2 single-file streams             [pack/unpack/test]\n");
    printf("  xz / zst     xz / Zstandard single-file streams           [pack/unpack/test]\n");
    printf("  dms          Amiga DMS! disk images (NOCOMP, SIMPLE RLE)  [read/write/list/test/info]\n");
    printf("  pp20 / pp    Amiga PowerPacker PP20 (reverse bitstream)   [pack/unpack/test/info]\n");
    printf("  xpk          Amiga XPKF / PX20 container inspector        [info]\n");
}

static void print_help(aix_tool_t tool) {
    const char *nm = "AiXPacker";
    if (tool == TOOL_LHA) nm = "lha";
    else if (tool == TOOL_LHZ) nm = "lhz";
    else if (tool == TOOL_ZIP) nm = "zip";
    else if (tool == TOOL_UNZIP) nm = "unzip";
    else if (tool == TOOL_7ZIP) nm = "7zip";
    else if (tool == TOOL_RAR) nm = "rar";
    else if (tool == TOOL_UNRAR) nm = "unrar";
    else if (tool == TOOL_DMS) nm = "dms";
    else if (tool == TOOL_PP20) nm = "powerpacker";
    else if (tool == TOOL_XPK) nm = "xpk";

    printf("AmI x64 Packer %s (invoked as '%s') - Universal Amiga & Modern Archiver\n\n", AIXPACKER_VERSION, nm);
    printf("Usage:\n");
    printf("  %s <command> [options] <archive> [files...]\n", nm);
    printf("  zip [-r] [-0..-9] <archive.zip> <files...>\n");
    printf("  unzip [-l|-t|-o|-j|-q] [-d <dir>] <archive.zip>\n");
    printf("  dms READ <in.dms> TO <out.adf> | WRITE <out.dms> FROM <in.adf> | VIEW|TEST <in.dms>\n");
    printf("  powerpacker pack|unpack|info <in> [out]\n\n");
    printf("Commands:\n");
    printf("  a, add, c, create   Create/add files to archive\n");
    printf("  x, extract          Extract archive preserving paths\n");
    printf("  e                   Extract archive flat (no subdirectories)\n");
    printf("  l, list, v          List archive contents\n");
    printf("  t, test             Test archive integrity / CRCs\n");
    printf("  d, delete           Delete matching entries from archive\n");
    printf("  i, info             Inspect archive / container header\n");
    printf("  pack / unpack       Single-file compress/decompress (gz, bz2, xz, zst, pp20)\n\n");
    printf("Options:\n");
    printf("  -t <fmt>, -t<fmt>   Force format (zip, 7z, lha, lhz, rar, tar, tar.gz, tar.xz, dms, pp20...)\n");
    printf("  -o <dir>, -o<dir>   Output directory (or output file for pack/unpack/dms)\n");
    printf("  -d <dir>, -C <dir>  Output directory\n");
    printf("  -m0..-m9, -0..-9    Compression level (0=store, 1..9=fast..best)\n");
    printf("  -mx0..-mx9, -mx=N   7-Zip compression level\n");
    printf("  -lh0-, -lh5-        LHA method (store / LZSS+Huffman)\n");
    printf("  -r                  Recurse subdirectories\n");
    printf("  -j                  Flat extract (junk paths, same as 'e')\n");
    printf("  -y, -f, -o+         Overwrite existing files\n");
    printf("  -v / -q             Verbose / quiet output\n");
    printf("  -k                  Keep input file after pack/unpack\n");
    printf("  -p <pass>           Password option (reserved)\n");
    printf("  --as <tool>         Emulate alias (lha, lhz, zip, unzip, 7zip, rar, unrar, dms, pp20)\n");
    printf("  --formats           List supported formats\n");
    printf("  --version           Print version\n");
    printf("  -h, --help          Show this help\n");
}

/* ==================== Archive dispatch ==================== */

static int encode_items(aix_fmt_t fmt, const aix_item_t *items, int count, const aix_opts_t *opt, aix_buf_t *out) {
    switch (fmt) {
        case FMT_ZIP: return aix_zip_create(items, count, opt, out);
        case FMT_7Z:  return aix_7z_create(items, count, opt, out);
        case FMT_LHA:
        case FMT_LHZ: return aix_lha_create(items, count, opt, out);
        case FMT_RAR: return aix_rar_create(items, count, opt, out);
        case FMT_TAR: return aix_tar_create(items, count, out);
        case FMT_TAR_GZ:
        case FMT_TAR_BZ2:
        case FMT_TAR_XZ:
        case FMT_TAR_ZST: {
            aix_buf_t tar = {0};
            if (aix_tar_create(items, count, &tar) != 0) { aix_buf_free(&tar); return -1; }
            int lvl = opt ? opt->level : 6;
            int rc = -1;
            if (fmt == FMT_TAR_GZ)  rc = aix_gz_compress(tar.data, tar.len, "archive.tar", lvl, out);
            if (fmt == FMT_TAR_BZ2) rc = aix_bz2_compress(tar.data, tar.len, lvl, out);
            if (fmt == FMT_TAR_XZ)  rc = aix_xz_compress(tar.data, tar.len, lvl, out);
            if (fmt == FMT_TAR_ZST) rc = aix_zst_compress(tar.data, tar.len, lvl, out);
            aix_buf_free(&tar);
            return rc;
        }
        default:
            return -1;
    }
}

static int strip_ext(const char *path, char *out, size_t cap) {
    strncpy(out, path, cap - 1);
    out[cap - 1] = '\0';
    char *dot = strrchr(out, '.');
    if (dot && dot != out) { *dot = '\0'; return 0; }
    size_t l = strlen(out);
    if (l + 4 < cap) strcat(out, ".out");
    return 0;
}

static int read_archive(aix_fmt_t fmt, const uint8_t *d, size_t len, const char *arc_path,
                        const char *dest, const aix_opts_t *opt, int *out_n) {
    if (out_n) *out_n = 0;
    switch (fmt) {
        case FMT_ZIP: return aix_zip_read(d, len, dest, opt, out_n);
        case FMT_7Z:  return aix_7z_read(d, len, dest, opt, out_n);
        case FMT_LHA:
        case FMT_LHZ: return aix_lha_read(d, len, dest, opt, out_n);
        case FMT_RAR: return aix_rar_read(d, len, dest, opt, out_n);
        case FMT_TAR: return aix_tar_read(d, len, dest, opt, out_n);
        case FMT_TAR_GZ:
        case FMT_TAR_BZ2:
        case FMT_TAR_XZ:
        case FMT_TAR_ZST: {
            aix_buf_t tar = {0};
            int rc = -1;
            if (fmt == FMT_TAR_GZ)  rc = aix_gz_decompress(d, len, &tar, NULL, 0);
            if (fmt == FMT_TAR_BZ2) rc = aix_bz2_decompress(d, len, &tar);
            if (fmt == FMT_TAR_XZ)  rc = aix_xz_decompress(d, len, &tar);
            if (fmt == FMT_TAR_ZST) rc = aix_zst_decompress(d, len, &tar);
            if (rc == 0) rc = aix_tar_read(tar.data, tar.len, dest, opt, out_n);
            aix_buf_free(&tar);
            return rc;
        }
        case FMT_DMS: {
            char out_adf[1024] = "";
            if (dest) {
                struct stat st;
                if (stat(dest, &st) == 0 && S_ISDIR(st.st_mode)) {
                    char base[512];
                    strip_ext(aix_basename(arc_path), base, sizeof(base));
                    snprintf(out_adf, sizeof(out_adf), "%s/%s.adf", dest, base);
                } else {
                    snprintf(out_adf, sizeof(out_adf), "%s", dest);
                }
            }
            return aix_dms_read(d, len, dest ? out_adf : NULL, opt, out_n);
        }
        case FMT_XPK:
            if (aix_xpk_info(d, len, opt) == 0) { if (out_n) *out_n = 1; return 0; }
            return -1;
        case FMT_PP20:
        case FMT_GZ:
        case FMT_BZ2:
        case FMT_XZ:
        case FMT_ZST: {
            if (opt && (opt->info_only || opt->list_only) && !dest && !opt->test_only) {
                if (fmt == FMT_PP20) return aix_xpk_info(d, len, opt);
                printf("Compressed stream: %s | Packed: %zu B | Name: %s\n",
                       aix_fmt_name(fmt), len, aix_basename(arc_path));
                if (out_n) *out_n = 1;
                return 0;
            }
            aix_buf_t dec = {0};
            char embedded[256] = "";
            int rc = -1;
            if (fmt == FMT_PP20) rc = aix_pp20_decompress(d, len, &dec);
            if (fmt == FMT_GZ)   rc = aix_gz_decompress(d, len, &dec, embedded, sizeof(embedded));
            if (fmt == FMT_BZ2)  rc = aix_bz2_decompress(d, len, &dec);
            if (fmt == FMT_XZ)   rc = aix_xz_decompress(d, len, &dec);
            if (fmt == FMT_ZST)  rc = aix_zst_decompress(d, len, &dec);
            if (rc != 0) { aix_buf_free(&dec); return -1; }
            if (opt && opt->test_only) {
                if (!opt->quiet) printf("  [OK] %s (%zu -> %zu B)\n", aix_basename(arc_path), len, dec.len);
                aix_buf_free(&dec);
                if (out_n) *out_n = 1;
                return 0;
            }
            if (dest) {
                char out_path[1024];
                struct stat st;
                if (stat(dest, &st) == 0 && S_ISDIR(st.st_mode)) {
                    char base[512];
                    if (embedded[0]) strncpy(base, aix_basename(embedded), sizeof(base) - 1);
                    else strip_ext(aix_basename(arc_path), base, sizeof(base));
                    base[sizeof(base) - 1] = '\0';
                    snprintf(out_path, sizeof(out_path), "%s/%s", dest, base);
                } else {
                    snprintf(out_path, sizeof(out_path), "%s", dest);
                }
                rc = aix_write_file(out_path, dec.data, dec.len, opt ? opt->overwrite : true);
                if (rc == 0 && !opt->quiet) printf("%s: unpacked %zu -> %zu B -> '%s'\n", aix_fmt_name(fmt), len, dec.len, out_path);
                if (rc == 0 && out_n) *out_n = 1;
            }
            aix_buf_free(&dec);
            return rc;
        }
        default:
            fprintf(stderr, "AmI x64 Packer: unsupported or unrecognized format for '%s'\n", arc_path);
            return -1;
    }
}

static int parse_command_word(const char *s, aix_tool_t tool) {
    if (!s || !*s) return CMD_NONE;
    if (aix_strcasecmp(s, "a") == 0 || aix_strcasecmp(s, "add") == 0 ||
        aix_strcasecmp(s, "c") == 0 || aix_strcasecmp(s, "create") == 0 ||
        aix_strcasecmp(s, "u") == 0 || aix_strcasecmp(s, "update") == 0) return CMD_ADD;
    if (aix_strcasecmp(s, "x") == 0 || aix_strcasecmp(s, "extract") == 0) return CMD_EXTRACT;
    if (aix_strcasecmp(s, "e") == 0) return CMD_EXTRACT_FLAT;
    if (aix_strcasecmp(s, "l") == 0 || aix_strcasecmp(s, "ls") == 0 ||
        aix_strcasecmp(s, "list") == 0 || aix_strcasecmp(s, "v") == 0 ||
        aix_strcasecmp(s, "view") == 0 || aix_strcasecmp(s, "verbose") == 0) return CMD_LIST;
    if (aix_strcasecmp(s, "t") == 0 || aix_strcasecmp(s, "test") == 0) return CMD_TEST;
    if (aix_strcasecmp(s, "d") == 0 || aix_strcasecmp(s, "del") == 0 || aix_strcasecmp(s, "delete") == 0) return CMD_DELETE;
    if (aix_strcasecmp(s, "i") == 0 || aix_strcasecmp(s, "info") == 0) return CMD_INFO;
    if (aix_strcasecmp(s, "pack") == 0 || aix_strcasecmp(s, "compress") == 0) return CMD_PACK;
    if (aix_strcasecmp(s, "unpack") == 0 || aix_strcasecmp(s, "decompress") == 0 || aix_strcasecmp(s, "decrunch") == 0) return CMD_UNPACK;
    if (tool == TOOL_DMS) {
        if (aix_strcasecmp(s, "READ") == 0)  return CMD_EXTRACT;
        if (aix_strcasecmp(s, "WRITE") == 0) return CMD_ADD;
    }
    return CMD_NONE;
}

int main(int argc, char **argv) {
    if (argc < 1) return 1;
    aix_tool_t tool = tool_from_name(argv[0]);
    aix_opts_t opt;
    memset(&opt, 0, sizeof(opt));
    opt.level = 6;
    opt.overwrite = true; /* convenient CLI default; explicit -n disables */

    aix_cmd_t cmd = CMD_NONE;
    aix_fmt_t forced_fmt = FMT_UNKNOWN;
    const char *dest_arg = NULL;
    const char *pos_args[512];
    int npos = 0;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--") == 0) {
            while (++i < argc && npos < 512) pos_args[npos++] = argv[i];
            break;
        }
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0 || strcmp(a, "-?") == 0) {
            cmd = CMD_HELP; break;
        }
        if (strcmp(a, "--version") == 0 || strcmp(a, "-V") == 0) {
            cmd = CMD_VERSION; break;
        }
        if (strcmp(a, "--formats") == 0) {
            cmd = CMD_FORMATS; break;
        }
        if (strcmp(a, "--as") == 0 && i + 1 < argc) {
            tool = tool_from_name(argv[++i]);
            continue;
        }
        if (aix_strcasecmp(a, "-lh0-") == 0) { opt.level = 0; forced_fmt = FMT_LHA; continue; }
        if (aix_strcasecmp(a, "-lh5-") == 0) { if (opt.level == 0) opt.level = 5; forced_fmt = FMT_LHA; continue; }
        if (strncmp(a, "-mx=", 4) == 0) { opt.level = atoi(a + 4); continue; }
        if (strncmp(a, "-mx", 3) == 0 && isdigit((unsigned char)a[3])) { opt.level = atoi(a + 3); continue; }
        if (strncmp(a, "-m", 2) == 0 && isdigit((unsigned char)a[2])) { opt.level = atoi(a + 2); continue; }
        if (a[0] == '-' && isdigit((unsigned char)a[1]) && a[2] == '\0') { opt.level = a[1] - '0'; continue; }
        if (strcmp(a, "-t") == 0 && i + 1 < argc) {
            const char *nx = argv[i + 1];
            aix_fmt_t f = aix_fmt_from_str(nx);
            if (f != FMT_UNKNOWN) { forced_fmt = f; i++; }
            else { cmd = CMD_TEST; }
            continue;
        }
        if (strncmp(a, "-t", 2) == 0 && a[2] != '\0') {
            aix_fmt_t f = aix_fmt_from_str(a + 2);
            if (f != FMT_UNKNOWN) { forced_fmt = f; continue; }
        }
        if ((strcmp(a, "-o") == 0 || strcmp(a, "-d") == 0 || strcmp(a, "-C") == 0) && i + 1 < argc) {
            if (strcmp(a, "-o") == 0 && (tool == TOOL_UNZIP)) { opt.overwrite = true; continue; }
            dest_arg = argv[++i];
            continue;
        }
        if (strcmp(a, "-o+") == 0 || strcmp(a, "-y") == 0 || strcmp(a, "-f") == 0) { opt.overwrite = true; continue; }
        if (strcmp(a, "-n") == 0) { opt.overwrite = false; continue; }
        if (strncmp(a, "-o", 2) == 0 && a[2] != '\0') { dest_arg = a + 2; continue; }
        if (strncmp(a, "xw=", 3) == 0) { dest_arg = a + 3; cmd = CMD_EXTRACT; continue; }
        if (strcmp(a, "-p") == 0 && i + 1 < argc) { opt.password = argv[++i]; continue; }
        if (strncmp(a, "-p", 2) == 0 && a[2] != '\0') { opt.password = a + 2; continue; }
        if (strcmp(a, "-r") == 0 || strcmp(a, "-R") == 0) { opt.recurse = true; continue; }
        if (strcmp(a, "-j") == 0) { opt.flat = true; continue; }
        if (strcmp(a, "-v") == 0) { opt.verbose = true; if (tool == TOOL_UNZIP && cmd == CMD_NONE) cmd = CMD_LIST; continue; }
        if (strcmp(a, "-q") == 0) { opt.quiet = true; continue; }
        if (strcmp(a, "-k") == 0) { opt.keep_input = true; continue; }
        if (strcmp(a, "-l") == 0) { cmd = CMD_LIST; continue; }
        if (strcmp(a, "-x") == 0) { cmd = CMD_EXTRACT; continue; }
        if (strcmp(a, "-T") == 0) { cmd = CMD_TEST; continue; }
        if (strcmp(a, "-d") == 0 && tool == TOOL_ZIP) { cmd = CMD_DELETE; continue; }
        if (a[0] == '-' && a[1] != '\0') {
            /* Handle combined short flags like -rv, -ry, -rq */
            bool all_ok = true;
            for (const char *q = a + 1; *q; q++) {
                if (*q == 'r' || *q == 'R') opt.recurse = true;
                else if (*q == 'y' || *q == 'f') opt.overwrite = true;
                else if (*q == 'n') opt.overwrite = false;
                else if (*q == 'v') opt.verbose = true;
                else if (*q == 'q') opt.quiet = true;
                else if (*q == 'k') opt.keep_input = true;
                else if (*q == 'j') opt.flat = true;
                else { all_ok = false; break; }
            }
            if (all_ok) continue;
        }
        if (tool == TOOL_DMS && (aix_strcasecmp(a, "TO") == 0 || aix_strcasecmp(a, "FROM") == 0)) continue;
        if (npos < 512) pos_args[npos++] = a;
    }

    if (cmd == CMD_HELP || (cmd == CMD_NONE && npos == 0)) {
        print_help(tool);
        return (cmd == CMD_HELP) ? 0 : 1;
    }
    if (cmd == CMD_VERSION) {
        printf("AmI x64 Packer %s (AmI x64 68k Archiver: zip/7z/lha/lhz/rar/tar/gz/bz2/xz/zst/dms/pp20/xpk)\n", AIXPACKER_VERSION);
        return 0;
    }
    if (cmd == CMD_FORMATS) {
        print_formats();
        return 0;
    }

    int arg_start = 0;
    if (cmd == CMD_NONE && npos > 0) {
        aix_cmd_t parsed = (aix_cmd_t)parse_command_word(pos_args[0], tool);
        if (parsed != CMD_NONE && npos >= 2) {
            cmd = parsed;
            arg_start = 1;
            if (cmd == CMD_LIST) opt.verbose = true;
            if (cmd == CMD_EXTRACT_FLAT) opt.flat = true;
        } else {
            /* Default command per personality */
            if (tool == TOOL_ZIP || tool == TOOL_LHA || tool == TOOL_LHZ || tool == TOOL_7ZIP || tool == TOOL_RAR) cmd = CMD_ADD;
            else if (tool == TOOL_UNZIP || tool == TOOL_UNRAR) cmd = CMD_EXTRACT;
            else if (tool == TOOL_XPK) cmd = CMD_INFO;
            else if (tool == TOOL_PP20) {
                char probe_p[1024];
                map_amiga_path(pos_args[0], probe_p, sizeof(probe_p));
                size_t pl = 0;
                uint8_t *pd = aix_read_file(probe_p, &pl);
                if (pd && pl >= 4 && memcmp(pd, "PP20", 4) == 0) cmd = CMD_UNPACK;
                else cmd = CMD_PACK;
                free(pd);
            } else {
                cmd = CMD_LIST;
            }
        }
    }

    if (arg_start >= npos) {
        fprintf(stderr, "AmI x64 Packer: missing archive/input path\n");
        return 1;
    }

    char arc_path[1024];
    map_amiga_path(pos_args[arg_start], arc_path, sizeof(arc_path));
    int n_rest = npos - arg_start - 1;
    const char **rest = &pos_args[arg_start + 1];

    /* Special: single-file pack / unpack */
    if (cmd == CMD_PACK || (cmd == CMD_ADD && tool == TOOL_PP20)) {
        size_t ilen = 0;
        uint8_t *in = aix_read_file(arc_path, &ilen);
        if (!in) { fprintf(stderr, "AmI x64 Packer: cannot read '%s'\n", arc_path); return 1; }
        char out_path[1040];
        if (dest_arg) map_amiga_path(dest_arg, out_path, sizeof(out_path));
        else if (n_rest >= 1) map_amiga_path(rest[0], out_path, sizeof(out_path));
        else {
            aix_fmt_t df = (forced_fmt != FMT_UNKNOWN) ? forced_fmt : ((tool == TOOL_PP20) ? FMT_PP20 : FMT_GZ);
            const char *ext = (df == FMT_PP20) ? ".pp" : ((df == FMT_BZ2) ? ".bz2" : ((df == FMT_XZ) ? ".xz" : ((df == FMT_ZST) ? ".zst" : ".gz")));
            snprintf(out_path, sizeof(out_path), "%s%s", arc_path, ext);
        }
        aix_fmt_t fmt = (forced_fmt != FMT_UNKNOWN) ? forced_fmt : aix_detect_fmt_mem(NULL, 0, out_path);
        if (fmt == FMT_UNKNOWN) fmt = default_fmt_for_tool(tool);
        aix_buf_t out = {0};
        int rc = -1;
        if (fmt == FMT_PP20) rc = aix_pp20_compress(in, ilen, opt.level, &out);
        else if (fmt == FMT_GZ)  rc = aix_gz_compress(in, ilen, aix_basename(arc_path), opt.level, &out);
        else if (fmt == FMT_BZ2) rc = aix_bz2_compress(in, ilen, opt.level, &out);
        else if (fmt == FMT_XZ)  rc = aix_xz_compress(in, ilen, opt.level, &out);
        else if (fmt == FMT_ZST) rc = aix_zst_compress(in, ilen, opt.level, &out);
        else if (fmt == FMT_DMS) rc = aix_dms_create(in, ilen, aix_basename(arc_path), &opt, &out);
        free(in);
        if (rc != 0 || aix_write_file(out_path, out.data, out.len, opt.overwrite) != 0) {
            aix_buf_free(&out);
            fprintf(stderr, "AmI x64 Packer: pack failed (%s)\n", aix_fmt_name(fmt));
            return 1;
        }
        if (!opt.quiet) printf("%s: packed %zu -> %zu B -> '%s'\n", aix_fmt_name(fmt), ilen, out.len, out_path);
        aix_buf_free(&out);
        return 0;
    }

    if (cmd == CMD_UNPACK) {
        size_t ilen = 0;
        uint8_t *in = aix_read_file(arc_path, &ilen);
        if (!in) { fprintf(stderr, "AmI x64 Packer: cannot read '%s'\n", arc_path); return 1; }
        aix_fmt_t fmt = (forced_fmt != FMT_UNKNOWN) ? forced_fmt : aix_detect_fmt_mem(in, ilen, arc_path);
        char out_path[1024];
        if (dest_arg) map_amiga_path(dest_arg, out_path, sizeof(out_path));
        else if (n_rest >= 1) map_amiga_path(rest[0], out_path, sizeof(out_path));
        else strip_ext(arc_path, out_path, sizeof(out_path));
        int count = 0;
        int rc = read_archive(fmt, in, ilen, arc_path, out_path, &opt, &count);
        free(in);
        return (rc == 0) ? 0 : 1;
    }

    /* Archive CREATE / ADD */
    if (cmd == CMD_ADD) {
        aix_fmt_t fmt = (forced_fmt != FMT_UNKNOWN) ? forced_fmt : aix_detect_fmt_mem(NULL, 0, arc_path);
        if (fmt == FMT_UNKNOWN) fmt = default_fmt_for_tool(tool);
        if (n_rest < 1) {
            fprintf(stderr, "AmI x64 Packer: no input files specified for '%s'\n", arc_path);
            return 1;
        }
        if (fmt == FMT_DMS) {
            char in_adf[1024];
            map_amiga_path(rest[0], in_adf, sizeof(in_adf));
            size_t alen = 0;
            uint8_t *adf = aix_read_file(in_adf, &alen);
            if (!adf) { fprintf(stderr, "AmI x64 Packer: cannot read '%s'\n", in_adf); return 1; }
            aix_buf_t out = {0};
            int rc = aix_dms_create(adf, alen, aix_basename(in_adf), &opt, &out);
            free(adf);
            if (rc != 0 || aix_write_file(arc_path, out.data, out.len, opt.overwrite) != 0) {
                aix_buf_free(&out);
                return 1;
            }
            if (!opt.quiet) printf("DMS: packed %zu -> %zu B -> '%s'\n", alen, out.len, arc_path);
            aix_buf_free(&out);
            return 0;
        }
        if (fmt == FMT_GZ || fmt == FMT_BZ2 || fmt == FMT_XZ || fmt == FMT_ZST || fmt == FMT_PP20) {
            char in_p[1024];
            map_amiga_path(rest[0], in_p, sizeof(in_p));
            size_t ilen = 0;
            uint8_t *in = aix_read_file(in_p, &ilen);
            if (!in) { fprintf(stderr, "AmI x64 Packer: cannot read '%s'\n", in_p); return 1; }
            aix_buf_t out = {0};
            int rc = -1;
            if (fmt == FMT_PP20) rc = aix_pp20_compress(in, ilen, opt.level, &out);
            else if (fmt == FMT_GZ)  rc = aix_gz_compress(in, ilen, aix_basename(in_p), opt.level, &out);
            else if (fmt == FMT_BZ2) rc = aix_bz2_compress(in, ilen, opt.level, &out);
            else if (fmt == FMT_XZ)  rc = aix_xz_compress(in, ilen, opt.level, &out);
            else if (fmt == FMT_ZST) rc = aix_zst_compress(in, ilen, opt.level, &out);
            free(in);
            if (rc != 0 || aix_write_file(arc_path, out.data, out.len, opt.overwrite) != 0) {
                aix_buf_free(&out);
                return 1;
            }
            if (!opt.quiet) printf("%s: packed %zu -> %zu B -> '%s'\n", aix_fmt_name(fmt), ilen, out.len, arc_path);
            aix_buf_free(&out);
            return 0;
        }

        item_list_t list = {0};
        for (int i = 0; i < n_rest; i++) {
            char fp[1024];
            map_amiga_path(rest[i], fp, sizeof(fp));
            const char *arc_nm = fp;
            /* Use clean relative name when not absolute or strip leading ./ */
            while (arc_nm[0] == '.' && arc_nm[1] == '/') arc_nm += 2;
            if (arc_nm[0] == '/') arc_nm = aix_basename(arc_nm);
            if (collect_path(&list, fp, arc_nm, opt.recurse) != 0) {
                item_list_free(&list);
                return 1;
            }
        }
        if (list.count == 0) {
            fprintf(stderr, "AmI x64 Packer: no files collected\n");
            item_list_free(&list);
            return 1;
        }
        aix_buf_t out = {0};
        int rc = encode_items(fmt, list.items, list.count, &opt, &out);
        if (rc != 0 || aix_write_file(arc_path, out.data, out.len, opt.overwrite) != 0) {
            aix_buf_free(&out);
            item_list_free(&list);
            fprintf(stderr, "AmI x64 Packer: failed to create %s archive '%s'\n", aix_fmt_name(fmt), arc_path);
            return 1;
        }
        if (!opt.quiet) {
            printf("AmI x64 Packer: created '%s' (%s, %d entries, %zu B)\n",
                   arc_path, aix_fmt_name(fmt), list.count, out.len);
        }
        aix_buf_free(&out);
        item_list_free(&list);
        return 0;
    }

    /* Archive READ operations: LIST / TEST / INFO / EXTRACT / DELETE */
    size_t alen = 0;
    uint8_t *adata = aix_read_file(arc_path, &alen);
    if (!adata) {
        fprintf(stderr, "AmI x64 Packer: cannot open '%s': %s\n", arc_path, strerror(errno));
        return 1;
    }
    aix_fmt_t fmt = (forced_fmt != FMT_UNKNOWN) ? forced_fmt : aix_detect_fmt_mem(adata, alen, arc_path);
    if (fmt == FMT_UNKNOWN) fmt = default_fmt_for_tool(tool);

    if (cmd == CMD_DELETE) {
        if (n_rest < 1) {
            fprintf(stderr, "AmI x64 Packer: specify pattern(s) to delete\n");
            free(adata);
            return 1;
        }
        char tmpl[] = "/tmp/.aixp_del_XXXXXX";
        char *tdir = mkdtemp(tmpl);
        if (!tdir) {
            fprintf(stderr, "AmI x64 Packer: mkdtemp failed: %s\n", strerror(errno));
            free(adata);
            return 1;
        }
        aix_opts_t eopt = opt;
        eopt.overwrite = true;
        eopt.quiet = true;
        eopt.flat = false;
        int n_ext = 0;
        if (read_archive(fmt, adata, alen, arc_path, tdir, &eopt, &n_ext) != 0) {
            remove_tree(tdir);
            free(adata);
            return 1;
        }
        free(adata);
        char mapped[1024];
        char *pats[64];
        int np = n_rest < 64 ? n_rest : 64;
        for (int i = 0; i < np; i++) {
            map_amiga_path(rest[i], mapped, sizeof(mapped));
            pats[i] = strdup(mapped);
        }
        item_list_t list = {0};
        int rc = collect_dir_contents(&list, tdir, "", pats, np);
        for (int i = 0; i < np; i++) free(pats[i]);
        remove_tree(tdir);
        if (rc != 0) { item_list_free(&list); return 1; }
        aix_buf_t out = {0};
        rc = encode_items(fmt, list.items, list.count, &opt, &out);
        if (rc == 0) rc = aix_write_file(arc_path, out.data, out.len, true);
        if (rc == 0 && !opt.quiet) {
            printf("AmI x64 Packer: updated '%s' (%s, %d entries remaining, %zu B)\n",
                   arc_path, aix_fmt_name(fmt), list.count, out.len);
        }
        aix_buf_free(&out);
        item_list_free(&list);
        return (rc == 0) ? 0 : 1;
    }

    char dest_buf[1024] = "";
    const char *dest = NULL;
    if (cmd == CMD_EXTRACT || cmd == CMD_EXTRACT_FLAT) {
        if (dest_arg) map_amiga_path(dest_arg, dest_buf, sizeof(dest_buf));
        else if (n_rest >= 1) map_amiga_path(rest[0], dest_buf, sizeof(dest_buf));
        else strcpy(dest_buf, ".");
        dest = dest_buf;
        if (fmt != FMT_DMS && fmt != FMT_PP20 && fmt != FMT_GZ && fmt != FMT_BZ2 && fmt != FMT_XZ && fmt != FMT_ZST) {
            if (aix_mkdir_p(dest) != 0) {
                fprintf(stderr, "AmI x64 Packer: cannot create destination '%s'\n", dest);
                free(adata);
                return 1;
            }
        }
    } else if (cmd == CMD_LIST) {
        opt.list_only = true;
    } else if (cmd == CMD_TEST) {
        opt.test_only = true;
    } else if (cmd == CMD_INFO) {
        opt.info_only = true;
        opt.list_only = true;
        if (!opt.quiet) printf("File: %s | Format: %s | Size: %zu B\n", arc_path, aix_fmt_name(fmt), alen);
    }

    int count = 0;
    int rc = read_archive(fmt, adata, alen, arc_path, dest, &opt, &count);
    free(adata);
    if (rc != 0) {
        fprintf(stderr, "AmI x64 Packer: operation failed on '%s' (%s)\n", arc_path, aix_fmt_name(fmt));
        return 1;
    }
    if (!opt.quiet) {
        if (cmd == CMD_EXTRACT || cmd == CMD_EXTRACT_FLAT) {
            printf("AmI x64 Packer: extracted %d item(s) from '%s' -> '%s'\n", count, arc_path, dest);
        } else if (cmd == CMD_TEST) {
            printf("AmI x64 Packer: tested %d item(s) OK in '%s'\n", count, arc_path);
        }
    }
    return 0;
}
