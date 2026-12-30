#define _POSIX_C_SOURCE 200809L
#include "aw_common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <curl/curl.h>
#include <amigaos68k/amiga_lvo.h>
#include "aw_fast_ascii.h"

#define AW_CA_FAST "/etc/ssl/certs/ca-fast.crt"
#define AW_CA_FULL "/etc/ssl/certs/ca-certificates.crt"

static const char *aw_select_ca_bundle(aw_app_t *app) {
    if (app && !app->use_full_ca && access(AW_CA_FAST, R_OK) == 0) {
        return AW_CA_FAST;
    }
    return AW_CA_FULL;
}

static int aw_curl_xfer_cb(void *clientp, curl_off_t dltotal, curl_off_t dlnow,
                           curl_off_t ultotal, curl_off_t ulnow) {
    (void)ultotal; (void)ulnow;
    aw_app_t *app = (aw_app_t *)clientp;
    if (!app) return 0;
    int pct = -1;
    if (dltotal > 0) {
        long p = (long)((dlnow * 100) / dltotal);
        if (p < 0) p = 0;
        if (p > 100) p = 100;
        pct = (int)(15 + (p * 50) / 100);
    }
    return aw_ui_pump_load(app, pct, (unsigned long)(dlnow > 0 ? dlnow : 0),
                           (unsigned long)(dltotal > 0 ? dltotal : 0),
                           app->load_stage[0] ? app->load_stage : "Loading");
}

typedef struct aw_rad_hdr {
    char     magic[4]; /* "AWC1" */
    uint32_t status;
    uint32_t is_tls;
    uint32_t created_epoch;
    uint16_t url_len;
    uint16_t ctype_len;
    uint16_t cenc_len;
    uint16_t pad;
    uint32_t body_len;
} aw_rad_hdr_t;

static uint32_t aw_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

typedef struct aw_mem {
    uint8_t *buf;
    size_t   len;
    size_t   cap;
    size_t   max_len;
    char     content_type[96];
    char     content_enc[32];
} aw_mem_t;

static size_t aw_write_cb(void *ptr, size_t size, size_t nmemb, void *ud) {
    aw_mem_t *m = (aw_mem_t *)ud;
    size_t n = size * nmemb;
    if (m->len + n > m->max_len) return 0;
    if (m->len + n + 1 > m->cap) {
        size_t nc = m->cap ? m->cap * 2 : 8192;
        while (nc < m->len + n + 1) nc *= 2;
        if (nc > m->max_len + 1) nc = m->max_len + 1;
        uint8_t *nb = (uint8_t *)realloc(m->buf, nc);
        if (!nb) return 0;
        m->buf = nb;
        m->cap = nc;
    }
    memcpy(m->buf + m->len, ptr, n);
    m->len += n;
    m->buf[m->len] = 0;
    return n;
}

static size_t aw_hdr_cb(char *buf, size_t size, size_t nmemb, void *ud) {
    aw_mem_t *m = (aw_mem_t *)ud;
    size_t n = size * nmemb;
    const char *end = buf + n;
    if (n >= 5 && strncasecmp(buf, "HTTP/", 5) == 0) {
        m->content_type[0] = 0;
        m->content_enc[0] = 0;
        return n;
    }
    if (n > 17 && strncasecmp(buf, "Content-Encoding:", 17) == 0) {
        const char *p = buf + 17;
        while (p < end && (*p == ' ' || *p == '\t')) p++;
        size_t k = 0;
        while (k + 1 < sizeof(m->content_enc) && p + k < end && p[k] && p[k] != '\r' && p[k] != '\n') {
            m->content_enc[k] = p[k]; k++;
        }
        m->content_enc[k] = 0;
    } else if (n > 13 && strncasecmp(buf, "Content-Type:", 13) == 0) {
        const char *p = buf + 13;
        while (p < end && (*p == ' ' || *p == '\t')) p++;
        size_t k = 0;
        while (k + 1 < sizeof(m->content_type) && p + k < end && p[k] && p[k] != '\r' && p[k] != '\n') {
            m->content_type[k] = p[k]; k++;
        }
        m->content_type[k] = 0;
    }
    return n;
}

static CURL   *g_aw_curl  = NULL;
static CURLSH *g_aw_share = NULL;
static CURLM  *g_aw_multi = NULL;

int aw_net_init(void) {
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) return -1;
    g_aw_share = curl_share_init();
    if (g_aw_share) {
        curl_share_setopt(g_aw_share, CURLSHOPT_SHARE, CURL_LOCK_DATA_DNS);
        curl_share_setopt(g_aw_share, CURLSHOPT_SHARE, CURL_LOCK_DATA_SSL_SESSION);
    }
    g_aw_curl = curl_easy_init();
    g_aw_multi = curl_multi_init();
    if (g_aw_multi) {
        curl_multi_setopt(g_aw_multi, CURLMOPT_PIPELINING, CURLPIPE_MULTIPLEX);
        curl_multi_setopt(g_aw_multi, CURLMOPT_MAX_TOTAL_CONNECTIONS, 4L);
        curl_multi_setopt(g_aw_multi, CURLMOPT_MAX_HOST_CONNECTIONS, 2L);
    }
    return 0;
}

void aw_net_shutdown(void) {
    if (g_aw_multi) { curl_multi_cleanup(g_aw_multi); g_aw_multi = NULL; }
    if (g_aw_curl)  { curl_easy_cleanup(g_aw_curl);   g_aw_curl  = NULL; }
    if (g_aw_share) { curl_share_cleanup(g_aw_share); g_aw_share = NULL; }
    curl_global_cleanup();
    unlink("/tmp/amigaweb_cookies.txt");
}

void aw_net_resp_free(aw_net_resp_t *r) {
    if (!r) return;
    free(r->body);
    memset(r, 0, sizeof(*r));
}

static uint32_t aw_now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec;
}

static void aw_http_free_slot(aw_app_t *app, int i) {
    aw_http_cache_entry_t *e = &app->http_cache[i];
    if (e->body) {
        if (app->http_cache_bytes >= e->body_len) app->http_cache_bytes -= e->body_len;
        else app->http_cache_bytes = 0;
        free(e->body);
    }
    free(e->url);
    free(e->ctype);
    free(e->cenc);
    memset(e, 0, sizeof(*e));
}

void aw_http_cache_clear(aw_app_t *app) {
    if (!app) return;
    for (int i = 0; i < AW_HTTP_CACHE_SLOTS; i++) {
        if (app->http_cache[i].url || app->http_cache[i].body) aw_http_free_slot(app, i);
    }
    app->http_cache_bytes = 0;
}

static uint32_t aw_url_hash32(const char *s) {
    uint32_t h = 2166136261U;
    if (!s) return 0;
    while (*s) { h ^= (uint32_t)(unsigned char)*s++; h *= 16777619U; }
    return h;
}

