#include "aerion.h"

#include <ctype.h>
#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define AE_FAST_CA    "/etc/ssl/certs/ca-fast.crt"
#define AE_DEFAULT_CA "/etc/ssl/certs/ca-certificates.crt"
#define AE_GMAIL_SCOPES "https://mail.google.com/ https://www.googleapis.com/auth/contacts https://www.googleapis.com/auth/userinfo.email"

typedef struct ae_buf {
    char  *data;
    size_t len;
    size_t cap;
} ae_buf_t;

static size_t ae_write_cb(void *ptr, size_t sz, size_t nm, void *ud) {
    ae_buf_t *b = (ae_buf_t *)ud;
    size_t add = sz * nm;
    if (b->len + add + 1 > b->cap) {
        size_t nc = b->cap ? b->cap * 2 : 4096;
        while (nc < b->len + add + 1) nc *= 2;
        if (nc > 4U * 1024U * 1024U) return 0;
        char *nb = (char *)realloc(b->data, nc);
        if (!nb) return 0;
        b->data = nb;
        b->cap = nc;
    }
    memcpy(b->data + b->len, ptr, add);
    b->len += add;
    b->data[b->len] = '\0';
    return add;
}

static void ae_buf_free(ae_buf_t *b) {
    if (b->data) free(b->data);
    b->data = NULL;
    b->len = b->cap = 0;
}

void aerion_net_init(void) {
    (void)curl_global_init(CURL_GLOBAL_DEFAULT);
}

void aerion_net_shutdown(void) {
    curl_global_cleanup();
}

static const char *ae_ca_path(void) {
    if (access(AE_FAST_CA, R_OK) == 0) return AE_FAST_CA;
    if (access(AE_DEFAULT_CA, R_OK) == 0) return AE_DEFAULT_CA;
    return NULL;
}

/* ==================== Tiny JSON string/int extractor ==================== */

static bool json_get_str(const char *json, const char *key, char *out, size_t out_sz) {
    if (!json || !key || !out || out_sz == 0) return false;
    out[0] = '\0';
    char pat[96];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = json;
    while ((p = strstr(p, pat)) != NULL) {
        p += strlen(pat);
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (*p != ':') continue;
        p++;
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (*p != '"') return false;
        p++;
        size_t oi = 0;
        while (*p && *p != '"' && oi + 1 < out_sz) {
            if (*p == '\\' && p[1]) {
                p++;
                if (*p == 'n') out[oi++] = '\n';
                else if (*p == 'r') out[oi++] = '\r';
                else if (*p == 't') out[oi++] = '\t';
                else if (*p == '"' || *p == '\\' || *p == '/') out[oi++] = *p;
                else if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) {
                    unsigned int cp = 0;
                    if (sscanf(p + 1, "%4x", &cp) == 1 && cp < 128U) out[oi++] = (char)cp;
                    else out[oi++] = '?';
                    p += 4;
                } else {
                    out[oi++] = *p;
                }
            } else {
                out[oi++] = *p;
            }
            p++;
        }
        out[oi] = '\0';
        return true;
    }
    return false;
}

static long json_get_long(const char *json, const char *key, long defv) {
    if (!json || !key) return defv;
    char pat[96];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = json;
    while ((p = strstr(p, pat)) != NULL) {
        p += strlen(pat);
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (*p != ':') continue;
        p++;
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        return strtol(p, NULL, 10);
    }
    return defv;
}

/* ==================== Base64 / Base64URL ==================== */

static int b64_val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

static size_t b64_decode(const char *src, uint8_t *dst, size_t max_dst) {
    if (!src || !dst || max_dst == 0) return 0;
    size_t di = 0;
    int buf = 0, bits = 0;
    for (const char *p = src; *p; p++) {
        if (*p == '=' || *p == '\r' || *p == '\n' || *p == ' ') continue;
        int v = b64_val(*p);
        if (v < 0) continue;
        buf = (buf << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (di < max_dst) dst[di++] = (uint8_t)((buf >> bits) & 0xFF);
        }
    }
    return di;
}

static char *b64url_encode(const uint8_t *src, size_t len) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    size_t cap = ((len + 2) / 3) * 4 + 4;
    char *out = (char *)malloc(cap);
    if (!out) return NULL;
    size_t oi = 0;
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = (uint32_t)src[i] << 16;
        if (i + 1 < len) v |= (uint32_t)src[i + 1] << 8;
        if (i + 2 < len) v |= (uint32_t)src[i + 2];
        out[oi++] = tbl[(v >> 18) & 63];
        out[oi++] = tbl[(v >> 12) & 63];
        if (i + 1 < len) out[oi++] = tbl[(v >> 6) & 63];
        if (i + 2 < len) out[oi++] = tbl[v & 63];
    }
    out[oi] = '\0';
    return out;
}

/* ==================== HTML to Readable Text + Tracking Stripper ==================== */

