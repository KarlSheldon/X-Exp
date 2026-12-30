#define _POSIX_C_SOURCE 200809L
#include "gh.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <ctype.h>
#include <unistd.h>
#include <sys/stat.h>
#include <curl/curl.h>

const gh_theme_t g_gh_themes[4] = {
    { /* 0: GitHub Dark */
        "GitHub Dark",
        0xFF0D1117U, 0xFFE6EDF3U, 0xFF161B22U, 0xFF1C2128U, 0xFF30363DU,
        0xFF2F81F7U, 0xFFFFFFFFU, 0xFF1F6FEBU, 0xFFFFFFFFU,
        0xFF010409U, 0xFFC9D1D9U, 0xFF1F2937U, 0xFF161B22U, 0xFFC9D1D9U,
        0xFF3FB950U, 0xFFF85149U, 0xFFD29922U, 0xFFA371F7U, 0xFF39C5CFU, 0xFF8B949EU
    },
    { /* 1: GitHub Light */
        "GitHub Light",
        0xFFFFFFFFU, 0xFF1F2328U, 0xFFF6F8FAU, 0xFFEFF2F5U, 0xFFD0D7DEU,
        0xFF0969DAU, 0xFFFFFFFFU, 0xFFDDF4FFU, 0xFF0550AEU,
        0xFFF6F8FAU, 0xFF1F2328U, 0xFFDDE5EEU, 0xFF24292FU, 0xFFFFFFFFU,
        0xFF1A7F37U, 0xFFCF222EU, 0xFF9A6700U, 0xFF8250DFU, 0xFF1B7C83U, 0xFF656D76U
    },
    { /* 2: Amiga Workbench */
        "Workbench",
        0xFF1E293BU, 0xFFE2E8F0U, 0xFF273449U, 0xFF334155U, 0xFF64748BU,
        0xFF2563EBU, 0xFFFFFFFFU, 0xFF3B82F6U, 0xFFFFFFFFU,
        0xFF0F172AU, 0xFFCBD5E1U, 0xFF1E40AFU, 0xFF0F172AU, 0xFFF8FAFCU,
        0xFF4ADE80U, 0xFFF87171U, 0xFFFBBF24U, 0xFFC084FCU, 0xFF22D3EEU, 0xFF94A3B8U
    },
    { /* 3: Amiga High-Contrast */
        "Amiga 3.1",
        0xFFAAAAAAU, 0xFF000000U, 0xFFBBBBBBU, 0xFFCCCCCCU, 0xFF000000U,
        0xFF0055AAU, 0xFFFFFFFFU, 0xFF0055AAU, 0xFFFFFFFFU,
        0xFF999999U, 0xFF000000U, 0xFF0055AAU, 0xFF000000U, 0xFFFFFFFFU,
        0xFF006600U, 0xFFAA0000U, 0xFF885500U, 0xFF550088U, 0xFF005577U, 0xFF444444U
    }
};

void gh_set_status(gh_app_t *app, int is_err, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(app->status, sizeof(app->status), fmt, ap);
    va_end(ap);
    app->status_is_err = is_err;
    app->dirty = 1;
}

void gh_shell_quote(const char *in, char *out, size_t cap) {
    if (!out || cap < 3) return;
    size_t j = 0;
    out[j++] = '\'';
    for (size_t i = 0; in && in[i] && j + 5 < cap; i++) {
        if (in[i] == '\'') {
            out[j++] = '\'';
            out[j++] = '\\';
            out[j++] = '\'';
            out[j++] = '\'';
        } else {
            out[j++] = in[i];
        }
    }
    out[j++] = '\'';
    out[j] = '\0';
}

void gh_extract_github_slug(const char *remote_url, char *out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!remote_url || !remote_url[0]) return;
    const char *p = strstr(remote_url, "github.com/");
    if (p) p += 11;
    else {
        p = strstr(remote_url, "github.com:");
        if (p) p += 11;
        else return;
    }
    size_t len = strlen(p);
    while (len > 0 && (p[len - 1] == '\n' || p[len - 1] == '\r' || p[len - 1] == ' ' || p[len - 1] == '/')) len--;
    if (len >= 4 && strcmp(p + len - 4, ".git") == 0) len -= 4;
    if (len == 0 || len >= cap) return;
    memcpy(out, p, len);
    out[len] = '\0';
    if (!strchr(out, '/')) out[0] = '\0';
}

static void trim_crlf(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
}

static int run_cmd_capture(const char *cmd, char *out, size_t out_cap) {
    if (out && out_cap > 0) out[0] = '\0';
    FILE *fp = popen(cmd, "r");
    if (!fp) return -1;
    size_t used = 0;
    if (out && out_cap > 1) {
        while (used + 1 < out_cap) {
            size_t r = fread(out + used, 1, out_cap - 1 - used, fp);
            if (r == 0) break;
            used += r;
        }
        out[used] = '\0';
    } else {
        char drain[256];
        while (fread(drain, 1, sizeof(drain), fp) > 0) {}
    }
    int rc = pclose(fp);
    return rc;
}

static void build_git_cmd(const gh_app_t *app, const char *args, char *buf, size_t cap) {
    if (app && app->repo_path[0]) {
        char qpath[512];
        gh_shell_quote(app->repo_path, qpath, sizeof(qpath));
        snprintf(buf, cap, "git --no-pager -c color.ui=false -C %s %s 2>&1", qpath, args);
    } else {
        snprintf(buf, cap, "git --no-pager -c color.ui=false %s 2>&1", args);
    }
}

void gh_git_probe_version(gh_app_t *app) {
    char buf[128];
    if (run_cmd_capture("git --version 2>&1", buf, sizeof(buf)) == 0 && buf[0]) {
        trim_crlf(buf);
        snprintf(app->git_version, sizeof(app->git_version), "%s", buf);
    } else {
        snprintf(app->git_version, sizeof(app->git_version), "git (unavailable)");
    }
}

static void token_path(char *out, size_t cap) {
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/root";
    snprintf(out, cap, "%s/.config/aixgithub/token", home);
}