static void aw_http_cache_store(aw_app_t *app, const char *url, const aw_net_resp_t *r, bool write_rad);

static bool aw_http_cache_lookup(aw_app_t *app, const char *url, aw_net_resp_t *out) {
    if (!app || app->no_cache || !url) return false;
    uint32_t now_s = aw_now_sec();
    for (int i = 0; i < AW_HTTP_CACHE_SLOTS; i++) {
        aw_http_cache_entry_t *e = &app->http_cache[i];
        if (!e->url || !e->body) continue;
        if (strcmp(e->url, url) != 0) continue;
        if (now_s - e->created_sec > AW_HTTP_CACHE_TTL_SEC) {
            aw_http_free_slot(app, i);
            app->http_cache_evictions++;
            return false;
        }
        uint8_t *cp = (uint8_t *)malloc(e->body_len + 1U);
        if (!cp) return false;
        memcpy(cp, e->body, e->body_len);
        cp[e->body_len] = 0;
        e->last_tick = ++app->http_cache_tick;
        app->http_cache_hits++;
        out->body = cp;
        out->body_len = e->body_len;
        out->status = e->status;
        out->is_tls = e->is_tls;
        strcpy(out->http_ver, "CACHE");
        snprintf(out->content_type, sizeof(out->content_type), "%s", e->ctype ? e->ctype : "");
        snprintf(out->content_enc, sizeof(out->content_enc), "%s", e->cenc ? e->cenc : "identity");
        snprintf(out->final_url, sizeof(out->final_url), "%s", e->url);
        out->elapsed_ms = 0;
        aw_log_net(app, "GET", url, out->status, "CACHE", out->content_enc, out->body_len, 0);
        return true;
    }

    size_t item_cap = (app && app->http_item_cap) ? app->http_item_cap : AW_HTTP_CACHE_ITEM_DEF;
    /* Cross-process RAD: persistent RAM drive cache read-back */
    if (app->rad_cache_dir[0]) {
        char sp[128];
        snprintf(sp, sizeof(sp), "%s/%08x.awc", app->rad_cache_dir, (unsigned)aw_url_hash32(url));
        FILE *fp = fopen(sp, "rb");
        if (fp) {
            aw_rad_hdr_t hdr;
            bool ok = (fread(&hdr, 1, sizeof(hdr), fp) == sizeof(hdr) &&
                       memcmp(hdr.magic, "AWC1", 4) == 0 &&
                       hdr.body_len > 0 && hdr.body_len <= item_cap &&
                       hdr.url_len > 0 && hdr.url_len < AW_MAX_URL &&
                       hdr.ctype_len < sizeof(out->content_type) &&
                       hdr.cenc_len < sizeof(out->content_enc));
            if (ok) {
                uint32_t now_epoch = (uint32_t)time(NULL);
                if (now_epoch >= hdr.created_epoch && (now_epoch - hdr.created_epoch) > AW_HTTP_CACHE_TTL_SEC) {
                    ok = false;
                }
            }
            if (ok) {
                char ubuf[AW_MAX_URL];
                char ctbuf[sizeof(out->content_type)];
                char cebuf[sizeof(out->content_enc)];
                memset(ctbuf, 0, sizeof(ctbuf));
                memset(cebuf, 0, sizeof(cebuf));
                if (fread(ubuf, 1, hdr.url_len, fp) == hdr.url_len) {
                    ubuf[hdr.url_len] = 0;
                    if (strcmp(ubuf, url) == 0 &&
                        (hdr.ctype_len == 0 || fread(ctbuf, 1, hdr.ctype_len, fp) == hdr.ctype_len) &&
                        (hdr.cenc_len == 0 || fread(cebuf, 1, hdr.cenc_len, fp) == hdr.cenc_len)) {
                        uint8_t *body = (uint8_t *)malloc((size_t)hdr.body_len + 1U);
                        if (body && fread(body, 1, hdr.body_len, fp) == hdr.body_len) {
                            body[hdr.body_len] = 0;
                            fclose(fp);
                            out->body = body;
                            out->body_len = hdr.body_len;
                            out->status = (long)hdr.status;
                            out->is_tls = (hdr.is_tls != 0);
                            strcpy(out->http_ver, "RAD-CACHE");
                            snprintf(out->content_type, sizeof(out->content_type), "%s", ctbuf);
                            snprintf(out->content_enc, sizeof(out->content_enc), "%s", cebuf[0] ? cebuf : "identity");
                            snprintf(out->final_url, sizeof(out->final_url), "%s", url);
                            out->elapsed_ms = 0;
                            app->http_cache_hits++;
                            app->rad_cache_hits++;
                            aw_log_net(app, "GET", url, out->status, "RAD-CACHE", out->content_enc, out->body_len, 0);
                            aw_http_cache_store(app, url, out, false);
                            return true;
                        }
                        free(body);
                    }
                }
            }
            fclose(fp);
        }
    }
    return false;
}

