#ifndef AMIGAWEB_URL_H
#define AMIGAWEB_URL_H

#include <stddef.h>
#include <stdint.h>

#define AW_URL_MAX_LEN 512

typedef struct aw_url {
    char     scheme[16];
    char     host[192];
    uint16_t port;
    char     path[256];
    char     query[128];
    char     fragment[96];
    int      is_tls;
    int      is_local;
} aw_url_t;

int aw_url_parse(const char *text, aw_url_t *out);
int aw_url_normalize_path(const char *input, char *out, size_t cap);
int aw_url_resolve(const char *base, const char *rel, char *out, size_t cap);
int aw_url_is_safe_github_repo(const char *repo, char *clean, size_t cap);

#endif /* AMIGAWEB_URL_H */
