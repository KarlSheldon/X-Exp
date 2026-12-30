/*
 * AmiWork - GitHub checkout, safe ZIP extractor, source editor & build runner
 * Clean-room POSIX/m68k adaptation incorporating AmiWork's github.c, editor.c,
 * and archive_safe_name() logic from AmigaWork.
 */
#include "archive.h"
#include "build.h"
#include "editor.h"
#include "github.h"

#include <ctype.h>
#include <errno.h>
#include <malloc.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <zlib.h>
#include <curl/curl.h>

#define AMIWORK_VERSION "1.0.0"
#define AMIWORK_SAFE_MAX_EXPANDED (64ULL * 1024ULL * 1024ULL)

static int amiwork_error(char *error, size_t size, const char *message, const char *name)
{
    if (error && size)
        snprintf(error, size, "%s%s%s", message, name ? " " : "", name ? name : "");
    return 0;
}

static void translate_amiga_path(const char *src, char *dst, size_t cap)
{
    static const struct {
        const char *pfx;
        const char *repl;
    } map[] = {
        { "SYS:", "/sys" },
        { "RAM:", "/ram" },
        { "T:", "/tmp" },
        { "GDRIVE:", "/mnt/gdrive" },
        { "DH0:", "/sys" },
    };
    if (!src || !dst || cap == 0) return;
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i) {
        size_t plen = strlen(map[i].pfx);
        if (strncasecmp(src, map[i].pfx, plen) == 0) {
            const char *rest = src + plen;
            while (*rest == '/') rest++;
            if (*rest) snprintf(dst, cap, "%s/%s", map[i].repl, rest);
            else snprintf(dst, cap, "%s", map[i].repl);
            return;
        }
    }
    snprintf(dst, cap, "%s", src);
}

int archive_safe_name(const char *name)
{
    const char *component;
    size_t length;
    size_t i;

    if (!name || !*name || *name == '/' || *name == '\\')
        return 0;
    length = strlen(name);
    for (i = 0; i < length; ++i) {
        unsigned char ch = (unsigned char)name[i];
        if (ch < 32 || ch == 127 || ch == ':')
            return 0;
    }
    if (name[length - 1U] == '/' || name[length - 1U] == '\\') {
        if (length < 2U || name[length - 2U] == '/' || name[length - 2U] == '\\')
            return 0;
        --length;
    }
    component = name;
    for (i = 0; i <= length; ++i) {
        unsigned char ch = (unsigned char)name[i];
        if (i == length || ch == '/' || ch == '\\') {
            size_t component_length = (size_t)(name + i - component);
            if (!component_length)
                return 0;
            if ((component_length == 1 && component[0] == '.') ||
                (component_length == 2 && component[0] == '.' && component[1] == '.'))
                return 0;
            component = name + i + 1U;
        }
    }
    return 1;
}

static int make_dir_ok(const char *path)
{
    if (mkdir(path, 0755) == 0) return 1;
    if (errno == EEXIST) {
        struct stat st;
        return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
    }
    return 0;
}