static void aw_http_cache_store(aw_app_t *app, const char *url, const aw_net_resp_t *r, bool write_rad) {
    if (!app || app->no_cache || !url || !r || !r->body) return;
    size_t item_cap = app->http_item_cap ? app->http_item_cap : AW_HTTP_CACHE_ITEM_DEF;
    if (r->status != 200 || r->body_len == 0 || r->body_len > item_cap) return;
    size_t budget = app->http_cache_budget ? app->http_cache_budget : AW_HTTP_CACHE_DEF;
    if (r->body_len > budget) return;

    for (int i = 0; i < AW_HTTP_CACHE_SLOTS; i++) {
        if (app->http_cache[i].url && strcmp(app->http_cache[i].url, url) == 0) {
            aw_http_free_slot(app, i);
            break;
        }
    }
    while (app->http_cache_bytes + r->body_len > budget) {
        int victim = -1;
        uint32_t oldest = UINT32_MAX;
        for (int i = 0; i < AW_HTTP_CACHE_SLOTS; i++) {
            if (app->http_cache[i].body && app->http_cache[i].last_tick < oldest) {
                oldest = app->http_cache[i].last_tick;
                victim = i;
            }
        }
        if (victim < 0) break;
        aw_http_free_slot(app, victim);
        app->http_cache_evictions++;
    }
    int slot = -1;
    for (int i = 0; i < AW_HTTP_CACHE_SLOTS; i++) {
        if (!app->http_cache[i].body) { slot = i; break; }
    }
    if (slot < 0) {
        int victim = 0;
        uint32_t oldest = app->http_cache[0].last_tick;
        for (int i = 1; i < AW_HTTP_CACHE_SLOTS; i++) {
            if (app->http_cache[i].last_tick < oldest) { oldest = app->http_cache[i].last_tick; victim = i; }
        }
        aw_http_free_slot(app, victim);
        app->http_cache_evictions++;
        slot = victim;
    }
    uint8_t *copy = (uint8_t *)malloc(r->body_len + 1U);
    char *u = strdup(url);
    char *ct = strdup(r->content_type);
    char *ce = strdup(r->content_enc[0] ? r->content_enc : "identity");
    if (!copy || !u || !ct || !ce) {
        free(copy); free(u); free(ct); free(ce);
        return;
    }
    memcpy(copy, r->body, r->body_len);
    copy[r->body_len] = 0;
    aw_http_cache_entry_t *e = &app->http_cache[slot];
    e->url = u;
    e->ctype = ct;
    e->cenc = ce;
    e->body = copy;
    e->body_len = r->body_len;
    e->status = r->status;
    e->last_tick = ++app->http_cache_tick;
    e->created_sec = aw_now_sec();
    e->is_tls = r->is_tls;
    app->http_cache_bytes += r->body_len;

    /* Optional write-through binary .awc spill to RAD: extended RAM drive */
    if (write_rad && app->rad_cache_dir[0]) {
        size_t ul = strlen(url);
        size_t cl = strlen(ct);
        size_t el = strlen(ce);
        if (ul < AW_MAX_URL && cl < 96U && el < 32U) {
            mkdir(app->rad_cache_dir, 0755);
            char sp[128];
            snprintf(sp, sizeof(sp), "%s/%08x.awc", app->rad_cache_dir, (unsigned)aw_url_hash32(url));
            FILE *fp = fopen(sp, "wb");
            if (fp) {
                aw_rad_hdr_t hdr;
                memset(&hdr, 0, sizeof(hdr));
                memcpy(hdr.magic, "AWC1", 4);
                hdr.status = (uint32_t)r->status;
                hdr.is_tls = r->is_tls ? 1U : 0U;
                hdr.created_epoch = (uint32_t)time(NULL);
                hdr.url_len = (uint16_t)ul;
                hdr.ctype_len = (uint16_t)cl;
                hdr.cenc_len = (uint16_t)el;
                hdr.body_len = (uint32_t)r->body_len;
                (void)fwrite(&hdr, 1, sizeof(hdr), fp);
                (void)fwrite(url, 1, ul, fp);
                if (cl > 0) (void)fwrite(ct, 1, cl, fp);
                if (el > 0) (void)fwrite(ce, 1, el, fp);
                (void)fwrite(r->body, 1, r->body_len, fp);
                fclose(fp);
            }
        }
    }
}

void aw_map_local_path(const char *url, char *out, size_t cap) {
    const char *p = url;
    if (strncasecmp(p, "file://", 7) == 0) {
        p += 7;
        if (p[0] == '/' && (strncasecmp(p + 1, "SYS:", 4) == 0 ||
            strncasecmp(p + 1, "RAM:", 4) == 0 || strncasecmp(p + 1, "RAD", 3) == 0 ||
            strncasecmp(p + 1, "DH0:", 4) == 0 || strncasecmp(p + 1, "GDRIVE:", 7) == 0)) {
            p++;
        }
    }
    if (strncasecmp(p, "gdrive://", 9) == 0) {
        snprintf(out, cap, "/mnt/gdrive%s%s", (p[9] && p[9] != '/') ? "/" : "", p + 9);
    } else if (strncasecmp(p, "GDRIVE:", 7) == 0) {
        snprintf(out, cap, "/mnt/gdrive%s%s", (p[7] && p[7] != '/') ? "/" : "", p + 7);
    } else if (strncasecmp(p, "RAD0:", 5) == 0) {
        snprintf(out, cap, "/mnt/rad0%s%s", (p[5] && p[5] != '/') ? "/" : "", p + 5);
    } else if (strncasecmp(p, "RAD1:", 5) == 0) {
        snprintf(out, cap, "/mnt/rad1%s%s", (p[5] && p[5] != '/') ? "/" : "", p + 5);
    } else if (strncasecmp(p, "RAD2:", 5) == 0) {
        snprintf(out, cap, "/mnt/rad2%s%s", (p[5] && p[5] != '/') ? "/" : "", p + 5);
    } else if (strncasecmp(p, "RAD3:", 5) == 0) {
        snprintf(out, cap, "/mnt/rad3%s%s", (p[5] && p[5] != '/') ? "/" : "", p + 5);
    } else if (strncasecmp(p, "RAD:", 4) == 0) {
        snprintf(out, cap, "/mnt/rad0%s%s", (p[4] && p[4] != '/') ? "/" : "", p + 4);
    } else if (strncasecmp(p, "SYS:", 4) == 0) {
        snprintf(out, cap, "/sys%s%s", (p[4] && p[4] != '/') ? "/" : "", p + 4);
    } else if (strncasecmp(p, "RAM:", 4) == 0) {
        snprintf(out, cap, "/ram%s%s", (p[4] && p[4] != '/') ? "/" : "", p + 4);
    } else if (strncasecmp(p, "DH0:", 4) == 0) {
        snprintf(out, cap, "/sys%s%s", (p[4] && p[4] != '/') ? "/" : "", p + 4);
    } else {
        snprintf(out, cap, "%s", p);
    }
    /* Strip trailing slash unless root "/" */
    size_t n = strlen(out);
    while (n > 1 && out[n - 1] == '/') out[--n] = 0;
}

static bool aw_ext_ci(const char *p, const char *ext) {
    size_t pl = strlen(p), el = strlen(ext);
    return pl >= el && strcasecmp(p + pl - el, ext) == 0;
}

static const char *aw_guess_mime(const char *path) {
    if (aw_ext_ci(path, ".html") || aw_ext_ci(path, ".htm")) return "text/html";
    if (aw_ext_ci(path, ".css")) return "text/css";
    if (aw_ext_ci(path, ".js") || aw_ext_ci(path, ".mjs")) return "application/javascript";
    if (aw_ext_ci(path, ".svg") || aw_ext_ci(path, ".svgz")) return "image/svg+xml";
    if (aw_ext_ci(path, ".png")) return "image/png";
    if (aw_ext_ci(path, ".jpg") || aw_ext_ci(path, ".jpeg")) return "image/jpeg";
    if (aw_ext_ci(path, ".webp")) return "image/webp";
    if (aw_ext_ci(path, ".gif")) return "image/gif";
    if (aw_ext_ci(path, ".json")) return "application/json";
    if (aw_ext_ci(path, ".md") || aw_ext_ci(path, ".markdown")) return "text/markdown";
    if (aw_ext_ci(path, ".csv")) return "text/csv";
    if (aw_ext_ci(path, ".tsv")) return "text/tab-separated-values";
    if (aw_ext_ci(path, ".pdf")) return "application/pdf";
    if (aw_ext_ci(path, ".yaml") || aw_ext_ci(path, ".yml") || aw_ext_ci(path, ".toml")) return "text/plain";
    if (aw_ext_ci(path, ".rtf")) return "application/rtf";
    if (aw_ext_ci(path, ".docx")) return "application/vnd.openxmlformats-officedocument.wordprocessingml.document";
    if (aw_ext_ci(path, ".sqlite") || aw_ext_ci(path, ".sqlite3") || aw_ext_ci(path, ".db")) return "application/x-sqlite3";
    if (aw_ext_ci(path, ".txt") || aw_ext_ci(path, ".c") || aw_ext_ci(path, ".h") || aw_ext_ci(path, ".pas")) return "text/plain";
    return "application/octet-stream";
}