void gh_token_load(gh_app_t *app) {
    app->gh_token[0] = '\0';
    const char *env = getenv("GITHUB_TOKEN");
    if (env && env[0]) {
        snprintf(app->gh_token, sizeof(app->gh_token), "%s", env);
        return;
    }
    char p[256];
    token_path(p, sizeof(p));
    FILE *fp = fopen(p, "r");
    if (!fp) fp = fopen("/etc/aixgithub.token", "r");
    if (fp) {
        if (fgets(app->gh_token, (int)sizeof(app->gh_token), fp)) {
            trim_crlf(app->gh_token);
        }
        fclose(fp);
    }
}

int gh_token_save(gh_app_t *app, const char *tok) {
    if (!tok) return -1;
    snprintf(app->gh_token, sizeof(app->gh_token), "%s", tok);
    trim_crlf(app->gh_token);
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/root";
    char dir[256], p[288];
    snprintf(dir, sizeof(dir), "%s/.config", home);
    mkdir(dir, 0700);
    snprintf(dir, sizeof(dir), "%s/.config/aixgithub", home);
    mkdir(dir, 0700);
    snprintf(p, sizeof(p), "%s/token", dir);
    FILE *fp = fopen(p, "w");
    if (!fp) {
        gh_set_status(app, 1, "Failed to save token to %s", p);
        return -1;
    }
    fprintf(fp, "%s\n", app->gh_token);
    fclose(fp);
    chmod(p, 0600);
    gh_set_status(app, 0, "GitHub token saved (0600)");
    return 0;
}

void gh_token_clear(gh_app_t *app) {
    app->gh_token[0] = '\0';
    char p[256];
    token_path(p, sizeof(p));
    unlink(p);
    gh_set_status(app, 0, "Signed out of GitHub (token cleared)");
}

void gh_app_init(gh_app_t *app) {
    memset(app, 0, sizeof(*app));
    app->running = 1;
    app->dirty = 1;
    app->theme_idx = 0; /* GitHub Dark */
    app->show_sidebar = 1;
    app->view = GH_VIEW_DASHBOARD;
    app->gh_rate_rem = -1;
    snprintf(app->gh_user, sizeof(app->gh_user), "KarlSheldon");
    snprintf(app->gh_owner_repo, sizeof(app->gh_owner_repo), "KarlSheldon/AI-X");
    gh_token_load(app);
    gh_git_probe_version(app);
    if (!getcwd(app->repo_path, sizeof(app->repo_path))) {
        snprintf(app->repo_path, sizeof(app->repo_path), ".");
    }
    gh_git_refresh(app);
}

int gh_git_open(gh_app_t *app, const char *path) {
    if (!path || !path[0]) return -1;
    snprintf(app->repo_path, sizeof(app->repo_path), "%s", path);
    trim_crlf(app->repo_path);
    app->sel_idx = 0;
    app->list_scroll = 0;
    app->detail_scroll = 0;
    return gh_git_refresh(app);
}

int gh_git_refresh(gh_app_t *app) {
    app->n_files = 0;
    app->n_staged = app->n_modified = app->n_untracked = 0;
    app->n_commits = 0;
    app->n_branches = 0;
    app->n_tags = 0;
    app->branch[0] = '\0';
    app->remote_url[0] = '\0';

    char cmd[768], buf[8192];
    build_git_cmd(app, "rev-parse --is-inside-work-tree", cmd, sizeof(cmd));
    if (run_cmd_capture(cmd, buf, sizeof(buf)) != 0 || strncmp(buf, "true", 4) != 0) {
        app->is_git_repo = 0;
        snprintf(app->diff_title, sizeof(app->diff_title), "No Git Repository");
        snprintf(app->diff_buf, sizeof(app->diff_buf),
                 "Current directory is not a Git repository:\n  %s\n\n"
                 "Use toolbar buttons or menu items:\n"
                 "  - Repository -> Open Local Repo...\n"
                 "  - Repository -> Clone Repository...\n"
                 "  - Repository -> New / Init Repo\n"
                 "  - GitHub -> Search GitHub...\n",
                 app->repo_path);
        gh_set_status(app, 0, "Not a git repo: %s", app->repo_path);
        return -1;
    }
    app->is_git_repo = 1;

    /* Current branch */
    build_git_cmd(app, "rev-parse --abbrev-ref HEAD", cmd, sizeof(cmd));
    if (run_cmd_capture(cmd, buf, sizeof(buf)) == 0) {
        trim_crlf(buf);
        snprintf(app->branch, sizeof(app->branch), "%s", buf);
    }

    /* Origin URL -> extract GitHub owner/repo slug */
    build_git_cmd(app, "remote get-url origin", cmd, sizeof(cmd));
    if (run_cmd_capture(cmd, buf, sizeof(buf)) == 0) {
        trim_crlf(buf);
        if (buf[0] && !strstr(buf, "No such remote")) {
            snprintf(app->remote_url, sizeof(app->remote_url), "%s", buf);
            char slug[128];
            gh_extract_github_slug(app->remote_url, slug, sizeof(slug));
            if (slug[0]) snprintf(app->gh_owner_repo, sizeof(app->gh_owner_repo), "%s", slug);
        }
    }

    /* Status --porcelain */
    build_git_cmd(app, "status --porcelain", cmd, sizeof(cmd));
    if (run_cmd_capture(cmd, buf, sizeof(buf)) == 0) {
        char *line = buf;
        while (*line && app->n_files < GH_MAX_FILES) {
            char *nl = strchr(line, '\n');
            if (nl) *nl = '\0';
            if (strlen(line) >= 4) {
                gh_file_t *f = &app->files[app->n_files++];
                f->x_st = line[0];
                f->y_st = line[1];
                const char *p = line + 3;
                snprintf(f->path, sizeof(f->path), "%s", p);
                if (f->x_st == '?' && f->y_st == '?') app->n_untracked++;
                else {
                    if (f->x_st != ' ') app->n_staged++;
                    if (f->y_st != ' ') app->n_modified++;
                }
            }
            if (!nl) break;
            line = nl + 1;
        }
    }

    /* Commit log (tab-separated) */
    char logbuf[16384];
    build_git_cmd(app, "log -n 80 --pretty=format:%h%x09%H%x09%an%x09%ad%x09%d%x09%s --date=short",
                  cmd, sizeof(cmd));
    if (run_cmd_capture(cmd, logbuf, sizeof(logbuf)) == 0) {
        char *line = logbuf;
        while (*line && app->n_commits < GH_MAX_COMMITS) {
            char *nl = strchr(line, '\n');
            if (nl) *nl = '\0';
            if (line[0]) {
                gh_commit_t *c = &app->commits[app->n_commits];
                memset(c, 0, sizeof(*c));
                char *p = line;
                char *cols[6] = {0};
                int nc = 0;
                while (nc < 6 && p) {
                    cols[nc++] = p;
                    char *tab = strchr(p, '\t');
                    if (tab && nc < 6) { *tab = '\0'; p = tab + 1; }
                    else p = NULL;
                }
                if (nc >= 5) {
                    snprintf(c->hash, sizeof(c->hash), "%s", cols[0] ? cols[0] : "");
                    snprintf(c->full_hash, sizeof(c->full_hash), "%s", cols[1] ? cols[1] : "");
                    snprintf(c->author, sizeof(c->author), "%s", cols[2] ? cols[2] : "");
                    snprintf(c->date, sizeof(c->date), "%s", cols[3] ? cols[3] : "");
                    snprintf(c->refs, sizeof(c->refs), "%s", cols[4] ? cols[4] : "");
                    snprintf(c->subject, sizeof(c->subject), "%s", (nc >= 6 && cols[5]) ? cols[5] : "");
                    trim_crlf(c->subject);
                    app->n_commits++;
                }
            }
            if (!nl) break;
            line = nl + 1;
        }
    }

    /* Branches */
    build_git_cmd(app, "branch -a", cmd, sizeof(cmd));
    if (run_cmd_capture(cmd, buf, sizeof(buf)) == 0) {
        char *line = buf;
        while (*line && app->n_branches < GH_MAX_BRANCHES) {
            char *nl = strchr(line, '\n');
            if (nl) *nl = '\0';
            if (strlen(line) >= 3) {
                gh_branch_t *b = &app->branches[app->n_branches++];
                b->is_current = (line[0] == '*');
                const char *nm = line + 2;
                while (*nm == ' ') nm++;
                b->is_remote = (strncmp(nm, "remotes/", 8) == 0);
                snprintf(b->name, sizeof(b->name), "%s", nm);
                trim_crlf(b->name);
            }
            if (!nl) break;
            line = nl + 1;
        }
    }

    /* Tags */
    build_git_cmd(app, "tag -l", cmd, sizeof(cmd));
    if (run_cmd_capture(cmd, buf, sizeof(buf)) == 0) {
        char *line = buf;
        while (*line && app->n_tags < GH_MAX_TAGS) {
            char *nl = strchr(line, '\n');
            if (nl) *nl = '\0';
            trim_crlf(line);
            if (line[0]) {
                snprintf(app->tags[app->n_tags++].name, sizeof(app->tags[0].name), "%s", line);
            }
            if (!nl) break;
            line = nl + 1;
        }
    }

    /* Populate initial diff */
    if (app->n_files > 0) {
        gh_git_load_file_diff(app, 0);
    } else if (app->n_commits > 0) {
        gh_git_load_commit_diff(app, 0);
    } else {
        snprintf(app->diff_title, sizeof(app->diff_title), "Clean working tree");
        snprintf(app->diff_buf, sizeof(app->diff_buf), "Working tree clean on branch '%s'.\n", app->branch);
    }

    gh_set_status(app, 0, "Repo OK [%s] staged=%d mod=%d untr=%d commits=%d",
                  app->branch[0] ? app->branch : "HEAD",
                  app->n_staged, app->n_modified, app->n_untracked, app->n_commits);
    return 0;
}

