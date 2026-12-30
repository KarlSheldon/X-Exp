/* Bounded URL parser, path normalizer & resolver for AmigaWeb.
 * Incorporates strict validation/normalization logic from AmigaWork/AmiRuntime/src/url.c
 * (MIT License) and AmigaWork/AmiWork/source/github.c, extended for Amiga volumes
 * (SYS:, RAM:, GDRIVE:, DH0:) and ftp/irc/ircs/telnet/github/gdrive/about schemes. */

#define _POSIX_C_SOURCE 200809L
#include "aw_url.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "aw_fast_ascii.h"

static int aw_valid_host_char(unsigned char c) {
    return isalnum(c) || c == '-' || c == '.' || c == ':';
}

static int aw_valid_url_text(const char *text, size_t length) {
    if (!text || length == 0 || length >= AW_URL_MAX_LEN) return 0;
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c < 32U || c == 127U || c == '\\') return 0;
    }
    return 1;
}

static int aw_is_amiga_volume(const char *url) {
    if (!url) return 0;
    return (strncasecmp(url, "SYS:", 4) == 0 ||
            strncasecmp(url, "RAM:", 4) == 0 ||
            strncasecmp(url, "RAD:", 4) == 0 ||
            strncasecmp(url, "RAD0:", 5) == 0 ||
            strncasecmp(url, "RAD1:", 5) == 0 ||
            strncasecmp(url, "RAD2:", 5) == 0 ||
            strncasecmp(url, "RAD3:", 5) == 0 ||
            strncasecmp(url, "GDRIVE:", 7) == 0 ||
            strncasecmp(url, "DH0:", 4) == 0);
}

static uint16_t aw_default_port(const char *scheme) {
    if (strcasecmp(scheme, "https") == 0) return 443;
    if (strcasecmp(scheme, "http") == 0)  return 80;
    if (strcasecmp(scheme, "ftp") == 0)   return 21;
    if (strcasecmp(scheme, "ircs") == 0)  return 6697;
    if (strcasecmp(scheme, "irc") == 0)   return 6667;
    if (strcasecmp(scheme, "telnet") == 0) return 23;
    if (strcasecmp(scheme, "ws") == 0)    return 80;
    if (strcasecmp(scheme, "wss") == 0)   return 443;
    return 0;
}

int aw_url_normalize_path(const char *input, char *out, size_t cap) {
    char work[AW_URL_MAX_LEN];
    char *segs[128];
    size_t count = 0;
    if (!input || !out || cap < 2U) return 0;
    size_t ilen = strlen(input);
    if (ilen >= sizeof(work)) return 0;
    int abs_path = (input[0] == '/');
    int trail_slash = (ilen > 0 && input[ilen - 1] == '/');
    memcpy(work, input, ilen + 1U);

    char *cur = work;
    while (*cur) {
        while (*cur == '/') ++cur;
        if (!*cur) break;
        char *start = cur;
        while (*cur && *cur != '/') ++cur;
        if (*cur) *cur++ = 0;
        if (strcmp(start, ".") == 0) continue;
        if (strcmp(start, "..") == 0) {
            if (count > 0) --count;
            continue;
        }
        if (count < sizeof(segs) / sizeof(segs[0])) {
            segs[count++] = start;
        }
    }

    size_t used = 0;
    if (abs_path) out[used++] = '/';
    out[used] = 0;
    for (size_t i = 0; i < count; ++i) {
        size_t sl = strlen(segs[i]);
        if (used + sl + 2U >= cap) return 0;
        if (i > 0) out[used++] = '/';
        memcpy(out + used, segs[i], sl);
        used += sl;
    }
    if (trail_slash && used > 0 && out[used - 1] != '/' && used + 1U < cap) {
        out[used++] = '/';
    }
    out[used] = 0;
    if (abs_path && used == 0) { out[0] = '/'; out[1] = 0; }
    return 1;
}

