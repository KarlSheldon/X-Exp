/*
 * Clean-room native MC68060 Google Drive API v3 + OAuth2 daemon/CLI (/usr/sbin/gdrived).
 * Connects to Google Drive REST v3 (or a configured --api-base endpoint) over strict
 * HTTPS using libcurl + mbedTLS and bridges GDRIVE: / /mnt/gdrive via SYS_AMIGA_LVO ops 16..23.
 */
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <curl/curl.h>

#include "gdrive_ipc.h"

#define GD_CFG_DIR  "/sys/Prefs/Env-Archive/GDrive"
#define GD_CFG_PATH "/sys/Prefs/Env-Archive/GDrive/config.ini"
#define GD_DEFAULT_CA "/etc/ssl/certs/ca-certificates.crt"
#define GD_FAST_CA    "/etc/ssl/certs/ca-fast.crt"
#define GD_DEFAULT_API "https://www.googleapis.com/drive/v3"
#define GD_DEFAULT_UPLOAD "https://www.googleapis.com/upload/drive/v3"
#define GD_DEFAULT_TOKEN "https://oauth2.googleapis.com/token"
#define GD_DEFAULT_DEVICE "https://oauth2.googleapis.com/device/code"
#define GD_DEFAULT_SCOPE "https://www.googleapis.com/auth/drive"

static long gd_sys2(long op, long a1) {
    register long d0 __asm__("d0") = GD_SYS_AMIGA_LVO;
    register long d1 __asm__("d1") = op;
    register long d2 __asm__("d2") = a1;
    __asm__ volatile("trap #0" : "+d"(d0) : "d"(d1), "d"(d2) : "memory");
    return d0;
}

/* ==================== Configuration ==================== */
typedef struct {
    char api_base[192];
    char upload_base[192];
    char token_url[192];
    char device_url[192];
    char client_id[160];
    char client_secret[160];
    char refresh_token[256];
    char access_token[512];
    long token_expiry;
    char label[36];
    char cacert[192];
    int  auto_sync;
    int  insecure;
} gd_cfg_t;

static void trim_ws(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
    size_t i = 0;
    while (s[i] == ' ' || s[i] == '\t') i++;
    if (i > 0) memmove(s, s + i, n - i + 1);
}

static void cfg_defaults(gd_cfg_t *c) {
    memset(c, 0, sizeof(*c));
    snprintf(c->api_base, sizeof(c->api_base), "%s", GD_DEFAULT_API);
    snprintf(c->upload_base, sizeof(c->upload_base), "%s", GD_DEFAULT_UPLOAD);
    snprintf(c->token_url, sizeof(c->token_url), "%s", GD_DEFAULT_TOKEN);
    snprintf(c->device_url, sizeof(c->device_url), "%s", GD_DEFAULT_DEVICE);
    snprintf(c->label, sizeof(c->label), "%s", "GoogleDrive");
    snprintf(c->cacert, sizeof(c->cacert), "%s",
             access(GD_FAST_CA, R_OK) == 0 ? GD_FAST_CA : GD_DEFAULT_CA);
    c->auto_sync = 1;
    c->insecure = 0;
}