static int mkdir_p(const char *path)
{
    char tmp[2048];
    size_t len;
    if (!path || !*path) return 0;
    if (snprintf(tmp, sizeof(tmp), "%s", path) >= (int)sizeof(tmp)) return 0;
    len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') tmp[--len] = '\0';
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            if (!make_dir_ok(tmp)) return 0;
            *p = '/';
        }
    }
    return make_dir_ok(tmp);
}

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int extract_entry_data(FILE *fp, uint16_t method, uint32_t comp_size,
                              uint32_t uncomp_size, uint32_t expected_crc,
                              const char *out_path, unsigned long long *total_expanded,
                              char *error, size_t error_size)
{
    FILE *out = fopen(out_path, "wb");
    if (!out) return amiwork_error(error, error_size, "Cannot create", out_path);

    uLong calc_crc = crc32(0L, Z_NULL, 0);
    unsigned long long written = 0;
    int ok = 0;

    if (method == 0) {
        uint8_t buf[16384];
        uint32_t rem = comp_size;
        while (rem > 0) {
            size_t chunk = rem > sizeof(buf) ? sizeof(buf) : rem;
            if (fread(buf, 1, chunk, fp) != chunk) {
                amiwork_error(error, error_size, "Truncated STORE entry:", out_path);
                goto done;
            }
            *total_expanded += chunk;
            written += chunk;
            if (*total_expanded > AMIWORK_SAFE_MAX_EXPANDED || written > AMIWORK_SAFE_MAX_EXPANDED) {
                amiwork_error(error, error_size, "ZIP exceeds 64 MiB limit:", out_path);
                goto done;
            }
            if (fwrite(buf, 1, chunk, out) != chunk) {
                amiwork_error(error, error_size, "Write failed:", out_path);
                goto done;
            }
            calc_crc = crc32(calc_crc, buf, (uInt)chunk);
            rem -= (uint32_t)chunk;
        }
        ok = (written == uncomp_size);
    } else if (method == 8) {
        uint8_t inbuf[16384];
        uint8_t outbuf[16384];
        z_stream strm;
        memset(&strm, 0, sizeof(strm));
        if (inflateInit2(&strm, -MAX_WBITS) != Z_OK) {
            amiwork_error(error, error_size, "zlib init failed:", out_path);
            goto done;
        }
        uint32_t rem = comp_size;
        int zret = Z_OK;
        while (zret != Z_STREAM_END) {
            if (strm.avail_in == 0 && rem > 0) {
                size_t chunk = rem > sizeof(inbuf) ? sizeof(inbuf) : rem;
                if (fread(inbuf, 1, chunk, fp) != chunk) {
                    inflateEnd(&strm);
                    amiwork_error(error, error_size, "Truncated DEFLATE entry:", out_path);
                    goto done;
                }
                strm.next_in = inbuf;
                strm.avail_in = (uInt)chunk;
                rem -= (uint32_t)chunk;
            }
            strm.next_out = outbuf;
            strm.avail_out = sizeof(outbuf);
            zret = inflate(&strm, Z_NO_FLUSH);
            size_t have = sizeof(outbuf) - strm.avail_out;
            if (have > 0) {
                *total_expanded += have;
                written += have;
                if (*total_expanded > AMIWORK_SAFE_MAX_EXPANDED || written > AMIWORK_SAFE_MAX_EXPANDED) {
                    inflateEnd(&strm);
                    amiwork_error(error, error_size, "ZIP exceeds 64 MiB limit:", out_path);
                    goto done;
                }
                if (fwrite(outbuf, 1, have, out) != have) {
                    inflateEnd(&strm);
                    amiwork_error(error, error_size, "Write failed:", out_path);
                    goto done;
                }
                calc_crc = crc32(calc_crc, outbuf, (uInt)have);
            }
            if (zret != Z_OK && zret != Z_STREAM_END) {
                inflateEnd(&strm);
                amiwork_error(error, error_size, "DEFLATE error:", out_path);
                goto done;
            }
            if (strm.avail_in == 0 && rem == 0 && zret != Z_STREAM_END) {
                inflateEnd(&strm);
                amiwork_error(error, error_size, "Incomplete DEFLATE stream:", out_path);
                goto done;
            }
        }
        inflateEnd(&strm);
        ok = (written == uncomp_size);
    } else {
        amiwork_error(error, error_size, "Unsupported ZIP method:", out_path);
        goto done;
    }

    if (!ok) {
        amiwork_error(error, error_size, "Size mismatch:", out_path);
    } else if ((uint32_t)calc_crc != expected_crc) {
        amiwork_error(error, error_size, "CRC mismatch:", out_path);
        ok = 0;
    }

done:
    if (fclose(out) != 0) ok = 0;
    if (!ok) unlink(out_path);
    return ok;
}