int gh_git_load_file_diff(gh_app_t *app, int file_idx) {
    if (!app->is_git_repo || file_idx < 0 || file_idx >= app->n_files) return -1;
    gh_file_t *f = &app->files[file_idx];
    char qp[512], cmd[768];
    gh_shell_quote(f->path, qp, sizeof(qp));
    app->detail_scroll = 0;
    if (f->x_st == '?' && f->y_st == '?') {
        snprintf(app->diff_title, sizeof(app->diff_title), "Untracked: %s", f->path);
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", app->repo_path, f->path);
        FILE *fp = fopen(full, "r");
        if (!fp) {
            snprintf(app->diff_buf, sizeof(app->diff_buf), "(cannot open %s)", full);
            return -1;
        }
        size_t pos = (size_t)snprintf(app->diff_buf, sizeof(app->diff_buf),
                                      "diff --git a/%s b/%s\nnew file\n--- /dev/null\n+++ b/%s\n",
                                      f->path, f->path, f->path);
        char line[512];
        while (fgets(line, sizeof(line), fp) && pos + 2 < sizeof(app->diff_buf)) {
            int n = snprintf(app->diff_buf + pos, sizeof(app->diff_buf) - pos, "+%s", line);
            if (n <= 0) break;
            pos += (size_t)n;
        }
        fclose(fp);
        app->dirty = 1;
        return 0;
    }
    snprintf(app->diff_title, sizeof(app->diff_title), "Diff: %s", f->path);
    char args[600];
    snprintf(args, sizeof(args), "%s -- %s",
             (f->x_st != ' ' && f->y_st == ' ') ? "diff --cached" : "diff", qp);
    build_git_cmd(app, args, cmd, sizeof(cmd));
    run_cmd_capture(cmd, app->diff_buf, sizeof(app->diff_buf));
    if (!app->diff_buf[0]) {
        snprintf(app->diff_buf, sizeof(app->diff_buf), "(no diff output for %s)\n", f->path);
    }
    app->dirty = 1;
    return 0;
}

int gh_git_load_commit_diff(gh_app_t *app, int commit_idx) {
    if (!app->is_git_repo || commit_idx < 0 || commit_idx >= app->n_commits) return -1;
    gh_commit_t *c = &app->commits[commit_idx];
    char args[128], cmd[768];
    snprintf(app->diff_title, sizeof(app->diff_title), "Commit %s: %s", c->hash, c->subject);
    snprintf(args, sizeof(args), "show --stat -p -n 1 %s", c->hash);
    build_git_cmd(app, args, cmd, sizeof(cmd));
    app->detail_scroll = 0;
    run_cmd_capture(cmd, app->diff_buf, sizeof(app->diff_buf));
    app->dirty = 1;
    return 0;
}