static void cfg_load(gd_cfg_t *c) {
    cfg_defaults(c);
    FILE *f = fopen(GD_CFG_PATH, "r");
    if (!f) return;
    char line[768];
    while (fgets(line, sizeof(line), f)) {
        trim_ws(line);
        if (!line[0] || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq++ = '\0';
        trim_ws(line);
        trim_ws(eq);
        if (strcmp(line, "api_base") == 0 && eq[0]) snprintf(c->api_base, sizeof(c->api_base), "%s", eq);
        else if (strcmp(line, "upload_base") == 0 && eq[0]) snprintf(c->upload_base, sizeof(c->upload_base), "%s", eq);
        else if (strcmp(line, "token_url") == 0 && eq[0]) snprintf(c->token_url, sizeof(c->token_url), "%s", eq);
        else if (strcmp(line, "device_url") == 0 && eq[0]) snprintf(c->device_url, sizeof(c->device_url), "%s", eq);
        else if (strcmp(line, "client_id") == 0) snprintf(c->client_id, sizeof(c->client_id), "%s", eq);
        else if (strcmp(line, "client_secret") == 0) snprintf(c->client_secret, sizeof(c->client_secret), "%s", eq);
        else if (strcmp(line, "refresh_token") == 0) snprintf(c->refresh_token, sizeof(c->refresh_token), "%s", eq);
        else if (strcmp(line, "access_token") == 0) snprintf(c->access_token, sizeof(c->access_token), "%s", eq);
        else if (strcmp(line, "token_expiry") == 0) c->token_expiry = strtol(eq, NULL, 10);
        else if (strcmp(line, "label") == 0 && eq[0]) snprintf(c->label, sizeof(c->label), "%s", eq);
        else if (strcmp(line, "cacert") == 0 && eq[0]) snprintf(c->cacert, sizeof(c->cacert), "%s", eq);
        else if (strcmp(line, "auto_sync") == 0) c->auto_sync = atoi(eq) ? 1 : 0;
        else if (strcmp(line, "insecure") == 0) c->insecure = atoi(eq) ? 1 : 0;
    }
    fclose(f);
}

static int cfg_save(const gd_cfg_t *c) {
    mkdir("/sys/Prefs/Env-Archive", 0755);
    mkdir(GD_CFG_DIR, 0755);
    FILE *f = fopen(GD_CFG_PATH, "w");
    if (!f) return -1;
    fprintf(f, "[gdrive]\n");
    fprintf(f, "api_base=%s\n", c->api_base);
    fprintf(f, "upload_base=%s\n", c->upload_base);
    fprintf(f, "token_url=%s\n", c->token_url);
    fprintf(f, "device_url=%s\n", c->device_url);
    fprintf(f, "client_id=%s\n", c->client_id);
    fprintf(f, "client_secret=%s\n", c->client_secret);
    fprintf(f, "refresh_token=%s\n", c->refresh_token);
    fprintf(f, "access_token=%s\n", c->access_token);
    fprintf(f, "token_expiry=%ld\n", c->token_expiry);
    fprintf(f, "label=%s\n", c->label);
    fprintf(f, "cacert=%s\n", c->cacert);
    fprintf(f, "auto_sync=%d\n", c->auto_sync ? 1 : 0);
    fprintf(f, "insecure=%d\n", c->insecure ? 1 : 0);
    fclose(f);
    return 0;
}

static void strip_trailing_slash(char *s) {
    size_t n = strlen(s);
    while (n > 0 && s[n - 1] == '/') s[--n] = '\0';
}

/* ==================== HTTP Buffer & curl Wrapper ==================== */
typedef struct {
    uint8_t *data;
    size_t   len;
    size_t   cap;
} buf_t;

static size_t buf_write_cb(void *ptr, size_t sz, size_t nm, void *ud) {
    buf_t *b = (buf_t *)ud;
    size_t add = sz * nm;
    if (b->len + add + 1 > b->cap) {
        size_t nc = b->cap ? (b->cap * 2) : 4096;
        while (nc < b->len + add + 1) nc *= 2;
        if (nc > GD_MAX_PAYLOAD_BYTES + 65536U) return 0;
        uint8_t *nb = (uint8_t *)realloc(b->data, nc);
        if (!nb) return 0;
        b->data = nb;
        b->cap = nc;
    }
    memcpy(b->data + b->len, ptr, add);
    b->len += add;
    b->data[b->len] = '\0';
    return add;
}

static void buf_free(buf_t *b) {
    if (b->data) free(b->data);
    b->data = NULL;
    b->len = b->cap = 0;
}

static CURL *g_curl_handle = NULL;

static int http_req(const gd_cfg_t *cfg, const char *method, const char *url,
                    const char *content_type, const void *body, size_t body_len,
                    bool auth, buf_t *out, long *out_status, bool quiet) {
    if (!g_curl_handle) g_curl_handle = curl_easy_init();
    if (!g_curl_handle) return -1;
    CURL *ch = g_curl_handle;
    curl_easy_reset(ch);
    struct curl_slist *hdrs = NULL;
    char auth_hdr[640];
    char ct_hdr[192];

    memset(out, 0, sizeof(*out));
    if (out_status) *out_status = 0;

    if (auth && cfg->access_token[0]) {
        snprintf(auth_hdr, sizeof(auth_hdr), "Authorization: Bearer %s", cfg->access_token);
        hdrs = curl_slist_append(hdrs, auth_hdr);
    }
    if (content_type && content_type[0]) {
        snprintf(ct_hdr, sizeof(ct_hdr), "Content-Type: %s", content_type);
        hdrs = curl_slist_append(hdrs, ct_hdr);
    }

    curl_easy_setopt(ch, CURLOPT_URL, url);
    curl_easy_setopt(ch, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(ch, CURLOPT_BUFFERSIZE, 16384L);
    curl_easy_setopt(ch, CURLOPT_MAXCONNECTS, 2L);
    curl_easy_setopt(ch, CURLOPT_DNS_CACHE_TIMEOUT, 120L);
    curl_easy_setopt(ch, CURLOPT_CUSTOMREQUEST, method);
    curl_easy_setopt(ch, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(ch, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(ch, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(ch, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(ch, CURLOPT_WRITEFUNCTION, buf_write_cb);
    curl_easy_setopt(ch, CURLOPT_WRITEDATA, out);
    curl_easy_setopt(ch, CURLOPT_USERAGENT, "AmigaOS68k-gdrived/1.0");
    if (hdrs) curl_easy_setopt(ch, CURLOPT_HTTPHEADER, hdrs);

    if (body && body_len > 0) {
        curl_easy_setopt(ch, CURLOPT_POSTFIELDS, body);
        curl_easy_setopt(ch, CURLOPT_POSTFIELDSIZE, (long)body_len);
    } else if (strcmp(method, "POST") == 0 || strcmp(method, "PATCH") == 0) {
        curl_easy_setopt(ch, CURLOPT_POSTFIELDS, "");
        curl_easy_setopt(ch, CURLOPT_POSTFIELDSIZE, 0L);
    }

    if (cfg->insecure) {
        curl_easy_setopt(ch, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(ch, CURLOPT_SSL_VERIFYHOST, 0L);
    } else {
        curl_easy_setopt(ch, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(ch, CURLOPT_SSL_VERIFYHOST, 2L);
        if (cfg->cacert[0]) curl_easy_setopt(ch, CURLOPT_CAINFO, cfg->cacert);
    }

    CURLcode rc = curl_easy_perform(ch);
    if (!cfg->insecure && rc == CURLE_PEER_FAILED_VERIFICATION && strcmp(cfg->cacert, GD_FAST_CA) == 0 &&
        access(GD_DEFAULT_CA, R_OK) == 0) {
        curl_easy_setopt(ch, CURLOPT_CAINFO, GD_DEFAULT_CA);
        curl_easy_setopt(ch, CURLOPT_FRESH_CONNECT, 1L);
        out->len = 0;
        if (out->data) out->data[0] = '\0';
        rc = curl_easy_perform(ch);
    }
    long code = 0;
    curl_easy_getinfo(ch, CURLINFO_RESPONSE_CODE, &code);
    if (out_status) *out_status = code;
    if (rc != CURLE_OK && !quiet) {
        fprintf(stderr, "gdrived: HTTP %s %s failed: %s\n", method, url, curl_easy_strerror(rc));
    }
    if (hdrs) curl_slist_free_all(hdrs);
    return (rc == CURLE_OK) ? 0 : -1;
}

/* ==================== Clean-Room Minimal JSON Helpers ==================== */
static const char *json_skip_ws(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

static const char *json_parse_str(const char *p, char *out, size_t cap) {
    p = json_skip_ws(p);
    if (*p != '"') return NULL;
    p++;
    size_t o = 0;
    while (*p && *p != '"') {
        char ch = *p++;
        if (ch == '\\' && *p) {
            char e = *p++;
            switch (e) {
                case '"':  ch = '"'; break;
                case '\\': ch = '\\'; break;
                case '/':  ch = '/'; break;
                case 'b':  ch = '\b'; break;
                case 'f':  ch = '\f'; break;
                case 'n':  ch = '\n'; break;
                case 'r':  ch = '\r'; break;
                case 't':  ch = '\t'; break;
                case 'u': {
                    unsigned int cp = 0;
                    for (int k = 0; k < 4 && *p; k++) {
                        char h = *p++;
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= (unsigned int)(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= (unsigned int)(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= (unsigned int)(h - 'A' + 10);
                    }
                    ch = (cp >= 32 && cp < 127) ? (char)cp : '?';
                    break;
                }
                default: ch = e; break;
            }
        }
        if (out && o + 1 < cap) out[o++] = ch;
    }
    if (out && cap > 0) out[o] = '\0';
    return (*p == '"') ? (p + 1) : NULL;
}

static const char *json_skip_value(const char *p) {
    p = json_skip_ws(p);
    if (*p == '"') return json_parse_str(p, NULL, 0);
    if (*p == '{' || *p == '[') {
        char open = *p++, close = (open == '{') ? '}' : ']';
        int depth = 1;
        while (*p && depth > 0) {
            if (*p == '"') {
                p = json_parse_str(p, NULL, 0);
                if (!p) return NULL;
                continue;
            }
            if (*p == open) depth++;
            else if (*p == close) depth--;
            p++;
        }
        return (depth == 0) ? p : NULL;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' && !isspace((unsigned char)*p)) p++;
    return p;
}

static const char *json_obj_find(const char *obj, const char *key) {
    const char *p = json_skip_ws(obj);
    if (*p != '{') return NULL;
    p++;
    while (*p) {
        p = json_skip_ws(p);
        if (*p == '}') return NULL;
        char k[128];
        p = json_parse_str(p, k, sizeof(k));
        if (!p) return NULL;
        p = json_skip_ws(p);
        if (*p != ':') return NULL;
        p = json_skip_ws(p + 1);
        if (strcmp(k, key) == 0) return p;
        p = json_skip_value(p);
        if (!p) return NULL;
        p = json_skip_ws(p);
        if (*p == ',') p++;
    }
    return NULL;
}

static bool json_get_str(const char *obj, const char *key, char *out, size_t cap) {
    const char *v = json_obj_find(obj, key);
    if (!v || *v != '"') return false;
    return json_parse_str(v, out, cap) != NULL;
}

static uint64_t json_get_u64(const char *obj, const char *key) {
    const char *v = json_obj_find(obj, key);
    if (!v) return 0;
    if (*v == '"') {
        char num[32] = "";
        if (!json_parse_str(v, num, sizeof(num))) return 0;
        return strtoull(num, NULL, 10);
    }
    return strtoull(v, NULL, 10);
}

static void json_escape(const char *in, char *out, size_t cap) {
    size_t o = 0;
    for (size_t i = 0; in[i] && o + 2 < cap; i++) {
        char c = in[i];
        if (c == '"' || c == '\\') {
            if (o + 3 >= cap) break;
            out[o++] = '\\';
            out[o++] = c;
        } else if (c == '\n' || c == '\r' || c == '\t') {
            out[o++] = ' ';
        } else {
            out[o++] = c;
        }
    }
    out[o] = '\0';
}

static void url_encode(const char *in, char *out, size_t cap) {
    static const char hex[] = "0123456789ABCDEF";
    size_t o = 0;
    for (size_t i = 0; in[i] && o + 4 < cap; i++) {
        unsigned char c = (unsigned char)in[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out[o++] = (char)c;
        } else {
            out[o++] = '%';
            out[o++] = hex[(c >> 4) & 0xFU];
            out[o++] = hex[c & 0xFU];
        }
    }
    out[o] = '\0';
}

static const char *path_basename(const char *path) {
    const char *s = strrchr(path, '/');
    return s ? (s + 1) : path;
}

/* ==================== OAuth2 Helpers ==================== */
static int oauth_refresh(gd_cfg_t *cfg, bool quiet) {
    if (!cfg->refresh_token[0]) {
        return cfg->access_token[0] ? 0 : -1;
    }
    char cid[320], csec[320], rtok[512], form[1280];
    url_encode(cfg->client_id, cid, sizeof(cid));
    url_encode(cfg->client_secret, csec, sizeof(csec));
    url_encode(cfg->refresh_token, rtok, sizeof(rtok));
    snprintf(form, sizeof(form),
             "grant_type=refresh_token&refresh_token=%s&client_id=%s&client_secret=%s",
             rtok, cid, csec);
    buf_t resp;
    long st = 0;
    if (http_req(cfg, "POST", cfg->token_url, "application/x-www-form-urlencoded",
                 form, strlen(form), false, &resp, &st, quiet) != 0) {
        buf_free(&resp);
        return -1;
    }
    if (st < 200 || st >= 300 || !resp.data) {
        if (!quiet) fprintf(stderr, "gdrived: OAuth2 refresh HTTP %ld: %s\n", st, resp.data ? (char *)resp.data : "");
        buf_free(&resp);
        return -1;
    }
    char tok[512] = "";
    if (!json_get_str((const char *)resp.data, "access_token", tok, sizeof(tok)) || !tok[0]) {
        if (!quiet) fprintf(stderr, "gdrived: OAuth2 response missing access_token\n");
        buf_free(&resp);
        return -1;
    }
    long exp_in = (long)json_get_u64((const char *)resp.data, "expires_in");
    snprintf(cfg->access_token, sizeof(cfg->access_token), "%s", tok);
    cfg->token_expiry = (long)time(NULL) + (exp_in > 0 ? exp_in : 3600L);
    buf_free(&resp);
    (void)cfg_save(cfg);
    return 0;
}

static int ensure_token(gd_cfg_t *cfg, bool quiet) {
    long now = (long)time(NULL);
    if (cfg->access_token[0] && (cfg->token_expiry == 0 || cfg->token_expiry > now + 60L)) {
        return 0;
    }
    if (cfg->refresh_token[0]) return oauth_refresh(cfg, quiet);
    return cfg->access_token[0] ? 0 : -1;
}

static int oauth_device_auth(gd_cfg_t *cfg) {
    if (!cfg->client_id[0]) {
        fprintf(stderr, "gdrived: --device-auth requires --client-id\n");
        return 1;
    }
    char cid[320], sc[256], form[1536];
    url_encode(cfg->client_id, cid, sizeof(cid));
    url_encode(GD_DEFAULT_SCOPE, sc, sizeof(sc));
    snprintf(form, sizeof(form), "client_id=%s&scope=%s", cid, sc);
    buf_t resp;
    long st = 0;
    if (http_req(cfg, "POST", cfg->device_url, "application/x-www-form-urlencoded",
                 form, strlen(form), false, &resp, &st, false) != 0 || st < 200 || st >= 300) {
        fprintf(stderr, "gdrived: device auth init failed (HTTP %ld)\n", st);
        buf_free(&resp);
        return 1;
    }
    char dev_code[256] = "", user_code[64] = "", vurl[192] = "";
    json_get_str((const char *)resp.data, "device_code", dev_code, sizeof(dev_code));
    json_get_str((const char *)resp.data, "user_code", user_code, sizeof(user_code));
    if (!json_get_str((const char *)resp.data, "verification_url", vurl, sizeof(vurl))) {
        json_get_str((const char *)resp.data, "verification_uri", vurl, sizeof(vurl));
    }
    buf_free(&resp);
    printf("Open %s and enter code: %s\n", vurl, user_code);
    fflush(stdout);
    char denc[512], csec[320];
    url_encode(dev_code, denc, sizeof(denc));
    url_encode(cfg->client_secret, csec, sizeof(csec));
    snprintf(form, sizeof(form),
             "client_id=%s&client_secret=%s&device_code=%s&grant_type=urn%%3Aietf%%3Aparams%%3Aoauth%%3Agrant-type%%3Adevice_code",
             cid, csec, denc);
    for (int i = 0; i < 60; i++) {
        if (http_req(cfg, "POST", cfg->token_url, "application/x-www-form-urlencoded",
                     form, strlen(form), false, &resp, &st, true) == 0 && st >= 200 && st < 300 && resp.data) {
            if (json_get_str((const char *)resp.data, "refresh_token", cfg->refresh_token, sizeof(cfg->refresh_token)) ||
                json_get_str((const char *)resp.data, "access_token", cfg->access_token, sizeof(cfg->access_token))) {
                (void)json_get_str((const char *)resp.data, "access_token", cfg->access_token, sizeof(cfg->access_token));
                long exp_in = (long)json_get_u64((const char *)resp.data, "expires_in");
                cfg->token_expiry = (long)time(NULL) + (exp_in > 0 ? exp_in : 3600L);
                buf_free(&resp);
                (void)cfg_save(cfg);
                printf("gdrived: OAuth2 authorized and saved to %s\n", GD_CFG_PATH);
                return 0;
            }
        }
        buf_free(&resp);
        struct timespec ts = { 5, 0 };
        nanosleep(&ts, NULL);
    }
    fprintf(stderr, "gdrived: device authorization timed out\n");
    return 1;
}

/* ==================== Drive v3 Tree Entry List ==================== */
typedef struct {
    char     id[64];
    char     name[128];
    char     mime[64];
    char     parent_id[64];
    char     full_path[192];
    uint32_t size;
    int      is_dir;
    int      is_gdoc;
    int      is_gsheet;
} drv_item_t;

static int find_item_by_id(const drv_item_t *items, int cnt, const char *id) {
    if (!id || !id[0]) return -1;
    for (int i = 0; i < cnt; i++) {
        if (strcmp(items[i].id, id) == 0) return i;
    }
    return -1;
}

static void resolve_item_path(drv_item_t *items, int cnt, int idx, int depth) {
    if (items[idx].full_path[0] || depth > 16) return;
    if (!items[idx].parent_id[0] || strcmp(items[idx].parent_id, "root") == 0) {
        snprintf(items[idx].full_path, sizeof(items[idx].full_path), "/%s", items[idx].name);
        return;
    }
    int pi = find_item_by_id(items, cnt, items[idx].parent_id);
    if (pi < 0 || pi == idx) {
        snprintf(items[idx].full_path, sizeof(items[idx].full_path), "/%s", items[idx].name);
        return;
    }
    resolve_item_path(items, cnt, pi, depth + 1);
    char tmp[384];
    snprintf(tmp, sizeof(tmp), "%s/%s", items[pi].full_path, items[idx].name);
    size_t tl = strlen(tmp);
    if (tl >= sizeof(items[idx].full_path)) tl = sizeof(items[idx].full_path) - 1;
    memcpy(items[idx].full_path, tmp, tl);
    items[idx].full_path[tl] = '\0';
}

static int fetch_about(const gd_cfg_t *cfg, char *email, size_t esz,
                       uint64_t *total, uint64_t *used, bool quiet) {
    char url[320];
    snprintf(url, sizeof(url), "%s/about?fields=user,storageQuota", cfg->api_base);
    buf_t resp;
    long st = 0;
    if (http_req(cfg, "GET", url, NULL, NULL, 0, true, &resp, &st, quiet) != 0 ||
        st < 200 || st >= 300 || !resp.data) {
        if (!quiet) fprintf(stderr, "gdrived: /about failed (HTTP %ld)\n", st);
        buf_free(&resp);
        return -1;
    }
    const char *u = json_obj_find((const char *)resp.data, "user");
    if (u && email && esz > 0) (void)json_get_str(u, "emailAddress", email, esz);
    const char *sq = json_obj_find((const char *)resp.data, "storageQuota");
    if (sq) {
        if (total) *total = json_get_u64(sq, "limit");
        if (used)  *used  = json_get_u64(sq, "usage");
    }
    buf_free(&resp);
    return 0;
}

static int parse_files_list(const char *json, drv_item_t **out_items, int *out_cnt) {
    *out_items = NULL;
    *out_cnt = 0;
    const char *arr = json_obj_find(json, "files");
    if (!arr || *arr != '[') return 0;
    const char *p = arr + 1;
    int cap = 32, cnt = 0;
    drv_item_t *items = (drv_item_t *)calloc((size_t)cap, sizeof(drv_item_t));
    if (!items) return -1;
    while (*p) {
        p = json_skip_ws(p);
        if (*p == ']') break;
        if (*p != '{') break;
        if (cnt >= cap) {
            cap *= 2;
            drv_item_t *ni = (drv_item_t *)realloc(items, (size_t)cap * sizeof(drv_item_t));
            if (!ni) { free(items); return -1; }
            items = ni;
        }
        drv_item_t *it = &items[cnt];
        memset(it, 0, sizeof(*it));
        (void)json_get_str(p, "id", it->id, sizeof(it->id));
        (void)json_get_str(p, "name", it->name, sizeof(it->name));
        (void)json_get_str(p, "mimeType", it->mime, sizeof(it->mime));
        it->size = (uint32_t)json_get_u64(p, "size");
        it->is_dir = (strcmp(it->mime, "application/vnd.google-apps.folder") == 0);
        it->is_gdoc = (strcmp(it->mime, "application/vnd.google-apps.document") == 0);
        it->is_gsheet = (strcmp(it->mime, "application/vnd.google-apps.spreadsheet") == 0);
        const char *par = json_obj_find(p, "parents");
        if (par && *par == '[') {
            (void)json_parse_str(par + 1, it->parent_id, sizeof(it->parent_id));
        }
        if (it->id[0] && it->name[0]) cnt++;
        p = json_skip_value(p);
        if (!p) break;
        p = json_skip_ws(p);
        if (*p == ',') p++;
    }
    for (int i = 0; i < cnt; i++) resolve_item_path(items, cnt, i, 0);
    *out_items = items;
    *out_cnt = cnt;
    return 0;
}

static int download_item_bytes(const gd_cfg_t *cfg, const drv_item_t *it, buf_t *out, bool quiet) {
    char url[384];
    if (it->is_gdoc) {
        snprintf(url, sizeof(url), "%s/files/%s/export?mimeType=text%%2Fplain", cfg->api_base, it->id);
    } else if (it->is_gsheet) {
        snprintf(url, sizeof(url), "%s/files/%s/export?mimeType=text%%2Fcsv", cfg->api_base, it->id);
    } else {
        snprintf(url, sizeof(url), "%s/files/%s?alt=media", cfg->api_base, it->id);
    }
    long st = 0;
    if (http_req(cfg, "GET", url, NULL, NULL, 0, true, out, &st, quiet) != 0 ||
        st < 200 || st >= 300) {
        buf_free(out);
        return -1;
    }
    return 0;
}

/* ==================== Actions ==================== */
static int do_mount(gd_cfg_t *cfg) {
    if (ensure_token(cfg, false) != 0) {
        fprintf(stderr, "gdrived: no valid OAuth2 token (configure --refresh-token or --token or run --device-auth)\n");
        return 1;
    }
    char email[96] = "";
    uint64_t total = 0, used = 0;
    if (fetch_about(cfg, email, sizeof(email), &total, &used, false) != 0) {
        return 1;
    }
    char url[448];
    snprintf(url, sizeof(url),
             "%s/files?q=trashed%%3Dfalse&fields=files(id,name,mimeType,size,modifiedTime,parents)&pageSize=1000",
             cfg->api_base);
    buf_t resp;
    long st = 0;
    if (http_req(cfg, "GET", url, NULL, NULL, 0, true, &resp, &st, false) != 0 ||
        st < 200 || st >= 300 || !resp.data) {
        fprintf(stderr, "gdrived: /files listing failed (HTTP %ld)\n", st);
        buf_free(&resp);
        return 1;
    }
    drv_item_t *items = NULL;
    int cnt = 0;
    if (parse_files_list((const char *)resp.data, &items, &cnt) != 0) {
        buf_free(&resp);
        return 1;
    }
    buf_free(&resp);

    gdrive_ipc_mount_t mreq;
    memset(&mreq, 0, sizeof(mreq));
    snprintf(mreq.label, sizeof(mreq.label), "%s", cfg->label[0] ? cfg->label : "GoogleDrive");
    snprintf(mreq.email, sizeof(mreq.email), "%s", email);
    snprintf(mreq.api_base, sizeof(mreq.api_base), "%s", cfg->api_base);
    mreq.total_hi = (uint32_t)(total >> 32);
    mreq.total_lo = (uint32_t)(total & 0xFFFFFFFFULL);
    mreq.used_hi  = (uint32_t)(used >> 32);
    mreq.used_lo  = (uint32_t)(used & 0xFFFFFFFFULL);
    mreq.auto_sync = cfg->auto_sync ? 1U : 0U;

    if (gd_sys2(GD_IPC_MOUNT, (long)(uintptr_t)&mreq) != 0) {
        free(items);
        fprintf(stderr, "gdrived: kernel VFS mount failed\n");
        return 1;
    }
    (void)gd_sys2(GD_IPC_CLEAR_TREE, 0);

    size_t preloaded = 0;
    int loaded_cnt = 0;
    /* Pass 1: directories first so parent IDs exist cleanly */
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < cnt; i++) {
            if ((pass == 0) != (items[i].is_dir != 0)) continue;
            gdrive_ipc_node_t nd;
            memset(&nd, 0, sizeof(nd));
            snprintf(nd.file_id, sizeof(nd.file_id), "%s", items[i].id);
            snprintf(nd.path, sizeof(nd.path), "%s", items[i].full_path);
            snprintf(nd.mime, sizeof(nd.mime), "%s", items[i].mime);
            nd.size = items[i].size;
            nd.is_dir = items[i].is_dir ? 1U : 0U;

            buf_t body = { NULL, 0, 0 };
            if (!items[i].is_dir &&
                (items[i].is_gdoc || items[i].is_gsheet || items[i].size <= GD_PRELOAD_MAX_BYTES) &&
                preloaded + items[i].size <= GD_MAX_PAYLOAD_BYTES) {
                if (download_item_bytes(cfg, &items[i], &body, true) == 0) {
                    nd.loaded = 1U;
                    nd.data_va = (uint32_t)(uintptr_t)body.data;
                    nd.data_len = (uint32_t)body.len;
                    nd.size = (uint32_t)body.len;
                    preloaded += body.len;
                    loaded_cnt++;
                }
            }
            (void)gd_sys2(GD_IPC_PUT_NODE, (long)(uintptr_t)&nd);
            buf_free(&body);
        }
    }
    free(items);
    printf("GDRIVE: mounted as '%s' (%s, %d item(s), %d cached)\n",
           mreq.label, email[0] ? email : "authenticated", cnt, loaded_cnt);
    return 0;
}

static int do_fetch(gd_cfg_t *cfg, const char *req_path) {
    if (ensure_token(cfg, true) != 0) return 1;
    char url[448];
    snprintf(url, sizeof(url),
             "%s/files?q=trashed%%3Dfalse&fields=files(id,name,mimeType,size,modifiedTime,parents)&pageSize=1000",
             cfg->api_base);
    buf_t resp;
    long st = 0;
    if (http_req(cfg, "GET", url, NULL, NULL, 0, true, &resp, &st, true) != 0 ||
        st < 200 || st >= 300 || !resp.data) {
        buf_free(&resp);
        return 1;
    }
    drv_item_t *items = NULL;
    int cnt = 0;
    if (parse_files_list((const char *)resp.data, &items, &cnt) != 0) {
        buf_free(&resp);
        return 1;
    }
    buf_free(&resp);
    int rc = 1;
    for (int i = 0; i < cnt; i++) {
        if (!items[i].is_dir && strcasecmp(items[i].full_path, req_path) == 0) {
            buf_t body = { NULL, 0, 0 };
            if (download_item_bytes(cfg, &items[i], &body, true) == 0) {
                gdrive_ipc_node_t nd;
                memset(&nd, 0, sizeof(nd));
                snprintf(nd.file_id, sizeof(nd.file_id), "%s", items[i].id);
                snprintf(nd.path, sizeof(nd.path), "%s", items[i].full_path);
                snprintf(nd.mime, sizeof(nd.mime), "%s", items[i].mime);
                nd.loaded = 1U;
                nd.size = (uint32_t)body.len;
                nd.data_va = (uint32_t)(uintptr_t)body.data;
                nd.data_len = (uint32_t)body.len;
                if (gd_sys2(GD_IPC_PUT_NODE, (long)(uintptr_t)&nd) == 0) rc = 0;
                buf_free(&body);
            }
            break;
        }
    }
    free(items);
    return rc;
}

static int do_sync(gd_cfg_t *cfg, bool quiet) {
    if (ensure_token(cfg, quiet) != 0) {
        if (!quiet) fprintf(stderr, "gdrived: sync failed (no OAuth2 token)\n");
        return 1;
    }
    uint32_t cap = 256U * 1024U;
    uint8_t *dbuf = (uint8_t *)malloc(cap);
    if (!dbuf) return 1;

    int synced = 0;
    for (int iter = 0; iter < 128; iter++) {
        gdrive_ipc_op_t op;
        memset(&op, 0, sizeof(op));
        op.data_va = (uint32_t)(uintptr_t)dbuf;
        op.data_cap = cap;
        long prc = gd_sys2(GD_IPC_POP_OP, (long)(uintptr_t)&op);
        if (prc <= 0) break;
        if (op.size > cap && op.size <= GD_MAX_PAYLOAD_BYTES) {
            uint8_t *nb = (uint8_t *)realloc(dbuf, op.size);
            if (!nb) break;
            dbuf = nb;
            cap = op.size;
            continue;
        }

        buf_t resp = { NULL, 0, 0 };
        long st = 0;
        int ok = 0;
        char assigned_id[64] = "";
        char url[512];
        const char *base = path_basename(op.path);
        char esc_name[256];
        json_escape(base, esc_name, sizeof(esc_name));

        if (op.op == GD_OP_MKDIR) {
            char jbody[512];
            snprintf(url, sizeof(url), "%s/files", cfg->api_base);
            snprintf(jbody, sizeof(jbody),
                     "{\"name\":\"%s\",\"mimeType\":\"application/vnd.google-apps.folder\",\"parents\":[\"%s\"]}",
                     esc_name, op.parent_id[0] ? op.parent_id : "root");
            if (http_req(cfg, "POST", url, "application/json", jbody, strlen(jbody),
                         true, &resp, &st, quiet) == 0 && st >= 200 && st < 300) {
                if (resp.data) (void)json_get_str((const char *)resp.data, "id", assigned_id, sizeof(assigned_id));
                ok = 1;
            }
        } else if (op.op == GD_OP_CREATE || (op.op == GD_OP_WRITE && !op.file_id[0])) {
            static const char *bnd = "AmigaGDriveBoundary7890";
            char meta[512], head[768], tail[64], ct[96];
            snprintf(meta, sizeof(meta),
                     "{\"name\":\"%s\",\"parents\":[\"%s\"]}",
                     esc_name, op.parent_id[0] ? op.parent_id : "root");
            int hlen = snprintf(head, sizeof(head),
                                "--%s\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n%s\r\n"
                                "--%s\r\nContent-Type: application/octet-stream\r\n\r\n",
                                bnd, meta, bnd);
            int tlen = snprintf(tail, sizeof(tail), "\r\n--%s--\r\n", bnd);
            size_t total_len = (size_t)hlen + (size_t)op.data_len + (size_t)tlen;
            uint8_t *mp = (uint8_t *)malloc(total_len);
            if (mp) {
                memcpy(mp, head, (size_t)hlen);
                if (op.data_len > 0) memcpy(mp + hlen, dbuf, op.data_len);
                memcpy(mp + hlen + op.data_len, tail, (size_t)tlen);
                snprintf(url, sizeof(url), "%s/files?uploadType=multipart", cfg->upload_base);
                snprintf(ct, sizeof(ct), "multipart/related; boundary=%s", bnd);
                if (http_req(cfg, "POST", url, ct, mp, total_len,
                             true, &resp, &st, quiet) == 0 && st >= 200 && st < 300) {
                    if (resp.data) (void)json_get_str((const char *)resp.data, "id", assigned_id, sizeof(assigned_id));
                    ok = 1;
                }
                free(mp);
            }
        } else if (op.op == GD_OP_WRITE && op.file_id[0]) {
            snprintf(url, sizeof(url), "%s/files/%s?uploadType=media", cfg->upload_base, op.file_id);
            if (http_req(cfg, "PATCH", url, "application/octet-stream", dbuf, op.data_len,
                         true, &resp, &st, quiet) == 0 && st >= 200 && st < 300) {
                ok = 1;
            }
        } else if (op.op == GD_OP_RENAME && op.file_id[0]) {
            char esc_new[256], jbody[320];
            json_escape(path_basename(op.new_path), esc_new, sizeof(esc_new));
            if (op.new_parent_id[0] && op.parent_id[0] &&
                strcmp(op.new_parent_id, op.parent_id) != 0) {
                snprintf(url, sizeof(url), "%s/files/%s?addParents=%s&removeParents=%s",
                         cfg->api_base, op.file_id, op.new_parent_id, op.parent_id);
            } else {
                snprintf(url, sizeof(url), "%s/files/%s", cfg->api_base, op.file_id);
            }
            snprintf(jbody, sizeof(jbody), "{\"name\":\"%s\"}", esc_new);
            if (http_req(cfg, "PATCH", url, "application/json", jbody, strlen(jbody),
                         true, &resp, &st, quiet) == 0 && st >= 200 && st < 300) {
                ok = 1;
            }
        } else if (op.op == GD_OP_DELETE && op.file_id[0]) {
            snprintf(url, sizeof(url), "%s/files/%s", cfg->api_base, op.file_id);
            if (http_req(cfg, "DELETE", url, NULL, NULL, 0,
                         true, &resp, &st, quiet) == 0 && ((st >= 200 && st < 300) || st == 404)) {
                ok = 1;
            }
        } else {
            ok = 1; /* no-op if missing server ID */
        }
        buf_free(&resp);

        if (!ok) {
            if (!quiet) fprintf(stderr, "gdrived: sync op %u (%s) failed (HTTP %ld)\n", op.op, op.path, st);
            free(dbuf);
            return 1;
        }
        gdrive_ipc_ack_t ack;
        memset(&ack, 0, sizeof(ack));
        snprintf(ack.path, sizeof(ack.path), "%s",
                 (op.op == GD_OP_RENAME && op.new_path[0]) ? op.new_path : op.path);
        snprintf(ack.assigned_id, sizeof(ack.assigned_id), "%s", assigned_id);
        ack.ok = 1U;
        (void)gd_sys2(GD_IPC_ACK_OP, (long)(uintptr_t)&ack);
        synced++;
    }
    free(dbuf);

    uint64_t total = 0, used = 0;
    if (fetch_about(cfg, NULL, 0, &total, &used, true) == 0) {
        gdrive_ipc_quota_t q;
        q.total_hi = (uint32_t)(total >> 32);
        q.total_lo = (uint32_t)(total & 0xFFFFFFFFULL);
        q.used_hi  = (uint32_t)(used >> 32);
        q.used_lo  = (uint32_t)(used & 0xFFFFFFFFULL);
        (void)gd_sys2(GD_IPC_SET_QUOTA, (long)(uintptr_t)&q);
    }
    if (!quiet) printf("GDRIVE: synced %d pending change(s)\n", synced);
    return 0;
}

static int do_status(void) {
    gdrive_ipc_status_t st;
    memset(&st, 0, sizeof(st));
    if (gd_sys2(GD_IPC_STATUS, (long)(uintptr_t)&st) != 0) {
        fprintf(stderr, "gdrived: failed to query kernel status\n");
        return 1;
    }
    if (!st.mounted) {
        printf("GDRIVE: not mounted\n");
        return 0;
    }
    uint64_t tot = ((uint64_t)st.total_hi << 32) | (uint64_t)st.total_lo;
    uint64_t used = ((uint64_t)st.used_hi << 32) | (uint64_t)st.used_lo;
    printf("GDRIVE: mounted (%s) -> /mnt/gdrive\n", st.label);
    printf("  Account: %s\n", st.email[0] ? st.email : "(unknown)");
    printf("  API:     %s\n", st.api_base);
    printf("  Nodes:   %u | Pending Ops: %u | AutoSync: %s\n",
           st.node_cnt, st.pending_ops, st.auto_sync ? "ON" : "OFF");
    printf("  Quota:   %llu / %llu MiB used\n",
           (unsigned long long)(used >> 20), (unsigned long long)(tot >> 20));
    return 0;
}

int main(int argc, char **argv) {
    gd_cfg_t cfg;
    cfg_load(&cfg);

    bool act_mount = false, act_unmount = false, act_sync = false;
    bool act_status = false, act_devauth = false, do_save = false, quiet = false;
    const char *fetch_path = NULL;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--mount") == 0) act_mount = true;
        else if (strcmp(a, "--unmount") == 0) act_unmount = true;
        else if (strcmp(a, "--sync") == 0) act_sync = true;
        else if (strcmp(a, "--status") == 0) act_status = true;
        else if (strcmp(a, "--device-auth") == 0) act_devauth = true;
        else if (strcmp(a, "--save") == 0) do_save = true;
        else if (strcmp(a, "--quiet") == 0) quiet = true;
        else if (strcmp(a, "--insecure") == 0) cfg.insecure = 1;
        else if (strcmp(a, "--no-auto-sync") == 0) cfg.auto_sync = 0;
        else if (strcmp(a, "--auto-sync") == 0) cfg.auto_sync = 1;
        else if (strcmp(a, "--fetch") == 0 && i + 1 < argc) fetch_path = argv[++i];
        else if (strcmp(a, "--api-base") == 0 && i + 1 < argc) snprintf(cfg.api_base, sizeof(cfg.api_base), "%s", argv[++i]);
        else if (strcmp(a, "--upload-base") == 0 && i + 1 < argc) snprintf(cfg.upload_base, sizeof(cfg.upload_base), "%s", argv[++i]);
        else if (strcmp(a, "--token-url") == 0 && i + 1 < argc) snprintf(cfg.token_url, sizeof(cfg.token_url), "%s", argv[++i]);
        else if (strcmp(a, "--device-url") == 0 && i + 1 < argc) snprintf(cfg.device_url, sizeof(cfg.device_url), "%s", argv[++i]);
        else if (strcmp(a, "--client-id") == 0 && i + 1 < argc) snprintf(cfg.client_id, sizeof(cfg.client_id), "%s", argv[++i]);
        else if (strcmp(a, "--client-secret") == 0 && i + 1 < argc) snprintf(cfg.client_secret, sizeof(cfg.client_secret), "%s", argv[++i]);
        else if (strcmp(a, "--refresh-token") == 0 && i + 1 < argc) {
            snprintf(cfg.refresh_token, sizeof(cfg.refresh_token), "%s", argv[++i]);
            cfg.access_token[0] = '\0';
            cfg.token_expiry = 0;
        } else if (strcmp(a, "--token") == 0 && i + 1 < argc) {
            snprintf(cfg.access_token, sizeof(cfg.access_token), "%s", argv[++i]);
            cfg.token_expiry = (long)time(NULL) + 3600L;
        } else if (strcmp(a, "--label") == 0 && i + 1 < argc) {
            snprintf(cfg.label, sizeof(cfg.label), "%s", argv[++i]);
        } else if (strcmp(a, "--cacert") == 0 && i + 1 < argc) {
            snprintf(cfg.cacert, sizeof(cfg.cacert), "%s", argv[++i]);
        } else if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) {
            printf("Usage: gdrived [--mount|--sync|--unmount|--status|--device-auth|--fetch <path>]\n"
                   "               [--api-base URL] [--upload-base URL] [--token-url URL]\n"
                   "               [--client-id ID] [--client-secret SEC] [--refresh-token TOK]\n"
                   "               [--token TOK] [--label NAME] [--cacert FILE] [--save] [--quiet]\n");
            return 0;
        }
    }

    strip_trailing_slash(cfg.api_base);
    strip_trailing_slash(cfg.upload_base);
    if (do_save) (void)cfg_save(&cfg);

    if (!act_mount && !act_unmount && !act_sync && !act_status && !act_devauth && !fetch_path) {
        if (do_save) { printf("gdrived: saved config to %s\n", GD_CFG_PATH); return 0; }
        act_status = true;
    }

    curl_global_init(CURL_GLOBAL_DEFAULT);
    int rc = 0;
    if (act_devauth) rc = oauth_device_auth(&cfg);
    else if (fetch_path) rc = do_fetch(&cfg, fetch_path);
    else if (act_unmount) {
        (void)do_sync(&cfg, true);
        rc = (gd_sys2(GD_IPC_UNMOUNT, 0) == 0) ? 0 : 1;
        if (rc == 0 && !quiet) printf("GDRIVE: unmounted\n");
    } else if (act_sync) {
        rc = do_sync(&cfg, quiet);
    } else if (act_mount) {
        rc = do_mount(&cfg);
    } else if (act_status) {
        rc = do_status();
    }
    if (g_curl_handle) {
        curl_easy_cleanup(g_curl_handle);
        g_curl_handle = NULL;
    }
    curl_global_cleanup();
    return rc;
}