int archive_extract(const char *zip_path, const char *destination,
                    ArchiveResult *result, char *error, size_t error_size)
{
    char zpath[1024], dpath[1024];
    FILE *fp = NULL;
    long file_size;
    uint8_t *tail = NULL;
    size_t tail_len;
    long eocd_pos = -1;
    uint16_t entry_count;
    uint32_t cd_size, cd_offset;
    uint8_t *cd = NULL;
    unsigned long long expanded = 0;
    int ok = 0;

    if (result) memset(result, 0, sizeof(*result));
    if (!zip_path || !destination || !*destination)
        return amiwork_error(error, error_size, "Invalid archive destination", NULL);
    translate_amiga_path(zip_path, zpath, sizeof(zpath));
    translate_amiga_path(destination, dpath, sizeof(dpath));

    fp = fopen(zpath, "rb");
    if (!fp) return amiwork_error(error, error_size, "Cannot open ZIP", zpath);
    if (fseek(fp, 0, SEEK_END) != 0 || (file_size = ftell(fp)) < 22) {
        amiwork_error(error, error_size, "Invalid ZIP file", zpath);
        goto done;
    }
    tail_len = file_size > 65557L ? 65557U : (size_t)file_size;
    tail = (uint8_t *)malloc(tail_len);
    if (!tail || fseek(fp, file_size - (long)tail_len, SEEK_SET) != 0 ||
        fread(tail, 1, tail_len, fp) != tail_len) {
        amiwork_error(error, error_size, "Cannot read ZIP trailer", zpath);
        goto done;
    }
    for (long i = (long)tail_len - 22; i >= 0; --i) {
        if (tail[i] == 0x50 && tail[i + 1] == 0x4b &&
            tail[i + 2] == 0x05 && tail[i + 3] == 0x06) {
            eocd_pos = i;
            break;
        }
    }
    if (eocd_pos < 0) {
        amiwork_error(error, error_size, "Missing ZIP EOCD", zpath);
        goto done;
    }
    entry_count = rd16(tail + eocd_pos + 10);
    cd_size = rd32(tail + eocd_pos + 12);
    cd_offset = rd32(tail + eocd_pos + 16);
    if (entry_count > ARCHIVE_MAX_ENTRIES) {
        amiwork_error(error, error_size, "ZIP contains too many entries", NULL);
        goto done;
    }
    if ((long)cd_offset + (long)cd_size > file_size || cd_size > 16U * 1024U * 1024U) {
        amiwork_error(error, error_size, "Invalid ZIP central directory", zpath);
        goto done;
    }
    cd = (uint8_t *)malloc(cd_size ? cd_size : 1);
    if (!cd || fseek(fp, (long)cd_offset, SEEK_SET) != 0 ||
        (cd_size && fread(cd, 1, cd_size, fp) != cd_size)) {
        amiwork_error(error, error_size, "Cannot read ZIP central directory", zpath);
        goto done;
    }
    if (!mkdir_p(dpath)) {
        amiwork_error(error, error_size, "Cannot create destination", dpath);
        goto done;
    }

    size_t off = 0;
    for (uint16_t e = 0; e < entry_count; ++e) {
        if (off + 46 > cd_size ||
            cd[off] != 0x50 || cd[off + 1] != 0x4b ||
            cd[off + 2] != 0x01 || cd[off + 3] != 0x02) {
            amiwork_error(error, error_size, "Corrupt ZIP central entry", NULL);
            goto done;
        }
        uint16_t method = rd16(cd + off + 10);
        uint32_t crc = rd32(cd + off + 16);
        uint32_t comp = rd32(cd + off + 20);
        uint32_t uncomp = rd32(cd + off + 24);
        uint16_t name_len = rd16(cd + off + 28);
        uint16_t extra_len = rd16(cd + off + 30);
        uint16_t comm_len = rd16(cd + off + 32);
        uint32_t lfh_off = rd32(cd + off + 42);
        if (off + 46 + name_len + extra_len + comm_len > cd_size || name_len >= 1024) {
            amiwork_error(error, error_size, "Invalid ZIP entry metadata", NULL);
            goto done;
        }
        char raw_name[1024], name[1024], out_path[2048];
        memcpy(raw_name, cd + off + 46, name_len);
        raw_name[name_len] = '\0';
        off += 46U + name_len + extra_len + comm_len;

        if (!archive_safe_name(raw_name)) {
            amiwork_error(error, error_size, "Unsafe ZIP entry:", raw_name);
            goto done;
        }
        for (uint16_t i = 0; i <= name_len; ++i)
            name[i] = (raw_name[i] == '\\') ? '/' : raw_name[i];
        int is_dir = (name_len > 0 && name[name_len - 1] == '/');

        if (result && !result->root[0]) {
            const char *slash = strchr(name, '/');
            size_t rlen = slash ? (size_t)(slash - name) : strlen(name);
            if (rlen >= sizeof(result->root)) rlen = sizeof(result->root) - 1;
            memcpy(result->root, name, rlen);
            result->root[rlen] = '\0';
        }
        if (snprintf(out_path, sizeof(out_path), "%s/%s", dpath, name) >= (int)sizeof(out_path)) {
            amiwork_error(error, error_size, "Output path too long", name);
            goto done;
        }
        if (is_dir) {
            if (!mkdir_p(out_path)) {
                amiwork_error(error, error_size, "Cannot create directory", out_path);
                goto done;
            }
            continue;
        }
        if (uncomp > AMIWORK_SAFE_MAX_EXPANDED || expanded + uncomp > AMIWORK_SAFE_MAX_EXPANDED) {
            amiwork_error(error, error_size, "ZIP exceeds 64 MiB limit:", name);
            goto done;
        }
        char parent[2048];
        snprintf(parent, sizeof(parent), "%s", out_path);
        char *last = strrchr(parent, '/');
        if (last) {
            *last = '\0';
            if (!mkdir_p(parent)) {
                amiwork_error(error, error_size, "Cannot create parent dir", parent);
                goto done;
            }
        }
        uint8_t lfh[30];
        if (fseek(fp, (long)lfh_off, SEEK_SET) != 0 || fread(lfh, 1, 30, fp) != 30 ||
            lfh[0] != 0x50 || lfh[1] != 0x4b || lfh[2] != 0x03 || lfh[3] != 0x04) {
            amiwork_error(error, error_size, "Invalid local file header:", name);
            goto done;
        }
        uint16_t l_name = rd16(lfh + 26);
        uint16_t l_extra = rd16(lfh + 28);
        if (fseek(fp, (long)lfh_off + 30L + l_name + l_extra, SEEK_SET) != 0) {
            amiwork_error(error, error_size, "Cannot seek to entry data:", name);
            goto done;
        }
        if (!extract_entry_data(fp, method, comp, uncomp, crc, out_path, &expanded, error, error_size))
            goto done;
        if (result) result->files++;
    }
    ok = 1;

done:
    free(cd);
    free(tail);
    if (fp) fclose(fp);
#ifdef __GLIBC__
    malloc_trim(0);
#endif
    if (ok && error && error_size) error[0] = '\0';
    return ok;
}