int gh_git_toggle_stage(gh_app_t *app, int file_idx) {
    if (!app->is_git_repo || file_idx < 0 || file_idx >= app->n_files) return -1;
    gh_file_t *f = &app->files[file_idx];
    char qp[512], args[600], cmd[768], out[512];
    gh_shell_quote(f->path, qp, sizeof(qp));
    int unstage = (f->x_st != ' ' && f->x_st != '?' && f->y_st == ' ');
    snprintf(args, sizeof(args), "%s -- %s", unstage ? "reset HEAD" : "add", qp);
    build_git_cmd(app, args, cmd, sizeof(cmd));
    int rc = run_cmd_capture(cmd, out, sizeof(out));
    gh_git_refresh(app);
    if (rc != 0) gh_set_status(app, 1, "Stage failed: %s", out);
    else gh_set_status(app, 0, "%s: %s", unstage ? "Unstaged" : "Staged", f->path);
    return rc;
}

int gh_git_stage_all(gh_app_t *app) {
    if (!app->is_git_repo) return -1;
    return gh_git_run_simple(app, "add -A", "Staged all changes");
}

int gh_git_commit(gh_app_t *app, const char *msg) {
    if (!app->is_git_repo || !msg || !msg[0]) return -1;
    char qm[512], args[600], cmd[768], out[1024];
    gh_shell_quote(msg, qm, sizeof(qm));
    snprintf(args, sizeof(args), "commit -m %s", qm);
    build_git_cmd(app, args, cmd, sizeof(cmd));
    int rc = run_cmd_capture(cmd, out, sizeof(out));
    trim_crlf(out);
    gh_git_refresh(app);
    if (rc != 0) gh_set_status(app, 1, "Commit failed: %.120s", out);
    else gh_set_status(app, 0, "Committed: %.120s", msg);
    return rc;
}

int gh_git_init_repo(gh_app_t *app, const char *path) {
    const char *p = (path && path[0]) ? path : app->repo_path;
    char qp[512], cmd[768], out[512];
    mkdir(p, 0755);
    gh_shell_quote(p, qp, sizeof(qp));
    snprintf(cmd, sizeof(cmd), "git init %s 2>&1", qp);
    int rc = run_cmd_capture(cmd, out, sizeof(out));
    trim_crlf(out);
    if (rc == 0) {
        snprintf(app->repo_path, sizeof(app->repo_path), "%s", p);
        gh_git_refresh(app);
        gh_set_status(app, 0, "Initialized repo at %s", p);
    } else {
        gh_set_status(app, 1, "git init failed: %.120s", out);
    }
    return rc;
}

int gh_git_clone(gh_app_t *app, const char *url, const char *dest) {
    if (!url || !url[0]) return -1;
    char qu[512], qd[512], cmd[1280], out[1024];
    gh_shell_quote(url, qu, sizeof(qu));
    if (dest && dest[0]) {
        gh_shell_quote(dest, qd, sizeof(qd));
        snprintf(cmd, sizeof(cmd), "git clone %s %s 2>&1", qu, qd);
    } else {
        snprintf(cmd, sizeof(cmd), "git clone %s 2>&1", qu);
    }
    gh_set_status(app, 0, "Cloning %s...", url);
    int rc = run_cmd_capture(cmd, out, sizeof(out));
    trim_crlf(out);
    if (rc == 0) {
        if (dest && dest[0]) snprintf(app->repo_path, sizeof(app->repo_path), "%s", dest);
        gh_git_refresh(app);
        gh_set_status(app, 0, "Cloned %s", url);
    } else {
        gh_set_status(app, 1, "Clone failed: %.120s", out);
    }
    return rc;
}

int gh_git_run_simple(gh_app_t *app, const char *args, const char *ok_label) {
    if (!app->is_git_repo) {
        gh_set_status(app, 1, "Open a git repository first");
        return -1;
    }
    char cmd[768], out[1024];
    build_git_cmd(app, args, cmd, sizeof(cmd));
    int rc = run_cmd_capture(cmd, out, sizeof(out));
    trim_crlf(out);
    gh_git_refresh(app);
    if (rc != 0) gh_set_status(app, 1, "git %s failed: %.120s", args, out);
    else gh_set_status(app, 0, "%s", ok_label ? ok_label : "Done");
    return rc;
}

int gh_git_checkout(gh_app_t *app, const char *branch) {
    if (!app->is_git_repo || !branch || !branch[0]) return -1;
    char qb[256], args[320];
    const char *b = branch;
    if (strncmp(b, "remotes/origin/", 15) == 0) b += 15;
    gh_shell_quote(b, qb, sizeof(qb));
    snprintf(args, sizeof(args), "checkout %s", qb);
    return gh_git_run_simple(app, args, "Switched branch");
}

int gh_git_new_branch(gh_app_t *app, const char *branch) {
    if (!app->is_git_repo || !branch || !branch[0]) return -1;
    char qb[256], args[320];
    gh_shell_quote(branch, qb, sizeof(qb));
    snprintf(args, sizeof(args), "checkout -b %s", qb);
    return gh_git_run_simple(app, args, "Created & switched to new branch");
}

/* ==================== Minimal JSON Parser ==================== */
typedef struct {
    char  *data;
    size_t len;
    size_t cap;
} mem_buf_t;

static size_t curl_write_cb(void *ptr, size_t size, size_t nmemb, void *user) {
    mem_buf_t *m = (mem_buf_t *)user;
    size_t n = size * nmemb;
    if (m->len + n + 1 > m->cap) {
        size_t ncap = m->cap ? m->cap * 2 : 8192;
        while (ncap < m->len + n + 1) ncap *= 2;
        if (ncap > 2 * 1024 * 1024) return 0;
        char *nb = (char *)realloc(m->data, ncap);
        if (!nb) return 0;
        m->data = nb;
        m->cap = ncap;
    }
    memcpy(m->data + m->len, ptr, n);
    m->len += n;
    m->data[m->len] = '\0';
    return n;
}

static size_t curl_hdr_cb(char *buf, size_t size, size_t nitems, void *user) {
    gh_app_t *app = (gh_app_t *)user;
    size_t n = size * nitems;
    if (n > 22 && strncasecmp(buf, "X-RateLimit-Remaining:", 22) == 0) {
        app->gh_rate_rem = atoi(buf + 22);
    }
    return n;
}

