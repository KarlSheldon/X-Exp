#include "github.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __AMIGA__
#include <proto/exec.h>
#include <proto/dos.h>
#include <dos/dos.h>
#include <utility/tagitem.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <proto/bsdsocket.h>
#include <libraries/amisslmaster.h>
#include <amissl/tags.h>
#include <proto/amisslmaster.h>
#include <proto/amissl.h>
#include <openssl/ssl.h>
#include <openssl/tls1.h>
#else
#include <errno.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

static GhHttpFn g_custom_http = NULL;

void gh_set_http_fn(GhHttpFn fn)
{
    g_custom_http = fn;
}

static void trim_crlf(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
}

static int gh_str_icmp(const char *a, const char *b)
{
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static int gh_str_nicmp(const char *a, const char *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i) {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb) return ca - cb;
        if (ca == 0) return 0;
    }
    return 0;
}

static void read_env_token(char *dst, size_t cap)
{
    if (!dst || cap == 0 || dst[0] != '\0') return;
#ifdef __AMIGA__
    if (DOSBase) {
        LONG len = GetVar((CONST_STRPTR)"GITHUB_TOKEN", (STRPTR)dst, (LONG)(cap - 1), 0L);
        if (len > 0) { dst[len] = '\0'; trim_crlf(dst); return; }
        len = GetVar((CONST_STRPTR)"GH_TOKEN", (STRPTR)dst, (LONG)(cap - 1), 0L);
        if (len > 0) { dst[len] = '\0'; trim_crlf(dst); return; }
    }
#else
    {
        const char *env = getenv("GITHUB_TOKEN");
        if (!env || !*env) env = getenv("GH_TOKEN");
        if (env && *env) {
            snprintf(dst, cap, "%s", env);
            trim_crlf(dst);
        }
    }
#endif
}

void gh_config_init(GhConfig *cfg, const char *default_repo)
{
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    if (default_repo && *default_repo) {
        snprintf(cfg->repo, sizeof(cfg->repo), "%s", default_repo);
    }
    snprintf(cfg->branch, sizeof(cfg->branch), "main");
    read_env_token(cfg->token, sizeof(cfg->token));
}

static void build_cfg_path(const char *cfg_name, int idx, char *out, size_t cap)
{
    const char *name = (cfg_name && *cfg_name) ? cfg_name : "basic_github.cfg";
#ifdef __AMIGA__
    if (idx == 0) snprintf(out, cap, "ENVARC:%s", name);
    else if (idx == 1) snprintf(out, cap, "S:%s", name);
    else snprintf(out, cap, "%s", name);
#else
    (void)idx;
    snprintf(out, cap, ".%s", name);
#endif
}

int gh_config_load(GhConfig *cfg, const char *cfg_name)
{
    char path[256];
    FILE *fp = NULL;
    int i;
    char line[512];

    if (!cfg) return -1;
    for (i = 0; i < 3; ++i) {
        build_cfg_path(cfg_name, i, path, sizeof(path));
        fp = fopen(path, "r");
        if (fp) break;
#ifndef __AMIGA__
        break;
#endif
    }
    if (!fp) {
        read_env_token(cfg->token, sizeof(cfg->token));
        return -1;
    }
    while (fgets(line, sizeof(line), fp)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        trim_crlf(line);
        trim_crlf(eq + 1);
        if (strcmp(line, "repo") == 0) snprintf(cfg->repo, sizeof(cfg->repo), "%s", eq + 1);
        else if (strcmp(line, "branch") == 0 && eq[1]) snprintf(cfg->branch, sizeof(cfg->branch), "%s", eq + 1);
        else if (strcmp(line, "remote_path") == 0) snprintf(cfg->remote_path, sizeof(cfg->remote_path), "%s", eq + 1);
        else if (strcmp(line, "token") == 0) snprintf(cfg->token, sizeof(cfg->token), "%s", eq + 1);
        else if (strcmp(line, "last_sha") == 0) snprintf(cfg->last_sha, sizeof(cfg->last_sha), "%s", eq + 1);
        else if (strcmp(line, "last_user") == 0) snprintf(cfg->last_user, sizeof(cfg->last_user), "%s", eq + 1);
    }
    fclose(fp);
    if (!cfg->branch[0]) snprintf(cfg->branch, sizeof(cfg->branch), "main");
    read_env_token(cfg->token, sizeof(cfg->token));
    return 0;
}

int gh_config_save(const GhConfig *cfg, const char *cfg_name)
{
    char path[256];
    FILE *fp = NULL;
    int i;

    if (!cfg) return -1;
    for (i = 0; i < 3; ++i) {
        build_cfg_path(cfg_name, i, path, sizeof(path));
        fp = fopen(path, "w");
        if (fp) break;
#ifndef __AMIGA__
        break;
#endif
    }
    if (!fp) return -1;
    fprintf(fp, "repo=%s\n", cfg->repo);
    fprintf(fp, "branch=%s\n", cfg->branch[0] ? cfg->branch : "main");
    fprintf(fp, "remote_path=%s\n", cfg->remote_path);
    fprintf(fp, "token=%s\n", cfg->token);
    fprintf(fp, "last_sha=%s\n", cfg->last_sha);
    fprintf(fp, "last_user=%s\n", cfg->last_user);
    fclose(fp);
#ifndef __AMIGA__
    chmod(path, 0600);
#endif
    return 0;
}