typedef struct {
    FILE *fp;
    char redirect[1024];
} dl_ctx_t;

static size_t dl_write_cb(void *ptr, size_t size, size_t nmemb, void *userdata)
{
    dl_ctx_t *ctx = (dl_ctx_t *)userdata;
    if (!ctx->fp) return size * nmemb;
    return fwrite(ptr, size, nmemb, ctx->fp);
}

static size_t dl_header_cb(char *buffer, size_t size, size_t nitems, void *userdata)
{
    dl_ctx_t *ctx = (dl_ctx_t *)userdata;
    size_t total = size * nitems;
    if (total > 9 && strncasecmp(buffer, "Location:", 9) == 0) {
        const char *p = buffer + 9;
        const char *end = buffer + total;
        while (p < end && (*p == ' ' || *p == '\t')) p++;
        size_t len = (size_t)(end - p);
        while (len > 0 && (p[len - 1] == '\r' || p[len - 1] == '\n' || p[len - 1] == ' '))
            len--;
        if (len < sizeof(ctx->redirect)) {
            memcpy(ctx->redirect, p, len);
            ctx->redirect[len] = '\0';
        }
    }
    return total;
}

static int fetch_url_to_file(const char *url, const char *out_path, int send_gh_auth, long *http_code_out)
{
    CURL *curl = curl_easy_init();
    struct curl_slist *hdrs = NULL;
    dl_ctx_t ctx;
    long code = 0;
    CURLcode res;

    if (!curl) return 0;
    memset(&ctx, 0, sizeof(ctx));
    ctx.fp = fopen(out_path, "wb");
    if (!ctx.fp) {
        curl_easy_cleanup(curl);
        return 0;
    }

    hdrs = curl_slist_append(hdrs, "User-Agent: AmiWork/1.0 (AmigaOS-m68k)");
    if (send_gh_auth && strncmp(url, "https://api.github.com/", 23) == 0) {
        const char *tok = getenv("GITHUB_TOKEN");
        if (tok && *tok) {
            char auth[512];
            snprintf(auth, sizeof(auth), "Authorization: Bearer %s", tok);
            hdrs = curl_slist_append(hdrs, auth);
        }
    }

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_BUFFERSIZE, 16384L);
    curl_easy_setopt(curl, CURLOPT_MAXCONNECTS, 2L);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, dl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, dl_header_cb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    const char *ca_used = NULL;
    if (access("/etc/ssl/certs/ca-fast.crt", R_OK) == 0) ca_used = "/etc/ssl/certs/ca-fast.crt";
    else if (access("/etc/ssl/certs/ca-certificates.crt", R_OK) == 0) ca_used = "/etc/ssl/certs/ca-certificates.crt";
    if (ca_used) curl_easy_setopt(curl, CURLOPT_CAINFO, ca_used);
    res = curl_easy_perform(curl);
    if (res == CURLE_PEER_FAILED_VERIFICATION && ca_used && strcmp(ca_used, "/etc/ssl/certs/ca-fast.crt") == 0 &&
        access("/etc/ssl/certs/ca-certificates.crt", R_OK) == 0) {
        fseek(ctx.fp, 0, SEEK_SET);
        if (ftruncate(fileno(ctx.fp), 0) != 0) { /* ignore */ }
        curl_easy_setopt(curl, CURLOPT_CAINFO, "/etc/ssl/certs/ca-certificates.crt");
        curl_easy_setopt(curl, CURLOPT_FRESH_CONNECT, 1L);
        res = curl_easy_perform(curl);
    }
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_slist_free_all(hdrs);
    curl_easy_cleanup(curl);
    fclose(ctx.fp);

    /* Follow a single redirect WITHOUT forwarding Authorization header */
    if (res == CURLE_OK && (code == 301 || code == 302 || code == 303 || code == 307) && ctx.redirect[0]) {
        return fetch_url_to_file(ctx.redirect, out_path, 0, http_code_out);
    }
    if (http_code_out) *http_code_out = code;
    return (res == CURLE_OK && code >= 200 && code < 300);
}