static const char *skip_ws(const char *p) {
    while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

static const char *json_skip_value(const char *p);

static const char *json_parse_str(const char *p, char *out, size_t cap) {
    p = skip_ws(p);
    if (*p != '"') {
        if (out && cap) out[0] = '\0';
        return p;
    }
    p++;
    size_t j = 0;
    while (*p && *p != '"') {
        char c = *p++;
        if (c == '\\' && *p) {
            char e = *p++;
            switch (e) {
                case 'n': c = '\n'; break;
                case 'r': c = '\r'; break;
                case 't': c = '\t'; break;
                case '"': c = '"'; break;
                case '\\': c = '\\'; break;
                case '/': c = '/'; break;
                case 'u':
                    for (int k = 0; k < 4 && *p; k++) p++;
                    c = '?';
                    break;
                default: c = e; break;
            }
        }
        if (out && j + 1 < cap) out[j++] = c;
    }
    if (out && cap) out[j] = '\0';
    if (*p == '"') p++;
    return p;
}

static const char *json_skip_value(const char *p) {
    p = skip_ws(p);
    if (*p == '"') return json_parse_str(p, NULL, 0);
    if (*p == '{') {
        p++;
        int depth = 1;
        while (*p && depth > 0) {
            if (*p == '"') p = json_parse_str(p, NULL, 0);
            else if (*p == '{') { depth++; p++; }
            else if (*p == '}') { depth--; p++; }
            else p++;
        }
        return p;
    }
    if (*p == '[') {
        p++;
        int depth = 1;
        while (*p && depth > 0) {
            if (*p == '"') p = json_parse_str(p, NULL, 0);
            else if (*p == '[') { depth++; p++; }
            else if (*p == ']') { depth--; p++; }
            else p++;
        }
        return p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' && !isspace((unsigned char)*p)) p++;
    return p;
}

/* Extract top-level key from a JSON object substring [obj..end) */
static int json_obj_get_str(const char *obj, const char *key, char *out, size_t cap) {
    const char *p = skip_ws(obj);
    if (out && cap) out[0] = '\0';
    if (*p != '{') return 0;
    p++;
    while (*p) {
        p = skip_ws(p);
        if (*p == '}') break;
        if (*p == ',') { p++; continue; }
        char k[64];
        p = json_parse_str(p, k, sizeof(k));
        p = skip_ws(p);
        if (*p == ':') p++;
        p = skip_ws(p);
        if (strcmp(k, key) == 0) {
            if (*p == '"') {
                json_parse_str(p, out, cap);
                return 1;
            }
            if (strncmp(p, "null", 4) == 0) return 0;
            size_t j = 0;
            while (*p && *p != ',' && *p != '}' && !isspace((unsigned char)*p)) {
                if (out && j + 1 < cap) out[j++] = *p;
                p++;
            }
            if (out && cap) out[j] = '\0';
            return 1;
        }
        p = json_skip_value(p);
    }
    return 0;
}

static int json_obj_get_sub(const char *obj, const char *key, const char **sub_out) {
    const char *p = skip_ws(obj);
    if (*p != '{') return 0;
    p++;
    while (*p) {
        p = skip_ws(p);
        if (*p == '}') break;
        if (*p == ',') { p++; continue; }
        char k[64];
        p = json_parse_str(p, k, sizeof(k));
        p = skip_ws(p);
        if (*p == ':') p++;
        p = skip_ws(p);
        if (strcmp(k, key) == 0) {
            if (*p == '{' || *p == '[') { *sub_out = p; return 1; }
            return 0;
        }
        p = json_skip_value(p);
    }
    return 0;
}

static int json_obj_get_int(const char *obj, const char *key) {
    char tmp[32];
    if (!json_obj_get_str(obj, key, tmp, sizeof(tmp))) return 0;
    return atoi(tmp);
}

static int gh_http_request(gh_app_t *app, const char *url, const char *post_json,
                           mem_buf_t *resp, long *http_code) {
    memset(resp, 0, sizeof(*resp));
    if (http_code) *http_code = 0;
    CURL *c = curl_easy_init();
    if (!c) return -1;
    struct curl_slist *hdrs = NULL;
    hdrs = curl_slist_append(hdrs, "Accept: application/vnd.github+json");
    hdrs = curl_slist_append(hdrs, "User-Agent: AmI x64 GitHub/1.0 (AmigaOS68k)");
    hdrs = curl_slist_append(hdrs, "X-GitHub-Api-Version: 2022-11-28");
    char auth[256];
    if (app->gh_token[0]) {
        snprintf(auth, sizeof(auth), "Authorization: Bearer %s", app->gh_token);
        hdrs = curl_slist_append(hdrs, auth);
    }
    if (post_json) {
        hdrs = curl_slist_append(hdrs, "Content-Type: application/json");
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, post_json);
    }
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, curl_write_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, resp);
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, curl_hdr_cb);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, app);
    if (access("/etc/ssl/certs/ca-fast.crt", R_OK) == 0) {
        curl_easy_setopt(c, CURLOPT_CAINFO, "/etc/ssl/certs/ca-fast.crt");
    }
    CURLcode rc = curl_easy_perform(c);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    if (http_code) *http_code = code;
    curl_slist_free_all(hdrs);
    curl_easy_cleanup(c);
    if (rc != CURLE_OK) {
        free(resp->data);
        memset(resp, 0, sizeof(*resp));
        gh_set_status(app, 1, "HTTP error: %s", curl_easy_strerror(rc));
        return -1;
    }
    return 0;
}

static void parse_repos_array(gh_app_t *app, const char *arr) {
    app->n_repos = 0;
    const char *p = skip_ws(arr);
    if (*p != '[') return;
    p++;
    while (*p && app->n_repos < GH_MAX_REPOS) {
        p = skip_ws(p);
        if (*p == ']') break;
        if (*p == ',') { p++; continue; }
        if (*p != '{') { p = json_skip_value(p); continue; }
        gh_repo_t *r = &app->repos[app->n_repos++];
        memset(r, 0, sizeof(*r));
        json_obj_get_str(p, "full_name", r->full_name, sizeof(r->full_name));
        json_obj_get_str(p, "description", r->description, sizeof(r->description));
        json_obj_get_str(p, "language", r->language, sizeof(r->language));
        json_obj_get_str(p, "default_branch", r->default_branch, sizeof(r->default_branch));
        json_obj_get_str(p, "clone_url", r->clone_url, sizeof(r->clone_url));
        r->stars = json_obj_get_int(p, "stargazers_count");
        r->forks = json_obj_get_int(p, "forks_count");
        r->open_issues = json_obj_get_int(p, "open_issues_count");
        char pv[16];
        json_obj_get_str(p, "private", pv, sizeof(pv));
        r->is_private = (strcmp(pv, "true") == 0);
        p = json_skip_value(p);
    }
}