void gh_mask_token(const char *tok, char *out, size_t cap)
{
    size_t len;
    if (!out || cap == 0) return;
    if (!tok || !*tok) {
        snprintf(out, cap, "(none)");
        return;
    }
    len = strlen(tok);
    if (len <= 4) {
        snprintf(out, cap, "****");
    } else {
        snprintf(out, cap, "********%s", tok + len - 4);
    }
}

/* Base64 encode / decode */
static const char b64_enc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int gh_base64_encode(const uint8_t *in, size_t len, char **out, size_t *out_len)
{
    size_t cap, i = 0, o = 0;
    char *buf;
    if (!out) return -1;
    cap = ((len + 2) / 3) * 4 + 1;
    buf = (char *)malloc(cap);
    if (!buf) return -1;
    while (i < len) {
        uint32_t a = in[i++];
        uint32_t b = (i < len) ? in[i++] : 0;
        uint32_t c = (i < len) ? in[i++] : 0;
        uint32_t triple = (a << 16) | (b << 8) | c;
        buf[o++] = b64_enc[(triple >> 18) & 0x3F];
        buf[o++] = b64_enc[(triple >> 12) & 0x3F];
        buf[o++] = b64_enc[(triple >> 6) & 0x3F];
        buf[o++] = b64_enc[triple & 0x3F];
    }
    if (len % 3 == 1) { buf[o - 1] = '='; buf[o - 2] = '='; }
    else if (len % 3 == 2) { buf[o - 1] = '='; }
    buf[o] = '\0';
    *out = buf;
    if (out_len) *out_len = o;
    return 0;
}

static int b64_val(unsigned char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

int gh_base64_decode(const char *in, size_t len, uint8_t **out, size_t *out_len)
{
    uint8_t *buf;
    size_t i = 0, o = 0;
    int q[4], qn = 0, pad = 0;
    if (!in || !out) return -1;
    buf = (uint8_t *)malloc((len / 4) * 3 + 4);
    if (!buf) return -1;
    while (i < len) {
        unsigned char c = (unsigned char)in[i++];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c == '=') {
            q[qn++] = 0;
            pad++;
        } else {
            int v = b64_val(c);
            if (v < 0) continue;
            q[qn++] = v;
        }
        if (qn == 4) {
            uint32_t t = ((uint32_t)q[0] << 18) | ((uint32_t)q[1] << 12) |
                         ((uint32_t)q[2] << 6) | (uint32_t)q[3];
            buf[o++] = (uint8_t)((t >> 16) & 0xFF);
            if (pad < 2) buf[o++] = (uint8_t)((t >> 8) & 0xFF);
            if (pad < 1) buf[o++] = (uint8_t)(t & 0xFF);
            qn = 0;
            pad = 0;
        }
    }
    buf[o] = '\0';
    *out = buf;
    if (out_len) *out_len = o;
    return 0;
}

/* JSON helpers */
void gh_json_escape(const char *src, char *dst, size_t cap)
{
    size_t o = 0;
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    while (*src && o + 2 < cap) {
        unsigned char c = (unsigned char)*src++;
        if (c == '"' || c == '\\') {
            if (o + 3 >= cap) break;
            dst[o++] = '\\';
            dst[o++] = (char)c;
        } else if (c == '\n') {
            if (o + 3 >= cap) break;
            dst[o++] = '\\';
            dst[o++] = 'n';
        } else if (c == '\r') {
            if (o + 3 >= cap) break;
            dst[o++] = '\\';
            dst[o++] = 'r';
        } else if (c == '\t') {
            if (o + 3 >= cap) break;
            dst[o++] = '\\';
            dst[o++] = 't';
        } else if (c >= 32) {
            dst[o++] = (char)c;
        }
    }
    dst[o] = '\0';
}

static const char *find_json_key(const char *json, const char *key)
{
    char pat[128];
    const char *p = json;
    size_t pl;
    if (!json || !key) return NULL;
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    pl = strlen(pat);
    while ((p = strstr(p, pat)) != NULL) {
        const char *q = p + pl;
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
        if (*q == ':') {
            q++;
            while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
            return q;
        }
        p += pl;
    }
    return NULL;
}

