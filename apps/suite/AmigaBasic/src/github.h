#ifndef BASIC_GITHUB_H
#define BASIC_GITHUB_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GH_MAX_ITEMS 64
#define GH_HOST      "api.github.com"

typedef struct GhConfig {
    char repo[128];        /* owner/repo */
    char branch[64];       /* default "main" */
    char remote_path[256]; /* last active remote file path */
    char token[160];       /* PAT (optional for public reads) */
    char last_sha[64];     /* last pulled/pushed blob SHA */
    char last_user[64];    /* last authenticated login */
} GhConfig;

typedef struct GhEntry {
    char name[96];
    char path[256];
    char sha[64];
    int is_dir;
    uint32_t size;
} GhEntry;

typedef int (*GhHttpFn)(const char *method, const char *host, const char *path,
                        const char *token, const char *user_agent,
                        const char *body, size_t body_len,
                        int *out_status, char **out_body, size_t *out_body_len,
                        char *err, size_t errcap);

void gh_set_http_fn(GhHttpFn fn);

void gh_config_init(GhConfig *cfg, const char *default_repo);
int  gh_config_load(GhConfig *cfg, const char *cfg_name);
int  gh_config_save(const GhConfig *cfg, const char *cfg_name);
void gh_mask_token(const char *tok, char *out, size_t cap);

int  gh_base64_encode(const uint8_t *in, size_t len, char **out, size_t *out_len);
int  gh_base64_decode(const char *in, size_t len, uint8_t **out, size_t *out_len);

void gh_json_escape(const char *src, char *dst, size_t cap);
int  gh_json_extract_string(const char *json, const char *key, char *out, size_t cap);
int  gh_json_extract_string_alloc(const char *json, const char *key, char **out, size_t *out_len);
int  gh_decode_chunked(const char *in, size_t len, char **out, size_t *out_len);

int  gh_https_request(const char *method, const char *host, const char *path,
                      const char *token, const char *user_agent,
                      const char *body, size_t body_len,
                      int *out_status, char **out_body, size_t *out_body_len,
                      char *err, size_t errcap);

int  gh_test_connection(const GhConfig *cfg, const char *ua,
                        char *summary, size_t cap, char *err, size_t errcap);
int  gh_list_contents(const GhConfig *cfg, const char *dir_path, const char *ua,
                      GhEntry *out, int max_items, int *out_count,
                      char *err, size_t errcap);
int  gh_pull_file(const GhConfig *cfg, const char *remote_path, const char *ua,
                  char **out_text, size_t *out_len,
                  char *out_sha, size_t sha_cap, char *err, size_t errcap);
int  gh_push_file(const GhConfig *cfg, const char *remote_path,
                  const char *content, size_t content_len,
                  const char *commit_msg, const char *known_sha, const char *ua,
                  char *out_new_sha, size_t sha_cap, char *err, size_t errcap);

#ifdef __cplusplus
}
#endif

#endif /* BASIC_GITHUB_H */