static bool is_tracker_img(const char *tag, size_t tlen) {
    if (tlen > 512) return false;
    char tmp[520];
    memcpy(tmp, tag, tlen);
    tmp[tlen] = '\0';
    for (size_t i = 0; i < tlen; i++) tmp[i] = (char)tolower((unsigned char)tmp[i]);
    if (strstr(tmp, "width=\"1\"") || strstr(tmp, "width='1'") || strstr(tmp, "width=1") ||
        strstr(tmp, "height=\"1\"") || strstr(tmp, "height='1'") || strstr(tmp, "height=1")) {
        return true;
    }
    if (strstr(tmp, "open.track") || strstr(tmp, "mailtrack") || strstr(tmp, "beacon") ||
        strstr(tmp, "pixel") || strstr(tmp, "wf/open") || strstr(tmp, "track/open") ||
        strstr(tmp, "utm_source=")) {
        return true;
    }
    return false;
}

void aerion_html_to_readable(const char *html, char *out, size_t out_sz, int *trackers_blocked) {
    if (trackers_blocked) *trackers_blocked = 0;
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!html || !html[0]) return;
    size_t oi = 0;
    bool in_skip = false;
    int blocked = 0;
    const char *p = html;
    while (*p && oi + 2 < out_sz) {
        if (*p == '<') {
            const char *end = strchr(p, '>');
            if (!end) break;
            size_t tlen = (size_t)(end - p + 1);
            if (strncasecmp(p, "<script", 7) == 0 || strncasecmp(p, "<style", 6) == 0) {
                in_skip = true;
            } else if (strncasecmp(p, "</script", 8) == 0 || strncasecmp(p, "</style", 7) == 0) {
                in_skip = false;
            } else if (!in_skip) {
                if (strncasecmp(p, "<img", 4) == 0) {
                    if (is_tracker_img(p, tlen)) {
                        blocked++;
                    } else if (oi + 10 < out_sz) {
                        memcpy(out + oi, "[Image] ", 8);
                        oi += 8;
                    }
                } else if (strncasecmp(p, "<br", 3) == 0 || strncasecmp(p, "</p", 3) == 0 ||
                           strncasecmp(p, "</div", 5) == 0 || strncasecmp(p, "</h", 3) == 0 ||
                           strncasecmp(p, "<li", 3) == 0 || strncasecmp(p, "</tr", 4) == 0) {
                    if (oi > 0 && out[oi - 1] != '\n') out[oi++] = '\n';
                    if (strncasecmp(p, "<li", 3) == 0 && oi + 3 < out_sz) {
                        out[oi++] = '*'; out[oi++] = ' ';
                    }
                }
            }
            p = end + 1;
            continue;
        }
        if (in_skip) { p++; continue; }
        if (*p == '&') {
            if (strncmp(p, "&amp;", 5) == 0)       { out[oi++] = '&'; p += 5; continue; }
            if (strncmp(p, "&lt;", 4) == 0)        { out[oi++] = '<'; p += 4; continue; }
            if (strncmp(p, "&gt;", 4) == 0)        { out[oi++] = '>'; p += 4; continue; }
            if (strncmp(p, "&quot;", 6) == 0)      { out[oi++] = '"'; p += 6; continue; }
            if (strncmp(p, "&nbsp;", 6) == 0)      { out[oi++] = ' '; p += 6; continue; }
            if (strncmp(p, "&#39;", 5) == 0)       { out[oi++] = '\''; p += 5; continue; }
        }
        if (*p == '\r') { p++; continue; }
        if (*p == '\n' && oi > 0 && out[oi - 1] == '\n') { p++; continue; }
        out[oi++] = *p++;
    }
    out[oi] = '\0';
    if (trackers_blocked) *trackers_blocked = blocked;
}

/* ==================== HTTP Helper (libcurl + mbedTLS) ==================== */