int gh_api_fetch_user_repos(gh_app_t *app, const char *user) {
    char url[256];
    if (user && user[0]) snprintf(app->gh_user, sizeof(app->gh_user), "%s", user);
    if (app->gh_token[0] && (!user || !user[0])) {
        snprintf(url, sizeof(url), "https://api.github.com/user/repos?sort=updated&per_page=40");
    } else {
        snprintf(url, sizeof(url), "https://api.github.com/users/%s/repos?sort=updated&per_page=40",
                 app->gh_user[0] ? app->gh_user : "KarlSheldon");
    }
    mem_buf_t mb;
    long code = 0;
    if (gh_http_request(app, url, NULL, &mb, &code) != 0) return -1;
    if (code >= 200 && code < 300 && mb.data) {
        parse_repos_array(app, mb.data);
        gh_set_status(app, 0, "Loaded %d GitHub repos for %s", app->n_repos, app->gh_user);
        free(mb.data);
        return 0;
    }
    gh_set_status(app, 1, "GitHub API HTTP %ld fetching repos", code);
    free(mb.data);
    return -1;
}

static void url_encode(const char *in, char *out, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 4 < cap; i++) {
        unsigned char c = (unsigned char)in[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '/') out[j++] = (char)c;
        else if (c == ' ') out[j++] = '+';
        else { j += (size_t)snprintf(out + j, cap - j, "%%%02X", c); }
    }
    out[j] = '\0';
}

int gh_api_search_repos(gh_app_t *app, const char *query) {
    if (!query || !query[0]) return -1;
    char enc[256], url[384];
    url_encode(query, enc, sizeof(enc));
    snprintf(url, sizeof(url), "https://api.github.com/search/repositories?q=%s&per_page=30", enc);
    mem_buf_t mb;
    long code = 0;
    if (gh_http_request(app, url, NULL, &mb, &code) != 0) return -1;
    if (code >= 200 && code < 300 && mb.data) {
        const char *items = NULL;
        if (json_obj_get_sub(mb.data, "items", &items)) {
            parse_repos_array(app, items);
        }
        gh_set_status(app, 0, "Found %d repos for '%s'", app->n_repos, query);
        free(mb.data);
        return 0;
    }
    gh_set_status(app, 1, "GitHub search HTTP %ld", code);
    free(mb.data);
    return -1;
}

int gh_api_fetch_issues(gh_app_t *app, const char *owner_repo) {
    if (owner_repo && owner_repo[0]) snprintf(app->gh_owner_repo, sizeof(app->gh_owner_repo), "%s", owner_repo);
    const char *st = (app->issue_filter == 1) ? "closed" : ((app->issue_filter == 2) ? "all" : "open");
    char url[288];
    snprintf(url, sizeof(url), "https://api.github.com/repos/%s/issues?state=%s&per_page=40", app->gh_owner_repo, st);
    mem_buf_t mb;
    long code = 0;
    if (gh_http_request(app, url, NULL, &mb, &code) != 0) return -1;
    if (code >= 200 && code < 300 && mb.data) {
        app->n_issues = 0;
        const char *p = skip_ws(mb.data);
        if (*p == '[') {
            p++;
            while (*p && app->n_issues < GH_MAX_ISSUES) {
                p = skip_ws(p);
                if (*p == ']') break;
                if (*p == ',') { p++; continue; }
                if (*p != '{') { p = json_skip_value(p); continue; }
                const char *pr_sub = NULL;
                int is_pr = json_obj_get_sub(p, "pull_request", &pr_sub);
                if (!is_pr) {
                    gh_issue_t *it = &app->issues[app->n_issues++];
                    memset(it, 0, sizeof(*it));
                    it->number = json_obj_get_int(p, "number");
                    it->comments = json_obj_get_int(p, "comments");
                    json_obj_get_str(p, "state", it->state, sizeof(it->state));
                    json_obj_get_str(p, "title", it->title, sizeof(it->title));
                    json_obj_get_str(p, "body", it->body, sizeof(it->body));
                    const char *usr = NULL;
                    if (json_obj_get_sub(p, "user", &usr)) {
                        json_obj_get_str(usr, "login", it->author, sizeof(it->author));
                    }
                }
                p = json_skip_value(p);
            }
        }
        gh_set_status(app, 0, "Loaded %d issues from %s", app->n_issues, app->gh_owner_repo);
        free(mb.data);
        return 0;
    }
    gh_set_status(app, 1, "Issues HTTP %ld for %s", code, app->gh_owner_repo);
    free(mb.data);
    return -1;
}

int gh_api_fetch_pulls(gh_app_t *app, const char *owner_repo) {
    if (owner_repo && owner_repo[0]) snprintf(app->gh_owner_repo, sizeof(app->gh_owner_repo), "%s", owner_repo);
    char url[288];
    snprintf(url, sizeof(url), "https://api.github.com/repos/%s/pulls?state=all&per_page=30", app->gh_owner_repo);
    mem_buf_t mb;
    long code = 0;
    if (gh_http_request(app, url, NULL, &mb, &code) != 0) return -1;
    if (code >= 200 && code < 300 && mb.data) {
        app->n_pulls = 0;
        const char *p = skip_ws(mb.data);
        if (*p == '[') {
            p++;
            while (*p && app->n_pulls < GH_MAX_ISSUES) {
                p = skip_ws(p);
                if (*p == ']') break;
                if (*p == ',') { p++; continue; }
                if (*p != '{') { p = json_skip_value(p); continue; }
                gh_issue_t *it = &app->pulls[app->n_pulls++];
                memset(it, 0, sizeof(*it));
                it->is_pr = 1;
                it->number = json_obj_get_int(p, "number");
                json_obj_get_str(p, "state", it->state, sizeof(it->state));
                json_obj_get_str(p, "title", it->title, sizeof(it->title));
                json_obj_get_str(p, "body", it->body, sizeof(it->body));
                const char *sub = NULL;
                if (json_obj_get_sub(p, "user", &sub)) json_obj_get_str(sub, "login", it->author, sizeof(it->author));
                if (json_obj_get_sub(p, "head", &sub)) json_obj_get_str(sub, "ref", it->head_ref, sizeof(it->head_ref));
                if (json_obj_get_sub(p, "base", &sub)) json_obj_get_str(sub, "ref", it->base_ref, sizeof(it->base_ref));
                p = json_skip_value(p);
            }
        }
        gh_set_status(app, 0, "Loaded %d PRs from %s", app->n_pulls, app->gh_owner_repo);
        free(mb.data);
        return 0;
    }
    gh_set_status(app, 1, "PRs HTTP %ld for %s", code, app->gh_owner_repo);
    free(mb.data);
    return -1;
}