static int run_build(const char *lang_name, const char *src_arg)
{
    char src[1024], out[1024], cmd[2400];
    const char *cc = "gcc";
    const char *dot;
    translate_amiga_path(src_arg, src, sizeof(src));
    snprintf(out, sizeof(out), "%s", src);
    dot = strrchr(out, '.');
    if (dot && dot > strrchr(out, '/')) *(char *)dot = '\0';
    else strncat(out, ".out", sizeof(out) - strlen(out) - 1);

    if (lang_name) {
        if (strcasecmp(lang_name, "cpp") == 0 || strcasecmp(lang_name, "c++") == 0) cc = "g++";
        else if (strcasecmp(lang_name, "pascal") == 0 || strcasecmp(lang_name, "bp7") == 0) cc = "fpc";
        else if (strcasecmp(lang_name, "fortran") == 0) cc = "gfortran";
        else if (strcasecmp(lang_name, "c") == 0) cc = "gcc";
        else {
            fprintf(stderr, "Unsupported language: %s\n", lang_name);
            return 2;
        }
    } else if (dot && (strcasecmp(dot, ".cpp") == 0 || strcasecmp(dot, ".cc") == 0)) {
        cc = "g++";
    } else if (dot && strcasecmp(dot, ".pas") == 0) {
        cc = "fpc";
    }
    if (strcmp(cc, "fpc") == 0)
        snprintf(cmd, sizeof(cmd), "%s %s -o%s > /tmp/amiwork-build.log 2>&1", cc, src, out);
    else
        snprintf(cmd, sizeof(cmd), "%s -O2 %s -o %s > /tmp/amiwork-build.log 2>&1", cc, src, out);
    printf("[AMIWORK] Build: %s\n", cmd);
    int rc = system(cmd);
    if (rc != 0) fprintf(stderr, "[AMIWORK] Build failed (see /tmp/amiwork-build.log)\n");
    else printf("[AMIWORK] Built %s\n", out);
    return rc == 0 ? 0 : 1;
}

#include <time.h>
#include "amigaos68k/amiga_lvo.h"
#include "bp_font_cp437.h"

static uint32_t aw_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static void awg_rect(uint32_t *fb, int fw, int fh, int x, int y, int w, int h, uint32_t col)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > fw) w = fw - x;
    if (y + h > fh) h = fh - y;
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) fb[j * fw + i] = col;
}

static void awg_border(uint32_t *fb, int fw, int fh, int x, int y, int w, int h, uint32_t col)
{
    awg_rect(fb, fw, fh, x, y, w, 1, col);
    awg_rect(fb, fw, fh, x, y + h - 1, w, 1, col);
    awg_rect(fb, fw, fh, x, y, 1, h, col);
    awg_rect(fb, fw, fh, x + w - 1, y, 1, h, col);
}

static void awg_text(uint32_t *fb, int fw, int x, int y, const char *s, uint32_t fg)
{
    for (int i = 0; s && s[i]; i++) {
        uint8_t rows[16];
        bp_glyph_rows((uint8_t)s[i], rows);
        int px = x + i * 8;
        if (px + 8 > fw) break;
        for (int r = 0; r < 16; r++) {
            uint8_t b = rows[r];
            uint32_t *dst = fb + (y + r) * fw + px;
            for (int c = 0; c < 8; c++)
                if (b & (0x80U >> c)) dst[c] = fg;
        }
    }
}