int aw_url_parse(const char *text, aw_url_t *out) {
    if (!text || !out) return 0;
    size_t tlen = strlen(text);
    if (!aw_valid_url_text(text, tlen)) return 0;

    aw_url_t parsed;
    memset(&parsed, 0, sizeof(parsed));

    /* Special schemes: about:, Amiga volumes, absolute POSIX path */
    if (strncasecmp(text, "about:", 6) == 0) {
        strcpy(parsed.scheme, "about");
        snprintf(parsed.path, sizeof(parsed.path), "%s", text + 6);
        parsed.is_local = 1;
        *out = parsed;
        return 1;
    }
    if (aw_is_amiga_volume(text)) {
        const char *col = strchr(text, ':');
        size_t sl = (size_t)(col - text);
        for (size_t i = 0; i < sl && i + 1 < sizeof(parsed.scheme); ++i)
            parsed.scheme[i] = (char)tolower((unsigned char)text[i]);
        snprintf(parsed.path, sizeof(parsed.path), "%s", col + 1);
        parsed.is_local = 1;
        *out = parsed;
        return 1;
    }
    if (text[0] == '/') {
        strcpy(parsed.scheme, "file");
        parsed.is_local = 1;
        aw_url_normalize_path(text, parsed.path, sizeof(parsed.path));
        *out = parsed;
        return 1;
    }

    const char *sep = strstr(text, "://");
    if (!sep) return 0;
    size_t sch_len = (size_t)(sep - text);
    if (sch_len == 0 || sch_len >= sizeof(parsed.scheme)) return 0;
    for (size_t i = 0; i < sch_len; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (!isalpha(c)) return 0;
        parsed.scheme[i] = (char)tolower(c);
    }

    if (strcmp(parsed.scheme, "http") != 0 &&
        strcmp(parsed.scheme, "https") != 0 &&
        strcmp(parsed.scheme, "ftp") != 0 &&
        strcmp(parsed.scheme, "irc") != 0 &&
        strcmp(parsed.scheme, "ircs") != 0 &&
        strcmp(parsed.scheme, "telnet") != 0 &&
        strcmp(parsed.scheme, "file") != 0 &&
        strcmp(parsed.scheme, "gdrive") != 0 &&
        strcmp(parsed.scheme, "github") != 0 &&
        strcmp(parsed.scheme, "ws") != 0 &&
        strcmp(parsed.scheme, "wss") != 0) {
        return 0;
    }

    parsed.is_tls = (strcmp(parsed.scheme, "https") == 0 ||
                     strcmp(parsed.scheme, "ircs") == 0 ||
                     strcmp(parsed.scheme, "wss") == 0 ||
                     strcmp(parsed.scheme, "github") == 0);
    parsed.is_local = (strcmp(parsed.scheme, "file") == 0 ||
                       strcmp(parsed.scheme, "gdrive") == 0);
    parsed.port = aw_default_port(parsed.scheme);

    const char *p = sep + 3;
    const char *frag = strchr(p, '#');
    if (frag) snprintf(parsed.fragment, sizeof(parsed.fragment), "%s", frag + 1);
    const char *end_no_frag = frag ? frag : text + tlen;

    if (strcmp(parsed.scheme, "file") == 0 || strcmp(parsed.scheme, "gdrive") == 0) {
        size_t pl = (size_t)(end_no_frag - p);
        char tmp[AW_URL_MAX_LEN];
        if (pl >= sizeof(tmp)) return 0;
        memcpy(tmp, p, pl);
        tmp[pl] = 0;
        aw_url_normalize_path(tmp, parsed.path, sizeof(parsed.path));
        *out = parsed;
        return 1;
    }

    const char *h_end = p;
    while (h_end < end_no_frag && *h_end != '/' && *h_end != '?') ++h_end;

    /* Skip optional userinfo@ (e.g. ftp://anonymous:pass@host:port/path) */
    const char *at = (const char *)memchr(p, '@', (size_t)(h_end - p));
    const char *host_start = at ? (at + 1) : p;

    /* Optional port split (supports IPv4 & hostnames; leaves bracketed IPv6 intact) */
    const char *host_end = h_end;
    const char *port_str = NULL;
    if (host_start < h_end && *host_start != '[') {
        for (const char *q = h_end - 1; q > host_start; --q) {
            if (*q == ':') { host_end = q; port_str = q + 1; break; }
        }
    }
    size_t hlen = (size_t)(host_end - host_start);
    if (hlen == 0 || hlen >= sizeof(parsed.host)) return 0;
    for (size_t i = 0; i < hlen; ++i) {
        unsigned char c = (unsigned char)host_start[i];
        if (!aw_valid_host_char(c)) return 0;
        parsed.host[i] = (char)tolower(c);
    }
    if (parsed.host[0] == '.' || parsed.host[hlen - 1] == '.' ||
        parsed.host[0] == '-' || parsed.host[hlen - 1] == '-') return 0;
    for (size_t i = 1; i < hlen; ++i) {
        if (parsed.host[i] == '.' && parsed.host[i - 1] == '.') return 0;
    }
    if (port_str) {
        unsigned long pv = 0;
        if (port_str >= h_end || !isdigit((unsigned char)*port_str)) return 0;
        for (const char *q = port_str; q < h_end; ++q) {
            if (!isdigit((unsigned char)*q)) return 0;
            pv = pv * 10UL + (unsigned long)(*q - '0');
            if (pv > 65535UL) return 0;
        }
        if (pv == 0) return 0;
        parsed.port = (uint16_t)pv;
    }

    const char *qmark = (const char *)memchr(h_end, '?', (size_t)(end_no_frag - h_end));
    const char *path_end = qmark ? qmark : end_no_frag;
    size_t plen = (size_t)(path_end - h_end);
    if (plen == 0) {
        strcpy(parsed.path, "/");
    } else {
        char tmp[AW_URL_MAX_LEN];
        if (plen >= sizeof(tmp)) return 0;
        memcpy(tmp, h_end, plen);
        tmp[plen] = 0;
        if (!aw_url_normalize_path(tmp, parsed.path, sizeof(parsed.path))) return 0;
    }
    if (qmark) {
        size_t ql = (size_t)(end_no_frag - (qmark + 1));
        if (ql >= sizeof(parsed.query)) ql = sizeof(parsed.query) - 1;
        memcpy(parsed.query, qmark + 1, ql);
        parsed.query[ql] = 0;
    }
    *out = parsed;
    return 1;
}