static int aw_fetch_local(aw_app_t *app, const char *url, aw_net_resp_t *out) {
    uint32_t t0 = aw_now_ms();
    char path[AW_MAX_URL];
    aw_map_local_path(url, path, sizeof(path));

    struct stat st;
    if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
        char *html = aw_dir_to_html(url, path);
        if (!html) { out->status = 500; return -1; }
        out->body = (uint8_t *)html;
        out->body_len = strlen(html);
        out->status = 200;
        strcpy(out->http_ver, "LOCAL");
        strcpy(out->content_type, "text/html");
        strcpy(out->content_enc, "none");
        snprintf(out->final_url, sizeof(out->final_url), "%s", url);
        out->elapsed_ms = aw_now_ms() - t0;
        aw_log_net(app, "DIR", url, 200, "local", "none", out->body_len, out->elapsed_ms);
        return 0;
    }

    FILE *fp = fopen(path, "rb");
    if (!fp) {
        snprintf(out->err, sizeof(out->err), "Cannot open %.140s", path);
        out->status = 404;
        aw_log_net(app, "FILE", url, 404, "local", "none", 0, aw_now_ms() - t0);
        return -1;
    }
    size_t max_sz = (app && app->low_mem) ? (2U * 1024U * 1024U) : (4U * 1024U * 1024U);
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz < 0) sz = 0;
    if ((size_t)sz > max_sz) sz = (long)max_sz;
    fseek(fp, 0, SEEK_SET);
    out->body = (uint8_t *)malloc((size_t)sz + 1);
    if (!out->body) { fclose(fp); return -1; }
    out->body_len = fread(out->body, 1, (size_t)sz, fp);
    out->body[out->body_len] = 0;
    fclose(fp);
    out->status = 200;
    strcpy(out->http_ver, "LOCAL");
    snprintf(out->final_url, sizeof(out->final_url), "%s", url);
    strcpy(out->content_type, aw_guess_mime(path));
    strcpy(out->content_enc, "none");
    out->elapsed_ms = aw_now_ms() - t0;
    aw_log_net(app, "FILE", url, 200, "local", "none", out->body_len, out->elapsed_ms);
    return 0;
}