static int run_amiwork_gui(int hold_ms)
{
    const int W = 680, H = 400;
    static const struct { const char *name; const char *bin; const char *desc; } apps[] = {
        { "AmigaWeb 1.4",   "/usr/bin/amigaweb",      "Web Browser (HTTPS/Forms/Tables)" },
        { "AmiTelnet 1.1",  "/usr/bin/amitelnet",     "Graphical Telnet Terminal" },
        { "AmigaFTP60 1.1", "/usr/bin/amigaftp60",    "Dual-Pane FTP Client" },
        { "AmigaWebIRC",    "/usr/bin/amigawebirc",   "TLS IRC Chat Client" },
        { "AmigaMarkdown",  "/usr/bin/amigamarkdown", "Markdown Viewer & Converter" },
        { "AmigaJSON",      "/usr/bin/amigajson",     "JSON Validator & Inspector" },
        { "AmigaPDF",       "/usr/bin/amigapdf",      "PDF Info & Previewer" },
        { "BP7 / FPC IDE",  "/usr/bin/bp",            "Borland Pascal 7.0 IDE" }
    };
    uint32_t *fb = (uint32_t *)calloc((size_t)(W * H), sizeof(uint32_t));
    if (!fb) return 1;
    char mem_txt[96] = "System memory: dynamic profile ready";
#ifdef __AMIGAOS68K_POSIX__
    amiga_mem_info_t mi;
    memset(&mi, 0, sizeof(mi));
    if (amiga_mem_query(&mi) == 0) {
        snprintf(mem_txt, sizeof(mem_txt), "Exec Free: %lu KiB | HighMem: %u/%u MiB | RAD: %u",
                 (unsigned long)(mi.exec_free_bytes / 1024U),
                 (unsigned)mi.hmem_free_mib, (unsigned)mi.hmem_total_mib, (unsigned)mi.rad_count);
    }
#endif
    int win = amiga_wb_win_open("AmiWork 1.1 Suite Hub (MC68060)", W, H, 0);
    if (win < 0) { free(fb); return 1; }
    {
        amiga_wb_menu_spec_t ms;
        memset(&ms, 0, sizeof(ms));
        ms.attach_to_win = 1;
        ms.menu_count = 1;
        strcpy(ms.menu_titles[0], "Project");
        ms.items[0].menu_idx = 0; strcpy(ms.items[0].label, "Print..."); ms.items[0].shortcut = 'P';
        ms.items[1].menu_idx = 0; strcpy(ms.items[1].label, "Quit");     ms.items[1].shortcut = 'Q';
        ms.item_count = 2;
        (void)amiga_wb_win_chrome(win, 0, &ms, 1);
    }
    char status[96] = "Click any app card to launch, or close window.";
    int dirty = 1, running = 1, printed = 0;
    uint32_t t0 = aw_now_ms();
#ifdef __AMIGAOS68K_POSIX__
    char rx_port_name[32]; rx_port_name[0] = '\0';
    int rx_port = amiga_rexx_port_open("AMIWORK", rx_port_name, sizeof(rx_port_name));
    if (rx_port >= 0) { printf("[AMIWORK-AREXX] port='%s'\n", rx_port_name); fflush(stdout); }
#endif
    while (running) {
#ifdef __AMIGAOS68K_POSIX__
        if (rx_port >= 0) {
            char rx_cmd[256];
            int mid = amiga_rexx_port_poll(rx_port, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                char verb[32]; size_t vi = 0; const char *rp = rx_cmd;
                while (*rp == ' ' || *rp == '\t') rp++;
                while (*rp && *rp != ' ' && *rp != '\t' && vi + 1 < sizeof(verb)) verb[vi++] = (*rp >= 'a' && *rp <= 'z') ? (char)(*rp - 32) : *rp, rp++;
                verb[vi] = '\0';
                while (*rp == ' ' || *rp == '\t') rp++;
                char rres[256]; rres[0] = '\0'; int rrc = 0;
                if (strcmp(verb, "STATUS") == 0) snprintf(rres, sizeof(rres), "%s", status);
                else if (strcmp(verb, "APPS") == 0) snprintf(rres, sizeof(rres), "AmigaWeb AmiTelnet AmigaFTP60 AmigaWebIRC AmigaMarkdown AmigaJSON AmigaPDF BP7IDE");
                else if (strcmp(verb, "MEMORY") == 0) snprintf(rres, sizeof(rres), "%s", mem_txt);
                else if (strcmp(verb, "LAUNCH") == 0 && rp[0]) {
                    int li = -1;
                    if (rp[0] >= '0' && rp[0] <= '7' && rp[1] == '\0') li = rp[0] - '0';
                    else {
                        for (int ai = 0; ai < 8; ai++) {
                            const char *bn = strrchr(apps[ai].bin, '/'); bn = bn ? bn + 1 : apps[ai].bin;
                            size_t rl = strlen(rp);
                            if (strncasecmp(bn, rp, rl) == 0 || strncasecmp(apps[ai].name, rp, rl) == 0) { li = ai; break; }
                        }
                    }
                    if (li >= 0) {
                        pid_t pid = fork();
                        if (pid == 0) { execl(apps[li].bin, apps[li].bin, (char *)NULL); _exit(127); }
                        snprintf(status, sizeof(status), "Launched %s (%s)", apps[li].name, apps[li].bin);
                        dirty = 1;
                        snprintf(rres, sizeof(rres), "OK %s", apps[li].name);
                    } else { snprintf(rres, sizeof(rres), "ERR unknown app"); rrc = 10; }
                } else if (strcmp(verb, "VERSION") == 0) snprintf(rres, sizeof(rres), "AmiWork 1.1");
                else if (strcmp(verb, "QUIT") == 0) { running = 0; snprintf(rres, sizeof(rres), "OK"); }
                else if (strcmp(verb, "HELP") == 0) snprintf(rres, sizeof(rres), "STATUS APPS MEMORY LAUNCH VERSION QUIT HELP");
                else { snprintf(rres, sizeof(rres), "ERR unknown command: %s", verb); rrc = 10; }
                amiga_rexx_port_reply(rx_port, mid, rrc, rres);
            }
        }
#endif
        if (dirty) {
            awg_rect(fb, W, H, 0, 0, W, H, 0xFF151E2DU);
            awg_rect(fb, W, H, 0, 0, W, 52, 0xFF23324AU);
            awg_text(fb, W, 16, 10, "AmiWork 1.1 - AmigaOS68k Internet & Dev Suite", 0xFFFFFFFFU);
            awg_text(fb, W, 16, 30, mem_txt, 0xFF9AE6B4U);
            for (int i = 0; i < 8; i++) {
                int col = i & 1, row = i >> 1;
                int bx = 18 + col * 328, by = 68 + row * 72;
                awg_rect(fb, W, H, bx, by, 316, 60, 0xFF1F2B3EU);
                awg_border(fb, W, H, bx, by, 316, 60, 0xFF63B3EDU);
                awg_text(fb, W, bx + 14, by + 12, apps[i].name, 0xFFFFFFFFU);
                awg_text(fb, W, bx + 14, by + 34, apps[i].desc, 0xFF90CDF4U);
            }
            awg_rect(fb, W, H, 0, H - 28, W, 28, 0xFF111827U);
            awg_text(fb, W, 14, H - 22, status, 0xFFE2E8F0U);
            amiga_wb_win_blit(win, fb, W, H);
            dirty = 0;
            if (!printed) {
                printed = 1;
                printf("[AMIWORK-GUI-READY] apps=8\n");
                fflush(stdout);
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 50) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) running = 0;
            else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                int mn = (int)(ev.code & 0x1FU), it = (int)((ev.code >> 5) & 0x3FU);
                if (mn == 0 && it == 0) (void)amiga_wb_print_window(win, "AmiWork Suite Hub", 0, 0);
                else if (mn == 0 && it == 1) running = 0;
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                if (ev.code == 16 || ((ev.qual & 0x08U) && (ev.code == 'p' || ev.code == 'P')))
                    (void)amiga_wb_print_window(win, "AmiWork Suite Hub", 0, 0);
                else if (ev.code == 'q' || ev.code == 'Q') running = 0;
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                for (int i = 0; i < 8; i++) {
                    int col = i & 1, row = i >> 1;
                    int bx = 18 + col * 328, by = 68 + row * 72;
                    if (ev.x >= bx && ev.x < bx + 316 && ev.y >= by && ev.y < by + 60) {
                        pid_t pid = fork();
                        if (pid == 0) { execl(apps[i].bin, apps[i].bin, (char *)NULL); _exit(127); }
                        snprintf(status, sizeof(status), "Launched %s (%s)", apps[i].name, apps[i].bin);
                        dirty = 1;
                        break;
                    }
                }
            }
        }
        if (hold_ms > 0 && (int)(aw_now_ms() - t0) >= hold_ms) running = 0;
    }
