#ifndef AIXGITHUB_GH_H
#define AIXGITHUB_GH_H

#include <stdint.h>
#include <stddef.h>

#define GH_VERSION      "AmI x64 GitHub 1.0 (MC68060)"
#define GH_MAX_FILES    128
#define GH_MAX_COMMITS  128
#define GH_MAX_BRANCHES 64
#define GH_MAX_TAGS     64
#define GH_MAX_REPOS    64
#define GH_MAX_ISSUES   64
#define GH_MAX_RELEASES 32
#define GH_MAX_DIFF_SZ  65536
#define GH_MAX_BODY_SZ  16384

typedef enum {
    GH_VIEW_DASHBOARD = 0,
    GH_VIEW_CHANGES,
    GH_VIEW_HISTORY,
    GH_VIEW_BRANCHES,
    GH_VIEW_REPOS,
    GH_VIEW_ISSUES,
    GH_VIEW_PULLS,
    GH_VIEW_RELEASES,
    GH_VIEW_COUNT
} gh_view_t;

typedef enum {
    GH_PROMPT_NONE = 0,
    GH_PROMPT_OPEN_PATH,
    GH_PROMPT_CLONE_URL,
    GH_PROMPT_COMMIT_MSG,
    GH_PROMPT_NEW_BRANCH,
    GH_PROMPT_SEARCH,
    GH_PROMPT_GH_USER,
    GH_PROMPT_GH_TOKEN,
    GH_PROMPT_NEW_ISSUE,
    GH_PROMPT_GH_REPO
} gh_prompt_t;

typedef struct {
    char x_st; /* index status: M, A, D, R, ?, ' ' */
    char y_st; /* worktree status: M, D, ?, ' ' */
    char path[160];
} gh_file_t;

typedef struct {
    char hash[16];
    char full_hash[48];
    char author[40];
    char date[24];
    char refs[64];
    char subject[128];
} gh_commit_t;

typedef struct {
    char name[96];
    int  is_current;
    int  is_remote;
} gh_branch_t;

typedef struct {
    char name[64];
} gh_tag_t;

typedef struct {
    char full_name[96];
    char description[160];
    char language[24];
    char default_branch[32];
    char clone_url[160];
    int  stars;
    int  forks;
    int  open_issues;
    int  is_private;
} gh_repo_t;

typedef struct {
    int  number;
    char state[16];
    char title[128];
    char author[32];
    char head_ref[48];
    char base_ref[48];
    char body[512];
    int  comments;
    int  is_pr;
} gh_issue_t;

typedef struct {
    char tag[48];
    char name[96];
    char published[24];
    char body[384];
    int  prerelease;
} gh_release_t;

typedef struct {
    const char *name;
    uint32_t bg, fg, panel_bg, panel_alt, border;
    uint32_t accent, accent_fg, sel_bg, sel_fg;
    uint32_t side_bg, side_fg, side_sel, status_bg, status_fg;
    uint32_t green, red, yellow, purple, cyan, muted;
} gh_theme_t;

typedef struct {
    int          running;
    int          dirty;
    int          theme_idx;
    int          show_sidebar;
    gh_view_t    view;
    int          sel_idx;
    int          list_scroll;
    int          detail_scroll;
    int          issue_filter; /* 0=open, 1=closed, 2=all */

    /* Local git repo state */
    char         repo_path[256];
    int          is_git_repo;
    char         branch[96];
    char         remote_url[256];
    char         gh_owner_repo[128];
    char         git_version[64];
    gh_file_t    files[GH_MAX_FILES];
    int          n_files;
    int          n_staged;
    int          n_modified;
    int          n_untracked;
    gh_commit_t  commits[GH_MAX_COMMITS];
    int          n_commits;
    gh_branch_t  branches[GH_MAX_BRANCHES];
    int          n_branches;
    gh_tag_t     tags[GH_MAX_TAGS];
    int          n_tags;
    char         diff_buf[GH_MAX_DIFF_SZ];
    char         diff_title[160];

    /* GitHub API state */
    char         gh_user[64];
    char         gh_token[160];
    int          gh_rate_rem;
    gh_repo_t    repos[GH_MAX_REPOS];
    int          n_repos;
    gh_issue_t   issues[GH_MAX_ISSUES];
    int          n_issues;
    gh_issue_t   pulls[GH_MAX_ISSUES];
    int          n_pulls;
    gh_release_t releases[GH_MAX_RELEASES];
    int          n_releases;
    char         detail_buf[GH_MAX_BODY_SZ];
    char         detail_title[160];

    /* Prompt / input bar */
    gh_prompt_t  prompt;
    char         prompt_label[48];
    char         prompt_buf[256];
    int          prompt_len;

    /* Status / overlay */
    char         status[192];
    int          status_is_err;
    int          overlay; /* 0=none, 1=shortcuts, 2=about */
} gh_app_t;

extern const gh_theme_t g_gh_themes[4];

void gh_app_init(gh_app_t *app);
void gh_set_status(gh_app_t *app, int is_err, const char *fmt, ...);
void gh_extract_github_slug(const char *remote_url, char *out, size_t cap);
void gh_shell_quote(const char *in, char *out, size_t cap);

/* Local Git CLI operations */
void gh_git_probe_version(gh_app_t *app);
int  gh_git_open(gh_app_t *app, const char *path);
int  gh_git_refresh(gh_app_t *app);
int  gh_git_load_file_diff(gh_app_t *app, int file_idx);
int  gh_git_load_commit_diff(gh_app_t *app, int commit_idx);
int  gh_git_toggle_stage(gh_app_t *app, int file_idx);
int  gh_git_stage_all(gh_app_t *app);
int  gh_git_commit(gh_app_t *app, const char *msg);
int  gh_git_init_repo(gh_app_t *app, const char *path);
int  gh_git_clone(gh_app_t *app, const char *url, const char *dest);
int  gh_git_run_simple(gh_app_t *app, const char *args, const char *ok_label);
int  gh_git_checkout(gh_app_t *app, const char *branch);
int  gh_git_new_branch(gh_app_t *app, const char *branch);

/* Token persistence (no hardcoded secrets) */
void gh_token_load(gh_app_t *app);
int  gh_token_save(gh_app_t *app, const char *tok);
void gh_token_clear(gh_app_t *app);

/* GitHub REST API v3 operations via libcurl */
int  gh_api_fetch_user_repos(gh_app_t *app, const char *user);
int  gh_api_search_repos(gh_app_t *app, const char *query);
int  gh_api_fetch_issues(gh_app_t *app, const char *owner_repo);
int  gh_api_fetch_pulls(gh_app_t *app, const char *owner_repo);
int  gh_api_fetch_releases(gh_app_t *app, const char *owner_repo);
int  gh_api_create_issue(gh_app_t *app, const char *owner_repo, const char *title, const char *body);
int  gh_api_fetch_rate_limit(gh_app_t *app);
int  gh_api_fetch_profile(gh_app_t *app);

/* ARexx command handler + self-test */
int  gh_handle_rexx(gh_app_t *app, const char *cmd, char *res, size_t res_cap);
int  gh_run_self_test(void);

#endif