int gh_api_fetch_releases(gh_app_t *app, const char *owner_repo) {
    if (owner_repo && owner_repo[0]) snprintf(app->gh_owner_repo, sizeof(app->gh_owner_repo), "%s", owner_repo);
    char url[288];
    snprintf(url, sizeof(url), "https://api.github.com/repos/%s/releases?per_page=20", app->gh_owner_repo);
    mem_buf_t mb;
    long code = 0;
    if (gh_http_request(app, url, NULL, &mb, &code) != 0) return -1;
    if (code >= 200 && code < 300 && mb.data) {
        app->n_releases = 0;
        const char *p = skip_ws(mb.data);
        if (*p == '[') {
            p++;
            while (*p && app->n_releases < GH_MAX_RELEASES) {
                p = skip_ws(p);
                if (*p == ']') break;
                if (*p == ',') { p++; continue; }
                if (*p != '{') { p = json_skip_value(p); continue; }
                gh_release_t *rl = &app->releases[app->n_releases++];
                memset(rl, 0, sizeof(*rl));
                json_obj_get_str(p, "tag_name", rl->tag, sizeof(rl->tag));
                json_obj_get_str(p, "name", rl->name, sizeof(rl->name));
                json_obj_get_str(p, "published_at", rl->published, sizeof(rl->published));
                if (strlen(rl->published) > 10) rl->published[10] = '\0';
                json_obj_get_str(p, "body", rl->body, sizeof(rl->body));
                char pv[16];
                json_obj_get_str(p, "prerelease", pv, sizeof(pv));
                rl->prerelease = (strcmp(pv, "true") == 0);
                p = json_skip_value(p);
            }
        }
        gh_set_status(app, 0, "Loaded %d releases from %s", app->n_releases, app->gh_owner_repo);
        free(mb.data);
        return 0;
    }
    gh_set_status(app, 1, "Releases HTTP %ld for %s", code, app->gh_owner_repo);
    free(mb.data);
    return -1;
}

int gh_api_create_issue(gh_app_t *app, const char *owner_repo, const char *title, const char *body) {
    if (!app->gh_token[0]) {
        gh_set_status(app, 1, "Sign in with a GitHub PAT token first");
        return -1;
    }
    if (!title || !title[0]) return -1;
    const char *slug = (owner_repo && owner_repo[0]) ? owner_repo : app->gh_owner_repo;
    char url[288], esc_t[256], esc_b[512], payload[1024];
    size_t j = 0;
    for (size_t i = 0; title[i] && j + 2 < sizeof(esc_t); i++) {
        if (title[i] == '"' || title[i] == '\\') esc_t[j++] = '\\';
        esc_t[j++] = title[i];
    }
    esc_t[j] = '\0';
    j = 0;
    for (size_t i = 0; body && body[i] && j + 2 < sizeof(esc_b); i++) {
        if (body[i] == '"' || body[i] == '\\') esc_b[j++] = '\\';
        if (body[i] == '\n') { esc_b[j++] = '\\'; esc_b[j++] = 'n'; }
        else esc_b[j++] = body[i];
    }
    esc_b[j] = '\0';
    snprintf(url, sizeof(url), "https://api.github.com/repos/%s/issues", slug);
    snprintf(payload, sizeof(payload), "{\"title\":\"%s\",\"body\":\"%s\"}", esc_t, esc_b);
    mem_buf_t mb;
    long code = 0;
    if (gh_http_request(app, url, payload, &mb, &code) != 0) return -1;
    if (code >= 200 && code < 300) {
        int num = mb.data ? json_obj_get_int(mb.data, "number") : 0;
        gh_set_status(app, 0, "Created issue #%d on %s", num, slug);
        free(mb.data);
        gh_api_fetch_issues(app, slug);
        return 0;
    }
    gh_set_status(app, 1, "Create issue failed (HTTP %ld)", code);
    free(mb.data);
    return -1;
}

int gh_api_fetch_rate_limit(gh_app_t *app) {
    mem_buf_t mb;
    long code = 0;
    if (gh_http_request(app, "https://api.github.com/rate_limit", NULL, &mb, &code) != 0) return -1;
    if (code >= 200 && code < 300 && mb.data) {
        const char *core = NULL;
        if (json_obj_get_sub(mb.data, "rate", &core)) {
            app->gh_rate_rem = json_obj_get_int(core, "remaining");
            int lim = json_obj_get_int(core, "limit");
            gh_set_status(app, 0, "GitHub API rate limit: %d/%d remaining", app->gh_rate_rem, lim);
        }
        free(mb.data);
        return 0;
    }
    gh_set_status(app, 1, "Rate limit HTTP %ld", code);
    free(mb.data);
    return -1;
}

int gh_api_fetch_profile(gh_app_t *app) {
    char url[256];
    if (app->gh_token[0]) snprintf(url, sizeof(url), "https://api.github.com/user");
    else snprintf(url, sizeof(url), "https://api.github.com/users/%s", app->gh_user[0] ? app->gh_user : "KarlSheldon");
    mem_buf_t mb;
    long code = 0;
    if (gh_http_request(app, url, NULL, &mb, &code) != 0) return -1;
    if (code >= 200 && code < 300 && mb.data) {
        char login[64], name[96], bio[192];
        json_obj_get_str(mb.data, "login", login, sizeof(login));
        json_obj_get_str(mb.data, "name", name, sizeof(name));
        json_obj_get_str(mb.data, "bio", bio, sizeof(bio));
        int pub_r = json_obj_get_int(mb.data, "public_repos");
        int foll = json_obj_get_int(mb.data, "followers");
        if (login[0]) snprintf(app->gh_user, sizeof(app->gh_user), "%s", login);
        snprintf(app->detail_title, sizeof(app->detail_title), "Profile: %s", app->gh_user);
        snprintf(app->detail_buf, sizeof(app->detail_buf),
                 "Login: %s\nName: %s\nPublic Repos: %d\nFollowers: %d\n\nBio:\n%s\n",
                 login, name[0] ? name : "-", pub_r, foll, bio[0] ? bio : "(none)");
        gh_set_status(app, 0, "Loaded profile %s (%d repos)", app->gh_user, pub_r);
        free(mb.data);
        return 0;
    }
    gh_set_status(app, 1, "Profile HTTP %ld", code);
    free(mb.data);
    return -1;
}