static int aw_net_fetch_impl(aw_app_t *app, const char *url, const char *method,
                             const char *body_in, size_t body_in_len,
                             aw_net_resp_t *out, bool is_sub) {
    memset(out, 0, sizeof(*out));
    if (!url || !url[0]) return -1;
    if (strncasecmp(url, "file://", 7) == 0 ||
        strncasecmp(url, "gdrive://", 9) == 0 ||
        strncasecmp(url, "GDRIVE:", 7) == 0 ||
        strncasecmp(url, "RAD:", 4) == 0 ||
        strncasecmp(url, "RAD0:", 5) == 0 ||
        strncasecmp(url, "RAD1:", 5) == 0 ||
        strncasecmp(url, "RAD2:", 5) == 0 ||
        strncasecmp(url, "RAD3:", 5) == 0 ||
        strncasecmp(url, "SYS:", 4) == 0 ||
        strncasecmp(url, "RAM:", 4) == 0 ||
        strncasecmp(url, "DH0:", 4) == 0 ||
        url[0] == '/') {
        return aw_fetch_local(app, url, out);
    }

    bool is_ftp = (strncasecmp(url, "ftp://", 6) == 0);
    bool is_get = (!is_ftp && (!method || strcasecmp(method, "GET") == 0));
    if (is_get && aw_http_cache_lookup(app, url, out)) {
        return 0;
    }
    if (is_get && app && !app->no_cache) app->http_cache_misses++;
    uint32_t t0 = aw_now_ms();
    CURL *c = g_aw_curl ? g_aw_curl : curl_easy_init();
    if (!c) {
        strcpy(out->err, "curl_easy_init failed");
        return -1;
    }
    if (c == g_aw_curl) curl_easy_reset(c);
    aw_mem_t mem;
    memset(&mem, 0, sizeof(mem));
    mem.max_len = (app && app->low_mem) ? (2U * 1024U * 1024U) : (4U * 1024U * 1024U);

    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, is_sub ? 5L : 8L);
    curl_easy_setopt(c, CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4);
    curl_easy_setopt(c, CURLOPT_TCP_NODELAY, 1L);
    curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 65536L);
    curl_easy_setopt(c, CURLOPT_MAXCONNECTS, 12L);
    curl_easy_setopt(c, CURLOPT_DNS_CACHE_TIMEOUT, 600L);
    if (g_aw_share) curl_easy_setopt(c, CURLOPT_SHARE, g_aw_share);
    long ct = (app && app->net_connect_timeout >= 2) ? (long)app->net_connect_timeout : 10L;
    long xt = (app && app->net_xfer_timeout >= 5) ? (long)app->net_xfer_timeout : 30L;
    if (ct > 10L) ct = 10L;
    curl_easy_setopt(c, CURLOPT_TIMEOUT, is_sub ? (xt < 6L ? xt : 6L) : xt);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, is_sub ? (ct < 4L ? ct : 4L) : ct);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 512L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, is_sub ? 4L : 10L);
    if (is_sub) {
        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 1L);
    } else {
        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, aw_curl_xfer_cb);
        curl_easy_setopt(c, CURLOPT_XFERINFODATA, app);
    }
    curl_easy_setopt(c, CURLOPT_USERAGENT, aw_user_agent_str(app));
    if (app && app->net_proxy[0]) {
        curl_easy_setopt(c, CURLOPT_PROXY, app->net_proxy);
    }
    if (is_ftp) {
        curl_easy_setopt(c, CURLOPT_FTP_USE_EPSV, 0L);
        curl_easy_setopt(c, CURLOPT_FTP_SKIP_PASV_IP, 1L);
        curl_easy_setopt(c, CURLOPT_FORBID_REUSE, 1L);
    } else {
        curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "br, gzip, deflate");
        if (!is_sub) {
            curl_easy_setopt(c, CURLOPT_COOKIEFILE, "/tmp/amigaweb_cookies.txt");
            curl_easy_setopt(c, CURLOPT_COOKIEJAR, "/tmp/amigaweb_cookies.txt");
        }
        curl_easy_setopt(c, CURLOPT_HTTP_VERSION,
                         (app && app->use_http2) ? CURL_HTTP_VERSION_2TLS : CURL_HTTP_VERSION_1_1);
    }
    if (app && app->insecure_tls) {
        curl_easy_setopt(c, CURLOPT_CAINFO, "/dev/null");
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    } else {
        curl_easy_setopt(c, CURLOPT_CAINFO, aw_select_ca_bundle(app));
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    }
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, aw_write_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &mem);
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, aw_hdr_cb);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &mem);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, out->err);
    if (!is_ftp && method && strcasecmp(method, "POST") == 0) {
        curl_easy_setopt(c, CURLOPT_POST, 1L);
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, body_in ? body_in : "");
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)body_in_len);
    }
    CURLcode rc = CURLE_OK;
    bool can_retry = (!is_sub && !is_ftp && (!method || strcasecmp(method, "GET") == 0));
    bool upgraded_ca = false;
    int max_attempts = can_retry ? 2 : 1;
    CURLM *lm = curl_multi_init();
    for (int attempt = 0; attempt < max_attempts; attempt++) {
        if (app && app->load_cancel) { rc = CURLE_ABORTED_BY_CALLBACK; break; }
        if (lm) {
            int still = 0;
            CURLMcode mc = curl_multi_add_handle(lm, c);
            if (mc == CURLM_OK) {
                rc = CURLE_OK;
                do {
                    mc = curl_multi_perform(lm, &still);
                    if (app && aw_ui_pump_load(app, -1, (unsigned long)mem.len, 0,
                                               is_sub ? "Resources" : (mem.len > 0 ? "Receiving" : "Connecting")) != 0) {
                        rc = CURLE_ABORTED_BY_CALLBACK;
                        break;
                    }
                    if (still > 0 && mc == CURLM_OK) {
                        int numfds = 0;
                        curl_multi_wait(lm, NULL, 0, 15, &numfds);
                    }
                } while (still > 0 && mc == CURLM_OK);
                if (rc != CURLE_ABORTED_BY_CALLBACK) {
                    int msgs = 0;
                    CURLMsg *msg;
                    while ((msg = curl_multi_info_read(lm, &msgs)) != NULL) {
                        if (msg->msg == CURLMSG_DONE && msg->easy_handle == c) {
                            rc = msg->data.result;
                        }
                    }
                }
                curl_multi_remove_handle(lm, c);
            } else {
                rc = curl_easy_perform(c);
            }
        } else {
            rc = curl_easy_perform(c);
        }
        if (rc == CURLE_OK || rc == CURLE_ABORTED_BY_CALLBACK) break;
        if (app && !app->insecure_tls && !app->use_full_ca && !upgraded_ca &&
            (rc == CURLE_PEER_FAILED_VERIFICATION || rc == CURLE_SSL_CACERT_BADFILE)) {
            upgraded_ca = true;
            app->use_full_ca = true;
            fprintf(stderr, "[AMIGAWEB-CA] Upgrading from ca-fast.crt to full ca-certificates.crt\n");
            fflush(stderr);
            curl_easy_setopt(c, CURLOPT_CAINFO, AW_CA_FULL);
            curl_easy_setopt(c, CURLOPT_FRESH_CONNECT, 1L);
            mem.len = 0;
            if (mem.buf) mem.buf[0] = 0;
            mem.content_type[0] = 0;
            mem.content_enc[0] = 0;
            out->err[0] = 0;
            attempt--;
            continue;
        }
        if (!can_retry || attempt >= max_attempts - 1 ||
            (rc != CURLE_COULDNT_CONNECT && rc != CURLE_RECV_ERROR &&
             rc != CURLE_SEND_ERROR && rc != CURLE_SSL_CONNECT_ERROR &&
             rc != CURLE_GOT_NOTHING && rc != CURLE_OPERATION_TIMEDOUT &&
             rc != CURLE_HTTP2 && rc != CURLE_HTTP2_STREAM)) {
            break;
        }
        fprintf(stderr, "[AMIGAWEB-RETRY] attempt=%d rc=%d (%s) url=%s\n",
                attempt + 1, (int)rc, out->err[0] ? out->err : curl_easy_strerror(rc), url);
        fflush(stderr);
        curl_easy_setopt(c, CURLOPT_FRESH_CONNECT, 1L);
        curl_easy_setopt(c, CURLOPT_FORBID_REUSE, 1L);
        if (rc == CURLE_HTTP2 || rc == CURLE_HTTP2_STREAM || attempt == 1) {
            curl_easy_setopt(c, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_1);
        }
        mem.len = 0;
        if (mem.buf) mem.buf[0] = 0;
        mem.content_type[0] = 0;
        mem.content_enc[0] = 0;
        out->err[0] = 0;
    }
    if (lm) curl_multi_cleanup(lm);
    long hv = 0;
    char *eff = NULL;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &out->status);
    curl_easy_getinfo(c, CURLINFO_HTTP_VERSION, &hv);
    curl_easy_getinfo(c, CURLINFO_EFFECTIVE_URL, &eff);
    snprintf(out->final_url, sizeof(out->final_url), "%s", eff ? eff : url);

    if (is_ftp) {
        strcpy(out->http_ver, "FTP");
        out->is_tls = false;
        size_t fl = strlen(out->final_url);
        if (fl > 0 && out->final_url[fl - 1] == '/') {
            strcpy(out->content_type, "text/x-ftp-listing");
        } else {
            strcpy(out->content_type, aw_guess_mime(out->final_url));
        }
        strcpy(out->content_enc, "binary");
    } else {
        if (hv == CURL_HTTP_VERSION_2_0 || hv == CURL_HTTP_VERSION_2TLS) strcpy(out->http_ver, "HTTP/2");
        else if (hv == CURL_HTTP_VERSION_1_0) strcpy(out->http_ver, "HTTP/1.0");
        else strcpy(out->http_ver, "HTTP/1.1");
        out->is_tls = (strncasecmp(out->final_url, "https://", 8) == 0);
        snprintf(out->content_type, sizeof(out->content_type), "%s", mem.content_type);
        snprintf(out->content_enc, sizeof(out->content_enc), "%s", mem.content_enc[0] ? mem.content_enc : "identity");
    }

    /* Trim doubling slack so unused memory returns to allocator immediately */
    if (mem.buf && mem.len + 1 < mem.cap) {
        uint8_t *shrunk = (uint8_t *)realloc(mem.buf, mem.len + 1);
        if (shrunk) mem.buf = shrunk;
    }
    out->body = mem.buf;
    out->body_len = mem.len;
    out->elapsed_ms = aw_now_ms() - t0;
    if (c == g_aw_curl) curl_easy_reset(c);
    else curl_easy_cleanup(c);

    aw_log_net(app, is_ftp ? "FTP" : (method ? method : "GET"), url, out->status,
               out->http_ver, out->content_enc, out->body_len, out->elapsed_ms);
    if (rc != CURLE_OK) {
        if (!out->err[0]) snprintf(out->err, sizeof(out->err), "%s", curl_easy_strerror(rc));
        return -1;
    }
    if (is_get) {
        aw_http_cache_store(app, url, out, true);
        if (out->final_url[0] && strcmp(out->final_url, url) != 0) {
            aw_http_cache_store(app, out->final_url, out, false);
        }
    }
    return 0;
}