int aw_url_resolve(const char *base, const char *rel, char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = 0;
    if (!rel || !rel[0]) {
        snprintf(out, cap, "%s", base ? base : "");
        return 1;
    }
    if (strstr(rel, "://") || aw_is_amiga_volume(rel) ||
        strncasecmp(rel, "about:", 6) == 0 || strncasecmp(rel, "mailto:", 7) == 0) {
        snprintf(out, cap, "%s", rel);
        return 1;
    }
    if (!base || !base[0]) {
        if (rel[0] == '/' && rel[1] == '/') {
            snprintf(out, cap, "https:%s", rel);
            return 1;
        }
        snprintf(out, cap, "%s", rel);
        return 1;
    }
    /* Protocol-relative URL (e.g. //wiki.aminet.net/...) */
    if (rel[0] == '/' && rel[1] == '/') {
        const char *cs = strstr(base, "://");
        if (cs) {
            size_t sl = (size_t)(cs - base);
            if (sl + 1U + strlen(rel) < cap) {
                memcpy(out, base, sl);
                out[sl] = ':';
                snprintf(out + sl + 1U, cap - sl - 1U, "%s", rel);
                return 1;
            }
        }
        snprintf(out, cap, "https:%s", rel);
        return 1;
    }
    /* Pure fragment */
    if (rel[0] == '#') {
        const char *hf = strchr(base, '#');
        size_t bl = hf ? (size_t)(hf - base) : strlen(base);
        if (bl >= cap - 1) bl = cap - 1;
        memcpy(out, base, bl);
        out[bl] = 0;
        strncat(out, rel, cap - 1 - strlen(out));
        return 1;
    }
    /* Amiga volume base (SYS:foo/bar.html) */
    if (aw_is_amiga_volume(base)) {
        const char *col = strchr(base, ':');
        size_t vlen = (size_t)(col - base + 1);
        char combined[AW_URL_MAX_LEN];
        if (rel[0] == '/') {
            snprintf(combined, sizeof(combined), "%s", rel + 1);
        } else {
            const char *ls = strrchr(col + 1, '/');
            size_t dlen = ls ? (size_t)(ls + 1 - (col + 1)) : 0;
            if (dlen >= sizeof(combined) - 1) dlen = sizeof(combined) - 1;
            memcpy(combined, col + 1, dlen);
            combined[dlen] = 0;
            strncat(combined, rel, sizeof(combined) - 1 - strlen(combined));
        }
        char norm[AW_URL_MAX_LEN];
        aw_url_normalize_path(combined, norm, sizeof(norm));
        if (vlen >= cap) return 0;
        memcpy(out, base, vlen);
        out[vlen] = 0;
        strncat(out, norm, cap - 1 - strlen(out));
        return 1;
    }
    /* Standard scheme://host[:port]/path */
    aw_url_t bu;
    if (!aw_url_parse(base, &bu) || strcmp(bu.scheme, "about") == 0) {
        const char *ls = strrchr(base, '/');
        if (ls && rel[0] != '/') {
            size_t dlen = (size_t)(ls + 1 - base);
            if (dlen >= cap - 1) dlen = cap - 1;
            memcpy(out, base, dlen);
            out[dlen] = 0;
            strncat(out, rel, cap - 1 - strlen(out));
        } else {
            snprintf(out, cap, "%s", rel);
        }
        return 1;
    }

    const char *rel_frag = strchr(rel, '#');
    const char *rel_no_frag_end = rel_frag ? rel_frag : rel + strlen(rel);
    const char *rel_q = (const char *)memchr(rel, '?', (size_t)(rel_no_frag_end - rel));
    const char *rel_path_end = rel_q ? rel_q : rel_no_frag_end;
    size_t rplen = (size_t)(rel_path_end - rel);

    char combined[AW_URL_MAX_LEN];
    if (rplen > 0 && rel[0] == '/') {
        if (rplen >= sizeof(combined)) return 0;
        memcpy(combined, rel, rplen);
        combined[rplen] = 0;
    } else if (rplen > 0) {
        const char *ls = strrchr(bu.path, '/');
        size_t dlen = ls ? (size_t)(ls + 1 - bu.path) : 0;
        if (dlen == 0) { strcpy(combined, "/"); dlen = 1; }
        else {
            if (dlen >= sizeof(combined)) return 0;
            memcpy(combined, bu.path, dlen);
            combined[dlen] = 0;
        }
        if (dlen + rplen >= sizeof(combined)) return 0;
        memcpy(combined + dlen, rel, rplen);
        combined[dlen + rplen] = 0;
    } else {
        snprintf(combined, sizeof(combined), "%s", bu.path[0] ? bu.path : "/");
    }

    char norm[AW_URL_MAX_LEN];
    if (!aw_url_normalize_path(combined, norm, sizeof(norm))) return 0;

    if (strcmp(bu.scheme, "file") == 0) {
        snprintf(out, cap, "file://%s", norm);
    } else {
        uint16_t dp = aw_default_port(bu.scheme);
        if (bu.port && bu.port != dp) {
            snprintf(out, cap, "%s://%s:%u%s", bu.scheme, bu.host, (unsigned)bu.port, norm);
        } else {
            snprintf(out, cap, "%s://%s%s", bu.scheme, bu.host, norm);
        }
    }
    if (rel_q) {
        size_t ql = (size_t)(rel_no_frag_end - rel_q);
        strncat(out, rel_q, (ql < cap - 1 - strlen(out)) ? ql : (cap - 1 - strlen(out)));
    } else if (rplen == 0 && bu.query[0]) {
        strncat(out, "?", cap - 1 - strlen(out));
        strncat(out, bu.query, cap - 1 - strlen(out));
    }
    if (rel_frag) {
        strncat(out, rel_frag, cap - 1 - strlen(out));
    }
    return 1;
}

/* Strict OWNER/REPO validator incorporated from AmigaWork/AmiWork/source/github.c */
int aw_url_is_safe_github_repo(const char *repo, char *clean, size_t cap) {
    if (!repo || !*repo || !clean || cap < 4U) return 0;
    size_t len = strlen(repo);
    if (len >= 256U || len >= cap) return 0;
    if (len >= 4U && strcmp(repo + len - 4U, ".git") == 0) len -= 4U;
    if (len == 0) return 0;
    memcpy(clean, repo, len);
    clean[len] = 0;
    const char *slash = strchr(clean, '/');
    if (!slash || slash == clean || !slash[1] || strchr(slash + 1, '/')) return 0;
    if ((slash - clean == 1 && clean[0] == '.') ||
        (slash - clean == 2 && clean[0] == '.' && clean[1] == '.') ||
        strcmp(slash + 1, ".") == 0 || strcmp(slash + 1, "..") == 0) return 0;
    for (size_t i = 0; clean[i]; ++i) {
        unsigned char ch = (unsigned char)clean[i];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' ||
              ch == '.' || ch == '/')) return 0;
    }
    return 1;
}