static int parse_json_str_at(const char *q, char **out, size_t *out_len)
{
    size_t cap = 128, o = 0;
    char *buf;
    if (!q || *q != '"') return -1;
    q++;
    buf = (char *)malloc(cap);
    if (!buf) return -1;
    while (*q && *q != '"') {
        char ch;
        if (*q == '\\' && q[1]) {
            q++;
            if (*q == 'n') ch = '\n';
            else if (*q == 'r') ch = '\r';
            else if (*q == 't') ch = '\t';
            else if (*q == 'b') ch = '\b';
            else if (*q == 'f') ch = '\f';
            else ch = *q;
            q++;
        } else {
            ch = *q++;
        }
        if (o + 2 >= cap) {
            size_t ncap = cap * 2;
            char *tmp = (char *)realloc(buf, ncap);
            if (!tmp) { free(buf); return -1; }
            buf = tmp;
            cap = ncap;
        }
        buf[o++] = ch;
    }
    buf[o] = '\0';
    *out = buf;
    if (out_len) *out_len = o;
    return 0;
}

int gh_json_extract_string_alloc(const char *json, const char *key, char **out, size_t *out_len)
{
    const char *v = find_json_key(json, key);
    if (!v || !out) return -1;
    return parse_json_str_at(v, out, out_len);
}

int gh_json_extract_string(const char *json, const char *key, char *out, size_t cap)
{
    char *tmp = NULL;
    size_t tl = 0;
    if (!out || cap == 0) return -1;
    out[0] = '\0';
    if (gh_json_extract_string_alloc(json, key, &tmp, &tl) < 0) return -1;
    if (tl >= cap) tl = cap - 1;
    memcpy(out, tmp, tl);
    out[tl] = '\0';
    free(tmp);
    return 0;
}

static int gh_json_extract_uint(const char *json, const char *key, uint32_t *out)
{
    const char *v = find_json_key(json, key);
    if (!v || !out) return -1;
    if (!isdigit((unsigned char)*v)) return -1;
    *out = (uint32_t)strtoul(v, NULL, 10);
    return 0;
}

int gh_decode_chunked(const char *in, size_t len, char **out, size_t *out_len)
{
    size_t pos = 0, cap = len + 1, o = 0;
    char *buf;
    if (!in || !out) return -1;
    buf = (char *)malloc(cap);
    if (!buf) return -1;
    while (pos < len) {
        size_t chunk_sz = 0;
        const char *endptr = NULL;
        while (pos < len && (in[pos] == '\r' || in[pos] == '\n' || in[pos] == ' ')) pos++;
        if (pos >= len) break;
        chunk_sz = (size_t)strtoul(in + pos, (char **)&endptr, 16);
        if (!endptr || endptr == in + pos) break;
        pos = (size_t)(endptr - in);
        while (pos < len && in[pos] != '\n') pos++;
        if (pos < len && in[pos] == '\n') pos++;
        if (chunk_sz == 0) break;
        if (pos + chunk_sz > len) chunk_sz = len - pos;
        if (o + chunk_sz + 1 > cap) {
            size_t ncap = (o + chunk_sz + 1) * 2;
            char *tmp = (char *)realloc(buf, ncap);
            if (!tmp) { free(buf); return -1; }
            buf = tmp;
            cap = ncap;
        }
        memcpy(buf + o, in + pos, chunk_sz);
        o += chunk_sz;
        pos += chunk_sz;
    }
    buf[o] = '\0';
    *out = buf;
    if (out_len) *out_len = o;
    return 0;
}

static int parse_http_response(const char *raw, size_t raw_len,
                               int *out_status, char **out_body, size_t *out_body_len)
{
    const char *sep = strstr(raw, "\r\n\r\n");
    size_t sep_len = 4;
    const char *body;
    size_t blen;
    int status = 0;
    int is_chunked = 0;
    const char *h;

    if (!sep) {
        sep = strstr(raw, "\n\n");
        sep_len = 2;
    }
    if (!sep) {
        *out_status = 0;
        *out_body = (char *)malloc(raw_len + 1);
        if (!*out_body) return -1;
        memcpy(*out_body, raw, raw_len);
        (*out_body)[raw_len] = '\0';
        if (out_body_len) *out_body_len = raw_len;
        return -1;
    }

    /* Handle multiple header blocks (e.g. HTTP/1.1 100 Continue) */
    for (;;) {
        const char *sp = strchr(raw, ' ');
        if (sp && sp < sep) status = atoi(sp + 1);
        if (status == 100) {
            raw = sep + sep_len;
            sep = strstr(raw, "\r\n\r\n");
            sep_len = 4;
            if (!sep) { sep = strstr(raw, "\n\n"); sep_len = 2; }
            if (!sep) break;
            continue;
        }
        break;
    }

    if (sep) {
        h = raw;
        while (h < sep) {
            if (gh_str_nicmp(h, "transfer-encoding:", 18) == 0) {
                const char *v = h + 18;
                while (v < sep && (*v == ' ' || *v == '\t')) v++;
                if (gh_str_nicmp(v, "chunked", 7) == 0) is_chunked = 1;
            }
            while (h < sep && *h != '\n') h++;
            if (h < sep) h++;
        }
        body = sep + sep_len;
        blen = raw_len - (size_t)(body - raw);
    } else {
        body = raw;
        blen = 0;
    }

    *out_status = status;
    if (is_chunked) {
        return gh_decode_chunked(body, blen, out_body, out_body_len);
    }
    *out_body = (char *)malloc(blen + 1);
    if (!*out_body) return -1;
    memcpy(*out_body, body, blen);
    (*out_body)[blen] = '\0';
    if (out_body_len) *out_body_len = blen;
    return 0;
}