int aw_net_fetch(aw_app_t *app, const char *url, const char *method,
                 const char *body_in, size_t body_in_len, aw_net_resp_t *out) {
    return aw_net_fetch_impl(app, url, method, body_in, body_in_len, out, false);
}

int aw_net_fetch_sub(aw_app_t *app, const char *url, aw_net_resp_t *out) {
    return aw_net_fetch_impl(app, url, "GET", NULL, 0, out, true);
}

static bool aw_same_origin(const char *u1, const char *u2) {
    if (!u1 || !u2 || !u1[0] || !u2[0]) return false;
    const char *s1 = strstr(u1, "://");
    const char *s2 = strstr(u2, "://");
    if (!s1 || !s2) return false;
    size_t sl1 = (size_t)(s1 - u1), sl2 = (size_t)(s2 - u2);
    if (sl1 != sl2 || strncasecmp(u1, u2, sl1) != 0) return false;
    const char *h1 = s1 + 3, *h2 = s2 + 3;
    const char *e1 = strchr(h1, '/');
    const char *e2 = strchr(h2, '/');
    size_t hl1 = e1 ? (size_t)(e1 - h1) : strlen(h1);
    size_t hl2 = e2 ? (size_t)(e2 - h2) : strlen(h2);
    return (hl1 == hl2 && strncasecmp(h1, h2, hl1) == 0);
}

static bool aw_http_cache_has(aw_app_t *app, const char *url) {
    if (!app || app->no_cache || !url || !url[0]) return false;
    uint32_t now_s = aw_now_sec();
    for (int i = 0; i < AW_HTTP_CACHE_SLOTS; i++) {
        aw_http_cache_entry_t *e = &app->http_cache[i];
        if (e->url && e->body && strcmp(e->url, url) == 0) {
            if (now_s - e->created_sec <= AW_HTTP_CACHE_TTL_SEC) return true;
        }
    }
    if (app->rad_cache_dir[0]) {
        char sp[128];
        snprintf(sp, sizeof(sp), "%s/%08x.awc", app->rad_cache_dir, (unsigned)aw_url_hash32(url));
        if (access(sp, R_OK) == 0) return true;
    }
    return false;
}

typedef struct aw_pf_slot {
    CURL       *easy;
    const char *url;
    aw_mem_t    mem;
    uint32_t    t0;
    bool        active;
} aw_pf_slot_t;