#ifdef __AMIGAOS68K_POSIX__
    if (rx_port >= 0) amiga_rexx_port_close(rx_port);
#endif
    amiga_wb_win_close(win);
    free(fb);
    return 0;
}

static void usage(void)
{
    printf("AmiWork %s - GitHub checkout, safe ZIP extractor, build tool & Workbench Hub\n"
           "Usage:\n"
           "  amiwork [--gui]       (open Workbench suite launcher GUI)\n"
           "  amiwork --version\n"
           "  amiwork --info OWNER/REPO\n"
           "  amiwork --checkout OWNER/REPO DEST\n"
           "  amiwork --extract ZIP DEST\n"
           "  amiwork --build FILE\n"
           "  amiwork --build-lang LANG FILE\n"
           "  amiwork FILE          (inspect line count/stats using AmiWork Editor)\n",
           AMIWORK_VERSION);
}

int main(int argc, char **argv)
{
    int hold_ms = 0, gui_flag = 0, other_arg = 0;
    signal(SIGCHLD, SIG_IGN);
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) { hold_ms = atoi(argv[++i]); }
        else if (strcmp(argv[i], "--gui") == 0) { gui_flag = 1; }
        else { other_arg = 1; }
    }
    if (argc < 2 || gui_flag || !other_arg) {
        return run_amiwork_gui(hold_ms);
    }
    if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
        usage();
        return 0;
    }
    if (strcmp(argv[1], "--version") == 0) {
        printf("AmiWork %s\n", AMIWORK_VERSION);
        return 0;
    }
    if (strcmp(argv[1], "--extract") == 0 && argc >= 4) {
        ArchiveResult res;
        char err[256] = {0};
        if (!archive_extract(argv[2], argv[3], &res, err, sizeof(err))) {
            fprintf(stderr, "AmiWork extract error: %s\n", err);
            return 1;
        }
        printf("Extracted %lu file(s), root=%s\n", res.files, res.root[0] ? res.root : "(none)");
        return 0;
    }
    if (strcmp(argv[1], "--checkout") == 0 && argc >= 4) {
        char url[512], tmpzip[256], err[256] = {0};
        long code = 0;
        ArchiveResult res;
        if (!github_snapshot_url(argv[2], url, sizeof(url))) {
            fprintf(stderr, "Invalid GitHub repository: %s\n", argv[2]);
            return 2;
        }
        snprintf(tmpzip, sizeof(tmpzip), "/tmp/amiwork_gh_%ld.zip", (long)getpid());
        curl_global_init(CURL_GLOBAL_DEFAULT);
        int ok = fetch_url_to_file(url, tmpzip, 1, &code);
        curl_global_cleanup();
        if (!ok) {
            unlink(tmpzip);
            fprintf(stderr, "Download failed (HTTP %ld) for %s\n", code, url);
            return 1;
        }
        ok = archive_extract(tmpzip, argv[3], &res, err, sizeof(err));
        unlink(tmpzip);
        if (!ok) {
            fprintf(stderr, "Extract failed: %s\n", err);
            return 1;
        }
        printf("Checked out %s (%lu files, root=%s)\n", argv[2], res.files, res.root);
        return 0;
    }
    if (strcmp(argv[1], "--info") == 0 && argc >= 3) {
        char url[512];
        long code = 0;
        if (!github_repo_info_url(argv[2], url, sizeof(url))) {
            fprintf(stderr, "Invalid GitHub repository: %s\n", argv[2]);
            return 2;
        }
        curl_global_init(CURL_GLOBAL_DEFAULT);
        int ok = fetch_url_to_file(url, "/tmp/amiwork_info.json", 1, &code);
        curl_global_cleanup();
        if (!ok) {
            fprintf(stderr, "Info fetch failed (HTTP %ld) for %s\n", code, url);
            return 1;
        }
        FILE *fp = fopen("/tmp/amiwork_info.json", "rb");
        if (fp) {
            char buf[512];
            size_t n;
            while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) fwrite(buf, 1, n, stdout);
            fclose(fp);
            putchar('\n');
        }
        unlink("/tmp/amiwork_info.json");
        return 0;
    }
    if (strcmp(argv[1], "--build") == 0 && argc >= 3) {
        return run_build(NULL, argv[2]);
    }
    if (strcmp(argv[1], "--build-lang") == 0 && argc >= 4) {
        return run_build(argv[2], argv[3]);
    }

    /* Fallback: load file into AmiWork Editor buffer and summarize */
    char path[1024], err[256] = {0};
    Editor ed;
    ed_init(&ed);
    translate_amiga_path(argv[1], path, sizeof(path));
    if (!ed_load(&ed, path, err, sizeof(err))) {
        fprintf(stderr, "AmiWork: %s\n", err);
        ed_free(&ed);
        return 1;
    }
    size_t lines = 1;
    for (size_t i = 0; i < ed.length; ++i)
        if (ed.data[i] == '\n') lines++;
    printf("AmiWork loaded %s: %lu bytes, %lu lines\n",
           argv[1], (unsigned long)ed.length, (unsigned long)lines);
    ed_free(&ed);
    return 0;
}