#ifdef __AMIGA__
struct Library *SocketBase = NULL;
struct Library *AmiSSLMasterBase = NULL;
struct Library *AmiSSLBase = NULL;
struct Library *AmiSSLExtBase = NULL;

static int amiga_https_request(const char *method, const char *host, const char *path,
                               const char *token, const char *user_agent,
                               const char *body, size_t body_len,
                               int *out_status, char **out_body, size_t *out_body_len,
                               char *err, size_t errcap)
{
    int rc = -1;
    LONG sock = -1;
    int sock_errno = 0;
    SSL_CTX *ctx = NULL;
    SSL *ssl = NULL;
    struct hostent *he;
    struct sockaddr_in sin;
    char req_hdr[1024];
    size_t hdr_len;
    char *resp = NULL;
    size_t resp_len = 0, resp_cap = 4096;
    LONG amissl_rc;
    struct TagItem ssl_tags[6];

    SocketBase = OpenLibrary((CONST_STRPTR)"bsdsocket.library", 4L);
    if (!SocketBase) {
        if (err && errcap) snprintf(err, errcap, "TCP/IP stack (bsdsocket.library v4+) required");
        return -1;
    }
    AmiSSLMasterBase = OpenLibrary((CONST_STRPTR)"amisslmaster.library", 5L);
    if (!AmiSSLMasterBase) {
        CloseLibrary(SocketBase);
        SocketBase = NULL;
        if (err && errcap) snprintf(err, errcap, "AmiSSL v5+ (amisslmaster.library v5) required");
        return -1;
    }

    ssl_tags[0].ti_Tag = AmiSSL_UsesOpenSSLStructs; ssl_tags[0].ti_Data = FALSE;
    ssl_tags[1].ti_Tag = AmiSSL_GetAmiSSLBase;      ssl_tags[1].ti_Data = (ULONG)&AmiSSLBase;
    ssl_tags[2].ti_Tag = AmiSSL_GetAmiSSLExtBase;   ssl_tags[2].ti_Data = (ULONG)&AmiSSLExtBase;
    ssl_tags[3].ti_Tag = AmiSSL_SocketBase;         ssl_tags[3].ti_Data = (ULONG)SocketBase;
    ssl_tags[4].ti_Tag = AmiSSL_ErrNoPtr;           ssl_tags[4].ti_Data = (ULONG)&sock_errno;
    ssl_tags[5].ti_Tag = TAG_DONE;                  ssl_tags[5].ti_Data = 0;

    amissl_rc = OpenAmiSSLTagList(AMISSL_V3xx, ssl_tags);
    if (amissl_rc != 0) {
        amissl_rc = OpenAmiSSLTagList(AMISSL_V11x, ssl_tags);
    }
    if (amissl_rc != 0 || !AmiSSLBase) {
        if (err && errcap) snprintf(err, errcap, "OpenAmiSSLTagList failed (rc=%ld)", (long)amissl_rc);
        goto cleanup;
    }

    he = gethostbyname((STRPTR)host);
    if (!he || !he->h_addr_list || !he->h_addr_list[0]) {
        if (err && errcap) snprintf(err, errcap, "DNS lookup failed for %s", host);
        goto cleanup;
    }
    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        if (err && errcap) snprintf(err, errcap, "socket() failed");
        goto cleanup;
    }
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_port = htons(443);
    memcpy(&sin.sin_addr, he->h_addr_list[0], 4);
    if (connect(sock, (struct sockaddr *)&sin, sizeof(sin)) < 0) {
        if (err && errcap) snprintf(err, errcap, "connect(%s:443) failed", host);
        goto cleanup;
    }

    ctx = SSL_CTX_new(TLS_client_method());
    if (!ctx) {
        if (err && errcap) snprintf(err, errcap, "SSL_CTX_new failed");
        goto cleanup;
    }
    SSL_CTX_set_default_verify_paths(ctx);
    ssl = SSL_new(ctx);
    if (!ssl) {
        if (err && errcap) snprintf(err, errcap, "SSL_new failed");
        goto cleanup;
    }
    SSL_set_fd(ssl, (int)sock);
    SSL_set_tlsext_host_name(ssl, host);
    if (SSL_connect(ssl) <= 0) {
        if (err && errcap) snprintf(err, errcap, "TLS handshake failed with %s", host);
        goto cleanup;
    }

    if (token && *token) {
        hdr_len = (size_t)snprintf(req_hdr, sizeof(req_hdr),
            "%s %s HTTP/1.1\r\n"
            "Host: %s\r\n"
            "User-Agent: %s\r\n"
            "Accept: application/vnd.github+json\r\n"
            "X-GitHub-Api-Version: 2022-11-28\r\n"
            "Authorization: Bearer %s\r\n"
            "%s"
            "Content-Length: %lu\r\n"
            "Connection: close\r\n\r\n",
            method, path, host, user_agent ? user_agent : "AmigaBASIC-IDE/1.0", token,
            body_len > 0 ? "Content-Type: application/json\r\n" : "",
            (unsigned long)body_len);
    } else {
        hdr_len = (size_t)snprintf(req_hdr, sizeof(req_hdr),
            "%s %s HTTP/1.1\r\n"
            "Host: %s\r\n"
            "User-Agent: %s\r\n"
            "Accept: application/vnd.github+json\r\n"
            "X-GitHub-Api-Version: 2022-11-28\r\n"
            "%s"
            "Content-Length: %lu\r\n"
            "Connection: close\r\n\r\n",
            method, path, host, user_agent ? user_agent : "AmigaBASIC-IDE/1.0",
            body_len > 0 ? "Content-Type: application/json\r\n" : "",
            (unsigned long)body_len);
    }

    if (SSL_write(ssl, req_hdr, (int)hdr_len) <= 0) {
        if (err && errcap) snprintf(err, errcap, "SSL_write header failed");
        goto cleanup;
    }
    if (body && body_len > 0) {
        size_t sent = 0;
        while (sent < body_len) {
            int n = SSL_write(ssl, body + sent, (int)(body_len - sent));
            if (n <= 0) {
                if (err && errcap) snprintf(err, errcap, "SSL_write body failed");
                goto cleanup;
            }
            sent += (size_t)n;
        }
    }

    resp = (char *)malloc(resp_cap);
    if (!resp) {
        if (err && errcap) snprintf(err, errcap, "Out of memory");
        goto cleanup;
    }
    for (;;) {
        int n;
        if (resp_len + 2048 >= resp_cap) {
            size_t ncap = resp_cap * 2;
            char *tmp = (char *)realloc(resp, ncap);
            if (!tmp) {
                if (err && errcap) snprintf(err, errcap, "Out of memory");
                goto cleanup;
            }
            resp = tmp;
            resp_cap = ncap;
        }
        n = SSL_read(ssl, resp + resp_len, (int)(resp_cap - resp_len - 1));
        if (n <= 0) break;
        resp_len += (size_t)n;
    }
    resp[resp_len] = '\0';
    rc = parse_http_response(resp, resp_len, out_status, out_body, out_body_len);