void aw_net_prefetch_batch(aw_app_t *app, const char **urls, int count) {
    if (!app || !urls || count <= 0 || !g_aw_multi) return;
    const char *page_url = (app->active_tab >= 0 && app->active_tab < app->tab_count)
                           ? app->tabs[app->active_tab].url : "";
    const char *todo[32];
    int todo_cnt = 0;
    for (int i = 0; i < count && todo_cnt < 32; i++) {
        const char *u = urls[i];
        if (!u || !u[0]) continue;
        if (strncasecmp(u, "http://", 7) != 0 && strncasecmp(u, "https://", 8) != 0) continue;
        /* Keep same-origin HTTPS subresources on g_aw_curl's warm keep-alive TLS socket! */
        if (page_url[0] && strncasecmp(u, "https://", 8) == 0 && aw_same_origin(u, page_url)) continue;
        if (aw_http_cache_has(app, u)) continue;
        bool dup = false;
        for (int j = 0; j < todo_cnt; j++) {
            if (strcmp(todo[j], u) == 0) { dup = true; break; }
        }
        if (!dup) todo[todo_cnt++] = u;
    }
    /* A single cross-origin URL is cheaper on g_aw_curl's keep-alive pool */
    if (todo_cnt < 2) return;

    const int max_conc = (app && app->low_mem) ? 2 : 4;
    aw_pf_slot_t slots[4];
    memset(slots, 0, sizeof(slots));
    size_t max_item = app->http_item_cap ? app->http_item_cap : AW_HTTP_CACHE_ITEM_DEF;
    const char *ca = aw_select_ca_bundle(app);
    bool is_local = (page_url[0] && (strstr(page_url, "://10.0.2.2") != NULL ||
                     strstr(page_url, "://127.0.0.1") != NULL ||
                     strstr(page_url, "://localhost") != NULL));
    uint32_t deadline = aw_now_ms() + (is_local ? 45000U : 7000U);
    int next_idx = 0;
    int in_flight = 0;

    while ((next_idx < todo_cnt || in_flight > 0) && (int32_t)(deadline - aw_now_ms()) > 0) {
        for (int s = 0; s < max_conc && next_idx < todo_cnt; s++) {
            if (slots[s].active) continue;
            CURL *e = curl_easy_init();
            if (!e) { next_idx++; continue; }
            aw_pf_slot_t *ps = &slots[s];
            memset(ps, 0, sizeof(*ps));
            ps->easy = e;
            ps->url = todo[next_idx++];
            ps->mem.max_len = max_item;
            ps->t0 = aw_now_ms();
            ps->active = true;

            curl_easy_setopt(e, CURLOPT_URL, ps->url);
            curl_easy_setopt(e, CURLOPT_NOSIGNAL, 1L);
            curl_easy_setopt(e, CURLOPT_FOLLOWLOCATION, 1L);
            curl_easy_setopt(e, CURLOPT_MAXREDIRS, 5L);
            curl_easy_setopt(e, CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4);
            curl_easy_setopt(e, CURLOPT_TCP_NODELAY, 1L);
            curl_easy_setopt(e, CURLOPT_BUFFERSIZE, 32768L);
            curl_easy_setopt(e, CURLOPT_DNS_CACHE_TIMEOUT, 600L);
            if (g_aw_share) curl_easy_setopt(e, CURLOPT_SHARE, g_aw_share);
            curl_easy_setopt(e, CURLOPT_TIMEOUT, 7L);
            curl_easy_setopt(e, CURLOPT_CONNECTTIMEOUT, 4L);
            curl_easy_setopt(e, CURLOPT_ACCEPT_ENCODING, "br, gzip, deflate");
            curl_easy_setopt(e, CURLOPT_USERAGENT, aw_user_agent_str(app));
            if (app->net_proxy[0]) curl_easy_setopt(e, CURLOPT_PROXY, app->net_proxy);
            curl_easy_setopt(e, CURLOPT_HTTP_VERSION,
                             app->use_http2 ? CURL_HTTP_VERSION_2TLS : CURL_HTTP_VERSION_1_1);
            if (app->insecure_tls) {
                curl_easy_setopt(e, CURLOPT_CAINFO, "/dev/null");
                curl_easy_setopt(e, CURLOPT_SSL_VERIFYPEER, 0L);
                curl_easy_setopt(e, CURLOPT_SSL_VERIFYHOST, 0L);
            } else {
                curl_easy_setopt(e, CURLOPT_CAINFO, ca);
                curl_easy_setopt(e, CURLOPT_SSL_VERIFYPEER, 1L);
                curl_easy_setopt(e, CURLOPT_SSL_VERIFYHOST, 2L);
            }
            curl_easy_setopt(e, CURLOPT_WRITEFUNCTION, aw_write_cb);
            curl_easy_setopt(e, CURLOPT_WRITEDATA, &ps->mem);
            curl_easy_setopt(e, CURLOPT_HEADERFUNCTION, aw_hdr_cb);
            curl_easy_setopt(e, CURLOPT_HEADERDATA, &ps->mem);
            curl_easy_setopt(e, CURLOPT_PRIVATE, ps);
            if (curl_multi_add_handle(g_aw_multi, e) == CURLM_OK) {
                in_flight++;
            } else {
                curl_easy_cleanup(e);
                ps->active = false;
                ps->easy = NULL;
            }
        }
        if (in_flight <= 0) break;
        int still = 0;
        curl_multi_perform(g_aw_multi, &still);
        if (app && app->load_active) {
            int done_n = next_idx - in_flight;
            int pct = todo_cnt > 0 ? (72 + (done_n * 20) / todo_cnt) : 85;
            if (aw_ui_pump_load(app, pct, (unsigned long)done_n, (unsigned long)todo_cnt, "Images") != 0) {
                for (int s = 0; s < max_conc; s++) {
                    if (slots[s].active && slots[s].easy) {
                        curl_multi_remove_handle(g_aw_multi, slots[s].easy);
                        curl_easy_cleanup(slots[s].easy);
                        free(slots[s].mem.buf);
                        slots[s].active = false;
                        slots[s].easy = NULL;
                    }
                }
                in_flight = 0;
                break;
            }
        }
        int msgs = 0;
        CURLMsg *msg;
        while ((msg = curl_multi_info_read(g_aw_multi, &msgs)) != NULL) {
            if (msg->msg != CURLMSG_DONE) continue;
            CURL *e = msg->easy_handle;
            aw_pf_slot_t *ps = NULL;
            curl_easy_getinfo(e, CURLINFO_PRIVATE, &ps);
            CURLcode rc = msg->data.result;
            if (ps && ps->active) {
                long status = 0, hv = 0;
                char *eff = NULL;
                curl_easy_getinfo(e, CURLINFO_RESPONSE_CODE, &status);
                curl_easy_getinfo(e, CURLINFO_HTTP_VERSION, &hv);
                curl_easy_getinfo(e, CURLINFO_EFFECTIVE_URL, &eff);
                uint32_t ms = aw_now_ms() - ps->t0;
                const char *pv = (hv == CURL_HTTP_VERSION_2_0 || hv == CURL_HTTP_VERSION_2TLS) ? "H2-PF" : "PF";
                if (rc == CURLE_OK && status == 200 && ps->mem.buf && ps->mem.len > 0) {
                    aw_net_resp_t r;
                    memset(&r, 0, sizeof(r));
                    r.status = status;
                    r.body = ps->mem.buf;
                    r.body_len = ps->mem.len;
                    r.is_tls = (strncasecmp(eff ? eff : ps->url, "https://", 8) == 0);
                    snprintf(r.http_ver, sizeof(r.http_ver), "%s", pv);
                    snprintf(r.content_type, sizeof(r.content_type), "%s", ps->mem.content_type);
                    snprintf(r.content_enc, sizeof(r.content_enc), "%s",
                             ps->mem.content_enc[0] ? ps->mem.content_enc : "identity");
                    snprintf(r.final_url, sizeof(r.final_url), "%s", eff ? eff : ps->url);
                    aw_http_cache_store(app, ps->url, &r, true);
                    if (r.final_url[0] && strcmp(r.final_url, ps->url) != 0) {
                        aw_http_cache_store(app, r.final_url, &r, false);
                    }
                    aw_log_net(app, "GET", ps->url, status, pv, r.content_enc, r.body_len, ms);
                } else {
                    aw_log_net(app, "GET", ps->url, status, pv, "skip", ps->mem.len, ms);
                }
                free(ps->mem.buf);
                ps->mem.buf = NULL;
                ps->active = false;
                ps->easy = NULL;
            }
            curl_multi_remove_handle(g_aw_multi, e);
            curl_easy_cleanup(e);
            in_flight--;
        }
        if (still > 0 && (int32_t)(deadline - aw_now_ms()) > 0) {
            int numfds = 0;
            curl_multi_poll(g_aw_multi, NULL, 0, 50, &numfds);
        }
    }

    /* Guarantee zero dangling handles on deadline/early exit */
    for (int s = 0; s < max_conc; s++) {
        if (slots[s].active && slots[s].easy) {
            curl_multi_remove_handle(g_aw_multi, slots[s].easy);
            curl_easy_cleanup(slots[s].easy);
            free(slots[s].mem.buf);
            slots[s].active = false;
            slots[s].easy = NULL;
            slots[s].mem.buf = NULL;
        }
    }
}

static size_t aw_dl_write_cb(void *ptr, size_t size, size_t nmemb, void *ud) {
    return fwrite(ptr, size, nmemb, (FILE *)ud);
}

static void aw_url_filename(const char *url, char *out, size_t cap) {
    const char *slash = strrchr(url, '/');
    const char *name = slash ? slash + 1 : url;
    size_t k = 0;
    while (name[k] && name[k] != '?' && name[k] != '#' && k + 1 < cap) {
        out[k] = name[k]; k++;
    }
    out[k] = 0;
    if (!out[0]) snprintf(out, cap, "download.bin");
}