/* ==================== ARexx Port Handler ==================== */
int gh_handle_rexx(gh_app_t *app, const char *cmd, char *res, size_t res_cap) {
    if (!cmd || !res || res_cap == 0) return 10;
    res[0] = '\0';
    while (*cmd == ' ') cmd++;
    if (strcasecmp(cmd, "VERSION") == 0) {
        snprintf(res, res_cap, "%s | %s", GH_VERSION, app->git_version);
        return 0;
    }
    if (strcasecmp(cmd, "STATUS") == 0) {
        snprintf(res, res_cap, "repo=%s branch=%s is_git=%d files=%d staged=%d mod=%d untr=%d commits=%d view=%d",
                 app->repo_path, app->branch, app->is_git_repo,
                 app->n_files, app->n_staged, app->n_modified, app->n_untracked,
                 app->n_commits, (int)app->view);
        return 0;
    }
    if (strcasecmp(cmd, "REFRESH") == 0) {
        int rc = gh_git_refresh(app);
        snprintf(res, res_cap, "%s", app->status);
        return rc == 0 ? 0 : 5;
    }
    if (strncasecmp(cmd, "OPEN ", 5) == 0) {
        int rc = gh_git_open(app, cmd + 5);
        snprintf(res, res_cap, "%s", app->status);
        return rc == 0 ? 0 : 5;
    }
    if (strncasecmp(cmd, "VIEW ", 5) == 0) {
        const char *v = cmd + 5;
        if (strcasecmp(v, "dashboard") == 0) app->view = GH_VIEW_DASHBOARD;
        else if (strcasecmp(v, "changes") == 0 || strcasecmp(v, "diff") == 0) app->view = GH_VIEW_CHANGES;
        else if (strcasecmp(v, "history") == 0 || strcasecmp(v, "log") == 0) app->view = GH_VIEW_HISTORY;
        else if (strcasecmp(v, "branches") == 0) app->view = GH_VIEW_BRANCHES;
        else if (strcasecmp(v, "repos") == 0) app->view = GH_VIEW_REPOS;
        else if (strcasecmp(v, "issues") == 0) app->view = GH_VIEW_ISSUES;
        else if (strcasecmp(v, "pulls") == 0 || strcasecmp(v, "prs") == 0) app->view = GH_VIEW_PULLS;
        else if (strcasecmp(v, "releases") == 0) app->view = GH_VIEW_RELEASES;
        else { snprintf(res, res_cap, "Unknown view: %s", v); return 5; }
        app->sel_idx = 0; app->list_scroll = 0; app->detail_scroll = 0; app->dirty = 1;
        snprintf(res, res_cap, "view=%d", (int)app->view);
        return 0;
    }
    if (strncasecmp(cmd, "THEME ", 6) == 0) {
        const char *t = cmd + 6;
        char *endp = NULL;
        long idx = strtol(t, &endp, 10);
        int is_num = (endp && endp != t && *endp == '\0');
        for (int i = 0; i < 4; i++) {
            if (strcasecmp(t, g_gh_themes[i].name) == 0 || (is_num && idx == i)) {
                app->theme_idx = i; app->dirty = 1;
                snprintf(res, res_cap, "%s", g_gh_themes[i].name);
                return 0;
            }
        }
        app->theme_idx = (app->theme_idx + 1) % 4; app->dirty = 1;
        snprintf(res, res_cap, "%s", g_gh_themes[app->theme_idx].name);
        return 0;
    }
    if (strcasecmp(cmd, "STAGE") == 0) {
        int rc = gh_git_stage_all(app);
        snprintf(res, res_cap, "%s", app->status);
        return rc == 0 ? 0 : 5;
    }
    if (strncasecmp(cmd, "COMMIT ", 7) == 0) {
        int rc = gh_git_commit(app, cmd + 7);
        snprintf(res, res_cap, "%s", app->status);
        return rc == 0 ? 0 : 5;
    }
    if (strncasecmp(cmd, "BRANCH ", 7) == 0) {
        int rc = gh_git_new_branch(app, cmd + 7);
        snprintf(res, res_cap, "%s", app->status);
        return rc == 0 ? 0 : 5;
    }
    if (strncasecmp(cmd, "SEARCH ", 7) == 0) {
        app->view = GH_VIEW_REPOS;
        int rc = gh_api_search_repos(app, cmd + 7);
        snprintf(res, res_cap, "%s", app->status);
        return rc == 0 ? 0 : 5;
    }
    if (strcasecmp(cmd, "QUIT") == 0) {
        app->running = 0;
        snprintf(res, res_cap, "BYE");
        return 0;
    }
    snprintf(res, res_cap, "Unknown cmd: %s", cmd);
    return 10;
}

int gh_run_self_test(void) {
    char slug[128], q[128];
    gh_extract_github_slug("https://github.com/KarlSheldon/AI-X.git", slug, sizeof(slug));
    if (strcmp(slug, "KarlSheldon/AI-X") != 0) return 1;
    gh_extract_github_slug("git@github.com:KarlSheldon/Ai-X-Mac.git", slug, sizeof(slug));
    if (strcmp(slug, "KarlSheldon/Ai-X-Mac") != 0) return 2;
    gh_shell_quote("it's ok", q, sizeof(q));
    if (strcmp(q, "'it'\\''s ok'") != 0) return 3;
    const char *sample = "[{\"full_name\":\"KarlSheldon/AI-X\",\"stargazers_count\":42,\"language\":\"C\",\"private\":false}]";
    gh_app_t tmp;
    memset(&tmp, 0, sizeof(tmp));
    parse_repos_array(&tmp, sample);
    if (tmp.n_repos != 1 || strcmp(tmp.repos[0].full_name, "KarlSheldon/AI-X") != 0 || tmp.repos[0].stars != 42)
        return 4;
    puts("[AMIGITHUB-SELFTEST] PASS");
    return 0;
}