cleanup:
    free(resp);
    if (ssl) { SSL_shutdown(ssl); SSL_free(ssl); }
    if (ctx) SSL_CTX_free(ctx);
    if (sock >= 0) CloseSocket(sock);
    if (AmiSSLBase) {
        CloseAmiSSL();
        AmiSSLBase = NULL;
        AmiSSLExtBase = NULL;
    }
    if (AmiSSLMasterBase) { CloseLibrary(AmiSSLMasterBase); AmiSSLMasterBase = NULL; }
    if (SocketBase) { CloseLibrary(SocketBase); SocketBase = NULL; }
    return rc;
}
#else
static int host_https_request(const char *method, const char *host, const char *path,
                              const char *token, const char *user_agent,
                              const char *body, size_t body_len,
                              int *out_status, char **out_body, size_t *out_body_len,
                              char *err, size_t errcap)
{
    char url[512];
    char hdr_ua[160];
    char hdr_auth[256];
    int in_pipe[2] = { -1, -1 };
    int out_pipe[2] = { -1, -1 };
    pid_t pid;
    char *resp = NULL;
    size_t resp_len = 0, resp_cap = 4096;
    int status = 0;

    snprintf(url, sizeof(url), "https://%s%s", host, path);
    snprintf(hdr_ua, sizeof(hdr_ua), "User-Agent: %s", user_agent ? user_agent : "BASIC-IDE/1.0");
    if (token && *token) snprintf(hdr_auth, sizeof(hdr_auth), "Authorization: Bearer %s", token);
    else hdr_auth[0] = '\0';

    if (pipe(out_pipe) < 0) {
        if (err && errcap) snprintf(err, errcap, "pipe() failed");
        return -1;
    }
    if (body && body_len > 0 && pipe(in_pipe) < 0) {
        close(out_pipe[0]); close(out_pipe[1]);
        if (err && errcap) snprintf(err, errcap, "pipe() failed");
        return -1;
    }

    pid = fork();
    if (pid < 0) {
        close(out_pipe[0]); close(out_pipe[1]);
        if (in_pipe[0] >= 0) { close(in_pipe[0]); close(in_pipe[1]); }
        if (err && errcap) snprintf(err, errcap, "fork() failed");
        return -1;
    }
    if (pid == 0) {
        char *argv[24];
        int ac = 0;
        dup2(out_pipe[1], STDOUT_FILENO);
        close(out_pipe[0]);
        close(out_pipe[1]);
        if (in_pipe[0] >= 0) {
            dup2(in_pipe[0], STDIN_FILENO);
            close(in_pipe[0]);
            close(in_pipe[1]);
        }
        argv[ac++] = (char *)"curl";
        argv[ac++] = (char *)"-sS";
        argv[ac++] = (char *)"-i";
        argv[ac++] = (char *)"-X";
        argv[ac++] = (char *)method;
        argv[ac++] = (char *)"-H";
        argv[ac++] = (char *)"Accept: application/vnd.github+json";
        argv[ac++] = (char *)"-H";
        argv[ac++] = (char *)"X-GitHub-Api-Version: 2022-11-28";
        argv[ac++] = (char *)"-H";
        argv[ac++] = hdr_ua;
        if (hdr_auth[0]) {
            argv[ac++] = (char *)"-H";
            argv[ac++] = hdr_auth;
        }
        if (body && body_len > 0) {
            argv[ac++] = (char *)"-H";
            argv[ac++] = (char *)"Content-Type: application/json";
            argv[ac++] = (char *)"--data-binary";
            argv[ac++] = (char *)"@-";
        }
        argv[ac++] = url;
        argv[ac] = NULL;
        execvp("curl", argv);
        _exit(127);
    }

    close(out_pipe[1]);
    if (in_pipe[0] >= 0) {
        size_t sent = 0;
        close(in_pipe[0]);
        while (sent < body_len) {
            ssize_t nw = write(in_pipe[1], body + sent, body_len - sent);
            if (nw <= 0) break;
            sent += (size_t)nw;
        }
        close(in_pipe[1]);
    }

    resp = (char *)malloc(resp_cap);
    if (!resp) {
        close(out_pipe[0]);
        waitpid(pid, &status, 0);
        if (err && errcap) snprintf(err, errcap, "Out of memory");
        return -1;
    }
    for (;;) {
        ssize_t nr;
        if (resp_len + 2048 >= resp_cap) {
            size_t ncap = resp_cap * 2;
            char *tmp = (char *)realloc(resp, ncap);
            if (!tmp) { free(resp); close(out_pipe[0]); waitpid(pid, &status, 0); return -1; }
            resp = tmp;
            resp_cap = ncap;
        }
        nr = read(out_pipe[0], resp + resp_len, resp_cap - resp_len - 1);
        if (nr < 0 && errno == EINTR) continue;
        if (nr <= 0) break;
        resp_len += (size_t)nr;
    }
    resp[resp_len] = '\0';
    close(out_pipe[0]);
    waitpid(pid, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        if (err && errcap) snprintf(err, errcap, "curl failed (exit %d)", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
        free(resp);
        return -1;
    }
    status = parse_http_response(resp, resp_len, out_status, out_body, out_body_len);
    free(resp);
    return status;
}
#endif

int gh_https_request(const char *method, const char *host, const char *path,
                     const char *token, const char *user_agent,
                     const char *body, size_t body_len,
                     int *out_status, char **out_body, size_t *out_body_len,
                     char *err, size_t errcap)
{
    if (out_status) *out_status = 0;
    if (out_body) *out_body = NULL;
    if (out_body_len) *out_body_len = 0;
    if (err && errcap) err[0] = '\0';
    if (g_custom_http) {
        return g_custom_http(method, host, path, token, user_agent, body, body_len,
                             out_status, out_body, out_body_len, err, errcap);
    }
#ifdef __AMIGA__
    return amiga_https_request(method, host, path, token, user_agent, body, body_len,
                               out_status, out_body, out_body_len, err, errcap);
#else
    return host_https_request(method, host, path, token, user_agent, body, body_len,
                              out_status, out_body, out_body_len, err, errcap);
#endif
}

static void extract_api_err(int status, const char *body, char *err, size_t errcap)
{
    char msg[160];
    if (!err || errcap == 0) return;
    if (body && gh_json_extract_string(body, "message", msg, sizeof(msg)) == 0 && msg[0]) {
        snprintf(err, errcap, "HTTP %d: %s", status, msg);
    } else {
        snprintf(err, errcap, "GitHub API HTTP %d", status);
    }
}

int gh_test_connection(const GhConfig *cfg, const char *ua,
                       char *summary, size_t cap, char *err, size_t errcap)
{
    char path[256];
    char *body = NULL;
    size_t blen = 0;
    int status = 0;

    if (!cfg || !summary || cap == 0) return -1;
    summary[0] = '\0';
    if (cfg->token[0]) {
        snprintf(path, sizeof(path), "/user");
    } else if (cfg->repo[0]) {
        snprintf(path, sizeof(path), "/repos/%s", cfg->repo);
    } else {
        snprintf(path, sizeof(path), "/rate_limit");
    }

    if (gh_https_request("GET", GH_HOST, path, cfg->token, ua, NULL, 0,
                         &status, &body, &blen, err, errcap) < 0) {
        free(body);
        return -1;
    }
    if (status < 200 || status >= 300) {
        extract_api_err(status, body, err, errcap);
        free(body);
        return -1;
    }
    if (cfg->token[0]) {
        char login[64];
        if (gh_json_extract_string(body, "login", login, sizeof(login)) == 0 && login[0]) {
            snprintf(summary, cap, "Authenticated as @%s", login);
        } else {
            snprintf(summary, cap, "Authenticated OK (HTTP %d)", status);
        }
    } else if (cfg->repo[0]) {
        char full[128], defb[64];
        if (gh_json_extract_string(body, "full_name", full, sizeof(full)) == 0) {
            if (gh_json_extract_string(body, "default_branch", defb, sizeof(defb)) != 0) {
                snprintf(defb, sizeof(defb), "main");
            }
            snprintf(summary, cap, "Public repo OK: %s (%s)", full, defb);
        } else {
            snprintf(summary, cap, "Repo OK (HTTP %d)", status);
        }
    } else {
        snprintf(summary, cap, "GitHub API reachable (HTTP %d)", status);
    }
    free(body);
    return 0;
}

static void sort_entries(GhEntry *arr, int n)
{
    int i, j;
    for (i = 1; i < n; ++i) {
        GhEntry key = arr[i];
        j = i - 1;
        while (j >= 0 && ((key.is_dir > arr[j].is_dir) ||
               (key.is_dir == arr[j].is_dir && gh_str_icmp(key.name, arr[j].name) < 0))) {
            arr[j + 1] = arr[j];
            j--;
        }
        arr[j + 1] = key;
    }
}

int gh_list_contents(const GhConfig *cfg, const char *dir_path, const char *ua,
                     GhEntry *out, int max_items, int *out_count,
                     char *err, size_t errcap)
{
    char path[512];
    char *body = NULL;
    size_t blen = 0;
    int status = 0, count = 0;
    const char *dir = dir_path ? dir_path : "";
    const char *branch = (cfg && cfg->branch[0]) ? cfg->branch : "main";
    const char *p;

    if (out_count) *out_count = 0;
    if (!cfg || !cfg->repo[0] || !out || max_items <= 0) {
        if (err && errcap) snprintf(err, errcap, "Configure GitHub owner/repo first");
        return -1;
    }
    while (*dir == '/') dir++;
    if (*dir) snprintf(path, sizeof(path), "/repos/%s/contents/%s?ref=%s", cfg->repo, dir, branch);
    else snprintf(path, sizeof(path), "/repos/%s/contents?ref=%s", cfg->repo, branch);

    if (gh_https_request("GET", GH_HOST, path, cfg->token, ua, NULL, 0,
                         &status, &body, &blen, err, errcap) < 0) {
        free(body);
        return -1;
    }
    if (status < 200 || status >= 300) {
        extract_api_err(status, body, err, errcap);
        free(body);
        return -1;
    }

    p = body;
    while (*p && count < max_items) {
        const char *obj_start, *q;
        int depth = 0, in_str = 0;
        char *obj;
        size_t olen;
        char type_buf[32];

        obj_start = strchr(p, '{');
        if (!obj_start) break;
        q = obj_start;
        while (*q) {
            if (*q == '\\' && in_str && q[1]) { q += 2; continue; }
            if (*q == '"') in_str = !in_str;
            else if (!in_str) {
                if (*q == '{') depth++;
                else if (*q == '}') { depth--; if (depth == 0) { q++; break; } }
            }
            q++;
        }
        olen = (size_t)(q - obj_start);
        obj = (char *)malloc(olen + 1);
        if (!obj) break;
        memcpy(obj, obj_start, olen);
        obj[olen] = '\0';

        memset(&out[count], 0, sizeof(GhEntry));
        if (gh_json_extract_string(obj, "name", out[count].name, sizeof(out[count].name)) == 0 &&
            out[count].name[0]) {
            gh_json_extract_string(obj, "path", out[count].path, sizeof(out[count].path));
            gh_json_extract_string(obj, "sha", out[count].sha, sizeof(out[count].sha));
            if (gh_json_extract_string(obj, "type", type_buf, sizeof(type_buf)) == 0 &&
                strcmp(type_buf, "dir") == 0) {
                out[count].is_dir = 1;
            }
            gh_json_extract_uint(obj, "size", &out[count].size);
            count++;
        }
        free(obj);
        p = q;
    }

    free(body);
    sort_entries(out, count);
    if (out_count) *out_count = count;
    return 0;
}

int gh_pull_file(const GhConfig *cfg, const char *remote_path, const char *ua,
                 char **out_text, size_t *out_len,
                 char *out_sha, size_t sha_cap, char *err, size_t errcap)
{
    char path[512];
    char *body = NULL, *b64 = NULL;
    size_t blen = 0, b64_len = 0, dlen = 0;
    uint8_t *dec = NULL;
    int status = 0;
    const char *rp = remote_path ? remote_path : "";
    const char *branch = (cfg && cfg->branch[0]) ? cfg->branch : "main";

    if (out_text) *out_text = NULL;
    if (out_len) *out_len = 0;
    if (out_sha && sha_cap) out_sha[0] = '\0';
    if (!cfg || !cfg->repo[0] || !*rp) {
        if (err && errcap) snprintf(err, errcap, "Repo and remote path required");
        return -1;
    }
    while (*rp == '/') rp++;
    snprintf(path, sizeof(path), "/repos/%s/contents/%s?ref=%s", cfg->repo, rp, branch);

    if (gh_https_request("GET", GH_HOST, path, cfg->token, ua, NULL, 0,
                         &status, &body, &blen, err, errcap) < 0) {
        free(body);
        return -1;
    }
    if (status < 200 || status >= 300) {
        extract_api_err(status, body, err, errcap);
        free(body);
        return -1;
    }
    if (out_sha && sha_cap) {
        gh_json_extract_string(body, "sha", out_sha, sha_cap);
    }
    if (gh_json_extract_string_alloc(body, "content", &b64, &b64_len) < 0) {
        free(body);
        if (err && errcap) snprintf(err, errcap, "Missing file content in GitHub response");
        return -1;
    }
    free(body);
    if (gh_base64_decode(b64, b64_len, &dec, &dlen) < 0) {
        free(b64);
        if (err && errcap) snprintf(err, errcap, "Base64 decode failed");
        return -1;
    }
    free(b64);
    *out_text = (char *)dec;
    if (out_len) *out_len = dlen;
    return 0;
}

int gh_push_file(const GhConfig *cfg, const char *remote_path,
                 const char *content, size_t content_len,
                 const char *commit_msg, const char *known_sha, const char *ua,
                 char *out_new_sha, size_t sha_cap, char *err, size_t errcap)
{
    char path[512];
    char sha_buf[64];
    char esc_msg[320];
    char esc_br[128];
    char *b64 = NULL, *payload = NULL, *resp_body = NULL;
    size_t b64_len = 0, payload_cap, payload_len, rlen = 0;
    int status = 0;
    const char *rp = remote_path ? remote_path : "";
    const char *branch = (cfg && cfg->branch[0]) ? cfg->branch : "main";
    const char *msg = (commit_msg && *commit_msg) ? commit_msg : "Update from BASIC IDE";

    if (out_new_sha && sha_cap) out_new_sha[0] = '\0';
    if (!cfg || !cfg->repo[0] || !*rp) {
        if (err && errcap) snprintf(err, errcap, "Repo and remote path required");
        return -1;
    }
    if (!cfg->token[0]) {
        if (err && errcap) snprintf(err, errcap, "GitHub Personal Access Token required to push");
        return -1;
    }
    while (*rp == '/') rp++;

    sha_buf[0] = '\0';
    if (known_sha && *known_sha) {
        snprintf(sha_buf, sizeof(sha_buf), "%s", known_sha);
    } else {
        char probe_path[512];
        char *probe_body = NULL;
        size_t probe_len = 0;
        int probe_status = 0;
        snprintf(probe_path, sizeof(probe_path), "/repos/%s/contents/%s?ref=%s", cfg->repo, rp, branch);
        if (gh_https_request("GET", GH_HOST, probe_path, cfg->token, ua, NULL, 0,
                             &probe_status, &probe_body, &probe_len, NULL, 0) == 0 &&
            probe_status >= 200 && probe_status < 300 && probe_body) {
            gh_json_extract_string(probe_body, "sha", sha_buf, sizeof(sha_buf));
        }
        free(probe_body);
    }

    if (gh_base64_encode((const uint8_t *)(content ? content : ""), content_len, &b64, &b64_len) < 0) {
        if (err && errcap) snprintf(err, errcap, "Base64 encode failed");
        return -1;
    }

    gh_json_escape(msg, esc_msg, sizeof(esc_msg));
    gh_json_escape(branch, esc_br, sizeof(esc_br));
    payload_cap = b64_len + strlen(esc_msg) + strlen(esc_br) + 192;
    payload = (char *)malloc(payload_cap);
    if (!payload) {
        free(b64);
        if (err && errcap) snprintf(err, errcap, "Out of memory");
        return -1;
    }
    if (sha_buf[0]) {
        payload_len = (size_t)snprintf(payload, payload_cap,
            "{\"message\":\"%s\",\"content\":\"%s\",\"branch\":\"%s\",\"sha\":\"%s\"}",
            esc_msg, b64, esc_br, sha_buf);
    } else {
        payload_len = (size_t)snprintf(payload, payload_cap,
            "{\"message\":\"%s\",\"content\":\"%s\",\"branch\":\"%s\"}",
            esc_msg, b64, esc_br);
    }
    free(b64);

    snprintf(path, sizeof(path), "/repos/%s/contents/%s", cfg->repo, rp);
    if (gh_https_request("PUT", GH_HOST, path, cfg->token, ua, payload, payload_len,
                         &status, &resp_body, &rlen, err, errcap) < 0) {
        free(payload);
        free(resp_body);
        return -1;
    }
    free(payload);
    if (status < 200 || status >= 300) {
        extract_api_err(status, resp_body, err, errcap);
        free(resp_body);
        return -1;
    }
    if (out_new_sha && sha_cap && resp_body) {
        const char *cobj = strstr(resp_body, "\"content\"");
        if (cobj) gh_json_extract_string(cobj, "sha", out_new_sha, sha_cap);
        else gh_json_extract_string(resp_body, "sha", out_new_sha, sha_cap);
    }
    free(resp_body);
    return 0;
}