int aw_net_download(aw_app_t *app, const char *url, char *saved_path, size_t cap, size_t *out_bytes) {
    if (out_bytes) *out_bytes = 0;
    aw_refresh_downloads_dir(app);
    mkdir(app->downloads_dir_posix, 0755);
    char fname[96];
    aw_url_filename(url, fname, sizeof(fname));
    char dest[320];
    snprintf(dest, sizeof(dest), "%s/%s", app->downloads_dir_posix, fname);

    uint32_t t0 = aw_now_ms();
    FILE *fp = fopen(dest, "wb");
    if (!fp) {
        aw_log_console(app, 'E', "Download failed: cannot open destination file");
        return -1;
    }
    CURL *c = g_aw_curl ? g_aw_curl : curl_easy_init();
    if (!c) { fclose(fp); return -1; }
    if (c == g_aw_curl) curl_easy_reset(c);
    char errbuf[256] = "";
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4);
    curl_easy_setopt(c, CURLOPT_TCP_NODELAY, 1L);
    curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 65536L);
    curl_easy_setopt(c, CURLOPT_MAXCONNECTS, 12L);
    if (g_aw_share) curl_easy_setopt(c, CURLOPT_SHARE, g_aw_share);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, aw_user_agent_str(app));
    if (app && app->net_proxy[0]) curl_easy_setopt(c, CURLOPT_PROXY, app->net_proxy);
    if (strncasecmp(url, "ftp://", 6) == 0) {
        curl_easy_setopt(c, CURLOPT_FTP_USE_EPSV, 0L);
        curl_easy_setopt(c, CURLOPT_FTP_SKIP_PASV_IP, 1L);
        curl_easy_setopt(c, CURLOPT_FORBID_REUSE, 1L);
    } else {
        curl_easy_setopt(c, CURLOPT_COOKIEFILE, "/tmp/amigaweb_cookies.txt");
        curl_easy_setopt(c, CURLOPT_COOKIEJAR, "/tmp/amigaweb_cookies.txt");
        curl_easy_setopt(c, CURLOPT_HTTP_VERSION,
                         (app && app->use_http2) ? CURL_HTTP_VERSION_2TLS : CURL_HTTP_VERSION_1_1);
    }
    if (app && app->insecure_tls) {
        curl_easy_setopt(c, CURLOPT_CAINFO, "/dev/null");
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    } else {
        curl_easy_setopt(c, CURLOPT_CAINFO, aw_select_ca_bundle(app));
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    }
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, aw_dl_write_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, fp);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, aw_curl_xfer_cb);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, app);
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errbuf);
    if (app) {
        app->load_active = true;
        app->load_cancel = false;
        app->load_pct = 5;
        snprintf(app->load_stage, sizeof(app->load_stage), "Downloading");
    }
    CURLcode rc = curl_easy_perform(c);
    if (app && !app->insecure_tls && !app->use_full_ca &&
        (rc == CURLE_PEER_FAILED_VERIFICATION || rc == CURLE_SSL_CACERT_BADFILE)) {
        app->use_full_ca = true;
        fprintf(stderr, "[AMIGAWEB-CA] Upgrading download from ca-fast.crt to full ca-certificates.crt\n");
        fflush(stderr);
        fseek(fp, 0, SEEK_SET);
        if (ftruncate(fileno(fp), 0) != 0) { /* ignore */ }
        curl_easy_setopt(c, CURLOPT_CAINFO, AW_CA_FULL);
        curl_easy_setopt(c, CURLOPT_FRESH_CONNECT, 1L);
        errbuf[0] = 0;
        rc = curl_easy_perform(c);
    }
    long status = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    if (app) { app->load_active = false; app->load_pct = 0; app->load_cancel = false; }
    if (c == g_aw_curl) curl_easy_reset(c);
    else curl_easy_cleanup(c);
    long sz = ftell(fp);
    fclose(fp);
    if (sz < 0) sz = 0;

    if (saved_path && cap) snprintf(saved_path, cap, "%s", dest);
    if (out_bytes) *out_bytes = (size_t)sz;
    {
        bool dl_ok = (rc == CURLE_OK && (strncasecmp(url, "ftp://", 6) == 0 ? sz >= 0 : (status >= 200 && status < 400)));
        aw_record_download(app, fname, dest, (size_t)sz, dl_ok, dl_ok ? "Saved" : "Failed");
    }
    aw_log_net(app, "DL", url, status, strncasecmp(url, "ftp://", 6) == 0 ? "FTP" : "HTTP",
               "stream", (size_t)sz, aw_now_ms() - t0);
    if (rc != CURLE_OK) {
        char m[200];
        snprintf(m, sizeof(m), "Download error: %s", errbuf[0] ? errbuf : curl_easy_strerror(rc));
        aw_log_console(app, 'E', m);
        return -1;
    }
    char okm[320];
    snprintf(okm, sizeof(okm), "Downloaded %s (%ld bytes) -> %s", fname, sz, app->downloads_dir_amiga);
    aw_log_console(app, 'I', okm);
    return 0;
}

int aw_net_ws_roundtrip(aw_app_t *app, const char *ws_url, const char *msg, char *reply, size_t cap) {
    if (!ws_url || !msg || !reply || cap == 0) return -1;
    reply[0] = 0;
    CURL *c = curl_easy_init();
    if (!c) return -1;
    curl_easy_setopt(c, CURLOPT_URL, ws_url);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECT_ONLY, 2L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    if (app && app->insecure_tls) {
        curl_easy_setopt(c, CURLOPT_CAINFO, "/dev/null");
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
    } else {
        curl_easy_setopt(c, CURLOPT_CAINFO, aw_select_ca_bundle(app));
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    }
    CURLcode rc = curl_easy_perform(c);
    if (app && !app->insecure_tls && !app->use_full_ca &&
        (rc == CURLE_PEER_FAILED_VERIFICATION || rc == CURLE_SSL_CACERT_BADFILE)) {
        app->use_full_ca = true;
        fprintf(stderr, "[AMIGAWEB-CA] Upgrading WebSocket from ca-fast.crt to full ca-certificates.crt\n");
        fflush(stderr);
        curl_easy_setopt(c, CURLOPT_CAINFO, AW_CA_FULL);
        curl_easy_setopt(c, CURLOPT_FRESH_CONNECT, 1L);
        rc = curl_easy_perform(c);
    }
    if (rc != CURLE_OK) {
        char em[192];
        snprintf(em, sizeof(em), "WebSocket connect error: %s", curl_easy_strerror(rc));
        aw_log_console(app, 'E', em);
        curl_easy_cleanup(c);
        return -1;
    }
    size_t sent = 0, rlen = 0;
    rc = curl_ws_send(c, msg, strlen(msg), &sent, 0, CURLWS_TEXT);
    if (rc == CURLE_OK) {
        const struct curl_ws_frame *meta = NULL;
        for (int tries = 0; tries < 30; tries++) {
            rc = curl_ws_recv(c, reply, cap - 1, &rlen, &meta);
            if (rc == CURLE_OK) { reply[rlen] = 0; break; }
            if (rc != CURLE_AGAIN) break;
            struct timespec ts = { 0, 20000000L };
            nanosleep(&ts, NULL);
        }
    }
    size_t cl = 0;
    curl_ws_send(c, "", 0, &cl, 0, CURLWS_CLOSE);
    curl_easy_cleanup(c);
    aw_log_net(app, "WS", ws_url, rc == CURLE_OK ? 101 : 0, "RFC6455", "text", rlen, 0);
    return (rc == CURLE_OK && rlen > 0) ? 0 : -1;
}