static int ae_http(const char *method, const char *url, const char *bearer,
                   const char *ctype, const char *body, ae_buf_t *out, long *status_out) {
    CURL *ch = curl_easy_init();
    if (!ch) return -1;
    struct curl_slist *hdrs = NULL;
    char ahdr[640], chdr[128];
    if (bearer && bearer[0]) {
        snprintf(ahdr, sizeof(ahdr), "Authorization: Bearer %s", bearer);
        hdrs = curl_slist_append(hdrs, ahdr);
    }
    if (ctype && ctype[0]) {
        snprintf(chdr, sizeof(chdr), "Content-Type: %s", ctype);
        hdrs = curl_slist_append(hdrs, chdr);
    }
    curl_easy_setopt(ch, CURLOPT_URL, url);
    curl_easy_setopt(ch, CURLOPT_CUSTOMREQUEST, method);
    if (hdrs) curl_easy_setopt(ch, CURLOPT_HTTPHEADER, hdrs);
    if (body) {
        curl_easy_setopt(ch, CURLOPT_POSTFIELDS, body);
        curl_easy_setopt(ch, CURLOPT_POSTFIELDSIZE, (long)strlen(body));
    }
    curl_easy_setopt(ch, CURLOPT_WRITEFUNCTION, ae_write_cb);
    curl_easy_setopt(ch, CURLOPT_WRITEDATA, out);
    curl_easy_setopt(ch, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(ch, CURLOPT_TIMEOUT, 25L);
    curl_easy_setopt(ch, CURLOPT_FOLLOWLOCATION, 1L);
    const char *ca = ae_ca_path();
    if (ca) curl_easy_setopt(ch, CURLOPT_CAINFO, ca);

    CURLcode rc = curl_easy_perform(ch);
    long st = 0;
    curl_easy_getinfo(ch, CURLINFO_RESPONSE_CODE, &st);
    if (status_out) *status_out = st;
    if (hdrs) curl_slist_free_all(hdrs);
    curl_easy_cleanup(ch);
    return (rc == CURLE_OK) ? 0 : -1;
}

/* ==================== Google OAuth2 (Shared with ENVARC:GDrive) ==================== */

int aerion_google_load_shared_creds(aerion_account_t *a) {
    if (!a) return -1;
    FILE *f = fopen(AERION_GDRIVE_CFG, "r");
    if (!f) return -1;
    char line[768];
    int got = 0;
    while (fgets(line, sizeof(line), f)) {
        aerion_str_trim(line);
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq++ = '\0';
        aerion_str_trim(line);
        aerion_str_trim(eq);
        if (strcmp(line, "client_id") == 0 && !a->client_id[0] && eq[0]) {
            snprintf(a->client_id, sizeof(a->client_id), "%s", eq);
            got++;
        } else if (strcmp(line, "client_secret") == 0 && !a->client_secret[0] && eq[0]) {
            snprintf(a->client_secret, sizeof(a->client_secret), "%s", eq);
            got++;
        }
    }
    fclose(f);
    return got > 0 ? 0 : -1;
}

int aerion_google_device_auth_start(aerion_account_t *a, char *err_out, size_t err_sz) {
    if (!a) return -1;
    if (!a->client_id[0]) aerion_google_load_shared_creds(a);
    if (!a->client_id[0]) {
        if (err_out) snprintf(err_out, err_sz, "Set client_id in ENVARC:Aerion/accounts.ini (or GDrive)");
        return -1;
    }
    char post[768];
    snprintf(post, sizeof(post), "client_id=%s&scope=%s", a->client_id, AE_GMAIL_SCOPES);
    ae_buf_t resp = { 0 };
    long st = 0;
    int rc = ae_http("POST", a->device_url[0] ? a->device_url : "https://oauth2.googleapis.com/device/code",
                     NULL, "application/x-www-form-urlencoded", post, &resp, &st);
    if (rc != 0 || !resp.data || st < 200 || st >= 300) {
        if (err_out) snprintf(err_out, err_sz, "Device auth HTTP %ld", st);
        ae_buf_free(&resp);
        return -1;
    }
    json_get_str(resp.data, "device_code", a->device_code, sizeof(a->device_code));
    json_get_str(resp.data, "user_code", a->user_code, sizeof(a->user_code));
    json_get_str(resp.data, "verification_url", a->verify_url, sizeof(a->verify_url));
    if (!a->verify_url[0]) json_get_str(resp.data, "verification_uri", a->verify_url, sizeof(a->verify_url));
    ae_buf_free(&resp);
    snprintf(a->status, sizeof(a->status), "Enter code %s at %s", a->user_code, a->verify_url);
    return a->device_code[0] ? 0 : -1;
}

int aerion_google_device_auth_poll(aerion_account_t *a, char *err_out, size_t err_sz) {
    if (!a || !a->device_code[0]) {
        if (err_out) snprintf(err_out, err_sz, "No pending device authorization");
        return -1;
    }
    char post[1024];
    snprintf(post, sizeof(post),
             "client_id=%s&client_secret=%s&device_code=%s&grant_type=urn:ietf:params:oauth:grant-type:device_code",
             a->client_id, a->client_secret, a->device_code);
    ae_buf_t resp = { 0 };
    long st = 0;
    int rc = ae_http("POST", a->token_url[0] ? a->token_url : "https://oauth2.googleapis.com/token",
                     NULL, "application/x-www-form-urlencoded", post, &resp, &st);
    if (rc == 0 && resp.data && st >= 200 && st < 300) {
        json_get_str(resp.data, "access_token", a->access_token, sizeof(a->access_token));
        char rt[256] = "";
        if (json_get_str(resp.data, "refresh_token", rt, sizeof(rt)) && rt[0]) {
            snprintf(a->refresh_token, sizeof(a->refresh_token), "%s", rt);
        }
        long exp_in = json_get_long(resp.data, "expires_in", 3600);
        a->token_expiry = (long)time(NULL) + exp_in;
        a->device_code[0] = '\0';
        snprintf(a->status, sizeof(a->status), "Google OAuth2 Connected");
        ae_buf_free(&resp);
        return 0;
    }
    char err[96] = "";
    if (resp.data) json_get_str(resp.data, "error", err, sizeof(err));
    if (err_out) snprintf(err_out, err_sz, "%s (HTTP %ld)", err[0] ? err : "auth pending", st);
    ae_buf_free(&resp);
    return -1;
}

int aerion_google_refresh_token(aerion_account_t *a, char *err_out, size_t err_sz) {
    if (!a || !a->refresh_token[0]) {
        if (err_out) snprintf(err_out, err_sz, "No refresh_token configured");
        return -1;
    }
    if (!a->client_id[0]) aerion_google_load_shared_creds(a);
    char post[1024];
    snprintf(post, sizeof(post),
             "client_id=%s&client_secret=%s&refresh_token=%s&grant_type=refresh_token",
             a->client_id, a->client_secret, a->refresh_token);
    ae_buf_t resp = { 0 };
    long st = 0;
    int rc = ae_http("POST", a->token_url[0] ? a->token_url : "https://oauth2.googleapis.com/token",
                     NULL, "application/x-www-form-urlencoded", post, &resp, &st);
    if (rc == 0 && resp.data && st >= 200 && st < 300) {
        json_get_str(resp.data, "access_token", a->access_token, sizeof(a->access_token));
        long exp_in = json_get_long(resp.data, "expires_in", 3600);
        a->token_expiry = (long)time(NULL) + exp_in;
        ae_buf_free(&resp);
        return 0;
    }
    if (err_out) snprintf(err_out, err_sz, "OAuth2 refresh HTTP %ld", st);
    ae_buf_free(&resp);
    return -1;
}

static int ensure_google_token(aerion_account_t *a, char *err_out, size_t err_sz) {
    if (!a) return -1;
    long now = (long)time(NULL);
    if (a->access_token[0] && (a->token_expiry == 0 || now < a->token_expiry - 60)) return 0;
    if (a->refresh_token[0]) return aerion_google_refresh_token(a, err_out, err_sz);
    if (a->access_token[0]) return 0;
    if (err_out) snprintf(err_out, err_sz, "Not authenticated with Google OAuth2");
    return -1;
}

/* ==================== Gmail REST API v1 Sync & Send ==================== */

static void gmail_extract_header(const char *msg_json, const char *hdr_name, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    char pat[64];
    snprintf(pat, sizeof(pat), "\"name\":\"%s\"", hdr_name);
    const char *p = strstr(msg_json, pat);
    if (!p) {
        snprintf(pat, sizeof(pat), "\"name\": \"%s\"", hdr_name);
        p = strstr(msg_json, pat);
    }
    if (!p) return;
    json_get_str(p, "value", out, out_sz);
}

int aerion_gmail_sync(aerion_app_t *app, int acc_idx, char *msg_out, size_t msg_sz) {
    if (!app || acc_idx < 0 || acc_idx >= app->account_count) return -1;
    aerion_account_t *a = &app->accounts[acc_idx];
    char err[128] = "";
    if (ensure_google_token(a, err, sizeof(err)) != 0) {
        snprintf(a->status, sizeof(a->status), "%s", err);
        if (msg_out) snprintf(msg_out, msg_sz, "Gmail auth required: %s", err);
        return -1;
    }

    char url[320];
    snprintf(url, sizeof(url), "%s/users/me/messages?maxResults=20",
             a->gmail_api_base[0] ? a->gmail_api_base : "https://gmail.googleapis.com/gmail/v1");
    ae_buf_t list_buf = { 0 };
    long st = 0;
    if (ae_http("GET", url, a->access_token, NULL, NULL, &list_buf, &st) != 0 ||
        !list_buf.data || st < 200 || st >= 300) {
        if (msg_out) snprintf(msg_out, msg_sz, "Gmail list failed (HTTP %ld)", st);
        ae_buf_free(&list_buf);
        return -1;
    }

    int fetched = 0;
    const char *p = list_buf.data;
    while (fetched < 15 && (p = strstr(p, "\"id\"")) != NULL) {
        char mid[64] = "";
        if (!json_get_str(p, "id", mid, sizeof(mid)) || !mid[0]) { p += 4; continue; }
        p += 4;
        /* Skip duplicates */
        bool dup = false;
        for (int i = 0; i < app->msg_count; i++) {
            if (app->msgs[i].used && strcmp(app->msgs[i].id, mid) == 0) { dup = true; break; }
        }
        if (dup || app->msg_count >= AERION_MAX_MSGS) continue;

        snprintf(url, sizeof(url), "%s/users/me/messages/%s?format=full",
                 a->gmail_api_base[0] ? a->gmail_api_base : "https://gmail.googleapis.com/gmail/v1", mid);
        ae_buf_t mb = { 0 };
        long mst = 0;
        if (ae_http("GET", url, a->access_token, NULL, NULL, &mb, &mst) == 0 && mb.data && mst >= 200 && mst < 300) {
            aerion_msg_t *m = &app->msgs[app->msg_count++];
            memset(m, 0, sizeof(*m));
            m->used = true;
            m->account_idx = acc_idx;
            m->folder_role = FLD_INBOX;
            snprintf(m->folder_name, sizeof(m->folder_name), "INBOX");
            snprintf(m->id, sizeof(m->id), "%s", mid);
            json_get_str(mb.data, "threadId", m->thread_id, sizeof(m->thread_id));
            if (strstr(mb.data, "\"UNREAD\"")) m->flags |= MSG_UNREAD;
            if (strstr(mb.data, "\"STARRED\"")) m->flags |= MSG_STARRED;
            if (strstr(mb.data, "\"SENT\"")) { m->folder_role = FLD_SENT; snprintf(m->folder_name, sizeof(m->folder_name), "Sent"); }
            else if (strstr(mb.data, "\"DRAFT\"")) { m->folder_role = FLD_DRAFTS; m->flags |= MSG_DRAFT; }
            else if (strstr(mb.data, "\"TRASH\"")) { m->folder_role = FLD_TRASH; }

            gmail_extract_header(mb.data, "From", m->from_addr, sizeof(m->from_addr));
            snprintf(m->from_name, sizeof(m->from_name), "%s", m->from_addr);
            char *lt = strchr(m->from_name, '<');
            if (lt) { *lt = '\0'; aerion_str_trim(m->from_name); }
            gmail_extract_header(mb.data, "To", m->to, sizeof(m->to));
            gmail_extract_header(mb.data, "Subject", m->subject, sizeof(m->subject));
            gmail_extract_header(mb.data, "Date", m->date_str, sizeof(m->date_str));
            m->timestamp = (long)time(NULL);

            char snip[512] = "";
            json_get_str(mb.data, "snippet", snip, sizeof(snip));
            char b64data[3072] = "";
            const char *bp = strstr(mb.data, "\"body\"");
            if (bp && json_get_str(bp, "data", b64data, sizeof(b64data)) && b64data[0]) {
                size_t dl = b64_decode(b64data, (uint8_t *)m->body_plain, sizeof(m->body_plain) - 1);
                m->body_plain[dl] = '\0';
            } else {
                snprintf(m->body_plain, sizeof(m->body_plain), "%s", snip);
            }
            if (strstr(m->body_plain, "<html") || strstr(m->body_plain, "<div") || strstr(m->body_plain, "<img")) {
                snprintf(m->body_html, sizeof(m->body_html), "%s", m->body_plain);
                aerion_html_to_readable(m->body_html, m->rendered, sizeof(m->rendered), &m->trackers_blocked);
                if (m->trackers_blocked > 0) m->flags |= MSG_TRACKERS_STRIPPED;
            } else {
                snprintf(m->rendered, sizeof(m->rendered), "%s", m->body_plain);
            }
            fetched++;
        }
        ae_buf_free(&mb);
    }
    ae_buf_free(&list_buf);
    a->last_sync_ts = (long)time(NULL);
    snprintf(a->status, sizeof(a->status), "Synced %d new via Gmail API", fetched);
    aerion_rebuild_folders(app);
    aerion_apply_filter(app);
    aerion_store_save_messages(app);
    if (msg_out) snprintf(msg_out, msg_sz, "Gmail sync OK: %d new message(s)", fetched);
    return fetched;
}

int aerion_gmail_send(aerion_app_t *app, int acc_idx, const aerion_compose_t *c, char *msg_out, size_t msg_sz) {
    if (!app || !c || acc_idx < 0 || acc_idx >= app->account_count) return -1;
    aerion_account_t *a = &app->accounts[acc_idx];
    char err[128] = "";
    if (ensure_google_token(a, err, sizeof(err)) != 0) {
        if (msg_out) snprintf(msg_out, msg_sz, "%s", err);
        return -1;
    }
    char rfc[6144];
    snprintf(rfc, sizeof(rfc),
             "From: %s <%s>\r\nTo: %s\r\n%s%s%sSubject: %s\r\nMIME-Version: 1.0\r\n"
             "Content-Type: text/plain; charset=UTF-8\r\n\r\n%s\r\n%s%s",
             a->name[0] ? a->name : a->email, a->email,
             c->to,
             c->cc[0] ? "Cc: " : "", c->cc[0] ? c->cc : "", c->cc[0] ? "\r\n" : "",
             c->subject, c->body,
             a->signature[0] ? "\r\n-- \r\n" : "", a->signature);
    char *raw = b64url_encode((const uint8_t *)rfc, strlen(rfc));
    if (!raw) return -1;
    size_t jcap = strlen(raw) + 32;
    char *jbody = (char *)malloc(jcap);
    if (!jbody) { free(raw); return -1; }
    snprintf(jbody, jcap, "{\"raw\":\"%s\"}", raw);
    free(raw);

    char url[320];
    snprintf(url, sizeof(url), "%s/users/me/messages/send",
             a->gmail_api_base[0] ? a->gmail_api_base : "https://gmail.googleapis.com/gmail/v1");
    ae_buf_t resp = { 0 };
    long st = 0;
    int rc = ae_http("POST", url, a->access_token, "application/json", jbody, &resp, &st);
    free(jbody);
    ae_buf_free(&resp);
    if (rc == 0 && st >= 200 && st < 300) {
        if (msg_out) snprintf(msg_out, msg_sz, "Sent via Gmail API");
        return 0;
    }
    if (msg_out) snprintf(msg_out, msg_sz, "Gmail send HTTP %ld", st);
    return -1;
}

/* ==================== Google People API v1 Contact Sync ==================== */

int aerion_google_contacts_sync(aerion_app_t *app, int acc_idx, char *msg_out, size_t msg_sz) {
    if (!app || acc_idx < 0 || acc_idx >= app->account_count) return -1;
    aerion_account_t *a = &app->accounts[acc_idx];
    char err[128] = "";
    if (ensure_google_token(a, err, sizeof(err)) != 0) {
        if (msg_out) snprintf(msg_out, msg_sz, "Google Contacts auth required: %s", err);
        return -1;
    }
    char url[384];
    snprintf(url, sizeof(url),
             "%s/people/me/connections?personFields=names,emailAddresses,phoneNumbers,organizations&pageSize=200",
             a->people_api_base[0] ? a->people_api_base : "https://people.googleapis.com/v1");
    ae_buf_t resp = { 0 };
    long st = 0;
    if (ae_http("GET", url, a->access_token, NULL, NULL, &resp, &st) != 0 ||
        !resp.data || st < 200 || st >= 300) {
        if (msg_out) snprintf(msg_out, msg_sz, "People API failed (HTTP %ld)", st);
        ae_buf_free(&resp);
        return -1;
    }

    int added = 0;
    const char *p = resp.data;
    while ((p = strstr(p, "\"resourceName\"")) != NULL) {
        const char *next = strstr(p + 14, "\"resourceName\"");
        size_t span = next ? (size_t)(next - p) : strlen(p);
        char *chunk = (char *)malloc(span + 1);
        if (!chunk) break;
        memcpy(chunk, p, span);
        chunk[span] = '\0';

        char res[80] = "", name[64] = "", email[96] = "", phone[36] = "", org[64] = "";
        json_get_str(chunk, "resourceName", res, sizeof(res));
        const char *np = strstr(chunk, "\"names\"");
        if (np) json_get_str(np, "displayName", name, sizeof(name));
        const char *ep = strstr(chunk, "\"emailAddresses\"");
        if (ep) json_get_str(ep, "value", email, sizeof(email));
        const char *pp = strstr(chunk, "\"phoneNumbers\"");
        if (pp) json_get_str(pp, "value", phone, sizeof(phone));
        const char *op = strstr(chunk, "\"organizations\"");
        if (op) json_get_str(op, "name", org, sizeof(org));
        free(chunk);

        if (email[0] && aerion_add_contact(app, name, email, phone, org, CONTACT_GOOGLE, res) >= 0) {
            added++;
        }
        p += 14;
    }
    ae_buf_free(&resp);
    aerion_store_save_contacts(app);
    if (msg_out) snprintf(msg_out, msg_sz, "Synced %d Google contact(s)", added);
    return added;
}

int aerion_google_contact_create(aerion_app_t *app, int acc_idx, const aerion_contact_t *ct, char *msg_out, size_t msg_sz) {
    if (!app || !ct || acc_idx < 0 || acc_idx >= app->account_count) return -1;
    aerion_account_t *a = &app->accounts[acc_idx];
    char err[128] = "";
    if (ensure_google_token(a, err, sizeof(err)) != 0) {
        if (msg_out) snprintf(msg_out, msg_sz, "%s", err);
        return -1;
    }
    char body[512];
    snprintf(body, sizeof(body),
             "{\"names\":[{\"givenName\":\"%s\"}],\"emailAddresses\":[{\"value\":\"%s\"}]}",
             ct->name, ct->email);
    char url[320];
    snprintf(url, sizeof(url), "%s/people:createContact",
             a->people_api_base[0] ? a->people_api_base : "https://people.googleapis.com/v1");
    ae_buf_t resp = { 0 };
    long st = 0;
    int rc = ae_http("POST", url, a->access_token, "application/json", body, &resp, &st);
    ae_buf_free(&resp);
    if (rc == 0 && st >= 200 && st < 300) {
        if (msg_out) snprintf(msg_out, msg_sz, "Created contact in Google Account");
        return 0;
    }
    if (msg_out) snprintf(msg_out, msg_sz, "Create contact HTTP %ld", st);
    return -1;
}

/* ==================== IMAPS / SMTPS / CardDAV (libcurl) ==================== */

int aerion_imap_sync(aerion_app_t *app, int acc_idx, char *msg_out, size_t msg_sz) {
    if (!app || acc_idx < 0 || acc_idx >= app->account_count) return -1;
    aerion_account_t *a = &app->accounts[acc_idx];
    if (!a->imap_host[0]) {
        if (msg_out) snprintf(msg_out, msg_sz, "No IMAP host configured");
        return -1;
    }
    CURL *ch = curl_easy_init();
    if (!ch) return -1;
    char url[256];
    snprintf(url, sizeof(url), "%s://%s:%u/INBOX",
             a->imap_tls ? "imaps" : "imap", a->imap_host, (unsigned)(a->imap_port ? a->imap_port : 993));
    ae_buf_t resp = { 0 };
    curl_easy_setopt(ch, CURLOPT_URL, url);
    curl_easy_setopt(ch, CURLOPT_USERNAME, a->email);
    if (a->auth_type == AUTH_OAUTH2_GOOGLE && a->access_token[0]) {
        curl_easy_setopt(ch, CURLOPT_XOAUTH2_BEARER, a->access_token);
    } else if (a->password[0]) {
        curl_easy_setopt(ch, CURLOPT_PASSWORD, a->password);
    } else {
        curl_easy_cleanup(ch);
        if (msg_out) snprintf(msg_out, msg_sz, "IMAP credentials needed for %s", a->email);
        return -1;
    }
    curl_easy_setopt(ch, CURLOPT_WRITEFUNCTION, ae_write_cb);
    curl_easy_setopt(ch, CURLOPT_WRITEDATA, &resp);
    curl_easy_setopt(ch, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(ch, CURLOPT_TIMEOUT, 20L);
    const char *ca = ae_ca_path();
    if (ca) curl_easy_setopt(ch, CURLOPT_CAINFO, ca);
    CURLcode rc = curl_easy_perform(ch);
    curl_easy_cleanup(ch);
    ae_buf_free(&resp);
    if (rc == CURLE_OK) {
        a->last_sync_ts = (long)time(NULL);
        snprintf(a->status, sizeof(a->status), "IMAP connected (%s)", a->imap_host);
        if (msg_out) snprintf(msg_out, msg_sz, "IMAP sync OK (%s)", a->imap_host);
        return 0;
    }
    snprintf(a->status, sizeof(a->status), "IMAP: %s", curl_easy_strerror(rc));
    if (msg_out) snprintf(msg_out, msg_sz, "IMAP %s: %s", a->imap_host, curl_easy_strerror(rc));
    return -1;
}

typedef struct smtp_read_ctx {
    const char *data;
    size_t      len;
    size_t      off;
} smtp_read_ctx_t;

static size_t smtp_payload_cb(char *ptr, size_t sz, size_t nm, void *ud) {
    smtp_read_ctx_t *ctx = (smtp_read_ctx_t *)ud;
    size_t max = sz * nm;
    if (ctx->off >= ctx->len) return 0;
    size_t take = ctx->len - ctx->off;
    if (take > max) take = max;
    memcpy(ptr, ctx->data + ctx->off, take);
    ctx->off += take;
    return take;
}

int aerion_smtp_send(aerion_app_t *app, int acc_idx, const aerion_compose_t *c, char *msg_out, size_t msg_sz) {
    if (!app || !c || acc_idx < 0 || acc_idx >= app->account_count) return -1;
    aerion_account_t *a = &app->accounts[acc_idx];
    if (!a->smtp_host[0] || (!a->password[0] && !a->access_token[0])) {
        if (msg_out) snprintf(msg_out, msg_sz, "SMTP credentials not configured");
        return -1;
    }
    char rfc[6144];
    snprintf(rfc, sizeof(rfc),
             "From: %s <%s>\r\nTo: %s\r\nSubject: %s\r\nMIME-Version: 1.0\r\n"
             "Content-Type: text/plain; charset=UTF-8\r\n\r\n%s\r\n",
             a->name[0] ? a->name : a->email, a->email, c->to, c->subject, c->body);
    smtp_read_ctx_t rctx = { rfc, strlen(rfc), 0 };

    CURL *ch = curl_easy_init();
    if (!ch) return -1;
    char url[256];
    snprintf(url, sizeof(url), "%s://%s:%u",
             a->smtp_tls && a->smtp_port == 465 ? "smtps" : "smtp",
             a->smtp_host, (unsigned)(a->smtp_port ? a->smtp_port : 587));
    struct curl_slist *rcpts = curl_slist_append(NULL, c->to);
    if (c->cc[0]) rcpts = curl_slist_append(rcpts, c->cc);
    curl_easy_setopt(ch, CURLOPT_URL, url);
    curl_easy_setopt(ch, CURLOPT_USE_SSL, (long)CURLUSESSL_ALL);
    curl_easy_setopt(ch, CURLOPT_USERNAME, a->email);
    if (a->auth_type == AUTH_OAUTH2_GOOGLE && a->access_token[0]) {
        curl_easy_setopt(ch, CURLOPT_XOAUTH2_BEARER, a->access_token);
    } else {
        curl_easy_setopt(ch, CURLOPT_PASSWORD, a->password);
    }
    curl_easy_setopt(ch, CURLOPT_MAIL_FROM, a->email);
    curl_easy_setopt(ch, CURLOPT_MAIL_RCPT, rcpts);
    curl_easy_setopt(ch, CURLOPT_READFUNCTION, smtp_payload_cb);
    curl_easy_setopt(ch, CURLOPT_READDATA, &rctx);
    curl_easy_setopt(ch, CURLOPT_UPLOAD, 1L);
    curl_easy_setopt(ch, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(ch, CURLOPT_TIMEOUT, 20L);
    const char *ca = ae_ca_path();
    if (ca) curl_easy_setopt(ch, CURLOPT_CAINFO, ca);
    CURLcode rc = curl_easy_perform(ch);
    curl_slist_free_all(rcpts);
    curl_easy_cleanup(ch);
    if (rc == CURLE_OK) {
        if (msg_out) snprintf(msg_out, msg_sz, "Sent via SMTP (%s)", a->smtp_host);
        return 0;
    }
    if (msg_out) snprintf(msg_out, msg_sz, "SMTP error: %s", curl_easy_strerror(rc));
    return -1;
}

int aerion_carddav_sync(aerion_app_t *app, int acc_idx, char *msg_out, size_t msg_sz) {
    if (!app || acc_idx < 0 || acc_idx >= app->account_count) return -1;
    aerion_account_t *a = &app->accounts[acc_idx];
    if (!a->carddav_url[0]) {
        if (msg_out) snprintf(msg_out, msg_sz, "No CardDAV URL configured");
        return -1;
    }
    if (a->provider == PROV_GMAIL) {
        return aerion_google_contacts_sync(app, acc_idx, msg_out, msg_sz);
    }
    ae_buf_t resp = { 0 };
    long st = 0;
    int rc = ae_http("REPORT", a->carddav_url, a->access_token, "application/xml",
                     "<c:addressbook-query xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:carddav\">"
                     "<d:prop><d:getetag/><c:address-data/></d:prop></c:addressbook-query>",
                     &resp, &st);
    ae_buf_free(&resp);
    if (rc == 0 && st >= 200 && st < 300) {
        if (msg_out) snprintf(msg_out, msg_sz, "CardDAV sync HTTP %ld", st);
        return 0;
    }
    if (msg_out) snprintf(msg_out, msg_sz, "CardDAV HTTP %ld", st);
    return -1;
}

int aerion_sync_account(aerion_app_t *app, int acc_idx, char *msg_out, size_t msg_sz) {
    if (!app || acc_idx < 0 || acc_idx >= app->account_count) return -1;
    aerion_account_t *a = &app->accounts[acc_idx];
    if (a->use_gmail_api && a->provider == PROV_GMAIL) {
        int r = aerion_gmail_sync(app, acc_idx, msg_out, msg_sz);
        if (r >= 0) return r;
    }
    return aerion_imap_sync(app, acc_idx, msg_out, msg_sz);
}

int aerion_send_compose(aerion_app_t *app, char *msg_out, size_t msg_sz) {
    if (!app) return -1;
    const aerion_compose_t *c = &app->comp;
    if (!c->to[0]) {
        if (msg_out) snprintf(msg_out, msg_sz, "Recipient (To) is required");
        return -1;
    }
    int ai = (c->account_idx >= 0 && c->account_idx < app->account_count) ? c->account_idx : 0;
    aerion_account_t *a = &app->accounts[ai];

    int net_rc = -1;
    char net_msg[128] = "";
    if (a->use_gmail_api && a->access_token[0]) {
        net_rc = aerion_gmail_send(app, ai, c, net_msg, sizeof(net_msg));
    } else if (a->password[0] || a->access_token[0]) {
        net_rc = aerion_smtp_send(app, ai, c, net_msg, sizeof(net_msg));
    }

    /* Always store copy in local Sent folder */
    if (app->msg_count < AERION_MAX_MSGS) {
        aerion_msg_t *m = &app->msgs[app->msg_count++];
        memset(m, 0, sizeof(*m));
        m->used = true;
        m->account_idx = ai;
        m->folder_role = FLD_SENT;
        snprintf(m->folder_name, sizeof(m->folder_name), "Sent");
        snprintf(m->id, sizeof(m->id), "local-%ld", (long)time(NULL));
        snprintf(m->thread_id, sizeof(m->thread_id), "thr-%ld", (long)time(NULL));
        snprintf(m->from_name, sizeof(m->from_name), "%s", a->name[0] ? a->name : "Me");
        snprintf(m->from_addr, sizeof(m->from_addr), "%s", a->email);
        snprintf(m->to, sizeof(m->to), "%s", c->to);
        snprintf(m->cc, sizeof(m->cc), "%s", c->cc);
        snprintf(m->subject, sizeof(m->subject), "%s", c->subject[0] ? c->subject : "(no subject)");
        snprintf(m->date_str, sizeof(m->date_str), "Just now");
        m->timestamp = (long)time(NULL);
        snprintf(m->body_plain, sizeof(m->body_plain), "%s", c->body);
        snprintf(m->rendered, sizeof(m->rendered), "%s", c->body);
        for (int k = 0; k < c->attach_count && k < AERION_MAX_ATTACH; k++) {
            m->attach[k].used = true;
            snprintf(m->attach[k].path, sizeof(m->attach[k].path), "%s", c->attach_paths[k]);
            const char *sl = strrchr(c->attach_paths[k], '/');
            snprintf(m->attach[k].filename, sizeof(m->attach[k].filename), "%s", sl ? sl + 1 : c->attach_paths[k]);
            m->attach_count++;
            m->flags |= MSG_HAS_ATTACH;
        }
        aerion_rebuild_folders(app);
        aerion_apply_filter(app);
        aerion_store_save_messages(app);
    }

    if (msg_out) {
        if (net_rc == 0) snprintf(msg_out, msg_sz, "%s & saved to Sent", net_msg);
        else snprintf(msg_out, msg_sz, "Saved to Sent (offline: %s)", net_msg[0] ? net_msg : "no live creds");
    }
    return 0;
}
