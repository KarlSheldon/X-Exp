#include "fw.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ARexx command processor, variable/stem store, macro recorder,
 * and self-contained ARexx script interpreter for AiWriter 1.0.
 *
 * Return codes (RC):
 *   0   = OK
 *   5   = Warning (e.g., not found / empty clipboard / spell issues found)
 *   10  = Failed (I/O error, unknown style/object, script error)
 *   20  = Bad arguments
 *   100 = Unknown command
 */

#define FW_AREXX_MAX_CLAUSES 512
#define FW_AREXX_MAX_STEPS   4096
#define FW_AREXX_MAX_DEPTH   8

static int g_rx_depth = 0;

/* ==================== String & Token Helpers ==================== */
static void trim_inplace(char *s)
{
    int len;
    if (!s) return;
    len = (int)strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) s[--len] = '\0';
    if (len > 0) {
        char *p = s;
        while (*p && isspace((unsigned char)*p)) p++;
        if (p != s) memmove(s, p, strlen(p) + 1);
    }
}

static void strip_quotes(char *s)
{
    size_t n;
    if (!s) return;
    n = strlen(s);
    if (n >= 2 && ((s[0] == '"' && s[n - 1] == '"') || (s[0] == '\'' && s[n - 1] == '\''))) {
        memmove(s, s + 1, n - 2);
        s[n - 2] = '\0';
    }
}

static void upper_copy(char *dst, size_t cap, const char *src)
{
    size_t i = 0;
    if (!dst || cap == 0) return;
    while (src && src[i] && i + 1 < cap) {
        dst[i] = (char)toupper((unsigned char)src[i]);
        i++;
    }
    dst[i] = '\0';
}

/* Read one token (possibly single- or double-quoted) advancing *pp */
static int next_tok(const char **pp, char *out, size_t cap)
{
    const char *p = *pp;
    size_t i = 0;
    if (!out || cap == 0) return 0;
    out[0] = '\0';
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) { *pp = p; return 0; }
    if (*p == '"' || *p == '\'') {
        char q = *p++;
        while (*p && i + 1 < cap) {
            if (*p == q) {
                if (p[1] == q) { out[i++] = q; p += 2; continue; }
                p++;
                break;
            }
            out[i++] = *p++;
        }
    } else {
        while (*p && !isspace((unsigned char)*p) && i + 1 < cap) {
            out[i++] = *p++;
        }
    }
    out[i] = '\0';
    *pp = p;
    return 1;
}

static int parse_on_off(const char *s, int cur_val, int *out_val)
{
    if (!s || !s[0] || fw_strcasecmp(s, "TOGGLE") == 0) {
        *out_val = !cur_val;
        return 1;
    }
    if (fw_strcasecmp(s, "ON") == 0 || fw_strcasecmp(s, "SHOW") == 0 ||
        fw_strcasecmp(s, "YES") == 0 || fw_strcasecmp(s, "TRUE") == 0 || strcmp(s, "1") == 0) {
        *out_val = 1;
        return 1;
    }
    if (fw_strcasecmp(s, "OFF") == 0 || fw_strcasecmp(s, "HIDE") == 0 ||
        fw_strcasecmp(s, "NO") == 0 || fw_strcasecmp(s, "FALSE") == 0 || strcmp(s, "0") == 0) {
        *out_val = 0;
        return 1;
    }
    return 0;
}

static int extract_stem_opt(char *arg, char *stem_out, size_t stem_cap)
{
    char *p = arg;
    char *found = NULL;
    stem_out[0] = '\0';
    while (*p) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (fw_strncasecmp(p, "STEM", 4) == 0 && (p[4] == ' ' || p[4] == '\t')) {
            char *sp = p + 4;
            size_t i = 0;
            while (*sp && isspace((unsigned char)*sp)) sp++;
            found = p;
            while (*sp && !isspace((unsigned char)*sp) && i + 1 < stem_cap) {
                stem_out[i++] = *sp++;
            }
            stem_out[i] = '\0';
            strip_quotes(stem_out);
            /* Trim trailing dot */
            if (i > 0 && stem_out[strlen(stem_out) - 1] == '.') {
                stem_out[strlen(stem_out) - 1] = '\0';
            }
            *found = '\0';
            trim_inplace(arg);
            return stem_out[0] != '\0';
        }
        if (*p == '"' || *p == '\'') {
            char q = *p++;
            while (*p && *p != q) p++;
            if (*p == q) p++;
        } else {
            while (*p && !isspace((unsigned char)*p)) p++;
        }
    }
    return 0;
}

static void parse_color_name(const char *s, int *out_col)
{
    if (!s || !s[0]) return;
    if (isdigit((unsigned char)s[0])) {
        int v = atoi(s);
        if (v >= 0 && v < FW_COL_COUNT) *out_col = v;
        return;
    }
    if (fw_strcasecmp(s, "BLACK") == 0)  *out_col = FW_COL_BLACK;
    else if (fw_strcasecmp(s, "BLUE") == 0)   *out_col = FW_COL_BLUE;
    else if (fw_strcasecmp(s, "RED") == 0)    *out_col = FW_COL_RED;
    else if (fw_strcasecmp(s, "GREEN") == 0)  *out_col = FW_COL_GREEN;
    else if (fw_strcasecmp(s, "PURPLE") == 0) *out_col = FW_COL_PURPLE;
    else if (fw_strcasecmp(s, "ORANGE") == 0) *out_col = FW_COL_ORANGE;
    else if (fw_strcasecmp(s, "GREY") == 0 || fw_strcasecmp(s, "GRAY") == 0) *out_col = FW_COL_GREY;
    else if (fw_strcasecmp(s, "WHITE") == 0)  *out_col = FW_COL_WHITE;
}

static int find_color_name(const char *s)
{
    int col = -1;
    parse_color_name(s, &col);
    return col;
}

static const char *align_name(uint8_t a)
{
    switch (a) {
        case FW_ALIGN_CENTER: return "CENTER";
        case FW_ALIGN_RIGHT:  return "RIGHT";
        case FW_ALIGN_FULL:   return "FULL";
        default:              return "LEFT";
    }
}

static const char *gfx_type_name(uint8_t t)
{
    switch (t) {
        case FW_GFX_ORTHOLINE: return "ORTHOLINE";
        case FW_GFX_BOX:       return "BOX";
        case FW_GFX_ROUND_BOX: return "ROUNDBOX";
        case FW_GFX_OVAL:      return "OVAL";
        case FW_GFX_ILBM:      return "IMAGE";
        default:               return "LINE";
    }
}

/* ==================== Variable & Stem Store ==================== */
void fw_arexx_set_var(FwApp *app, const char *name, const char *val)
{
    char uname[48];
    int i;
    if (!app || !name || !name[0]) return;
    if (!val) val = "";
    upper_copy(uname, sizeof(uname), name);
    for (i = 0; i < app->arexx_var_count; i++) {
        if (strcmp(app->arexx_vars[i].name, uname) == 0) {
            fw_strlcpy(app->arexx_vars[i].val, val, sizeof(app->arexx_vars[i].val));
            fw_plat_arexx_set_var(app, uname, val);
            return;
        }
    }
    if (app->arexx_var_count < FW_AREXX_VAR_MAX) {
        fw_strlcpy(app->arexx_vars[app->arexx_var_count].name, uname, sizeof(app->arexx_vars[0].name));
        fw_strlcpy(app->arexx_vars[app->arexx_var_count].val, val, sizeof(app->arexx_vars[0].val));
        app->arexx_var_count++;
    } else {
        /* Evict oldest entry */
        memmove(&app->arexx_vars[0], &app->arexx_vars[1],
                (FW_AREXX_VAR_MAX - 1) * sizeof(app->arexx_vars[0]));
        fw_strlcpy(app->arexx_vars[FW_AREXX_VAR_MAX - 1].name, uname, sizeof(app->arexx_vars[0].name));
        fw_strlcpy(app->arexx_vars[FW_AREXX_VAR_MAX - 1].val, val, sizeof(app->arexx_vars[0].val));
    }
    fw_plat_arexx_set_var(app, uname, val);
}

int fw_arexx_get_var(FwApp *app, const char *name, char *out, size_t cap)
{
    char uname[48];
    int i;
    if (out && cap) out[0] = '\0';
    if (!app || !name || !name[0]) return 0;
    upper_copy(uname, sizeof(uname), name);
    for (i = 0; i < app->arexx_var_count; i++) {
        if (strcmp(app->arexx_vars[i].name, uname) == 0) {
            if (out && cap) fw_strlcpy(out, app->arexx_vars[i].val, cap);
            return 1;
        }
    }
    if (fw_plat_arexx_get_var(app, uname, out, cap)) {
        return 1;
    }
    return 0;
}

static void set_stem_str(FwApp *app, const char *stem, const char *field, const char *val)
{
    char full[96], clean[48];
    size_t n;
    if (!stem || !stem[0] || !field || !field[0]) return;
    fw_strlcpy(clean, stem, sizeof(clean));
    n = strlen(clean);
    while (n > 0 && clean[n - 1] == '.') clean[--n] = '\0';
    snprintf(full, sizeof(full), "%s.%s", clean, field);
    fw_arexx_set_var(app, full, val ? val : "");
}

static void set_stem_int(FwApp *app, const char *stem, const char *field, int v)
{
    char num[32];
    snprintf(num, sizeof(num), "%d", v);
    set_stem_str(app, stem, field, num);
}

/* ==================== Console Log & Macro Recorder ==================== */
void fw_arexx_log_add(FwApp *app, const char *cmd, int rc, const char *reply)
{
    int idx;
    if (!app) return;
    if (app->arexx_log_count < FW_AREXX_LOG_MAX) {
        idx = app->arexx_log_count++;
    } else {
        memmove(&app->arexx_log[0], &app->arexx_log[1],
                (FW_AREXX_LOG_MAX - 1) * sizeof(app->arexx_log[0]));
        idx = FW_AREXX_LOG_MAX - 1;
    }
    fw_strlcpy(app->arexx_log[idx].cmd, cmd ? cmd : "", sizeof(app->arexx_log[idx].cmd));
    fw_strlcpy(app->arexx_log[idx].reply, reply ? reply : "", sizeof(app->arexx_log[idx].reply));
    app->arexx_log[idx].rc = rc;
    app->arexx_last_rc = rc;
    if (rc < 10) {
        if (reply && reply[0]) fw_strlcpy(app->arexx_last_result, reply, sizeof(app->arexx_last_result));
    } else {
        fw_strlcpy(app->arexx_last_error, (reply && reply[0]) ? reply : "Command failed", sizeof(app->arexx_last_error));
    }
    if (app->arexx_log_count > 8) {
        app->arexx_log_scroll = app->arexx_log_count - 8;
    } else {
        app->arexx_log_scroll = 0;
    }
}

void fw_arexx_record_start(FwApp *app)
{
    if (!app) return;
    app->arexx_rec_count = 0;
    app->arexx_rec_active = 1;
    fw_ui_set_status(app, "ARexx macro recording started");
    fw_ui_sync_chrome(app);
}

void fw_arexx_record_stop(FwApp *app)
{
    if (!app) return;
    app->arexx_rec_active = 0;
    fw_ui_set_status(app, "ARexx recording stopped (%d line%s)",
                     app->arexx_rec_count, app->arexx_rec_count == 1 ? "" : "s");
    fw_ui_sync_chrome(app);
}

void fw_arexx_record_cmd(FwApp *app, const char *cmd_line)
{
    if (!app || !app->arexx_rec_active || !cmd_line || !cmd_line[0]) return;
    /* Coalesce consecutive TYPE "..." commands up to 110 chars */
    if (strncmp(cmd_line, "TYPE \"", 6) == 0 && app->arexx_rec_count > 0) {
        char *prev = app->arexx_rec_lines[app->arexx_rec_count - 1];
        size_t plen = strlen(prev);
        size_t nlen = strlen(cmd_line);
        if (strncmp(prev, "TYPE \"", 6) == 0 && plen >= 7 && prev[plen - 1] == '"' &&
            nlen >= 7 && cmd_line[nlen - 1] == '"') {
            const char *add = cmd_line + 6;
            size_t add_len = nlen - 7;
            if (plen - 1 + add_len + 1 < 110) {
                memcpy(prev + plen - 1, add, add_len);
                prev[plen - 1 + add_len] = '"';
                prev[plen + add_len] = '\0';
                return;
            }
        }
    }
    if (app->arexx_rec_count < FW_AREXX_REC_MAX) {
        fw_strlcpy(app->arexx_rec_lines[app->arexx_rec_count++], cmd_line, sizeof(app->arexx_rec_lines[0]));
    }
}

int fw_arexx_record_play(FwApp *app, char *summary, size_t summary_cap)
{
    char *script;
    size_t cap = 16384, pos = 0;
    int i, was_rec, rc;
    if (!app || app->arexx_rec_count == 0) {
        if (summary && summary_cap) fw_strlcpy(summary, "No recorded macro", summary_cap);
        return 5;
    }
    script = (char *)malloc(cap);
    if (!script) return 10;
    script[0] = '\0';
    for (i = 0; i < app->arexx_rec_count; i++) {
        size_t ln = strlen(app->arexx_rec_lines[i]);
        if (pos + ln + 2 < cap) {
            memcpy(script + pos, app->arexx_rec_lines[i], ln);
            pos += ln;
            script[pos++] = '\n';
            script[pos] = '\0';
        }
    }
    was_rec = app->arexx_rec_active;
    app->arexx_rec_active = 0;
    rc = fw_arexx_run_string(app, script, summary, summary_cap);
    app->arexx_rec_active = was_rec;
    free(script);
    return rc;
}

int fw_arexx_record_save(FwApp *app, const char *path, char *err, size_t errcap)
{
    FILE *fp;
    int i;
    if (!app || !path || !path[0]) {
        if (err && errcap) fw_strlcpy(err, "Missing output path", errcap);
        return 0;
    }
    fp = fopen(path, "w");
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot write %s", path);
        return 0;
    }
    fprintf(fp, "/* Recorded by AiWriter %s */\n", FW_VERSION);
    fprintf(fp, "ADDRESS '%s'\n", app->arexx_port_name[0] ? app->arexx_port_name : "AIWITER.1");
    fprintf(fp, "OPTIONS RESULTS\n\n");
    for (i = 0; i < app->arexx_rec_count; i++) {
        fprintf(fp, "%s\n", app->arexx_rec_lines[i]);
    }
    fclose(fp);
    fw_ui_set_status(app, "Saved macro: %s (%d lines)", path, app->arexx_rec_count);
    return 1;
}

/* ==================== Table Helpers for ARexx ==================== */
static int find_table_rows(const FwSection *sec, int *out_first, int *out_count)
{
    int i, first = -1, cnt = 0;
    for (i = 0; i < sec->count; i++) {
        if (sec->paras[i].fmt.table_flags & FW_TBL_ROW) {
            if (first < 0) first = i;
            cnt++;
        } else if (first >= 0) {
            break;
        }
    }
    if (out_first) *out_first = first;
    if (out_count) *out_count = cnt;
    return first >= 0;
}

static int get_para_cell(const FwParagraph *p, int col_1based, char *out, size_t cap)
{
    int cur = 1, s = 0, i;
    if (out && cap) out[0] = '\0';
    if (!p || col_1based < 1) return 0;
    for (i = 0; i <= p->len; i++) {
        if (i == p->len || p->text[i] == '\t') {
            if (cur == col_1based) {
                int n = i - s;
                if (out && cap) {
                    if ((size_t)n >= cap) n = (int)cap - 1;
                    if (n > 0) memcpy(out, p->text + s, (size_t)n);
                    out[n] = '\0';
                }
                return 1;
            }
            cur++;
            s = i + 1;
        }
    }
    return 0;
}

static int set_para_cell(FwDocument *doc, FwParagraph *p, int col_1based, const char *val)
{
    int cur = 1, s = 0, e = p->len, i;
    uint8_t aid = fw_attr_intern(&doc->attrs, &doc->cur_attr);
    int vlen = (int)strlen(val);
    if (col_1based < 1) return 0;

    /* Ensure enough tab separators exist */
    while (1) {
        int tabs = 0;
        for (i = 0; i < p->len; i++) if (p->text[i] == '\t') tabs++;
        if (tabs + 1 >= col_1based) break;
        fw_para_insert_bytes(p, p->len, "\t", &aid, 1);
    }

    for (i = 0; i <= p->len; i++) {
        if (i == p->len || p->text[i] == '\t') {
            if (cur == col_1based) { e = i; break; }
            cur++;
            s = i + 1;
        }
    }
    if (p->len > s && s < p->len) aid = p->attr_ids[s];
    if (e > s) fw_para_delete_range(p, s, e - s);
    if (vlen > 0) {
        uint8_t *aids = (uint8_t *)malloc((size_t)vlen);
        if (aids) {
            memset(aids, aid, (size_t)vlen);
            fw_para_insert_bytes(p, s, val, aids, vlen);
            free(aids);
        }
    }
    doc->modified = 1;
    return 1;
}

/* ==================== ARexx Command Dispatcher ==================== */
static void finish_change(FwApp *app)
{
    app->layout.dirty = 1;
    app->dirty_render = 1;
    if (!app->arexx_gui_locked) {
        fw_layout_compute(&app->layout, &app->doc);
        fw_ui_sync_chrome(app);
    }
}

int fw_arexx_exec(FwApp *app, const char *cmd_line, char *reply, size_t reply_cap)
{
    char buf[512], cmd[64], arg[448], stem[48];
    char *sp;
    char err[128] = "";
    int has_stem = 0;

    if (reply && reply_cap) reply[0] = '\0';
    if (!app || !cmd_line) return 20;
    fw_strlcpy(buf, cmd_line, sizeof(buf));
    trim_inplace(buf);
    if (!buf[0]) return 0;
    if (strncmp(buf, "/*", 2) == 0) return 0;

    sp = strpbrk(buf, " \t");
    if (sp) {
        *sp++ = '\0';
        fw_strlcpy(cmd, buf, sizeof(cmd));
        fw_strlcpy(arg, sp, sizeof(arg));
        trim_inplace(arg);
    } else {
        fw_strlcpy(cmd, buf, sizeof(cmd));
        arg[0] = '\0';
    }

    /* -------- Host / Session / Meta -------- */
    if (fw_strcasecmp(cmd, "ADDRESS") == 0 || fw_strcasecmp(cmd, "OPTIONS") == 0 ||
        fw_strcasecmp(cmd, "NOP") == 0) {
        return 0;
    }
    if (fw_strcasecmp(cmd, "VERSION") == 0) {
        if (reply && reply_cap) snprintf(reply, reply_cap, "AiWriter %s (%s) Amiga 68060", FW_VERSION, FW_DATE);
        return 0;
    }
    if (fw_strcasecmp(cmd, "PORTNAME") == 0 || fw_strcasecmp(cmd, "GETPORT") == 0) {
        if (reply && reply_cap) fw_strlcpy(reply, app->arexx_port_name[0] ? app->arexx_port_name : "AIWITER.1", reply_cap);
        return 0;
    }
    if (fw_strcasecmp(cmd, "STATUS") == 0) {
        if (arg[0]) {
            strip_quotes(arg);
            fw_ui_set_status(app, "%s", arg);
        }
        if (reply && reply_cap) fw_strlcpy(reply, app->status_msg, reply_cap);
        return 0;
    }
    if (fw_strcasecmp(cmd, "BEEP") == 0) { fw_plat_arexx_window_op(app, 5); return 0; }
    if (fw_strcasecmp(cmd, "SCREENTOFRONT") == 0) { fw_plat_arexx_window_op(app, 1); return 0; }
    if (fw_strcasecmp(cmd, "SCREENTOBACK") == 0)  { fw_plat_arexx_window_op(app, 2); return 0; }
    if (fw_strcasecmp(cmd, "WINDOWTOFRONT") == 0) { fw_plat_arexx_window_op(app, 3); return 0; }
    if (fw_strcasecmp(cmd, "WINDOWTOBACK") == 0)  { fw_plat_arexx_window_op(app, 4); return 0; }
    if (fw_strcasecmp(cmd, "REDRAW") == 0 || fw_strcasecmp(cmd, "REFRESH") == 0) {
        fw_layout_compute(&app->layout, &app->doc);
        app->dirty_render = 1;
        fw_ui_sync_chrome(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "LOCKGUI") == 0) { app->arexx_gui_locked = 1; return 0; }
    if (fw_strcasecmp(cmd, "UNLOCKGUI") == 0) {
        app->arexx_gui_locked = 0;
        fw_layout_compute(&app->layout, &app->doc);
        app->dirty_render = 1;
        fw_ui_sync_chrome(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "HELP") == 0) {
        if (reply && reply_cap) {
            fw_strlcpy(reply,
                "NEW OPEN SAVE CLOSE TYPE GETTEXT SELECT FIND REPLACE STYLE FONT ALIGN "
                "INSERTTABLE SETCELL GETCELL DRAWBOX STATISTICS SPELLCHECK CLIPMANAGER "
                "RECORDSTART RECORDSTOP RECORDPLAY RECORDSAVE", reply_cap);
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "RX") == 0 || fw_strcasecmp(cmd, "EXEC") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        if (g_rx_depth >= FW_AREXX_MAX_DEPTH) {
            if (reply && reply_cap) fw_strlcpy(reply, "Max RX nesting depth exceeded", reply_cap);
            return 10;
        }
        return fw_arexx_run_script(app, arg, reply, reply_cap);
    }
    if (fw_strcasecmp(cmd, "GETVAR") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return fw_arexx_get_var(app, arg, reply, reply_cap) ? 0 : 5;
    }
    if (fw_strcasecmp(cmd, "SETVAR") == 0) {
        const char *p = arg;
        char k[48], v[192];
        if (!next_tok(&p, k, sizeof(k))) return 20;
        while (*p && isspace((unsigned char)*p)) p++;
        fw_strlcpy(v, p, sizeof(v));
        strip_quotes(v);
        fw_arexx_set_var(app, k, v);
        return 0;
    }
    if (fw_strcasecmp(cmd, "LASTERROR") == 0) {
        if (reply && reply_cap) fw_strlcpy(reply, app->arexx_last_error, reply_cap);
        return 0;
    }
    if (fw_strcasecmp(cmd, "LASTRESULT") == 0) {
        if (reply && reply_cap) fw_strlcpy(reply, app->arexx_last_result, reply_cap);
        return 0;
    }
    if (fw_strcasecmp(cmd, "RECORDSTART") == 0) { fw_arexx_record_start(app); return 0; }
    if (fw_strcasecmp(cmd, "RECORDSTOP") == 0)  { fw_arexx_record_stop(app); return 0; }
    if (fw_strcasecmp(cmd, "RECORDPLAY") == 0)  { return fw_arexx_record_play(app, reply, reply_cap); }
    if (fw_strcasecmp(cmd, "RECORDSAVE") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        if (!fw_arexx_record_save(app, arg, err, sizeof(err))) {
            if (reply && reply_cap) fw_strlcpy(reply, err, reply_cap);
            return 10;
        }
        if (reply && reply_cap) snprintf(reply, reply_cap, "SAVED %d", app->arexx_rec_count);
        return 0;
    }
    if (fw_strcasecmp(cmd, "RECORDSTATUS") == 0) {
        if (reply && reply_cap) {
            snprintf(reply, reply_cap, "%s %d", app->arexx_rec_active ? "REC" : "IDLE", app->arexx_rec_count);
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "AREXXCONSOLE") == 0) {
        fw_exec_command(app, FW_CMD_AREXX_CONSOLE);
        return 0;
    }
    if (fw_strcasecmp(cmd, "REQUESTNOTIFY") == 0) {
        strip_quotes(arg);
        fw_ui_set_status(app, "%s", arg);
        if (reply && reply_cap) fw_strlcpy(reply, "OK", reply_cap);
        return 0;
    }
    if (fw_strcasecmp(cmd, "REQUESTCHOICE") == 0) {
        strip_quotes(arg);
        fw_ui_set_status(app, "%s", arg);
        if (reply && reply_cap) fw_strlcpy(reply, "1", reply_cap);
        return 0;
    }
    if (fw_strcasecmp(cmd, "REQUESTSTRING") == 0) {
        strip_quotes(arg);
        if (reply && reply_cap) fw_strlcpy(reply, arg, reply_cap);
        return 0;
    }

    /* -------- Document / File / Export / Import / Merge / Prefs -------- */
    if (fw_strcasecmp(cmd, "NEW") == 0) {
        fw_exec_command(app, FW_CMD_NEW);
        return 0;
    }
    if (fw_strcasecmp(cmd, "CLEAR") == 0) {
        fw_doc_clear(&app->doc);
        app->cur_page = 0; app->scroll_y = 0;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "CLOSE") == 0) {
        fw_doc_clear(&app->doc);
        app->cur_page = 0; app->scroll_y = 0;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "FILENAME") == 0 || fw_strcasecmp(cmd, "GETFILENAME") == 0) {
        if (reply && reply_cap) fw_strlcpy(reply, app->doc.filename, reply_cap);
        return 0;
    }
    if (fw_strcasecmp(cmd, "ISMODIFIED") == 0) {
        if (reply && reply_cap) fw_strlcpy(reply, app->doc.modified ? "1" : "0", reply_cap);
        return 0;
    }
    if (fw_strcasecmp(cmd, "SETMODIFIED") == 0) {
        int mv = app->doc.modified;
        if (!parse_on_off(arg, app->doc.modified, &mv)) return 20;
        app->doc.modified = mv;
        fw_ui_sync_chrome(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "OPEN") == 0) {
        strip_quotes(arg);
        if (!arg[0]) { fw_exec_command(app, FW_CMD_OPEN); return 0; }
        if (!fw_load_document_auto(&app->doc, arg, err, sizeof(err))) {
            if (reply && reply_cap) fw_strlcpy(reply, err, reply_cap);
            return 10;
        }
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "SAVE") == 0 || fw_strcasecmp(cmd, "SAVEAS") == 0) {
        const char *target = arg;
        strip_quotes(arg);
        if (!target[0]) target = app->doc.filename;
        fw_layout_compute(&app->layout, &app->doc);
        if (!fw_save_document_auto(&app->doc, &app->layout, target, &app->prefs, err, sizeof(err))) {
            if (reply && reply_cap) fw_strlcpy(reply, err, reply_cap);
            return 10;
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "EXPORTASCII") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return fw_export_ascii(&app->doc, arg, app->prefs.ascii_wrap_cols, err, sizeof(err)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "EXPORTFTXT") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return fw_export_ftxt(&app->doc, arg, err, sizeof(err)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "EXPORTPS") == 0 || fw_strcasecmp(cmd, "PRINT") == 0) {
        strip_quotes(arg);
        if (!arg[0]) { fw_exec_command(app, FW_CMD_PRINT); return 0; }
        fw_layout_compute(&app->layout, &app->doc);
        return fw_export_ps(&app->doc, &app->layout, arg, err, sizeof(err)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "EXPORTPDF") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        fw_layout_compute(&app->layout, &app->doc);
        return fw_export_pdf(&app->doc, &app->layout, arg, err, sizeof(err)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "EXPORTDOCX") == 0 || fw_strcasecmp(cmd, "SAVEDOCX") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return fw_export_docx(&app->doc, arg, err, sizeof(err)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "EXPORTRTF") == 0 || fw_strcasecmp(cmd, "SAVERTF") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return fw_export_rtf(&app->doc, arg, err, sizeof(err)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "EXPORTODT") == 0 || fw_strcasecmp(cmd, "SAVEODT") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return fw_export_odt(&app->doc, arg, err, sizeof(err)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "EXPORTHTML") == 0 || fw_strcasecmp(cmd, "SAVEHTML") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return fw_export_html(&app->doc, arg, err, sizeof(err)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "EXPORTMD") == 0 || fw_strcasecmp(cmd, "SAVEMD") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return fw_export_markdown(&app->doc, arg, err, sizeof(err)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "EXPORTGUIDE") == 0 || fw_strcasecmp(cmd, "SAVEGUIDE") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return fw_export_amigaguide(&app->doc, arg, err, sizeof(err)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "EXPORTCSV") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        return fw_export_csv(&app->doc, arg, err, sizeof(err)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "PRINTMERGE") == 0) {
        const char *p = arg;
        char csv[192], out[192], mode[16] = "";
        int recs = 0, as_ps = 0;
        if (!next_tok(&p, csv, sizeof(csv)) || !next_tok(&p, out, sizeof(out))) return 20;
        next_tok(&p, mode, sizeof(mode));
        if (fw_strcasecmp(mode, "PS") == 0) as_ps = 1;
        if (!fw_print_merge(&app->doc, csv, out, as_ps, &recs, err, sizeof(err))) {
            if (reply && reply_cap) fw_strlcpy(reply, err, reply_cap);
            return 10;
        }
        if (reply && reply_cap) snprintf(reply, reply_cap, "MERGED %d", recs);
        return 0;
    }
    if (fw_strcasecmp(cmd, "SAVEPREFS") == 0) {
        strip_quotes(arg);
        return fw_save_prefs(&app->prefs, arg[0] ? arg : "Prefs/AiWriter.prefs") ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "LOADPREFS") == 0) {
        strip_quotes(arg);
        if (!fw_load_prefs(&app->prefs, arg[0] ? arg : "Prefs/AiWriter.prefs")) return 10;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "IMPORT") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        if (!fw_import_any_file(app, arg, 1, err, sizeof(err))) {
            if (reply && reply_cap) fw_strlcpy(reply, err, reply_cap);
            return 10;
        }
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "IMPORTTEXT") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        if (!fw_import_text_at_cursor(&app->doc, arg, err, sizeof(err))) {
            if (reply && reply_cap) fw_strlcpy(reply, err, reply_cap);
            return 10;
        }
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "IMPORTGFX") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        if (!fw_import_graphic_file(app, arg, err, sizeof(err))) {
            if (reply && reply_cap) fw_strlcpy(reply, err, reply_cap);
            return 10;
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "IMPORTTABLE") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        if (!fw_import_table_file(&app->doc, arg, err, sizeof(err))) {
            if (reply && reply_cap) fw_strlcpy(reply, err, reply_cap);
            return 10;
        }
        finish_change(app);
        return 0;
    }

    /* -------- Editing / Cursor / Selection / Text Queries -------- */
    if (fw_strcasecmp(cmd, "TYPE") == 0) {
        strip_quotes(arg);
        fw_doc_insert_text(&app->doc, arg);
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "NEWLINE") == 0) {
        fw_doc_split_para(&app->doc);
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "UNDO") == 0) {
        if (!fw_doc_undo(&app->doc)) return 5;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "BACKSPACE") == 0) { fw_doc_backspace(&app->doc); finish_change(app); return 0; }
    if (fw_strcasecmp(cmd, "DELETE") == 0)    { fw_doc_delete_char(&app->doc); finish_change(app); return 0; }
    if (fw_strcasecmp(cmd, "DELETESEL") == 0) {
        if (!app->doc.sel_active) return 5;
        fw_doc_push_undo(&app->doc);
        fw_doc_delete_selection(&app->doc);
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "DELETEWORD") == 0) {
        fw_doc_push_undo(&app->doc);
        fw_doc_select_word_at(&app->doc, app->doc.cur_para, app->doc.cur_col);
        fw_doc_delete_selection(&app->doc);
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "DELETEPARA") == 0) {
        FwSection *sec = &app->doc.secs[app->doc.active_sec];
        fw_doc_push_undo(&app->doc);
        if (sec->count > 1) {
            fw_sec_remove_para(sec, app->doc.cur_para);
            if (app->doc.cur_para >= sec->count) app->doc.cur_para = sec->count - 1;
            app->doc.cur_col = 0;
        } else {
            fw_para_delete_range(&sec->paras[0], 0, sec->paras[0].len);
            app->doc.cur_col = 0;
        }
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "MOVECURSOR") == 0) {
        const char *p = arg;
        char dir[32], opt[16] = "";
        int mk = -1, ext = 0;
        if (!next_tok(&p, dir, sizeof(dir))) return 20;
        next_tok(&p, opt, sizeof(opt));
        if (fw_strcasecmp(opt, "SELECT") == 0 || fw_strcasecmp(opt, "EXTEND") == 0) ext = 1;
        if (fw_strcasecmp(dir, "LEFT") == 0) mk = FW_MOVE_CHAR_LEFT;
        else if (fw_strcasecmp(dir, "RIGHT") == 0) mk = FW_MOVE_CHAR_RIGHT;
        else if (fw_strcasecmp(dir, "UP") == 0) mk = FW_MOVE_LINE_UP;
        else if (fw_strcasecmp(dir, "DOWN") == 0) mk = FW_MOVE_LINE_DOWN;
        else if (fw_strcasecmp(dir, "WORDLEFT") == 0) mk = FW_MOVE_WORD_LEFT;
        else if (fw_strcasecmp(dir, "WORDRIGHT") == 0) mk = FW_MOVE_WORD_RIGHT;
        else if (fw_strcasecmp(dir, "SENTLEFT") == 0) mk = FW_MOVE_SENT_LEFT;
        else if (fw_strcasecmp(dir, "SENTRIGHT") == 0) mk = FW_MOVE_SENT_RIGHT;
        else if (fw_strcasecmp(dir, "PARAUP") == 0) mk = FW_MOVE_PARA_UP;
        else if (fw_strcasecmp(dir, "PARADOWN") == 0) mk = FW_MOVE_PARA_DOWN;
        else if (fw_strcasecmp(dir, "LINESTART") == 0 || fw_strcasecmp(dir, "HOME") == 0) mk = FW_MOVE_LINE_START;
        else if (fw_strcasecmp(dir, "LINEEND") == 0 || fw_strcasecmp(dir, "END") == 0) mk = FW_MOVE_LINE_END;
        else if (fw_strcasecmp(dir, "DOCSTART") == 0 || fw_strcasecmp(dir, "TOP") == 0) mk = FW_MOVE_DOC_START;
        else if (fw_strcasecmp(dir, "DOCEND") == 0 || fw_strcasecmp(dir, "BOTTOM") == 0) mk = FW_MOVE_DOC_END;
        else return 20;
        fw_doc_move_cursor(&app->doc, mk, ext);
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "SETPOS") == 0) {
        int pa = 1, co = 1;
        FwSection *sec = &app->doc.secs[app->doc.active_sec];
        if (sscanf(arg, "%d %d", &pa, &co) < 1) return 20;
        pa--; co--;
        if (pa < 0) pa = 0;
        if (pa >= sec->count) pa = sec->count - 1;
        if (co < 0) co = 0;
        if (co > sec->paras[pa].len) co = sec->paras[pa].len;
        app->doc.sel_active = 0;
        app->doc.cur_para = pa;
        app->doc.cur_col = co;
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "SELECT") == 0) {
        int p0, c0, p1, c1;
        FwSection *sec = &app->doc.secs[app->doc.active_sec];
        if (sscanf(arg, "%d %d %d %d", &p0, &c0, &p1, &c1) != 4) return 20;
        p0--; c0--; p1--; c1--;
        if (p0 < 0) p0 = 0;
        if (p0 >= sec->count) p0 = sec->count - 1;
        if (p1 < 0) p1 = 0;
        if (p1 >= sec->count) p1 = sec->count - 1;
        if (c0 < 0) c0 = 0;
        if (c0 > sec->paras[p0].len) c0 = sec->paras[p0].len;
        if (c1 < 0) c1 = 0;
        if (c1 > sec->paras[p1].len) c1 = sec->paras[p1].len;
        app->doc.sel_active = 1;
        app->doc.sel_para = p0; app->doc.sel_col = c0;
        app->doc.cur_para = p1; app->doc.cur_col = c1;
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "SELECTALL") == 0) { fw_exec_command(app, FW_CMD_SELECT_ALL); return 0; }
    if (fw_strcasecmp(cmd, "SELECTWORD") == 0) {
        fw_doc_select_word_at(&app->doc, app->doc.cur_para, app->doc.cur_col);
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "SELECTPARA") == 0) {
        FwParagraph *cp = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para];
        app->doc.sel_active = 1;
        app->doc.sel_para = app->doc.cur_para; app->doc.sel_col = 0;
        app->doc.cur_col = cp->len;
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "CLEARSEL") == 0 || fw_strcasecmp(cmd, "DESELECT") == 0) {
        fw_doc_clear_sel(&app->doc);
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "GETCURSOR") == 0) {
        int pg = 0, ln = 1;
        int32_t xdp = 0, ydp = 0, hdp = 0;
        has_stem = extract_stem_opt(arg, stem, sizeof(stem));
        fw_layout_compute(&app->layout, &app->doc);
        fw_layout_pos_to_point(&app->layout, &app->doc, app->doc.active_sec,
                               app->doc.cur_para, app->doc.cur_col,
                               &pg, &xdp, &ydp, &hdp, &ln);
        if (has_stem) {
            set_stem_int(app, stem, "PARA", app->doc.cur_para + 1);
            set_stem_int(app, stem, "COL", app->doc.cur_col + 1);
            set_stem_int(app, stem, "PAGE", pg + 1);
            set_stem_int(app, stem, "LINE", ln);
            set_stem_str(app, stem, "SECTION", fw_section_name(app->doc.active_sec));
        }
        if (reply && reply_cap) {
            snprintf(reply, reply_cap, "PARA %d COL %d PAGE %d LINE %d",
                     app->doc.cur_para + 1, app->doc.cur_col + 1, pg + 1, ln);
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "GETPARACOUNT") == 0) {
        if (reply && reply_cap) snprintf(reply, reply_cap, "%d", app->doc.secs[app->doc.active_sec].count);
        return 0;
    }
    if (fw_strcasecmp(cmd, "GETTEXT") == 0) {
        FwSection *sec = &app->doc.secs[app->doc.active_sec];
        if (fw_strcasecmp(arg, "ALL") == 0) {
            size_t pos = 0;
            int i;
            if (reply && reply_cap) {
                reply[0] = '\0';
                for (i = 0; i < sec->count && pos + 1 < reply_cap; i++) {
                    size_t avail = reply_cap - 1 - pos;
                    size_t cp = (size_t)sec->paras[i].len < avail ? (size_t)sec->paras[i].len : avail;
                    if (cp > 0) memcpy(reply + pos, sec->paras[i].text, cp);
                    pos += cp;
                    if (i + 1 < sec->count && pos + 1 < reply_cap) reply[pos++] = '\n';
                }
                reply[pos] = '\0';
            }
            return 0;
        }
        {
            int idx = arg[0] ? (atoi(arg) - 1) : app->doc.cur_para;
            if (idx < 0 || idx >= sec->count) return 20;
            if (reply && reply_cap) fw_strlcpy(reply, sec->paras[idx].text, reply_cap);
            return 0;
        }
    }
    if (fw_strcasecmp(cmd, "GETSEL") == 0) {
        int p0, c0, p1, c1;
        FwSection *sec = &app->doc.secs[app->doc.active_sec];
        if (!fw_doc_get_sel(&app->doc, &p0, &c0, &p1, &c1)) return 5;
        if (reply && reply_cap) {
            size_t pos = 0;
            int p;
            reply[0] = '\0';
            for (p = p0; p <= p1 && pos + 1 < reply_cap; p++) {
                int s = (p == p0) ? c0 : 0;
                int e = (p == p1) ? c1 : sec->paras[p].len;
                size_t n = (size_t)(e > s ? e - s : 0);
                size_t avail = reply_cap - 1 - pos;
                if (n > avail) n = avail;
                if (n > 0) memcpy(reply + pos, sec->paras[p].text + s, n);
                pos += n;
                if (p < p1 && pos + 1 < reply_cap) reply[pos++] = '\n';
            }
            reply[pos] = '\0';
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "GETWORD") == 0) {
        FwParagraph *cp = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para];
        int s = app->doc.cur_col, e = app->doc.cur_col;
        if (s > cp->len) s = cp->len;
        if (e > cp->len) e = cp->len;
        while (s > 0 && isalnum((unsigned char)cp->text[s - 1])) s--;
        while (e < cp->len && isalnum((unsigned char)cp->text[e])) e++;
        if (s == e) return 5;
        if (reply && reply_cap) {
            size_t n = (size_t)(e - s);
            if (n >= reply_cap) n = reply_cap - 1;
            memcpy(reply, cp->text + s, n);
            reply[n] = '\0';
        }
        return 0;
    }

    /* -------- Clipboard (all existing + enhanced commands) -------- */
    if (fw_strcasecmp(cmd, "CUT") == 0) { fw_exec_command(app, FW_CMD_CUT); return 0; }
    if (fw_strcasecmp(cmd, "COPY") == 0) { fw_exec_command(app, FW_CMD_COPY); return 0; }
    if (fw_strcasecmp(cmd, "PASTE") == 0) { fw_exec_command(app, FW_CMD_PASTE); return 0; }
    if (fw_strcasecmp(cmd, "PASTEPLAIN") == 0) { fw_exec_command(app, FW_CMD_PASTE_PLAIN); return 0; }
    if (fw_strcasecmp(cmd, "CLIPUNIT") == 0) {
        int u = atoi(arg);
        if (u < 0 || u > 9) return 20;
        app->prefs.clip_unit = (uint8_t)u;
        if (reply && reply_cap) snprintf(reply, reply_cap, "UNIT %d", u);
        return 0;
    }
    if (fw_strcasecmp(cmd, "CLIPCOPYTEXT") == 0) {
        strip_quotes(arg);
        return fw_clip_set_text(app, arg) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "CLIPGETTEXT") == 0) {
        if (reply && reply_cap) fw_clip_get_text(app, reply, reply_cap);
        return 0;
    }
    if (fw_strcasecmp(cmd, "CLIPIMPORT") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        if (!fw_clip_import_file(app, arg, err, sizeof(err))) {
            if (reply && reply_cap) fw_strlcpy(reply, err, reply_cap);
            return 10;
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "CLIPEXPORT") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        if (!fw_clip_export_file(app, arg, err, sizeof(err))) {
            if (reply && reply_cap) fw_strlcpy(reply, err, reply_cap);
            return 10;
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "CLIPCLEAR") == 0) { fw_exec_command(app, FW_CMD_CLIP_CLEAR); return 0; }
    if (fw_strcasecmp(cmd, "COPYAPPEND") == 0) { return fw_clip_copy_append(app) ? 0 : 5; }
    if (fw_strcasecmp(cmd, "CUTAPPEND") == 0) { return fw_clip_cut_append(app) ? 0 : 5; }
    if (fw_strcasecmp(cmd, "PASTESTYLE") == 0) { return fw_clip_paste_style(app) ? 0 : 5; }
    if (fw_strcasecmp(cmd, "PASTETABLE") == 0) { return fw_clip_paste_table(app) ? 0 : 5; }
    if (fw_strcasecmp(cmd, "PASTESMART") == 0) { return fw_clip_paste_smart(app) ? 0 : 5; }
    if (fw_strcasecmp(cmd, "COPYAS") == 0) {
        int mode = -1;
        strip_quotes(arg);
        if (fw_strcasecmp(arg, "PLAIN") == 0 || fw_strcasecmp(arg, "TXT") == 0) mode = FW_COPY_AS_PLAIN;
        else if (fw_strcasecmp(arg, "HTML") == 0) mode = FW_COPY_AS_HTML;
        else if (fw_strcasecmp(arg, "MD") == 0 || fw_strcasecmp(arg, "MARKDOWN") == 0) mode = FW_COPY_AS_MD;
        else if (fw_strcasecmp(arg, "RTF") == 0) mode = FW_COPY_AS_RTF;
        else return 20;
        return fw_clip_copy_as(app, mode) ? 0 : 5;
    }
    if (fw_strcasecmp(cmd, "CLIPINFO") == 0) {
        int u = arg[0] ? atoi(arg) : (int)(app->prefs.clip_unit % 10);
        if (u < 0 || u > 9) return 20;
        if (reply && reply_cap) fw_clip_unit_summary(u, reply, reply_cap);
        return 0;
    }
    if (fw_strcasecmp(cmd, "CLIPHIST") == 0) {
        if (reply && reply_cap) {
            snprintf(reply, reply_cap, "HIST %d", app->clip_hist_count);
            if (app->clip_hist_count > 0) {
                char extra[80];
                snprintf(extra, sizeof(extra), " [%s%s] %.32s",
                         app->clip_hist[0].pinned ? "P:" : "",
                         fw_clip_kind_tag(app->clip_hist[0].kind),
                         app->clip_hist[0].preview);
                if (strlen(reply) + strlen(extra) < reply_cap) strcat(reply, extra);
            }
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "CLIPPASTEHIST") == 0) {
        int idx = -1, plain = 0;
        char opt[16] = "";
        if (sscanf(arg, "%d %15s", &idx, opt) < 1 || idx < 0) return 20;
        if (opt[0] && fw_strcasecmp(opt, "PLAIN") == 0) plain = 1;
        return fw_clip_hist_paste(app, idx, plain) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "CLIPPIN") == 0) {
        if (!arg[0]) return 20;
        return fw_clip_hist_toggle_pin(app, atoi(arg)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "CLIPDELHIST") == 0) {
        if (!arg[0]) return 20;
        return fw_clip_hist_delete(app, atoi(arg)) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "CLIPCLEARHIST") == 0) {
        strip_quotes(arg);
        fw_clip_hist_clear(app, fw_strcasecmp(arg, "ALL") == 0 ? 0 : 1);
        return 0;
    }
    if (fw_strcasecmp(cmd, "COPYUNIT") == 0) {
        int u = atoi(arg);
        if (!arg[0] || u < 0 || u > 9) return 20;
        return fw_clip_copy_unit(app, u) ? 0 : 5;
    }
    if (fw_strcasecmp(cmd, "PASTEUNIT") == 0) {
        int u = -1, plain = 0;
        char opt[16] = "";
        if (sscanf(arg, "%d %15s", &u, opt) < 1 || u < 0 || u > 9) return 20;
        if (opt[0] && fw_strcasecmp(opt, "PLAIN") == 0) plain = 1;
        return fw_clip_paste_unit(app, u, plain) ? 0 : 5;
    }
    if (fw_strcasecmp(cmd, "CLIPMANAGER") == 0) {
        fw_exec_command(app, FW_CMD_CLIP_MANAGER);
        return 0;
    }

    /* -------- Fields / Sections / Breaks -------- */
    if (fw_strcasecmp(cmd, "INSERTDATE") == 0) { fw_exec_command(app, FW_CMD_INSERT_DATE); return 0; }
    if (fw_strcasecmp(cmd, "INSERTTIME") == 0) { fw_exec_command(app, FW_CMD_INSERT_TIME); return 0; }
    if (fw_strcasecmp(cmd, "INSERTPAGENO") == 0) { fw_exec_command(app, FW_CMD_INSERT_PAGENO); return 0; }
    if (fw_strcasecmp(cmd, "INSERTMERGE") == 0) {
        char spec[80];
        strip_quotes(arg);
        if (!arg[0]) return 20;
        snprintf(spec, sizeof(spec), "MERGE:%.70s", arg);
        fw_doc_insert_field(&app->doc, spec);
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "UPDATEDATE") == 0) { fw_exec_command(app, FW_CMD_UPDATE_DATE); return 0; }
    if (fw_strcasecmp(cmd, "UPDATETIME") == 0) { fw_exec_command(app, FW_CMD_UPDATE_TIME); return 0; }
    if (fw_strcasecmp(cmd, "UPDATEMERGE") == 0) {
        strip_quotes(arg);
        if (arg[0]) fw_strlcpy(app->doc.merge_sample, arg, sizeof(app->doc.merge_sample));
        fw_exec_command(app, FW_CMD_UPDATE_MERGE);
        return 0;
    }
    if (fw_strcasecmp(cmd, "INSERTPAGEBREAK") == 0) { fw_exec_command(app, FW_CMD_INSERT_PB); return 0; }
    if (fw_strcasecmp(cmd, "REMOVEPAGEBREAK") == 0) { fw_exec_command(app, FW_CMD_REMOVE_PB); return 0; }
    if (fw_strcasecmp(cmd, "SECTION") == 0) {
        if (!arg[0]) {
            if (reply && reply_cap) fw_strlcpy(reply, fw_section_name(app->doc.active_sec), reply_cap);
            return 0;
        }
        if (fw_strcasecmp(arg, "BODY") == 0) fw_exec_command(app, FW_CMD_SEC_BODY);
        else if (fw_strcasecmp(arg, "LMASTER") == 0) fw_exec_command(app, FW_CMD_SEC_LMASTER);
        else if (fw_strcasecmp(arg, "RMASTER") == 0) fw_exec_command(app, FW_CMD_SEC_RMASTER);
        else if (fw_strcasecmp(arg, "HEADER") == 0) fw_exec_command(app, FW_CMD_SEC_HEADER);
        else if (fw_strcasecmp(arg, "FOOTER") == 0) fw_exec_command(app, FW_CMD_SEC_FOOTER);
        else return 20;
        return 0;
    }

    /* -------- Tables -------- */
    if (fw_strcasecmp(cmd, "INSERTTABLE") == 0) {
        int rows = 0, cols = 0, r, c;
        FwTableGrid g;
        if (sscanf(arg, "%d %d", &rows, &cols) != 2 || rows < 1 || rows > 100 || cols < 1 || cols > FW_TABLE_MAX_COLS) {
            return 20;
        }
        fw_table_init(&g);
        for (r = 0; r < rows; r++) {
            for (c = 0; c < cols; c++) {
                char cell[32];
                if (r == 0) snprintf(cell, sizeof(cell), "Col %d", c + 1);
                else cell[0] = '\0';
                fw_table_set_cell(&g, r, c, cell);
            }
        }
        fw_table_insert_grid(&app->doc, &g);
        fw_table_free(&g);
        finish_change(app);
        if (reply && reply_cap) snprintf(reply, reply_cap, "TABLE %dx%d", rows, cols);
        return 0;
    }
    if (fw_strcasecmp(cmd, "SETCELL") == 0) {
        const char *p = arg;
        char rt[16], ct[16], val[256];
        int r, c, first = -1, cnt = 0;
        FwSection *sec = &app->doc.secs[app->doc.active_sec];
        if (!next_tok(&p, rt, sizeof(rt)) || !next_tok(&p, ct, sizeof(ct))) return 20;
        while (*p && isspace((unsigned char)*p)) p++;
        fw_strlcpy(val, p, sizeof(val));
        strip_quotes(val);
        r = atoi(rt); c = atoi(ct);
        if (r < 1 || c < 1 || c > FW_TABLE_MAX_COLS) return 20;
        if (!find_table_rows(sec, &first, &cnt) || r > cnt) return 10;
        set_para_cell(&app->doc, &sec->paras[first + r - 1], c, val);
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "GETCELL") == 0) {
        int r = 0, c = 0, first = -1, cnt = 0;
        FwSection *sec = &app->doc.secs[app->doc.active_sec];
        if (sscanf(arg, "%d %d", &r, &c) != 2 || r < 1 || c < 1) return 20;
        if (!find_table_rows(sec, &first, &cnt) || r > cnt) return 10;
        if (!get_para_cell(&sec->paras[first + r - 1], c, reply, reply_cap)) return 5;
        return 0;
    }

    /* -------- Fonts, Typography, Paragraph, Rulers, Styles & Outline -------- */
    if (fw_strcasecmp(cmd, "OPENFONT") == 0) {
        int fid;
        strip_quotes(arg);
        if (!arg[0]) return 20;
        fid = fw_fonts_open_file(arg);
        if (fid < 0) {
            if (reply && reply_cap) snprintf(reply, reply_cap, "Cannot open font: %s", arg);
            return 10;
        }
        if (reply && reply_cap) snprintf(reply, reply_cap, "FONT %d %s", fid, fw_fonts_name(fid));
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "WBFONT") == 0) {
        char fname[96] = "";
        int sz = 0, fid;
        const char *p = arg;
        if (!next_tok(&p, fname, sizeof(fname))) return 20;
        while (*p && isspace((unsigned char)*p)) p++;
        if (*p) sz = atoi(p);
        fid = fw_fonts_open_amiga(fname, sz);
        if (fid < 0) {
            if (reply && reply_cap) snprintf(reply, reply_cap, "Cannot open Workbench font: %s", fname);
            return 10;
        }
        {
            FwTextAttr a;
            uint32_t mask = FW_AMASK_FONT;
            memset(&a, 0, sizeof(a));
            a.font_id = (uint8_t)fid;
            if (sz >= 6 && sz <= 96) {
                a.size_pt = (uint8_t)sz;
                mask |= FW_AMASK_SIZE;
            }
            fw_doc_apply_attr_to_sel(&app->doc, &a, (int)mask);
            finish_change(app);
        }
        if (reply && reply_cap) snprintf(reply, reply_cap, "WBFONT %d %s", fid, fw_fonts_name(fid));
        return 0;
    }
    if (fw_strcasecmp(cmd, "FONT") == 0) {
        int fid = -1;
        strip_quotes(arg);
        if (fw_strcasecmp(arg, "SoftSerif") == 0 || fw_strcasecmp(arg, "Serif") == 0) fid = FW_FONT_SOFTSERIF;
        else if (fw_strcasecmp(arg, "SoftSans") == 0 || fw_strcasecmp(arg, "Sans") == 0) fid = FW_FONT_SOFTSANS;
        else if (fw_strcasecmp(arg, "Topaz") == 0) fid = FW_FONT_TOPAZ;
        else if (fw_strcasecmp(arg, "Courier") == 0) fid = FW_FONT_COURIER;
        else fid = fw_fonts_find_by_name(arg);
        if (fid < 0) return 20;
        {
            FwTextAttr a;
            memset(&a, 0, sizeof(a));
            a.font_id = (uint8_t)fid;
            fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_FONT);
            finish_change(app);
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "FONTSIZE") == 0) {
        int pt = atoi(arg);
        FwTextAttr a;
        if (pt < 6 || pt > 96) return 20;
        memset(&a, 0, sizeof(a));
        a.size_pt = (uint8_t)pt;
        fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_SIZE);
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "LISTFONTS") == 0) {
        int i, fc = fw_fonts_count();
        has_stem = extract_stem_opt(arg, stem, sizeof(stem));
        if (has_stem) {
            set_stem_int(app, stem, "COUNT", fc);
            for (i = 0; i < fc && i < 24; i++) {
                char idx[12];
                snprintf(idx, sizeof(idx), "%d", i + 1);
                set_stem_str(app, stem, idx, fw_fonts_name(i));
            }
        }
        if (reply && reply_cap) snprintf(reply, reply_cap, "FONTS %d", fc);
        return 0;
    }
    if (fw_strcasecmp(cmd, "GETFONT") == 0) {
        const FwTextAttr *a = &app->doc.cur_attr;
        has_stem = extract_stem_opt(arg, stem, sizeof(stem));
        if (has_stem) {
            set_stem_str(app, stem, "NAME", fw_fonts_name(a->font_id));
            set_stem_int(app, stem, "ID", (int)a->font_id);
            set_stem_int(app, stem, "SIZE", (int)a->size_pt);
            set_stem_int(app, stem, "BOLD", (a->style_flags & FW_STYLE_BOLD) ? 1 : 0);
            set_stem_int(app, stem, "ITALIC", (a->style_flags & FW_STYLE_ITALIC) ? 1 : 0);
            set_stem_int(app, stem, "UNDERLINE", (a->style_flags & FW_STYLE_UNDERLINE) ? 1 : 0);
            set_stem_int(app, stem, "COLOR", (int)a->color_idx);
        }
        if (reply && reply_cap) {
            snprintf(reply, reply_cap, "%s %d", fw_fonts_name(a->font_id), (int)a->size_pt);
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "STYLE") == 0) {
        const char *p = arg;
        char st[32], mode[16] = "";
        int bit = 0;
        if (!next_tok(&p, st, sizeof(st))) return 20;
        next_tok(&p, mode, sizeof(mode));
        if (fw_strcasecmp(st, "NORMAL") == 0) {
            fw_exec_command(app, FW_CMD_STYLE_NORMAL);
            return 0;
        }
        if (fw_strcasecmp(st, "BOLD") == 0) bit = FW_STYLE_BOLD;
        else if (fw_strcasecmp(st, "ITALIC") == 0) bit = FW_STYLE_ITALIC;
        else if (fw_strcasecmp(st, "UNDERLINE") == 0) bit = FW_STYLE_UNDERLINE;
        else if (fw_strcasecmp(st, "DBLUNDER") == 0) bit = FW_STYLE_DBLUNDER;
        else if (fw_strcasecmp(st, "STRIKE") == 0) bit = FW_STYLE_STRIKE;
        else return 20;
        if (!mode[0] || fw_strcasecmp(mode, "TOGGLE") == 0) {
            FwTextAttr a;
            memset(&a, 0, sizeof(a));
            a.style_flags = (uint8_t)bit;
            fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_STYLE | FW_AMASK_TOGGLE);
        } else {
            int want = 0;
            FwTextAttr a;
            if (!parse_on_off(mode, (app->doc.cur_attr.style_flags & bit) ? 1 : 0, &want)) return 20;
            memset(&a, 0, sizeof(a));
            a.style_flags = want ? (uint8_t)(app->doc.cur_attr.style_flags | bit)
                                 : (uint8_t)(app->doc.cur_attr.style_flags & ~bit);
            fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_STYLE);
        }
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "POSITION") == 0) {
        if (fw_strcasecmp(arg, "NORMAL") == 0) fw_exec_command(app, FW_CMD_POS_NORMAL);
        else if (fw_strcasecmp(arg, "SUPER") == 0) fw_exec_command(app, FW_CMD_POS_SUPER);
        else if (fw_strcasecmp(arg, "SUB") == 0) fw_exec_command(app, FW_CMD_POS_SUB);
        else return 20;
        return 0;
    }
    if (fw_strcasecmp(cmd, "TEXTWIDTH") == 0) {
        int w = atoi(arg);
        FwTextAttr a;
        if (w != 80 && w != 100 && w != 125) return 20;
        memset(&a, 0, sizeof(a));
        a.width_pct = (uint8_t)w;
        fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_WIDTH);
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "CASE") == 0) {
        if (fw_strcasecmp(arg, "NORMAL") == 0) fw_exec_command(app, FW_CMD_CASE_NORMAL);
        else if (fw_strcasecmp(arg, "SMALLCAPS") == 0) fw_exec_command(app, FW_CMD_CASE_SMALLCAPS);
        else if (fw_strcasecmp(arg, "ALLCAPS") == 0) fw_exec_command(app, FW_CMD_CASE_ALLCAPS);
        else return 20;
        return 0;
    }
    if (fw_strcasecmp(cmd, "COLOR") == 0) {
        int col = find_color_name(arg);
        FwTextAttr a;
        if (col < 0) return 20;
        memset(&a, 0, sizeof(a));
        a.color_idx = (uint8_t)col;
        fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_COLOR);
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "OBLIQUE") == 0) {
        int ob = atoi(arg);
        FwTextAttr a;
        if (ob < 0 || ob > 30) return 20;
        memset(&a, 0, sizeof(a));
        a.oblique_pct = (uint8_t)ob;
        fw_doc_apply_attr_to_sel(&app->doc, &a, FW_AMASK_OBLIQUE);
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "ALIGN") == 0) {
        if (fw_strcasecmp(arg, "LEFT") == 0) fw_exec_command(app, FW_CMD_ALIGN_LEFT);
        else if (fw_strcasecmp(arg, "CENTER") == 0) fw_exec_command(app, FW_CMD_ALIGN_CENTER);
        else if (fw_strcasecmp(arg, "RIGHT") == 0) fw_exec_command(app, FW_CMD_ALIGN_RIGHT);
        else if (fw_strcasecmp(arg, "FULL") == 0) fw_exec_command(app, FW_CMD_ALIGN_FULL);
        else return 20;
        return 0;
    }
    if (fw_strcasecmp(cmd, "SPACING") == 0) {
        if (fw_strcasecmp(arg, "1") == 0 || fw_strcasecmp(arg, "SINGLE") == 0) fw_exec_command(app, FW_CMD_SPACE_SINGLE);
        else if (fw_strcasecmp(arg, "1.5") == 0) fw_exec_command(app, FW_CMD_SPACE_15);
        else if (fw_strcasecmp(arg, "2") == 0 || fw_strcasecmp(arg, "DOUBLE") == 0) fw_exec_command(app, FW_CMD_SPACE_DOUBLE);
        else return 20;
        return 0;
    }
    if (fw_strcasecmp(cmd, "HYPHEN") == 0) {
        FwParaFmt *pf = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para].fmt;
        int v = pf->hyphen_on;
        if (!parse_on_off(arg, pf->hyphen_on, &v)) return 20;
        pf->hyphen_on = (uint8_t)v;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "INDENT") == 0) {
        FwParaFmt *pf = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para].fmt;
        if (!arg[0]) return 20;
        pf->first_indent = (int32_t)atoi(arg);
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "ADDTAB") == 0) {
        FwParaFmt *pf = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para].fmt;
        int pos_dp = 0;
        char al[16] = "LEFT";
        uint8_t ta = FW_TAB_LEFT;
        if (sscanf(arg, "%d %15s", &pos_dp, al) < 1 || pos_dp < 0 || pf->tab_count >= FW_MAX_TABS) return 20;
        if (fw_strcasecmp(al, "RIGHT") == 0) ta = FW_TAB_RIGHT;
        else if (fw_strcasecmp(al, "CENTER") == 0) ta = FW_TAB_CENTER;
        else if (fw_strcasecmp(al, "DECIMAL") == 0) ta = FW_TAB_DECIMAL;
        pf->tabs[pf->tab_count].pos_dp = (int32_t)pos_dp;
        pf->tabs[pf->tab_count].align = ta;
        pf->tab_count++;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "CLEARTABS") == 0) {
        app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para].fmt.tab_count = 0;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "COPYRULER") == 0) { fw_exec_command(app, FW_CMD_COPY_RULER); return 0; }
    if (fw_strcasecmp(cmd, "PASTERULER") == 0) { fw_exec_command(app, FW_CMD_PASTE_RULER); return 0; }
    if (fw_strcasecmp(cmd, "APPLYSTYLE") == 0) {
        int i;
        strip_quotes(arg);
        for (i = 0; i < app->doc.style_count; i++) {
            if (fw_strcasecmp(app->doc.styles[i].name, arg) == 0) {
                fw_doc_apply_style(&app->doc, i);
                finish_change(app);
                return 0;
            }
        }
        return 10;
    }
    if (fw_strcasecmp(cmd, "DEFINESTYLE") == 0) {
        const char *p = arg;
        char nm[32], szt[16] = "";
        int sz = (int)app->doc.cur_attr.size_pt;
        if (!next_tok(&p, nm, sizeof(nm))) return 20;
        if (next_tok(&p, szt, sizeof(szt)) && atoi(szt) >= 6 && atoi(szt) <= 96) sz = atoi(szt);
        if (app->doc.style_count >= FW_MAX_STYLES) return 10;
        {
            FwStyleDef *sd = &app->doc.styles[app->doc.style_count++];
            fw_strlcpy(sd->name, nm, sizeof(sd->name));
            sd->attr = app->doc.cur_attr;
            sd->attr.size_pt = (uint8_t)sz;
            sd->fmt = app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para].fmt;
        }
        if (reply && reply_cap) snprintf(reply, reply_cap, "STYLE %d %s", app->doc.style_count - 1, nm);
        return 0;
    }
    if (fw_strcasecmp(cmd, "GETSTYLES") == 0) {
        int i;
        has_stem = extract_stem_opt(arg, stem, sizeof(stem));
        if (has_stem) {
            set_stem_int(app, stem, "COUNT", app->doc.style_count);
            for (i = 0; i < app->doc.style_count; i++) {
                char idx[12];
                snprintf(idx, sizeof(idx), "%d", i + 1);
                set_stem_str(app, stem, idx, app->doc.styles[i].name);
            }
        }
        if (reply && reply_cap) snprintf(reply, reply_cap, "STYLES %d", app->doc.style_count);
        return 0;
    }
    if (fw_strcasecmp(cmd, "OUTLINE") == 0) {
        FwParaFmt *pf = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para].fmt;
        if (fw_strcasecmp(arg, "PROMOTE") == 0) fw_doc_outline_step(&app->doc, -1);
        else if (fw_strcasecmp(arg, "DEMOTE") == 0) fw_doc_outline_step(&app->doc, 1);
        else if (isdigit((unsigned char)arg[0])) {
            int lv = atoi(arg);
            if (lv < 0 || lv > 4) return 20;
            pf->outline_level = (uint8_t)lv;
        } else return 20;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "GETPARA") == 0) {
        const FwParaFmt *pf = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para].fmt;
        has_stem = extract_stem_opt(arg, stem, sizeof(stem));
        if (has_stem) {
            set_stem_str(app, stem, "ALIGN", align_name(pf->align));
            set_stem_int(app, stem, "SPACING", (int)pf->spacing);
            set_stem_int(app, stem, "HYPHEN", (int)pf->hyphen_on);
            set_stem_int(app, stem, "INDENT", (int)pf->first_indent);
            set_stem_int(app, stem, "TABS", (int)pf->tab_count);
            set_stem_int(app, stem, "OUTLINE", (int)pf->outline_level);
            set_stem_int(app, stem, "TABLE", (pf->table_flags & FW_TBL_ROW) ? 1 : 0);
        }
        if (reply && reply_cap) {
            snprintf(reply, reply_cap, "ALIGN=%s SPACING=%d INDENT=%d TABS=%d",
                     align_name(pf->align), (int)pf->spacing, (int)pf->first_indent, (int)pf->tab_count);
        }
        return 0;
    }

    /* -------- Find / Replace / Sort -------- */
    if (fw_strcasecmp(cmd, "FIND") == 0 || fw_strcasecmp(cmd, "FINDCASE") == 0) {
        int p, c, cs = (fw_strcasecmp(cmd, "FINDCASE") == 0);
        strip_quotes(arg);
        if (!arg[0]) return 20;
        fw_strlcpy(app->arexx_last_find, arg, sizeof(app->arexx_last_find));
        if (fw_doc_find(&app->doc, arg, app->doc.cur_para, app->doc.cur_col, cs, &p, &c)) {
            app->doc.sel_active = 1;
            app->doc.sel_para = p; app->doc.sel_col = c;
            app->doc.cur_para = p; app->doc.cur_col = c + (int)strlen(arg);
            if (reply && reply_cap) snprintf(reply, reply_cap, "FOUND %d:%d", p, c);
            return 0;
        }
        return 5;
    }
    if (fw_strcasecmp(cmd, "FINDNEXT") == 0) {
        int p, c;
        const char *needle = arg;
        strip_quotes(arg);
        if (!needle[0]) needle = app->arexx_last_find;
        else fw_strlcpy(app->arexx_last_find, arg, sizeof(app->arexx_last_find));
        if (!needle[0]) return 20;
        if (fw_doc_find(&app->doc, needle, app->doc.cur_para, app->doc.cur_col, 0, &p, &c)) {
            app->doc.sel_active = 1;
            app->doc.sel_para = p; app->doc.sel_col = c;
            app->doc.cur_para = p; app->doc.cur_col = c + (int)strlen(needle);
            if (reply && reply_cap) snprintf(reply, reply_cap, "FOUND %d:%d", p, c);
            return 0;
        }
        return 5;
    }
    if (fw_strcasecmp(cmd, "REPLACE") == 0 || fw_strcasecmp(cmd, "REPLACEALL") == 0) {
        const char *p = arg;
        char s1[128] = "", s2[128] = "", opt[16] = "";
        int cnt, cs = 0;
        if (!next_tok(&p, s1, sizeof(s1)) || !s1[0]) return 20;
        next_tok(&p, s2, sizeof(s2));
        if (next_tok(&p, opt, sizeof(opt)) && fw_strcasecmp(opt, "CASE") == 0) cs = 1;
        cnt = fw_doc_replace_all(&app->doc, s1, s2, cs);
        finish_change(app);
        if (reply && reply_cap) snprintf(reply, reply_cap, "REPLACED %d", cnt);
        return cnt > 0 ? 0 : 5;
    }
    if (fw_strcasecmp(cmd, "SORT") == 0) {
        fw_doc_sort_paras(&app->doc, fw_strcasecmp(arg, "DESC") == 0);
        finish_change(app);
        return 0;
    }

    /* -------- Page Setup -------- */
    if (fw_strcasecmp(cmd, "PAGESIZE") == 0) {
        int w = 0, h = 0;
        if (fw_strcasecmp(arg, "LETTER") == 0) { app->doc.setup.page_w = 6120; app->doc.setup.page_h = 7920; }
        else if (fw_strcasecmp(arg, "A4") == 0) { app->doc.setup.page_w = 5950; app->doc.setup.page_h = 8420; }
        else if (fw_strcasecmp(arg, "LEGAL") == 0) { app->doc.setup.page_w = 6120; app->doc.setup.page_h = 10080; }
        else if (sscanf(arg, "%d %d", &w, &h) == 2 && w >= 1440 && h >= 1440) {
            app->doc.setup.page_w = w; app->doc.setup.page_h = h;
        } else return 20;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "ORIENTATION") == 0) {
        if (fw_strcasecmp(arg, "PORTRAIT") == 0) app->doc.setup.landscape = 0;
        else if (fw_strcasecmp(arg, "LANDSCAPE") == 0) app->doc.setup.landscape = 1;
        else return 20;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "COLUMNS") == 0) {
        int cols = 0, gap = -1;
        int n = sscanf(arg, "%d %d", &cols, &gap);
        if (n < 1 || cols < 1 || cols > 4) return 20;
        app->doc.setup.columns = (uint8_t)cols;
        if (n >= 2 && gap >= 0) app->doc.setup.col_gap = gap;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "MARGINS") == 0) {
        int t, b, l, r;
        if (sscanf(arg, "%d %d %d %d", &t, &b, &l, &r) != 4) return 20;
        app->doc.setup.margin_top = t;
        app->doc.setup.margin_bottom = b;
        app->doc.setup.margin_left = l;
        app->doc.setup.margin_right = r;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "FIRSTPAGE") == 0) {
        int fp = atoi(arg);
        if (fp < 1) return 20;
        app->doc.setup.first_page_num = fp;
        finish_change(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "GETPAGESETUP") == 0) {
        const FwPageSetup *s = &app->doc.setup;
        has_stem = extract_stem_opt(arg, stem, sizeof(stem));
        if (has_stem) {
            set_stem_int(app, stem, "WIDTH", (int)s->page_w);
            set_stem_int(app, stem, "HEIGHT", (int)s->page_h);
            set_stem_str(app, stem, "ORIENTATION", s->landscape ? "LANDSCAPE" : "PORTRAIT");
            set_stem_int(app, stem, "COLUMNS", (int)s->columns);
            set_stem_int(app, stem, "TOP", (int)s->margin_top);
            set_stem_int(app, stem, "BOTTOM", (int)s->margin_bottom);
            set_stem_int(app, stem, "LEFT", (int)s->margin_left);
            set_stem_int(app, stem, "RIGHT", (int)s->margin_right);
        }
        if (reply && reply_cap) {
            snprintf(reply, reply_cap, "%dx%d %s COLS=%d",
                     (int)s->page_w, (int)s->page_h, s->landscape ? "LANDSCAPE" : "PORTRAIT", (int)s->columns);
        }
        return 0;
    }

    /* -------- Vector Graphics -------- */
    if (fw_strcasecmp(cmd, "TOOL") == 0) {
        if (fw_strcasecmp(arg, "TEXT") == 0) app->doc.active_tool = FW_TOOL_TEXT;
        else if (fw_strcasecmp(arg, "SELECT") == 0) app->doc.active_tool = FW_TOOL_SELECT;
        else if (fw_strcasecmp(arg, "LINE") == 0) app->doc.active_tool = FW_TOOL_LINE;
        else if (fw_strcasecmp(arg, "ORTHO") == 0) app->doc.active_tool = FW_TOOL_ORTHO;
        else if (fw_strcasecmp(arg, "BOX") == 0) app->doc.active_tool = FW_TOOL_BOX;
        else if (fw_strcasecmp(arg, "OVAL") == 0) app->doc.active_tool = FW_TOOL_OVAL;
        else if (fw_strcasecmp(arg, "CROP") == 0) app->doc.active_tool = FW_TOOL_CROP;
        else return 20;
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "DRAWLINE") == 0 || fw_strcasecmp(cmd, "DRAWORTHO") == 0 ||
        fw_strcasecmp(cmd, "DRAWBOX") == 0 || fw_strcasecmp(cmd, "DRAWROUNDBOX") == 0 ||
        fw_strcasecmp(cmd, "DRAWOVAL") == 0) {
        int x = 0, y = 0, w = 0, h = 0, filled = 0, idx;
        char ctok[24] = "";
        FwGraphic g;
        int n = sscanf(arg, "%d %d %d %d %23s %d", &x, &y, &w, &h, ctok, &filled);
        if (n < 4) return 20;
        memset(&g, 0, sizeof(g));
        if (fw_strcasecmp(cmd, "DRAWLINE") == 0) g.type = FW_GFX_LINE;
        else if (fw_strcasecmp(cmd, "DRAWORTHO") == 0) g.type = FW_GFX_ORTHOLINE;
        else if (fw_strcasecmp(cmd, "DRAWBOX") == 0) g.type = FW_GFX_BOX;
        else if (fw_strcasecmp(cmd, "DRAWROUNDBOX") == 0) g.type = FW_GFX_ROUND_BOX;
        else g.type = FW_GFX_OVAL;
        g.page_idx = (int8_t)(app->doc.active_sec == FW_SEC_LMASTER ? -1 :
                              (app->doc.active_sec == FW_SEC_RMASTER ? -2 : app->cur_page));
        g.x = x; g.y = y; g.w = w; g.h = h;
        g.line_width = 1;
        g.stroke_color = FW_COL_BLACK;
        g.fill_color = FW_COL_WHITE;
        if (n >= 5 && ctok[0]) {
            int col = find_color_name(ctok);
            if (col >= 0) { g.stroke_color = (uint8_t)col; g.fill_color = (uint8_t)col; }
        }
        g.filled = (uint8_t)(filled ? 1 : 0);
        idx = fw_doc_add_graphic(&app->doc, &g);
        app->dirty_render = 1;
        if (reply && reply_cap) snprintf(reply, reply_cap, "GFX %d", idx + 1);
        return 0;
    }
    if (fw_strcasecmp(cmd, "SELECTGFX") == 0) {
        int idx = atoi(arg) - 1;
        if (idx < -1 || idx >= app->doc.gfx_count) return 20;
        app->doc.selected_gfx = idx;
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "MOVEGFX") == 0) {
        int x, y;
        if (app->doc.selected_gfx < 0 || app->doc.selected_gfx >= app->doc.gfx_count) return 10;
        if (sscanf(arg, "%d %d", &x, &y) != 2) return 20;
        app->doc.gfx[app->doc.selected_gfx].x = x;
        app->doc.gfx[app->doc.selected_gfx].y = y;
        app->doc.modified = 1;
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "RESIZEGFX") == 0) {
        int w, h;
        if (app->doc.selected_gfx < 0 || app->doc.selected_gfx >= app->doc.gfx_count) return 10;
        if (sscanf(arg, "%d %d", &w, &h) != 2) return 20;
        app->doc.gfx[app->doc.selected_gfx].w = w;
        app->doc.gfx[app->doc.selected_gfx].h = h;
        app->doc.modified = 1;
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "GFXFRONT") == 0) { fw_exec_command(app, FW_CMD_GFX_FRONT); return 0; }
    if (fw_strcasecmp(cmd, "GFXBACK") == 0)  { fw_exec_command(app, FW_CMD_GFX_BACK); return 0; }
    if (fw_strcasecmp(cmd, "GFXLOCK") == 0) {
        int v = 1;
        if (app->doc.selected_gfx < 0 || app->doc.selected_gfx >= app->doc.gfx_count) return 10;
        if (!parse_on_off(arg, app->doc.gfx[app->doc.selected_gfx].locked, &v)) return 20;
        app->doc.gfx[app->doc.selected_gfx].locked = (uint8_t)v;
        return 0;
    }
    if (fw_strcasecmp(cmd, "DELETEGFX") == 0) {
        if (app->doc.selected_gfx < 0) return 5;
        fw_exec_command(app, FW_CMD_GFX_DELETE);
        return 0;
    }
    if (fw_strcasecmp(cmd, "GFXCOUNT") == 0) {
        if (reply && reply_cap) snprintf(reply, reply_cap, "%d", app->doc.gfx_count);
        return 0;
    }
    if (fw_strcasecmp(cmd, "GETGFX") == 0) {
        int idx;
        const FwGraphic *g;
        has_stem = extract_stem_opt(arg, stem, sizeof(stem));
        idx = arg[0] ? (atoi(arg) - 1) : app->doc.selected_gfx;
        if (idx < 0 || idx >= app->doc.gfx_count) return 10;
        g = &app->doc.gfx[idx];
        if (has_stem) {
            set_stem_str(app, stem, "TYPE", gfx_type_name(g->type));
            set_stem_int(app, stem, "X", (int)g->x);
            set_stem_int(app, stem, "Y", (int)g->y);
            set_stem_int(app, stem, "W", (int)g->w);
            set_stem_int(app, stem, "H", (int)g->h);
            set_stem_int(app, stem, "PAGE", (int)g->page_idx + 1);
            set_stem_int(app, stem, "LOCKED", (int)g->locked);
        }
        if (reply && reply_cap) {
            snprintf(reply, reply_cap, "%s %d %d %d %d",
                     gfx_type_name(g->type), (int)g->x, (int)g->y, (int)g->w, (int)g->h);
        }
        return 0;
    }

    /* -------- View / Display / Toolbars / Prefs / Queries -------- */
    if (fw_strcasecmp(cmd, "GOTOPAGE") == 0) {
        int pg = atoi(arg);
        if (pg < 1) pg = 1;
        if (pg > app->layout.page_count) pg = app->layout.page_count;
        app->cur_page = pg - 1;
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "VIEW") == 0) {
        if (fw_strcasecmp(arg, "FITWIDTH") == 0 || fw_strcasecmp(arg, "FIT-WIDTH") == 0) {
            app->fit_mode = FW_FIT_WIDTH;
            app->dirty_render = 1;
            return 0;
        }
        if (fw_strcasecmp(arg, "FITPAGE") == 0 || fw_strcasecmp(arg, "FIT-PAGE") == 0) {
            app->fit_mode = FW_FIT_PAGE;
            app->dirty_render = 1;
            return 0;
        }
        {
            int z = atoi(arg);
            if (z < 25 || z > 400) return 20;
            app->fit_mode = FW_FIT_NONE;
            app->zoom_pct = z;
            app->dirty_render = 1;
            return 0;
        }
    }
    if (fw_strcasecmp(cmd, "DPI") == 0) {
        int dx = 0, dy = 0;
        int parsed = sscanf(arg, "%d %d", &dx, &dy);
        if (parsed < 1 || dx < 36 || dx > 288) return 20;
        if (parsed < 2 || dy < 36 || dy > 288) dy = dx;
        app->prefs.screen_dpi_x = dx;
        app->prefs.screen_dpi_y = dy;
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "RULER") == 0) {
        if (fw_strcasecmp(arg, "NONE") == 0 || strcmp(arg, "0") == 0) app->prefs.ruler_mode = 0;
        else if (fw_strcasecmp(arg, "TOP") == 0 || strcmp(arg, "1") == 0) app->prefs.ruler_mode = 1;
        else if (fw_strcasecmp(arg, "BOTH") == 0 || strcmp(arg, "2") == 0) app->prefs.ruler_mode = 2;
        else return 20;
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "GUIDES") == 0) {
        int v = app->prefs.show_guides;
        if (!parse_on_off(arg, app->prefs.show_guides, &v)) return 20;
        app->prefs.show_guides = (uint8_t)v;
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "UNITS") == 0) {
        if (fw_strcasecmp(arg, "INCH") == 0 || fw_strcasecmp(arg, "IN") == 0) app->prefs.units = FW_UNIT_INCH;
        else if (fw_strcasecmp(arg, "CM") == 0) app->prefs.units = FW_UNIT_CM;
        else if (fw_strcasecmp(arg, "PT") == 0 || fw_strcasecmp(arg, "POINTS") == 0) app->prefs.units = FW_UNIT_POINTS;
        else return 20;
        app->dirty_render = 1;
        return 0;
    }
    if (fw_strcasecmp(cmd, "BACKUP") == 0) {
        int v = app->prefs.make_backup;
        if (!parse_on_off(arg, app->prefs.make_backup, &v)) return 20;
        app->prefs.make_backup = (uint8_t)v;
        return 0;
    }
    if (fw_strcasecmp(cmd, "GETVIEW") == 0) {
        has_stem = extract_stem_opt(arg, stem, sizeof(stem));
        if (has_stem) {
            set_stem_int(app, stem, "ZOOM", app->zoom_pct);
            set_stem_int(app, stem, "PAGE", app->cur_page + 1);
            set_stem_int(app, stem, "PAGES", app->layout.page_count);
            set_stem_int(app, stem, "DPI_X", (int)app->prefs.screen_dpi_x);
            set_stem_int(app, stem, "DPI_Y", (int)app->prefs.screen_dpi_y);
            set_stem_int(app, stem, "RULER", (int)app->prefs.ruler_mode);
            set_stem_int(app, stem, "TABBED", (int)app->prefs.tabbed_toolbars);
        }
        if (reply && reply_cap) {
            snprintf(reply, reply_cap, "ZOOM=%d PAGE=%d/%d DPI=%dx%d",
                     app->zoom_pct, app->cur_page + 1, app->layout.page_count,
                     (int)app->prefs.screen_dpi_x, (int)app->prefs.screen_dpi_y);
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "GETATTR") == 0) {
        strip_quotes(arg);
        if (!reply || !reply_cap) return 0;
        if (fw_strcasecmp(arg, "FILENAME") == 0) fw_strlcpy(reply, app->doc.filename, reply_cap);
        else if (fw_strcasecmp(arg, "VERSION") == 0) fw_strlcpy(reply, FW_VERSION, reply_cap);
        else if (fw_strcasecmp(arg, "PORT") == 0) fw_strlcpy(reply, app->arexx_port_name, reply_cap);
        else if (fw_strcasecmp(arg, "MODIFIED") == 0) snprintf(reply, reply_cap, "%d", app->doc.modified);
        else if (fw_strcasecmp(arg, "ZOOM") == 0) snprintf(reply, reply_cap, "%d", app->zoom_pct);
        else if (fw_strcasecmp(arg, "PAGE") == 0) snprintf(reply, reply_cap, "%d", app->cur_page + 1);
        else if (fw_strcasecmp(arg, "PAGES") == 0) snprintf(reply, reply_cap, "%d", app->layout.page_count);
        else if (fw_strcasecmp(arg, "PARAS") == 0) snprintf(reply, reply_cap, "%d", app->doc.secs[app->doc.active_sec].count);
        else if (fw_strcasecmp(arg, "GFX") == 0) snprintf(reply, reply_cap, "%d", app->doc.gfx_count);
        else if (fw_strcasecmp(arg, "CLIPUNIT") == 0) snprintf(reply, reply_cap, "%d", (int)app->prefs.clip_unit);
        else if (fw_strcasecmp(arg, "LIVESPELL") == 0) snprintf(reply, reply_cap, "%d", (int)app->prefs.live_spell);
        else if (fw_strcasecmp(arg, "SECTION") == 0) fw_strlcpy(reply, fw_section_name(app->doc.active_sec), reply_cap);
        else return 20;
        return 0;
    }
    if (fw_strcasecmp(cmd, "TOOLBAR") == 0) {
        char which[32] = "", mode[32] = "";
        int parsed = sscanf(arg, "%31s %31s", which, mode);
        int set_val = -1;
        if (parsed < 2) return 20;
        if (fw_strcasecmp(which, "TABBED") == 0) {
            if (fw_strcasecmp(mode, "ON") == 0 || fw_strcasecmp(mode, "SHOW") == 0 || strcmp(mode, "1") == 0)
                app->prefs.tabbed_toolbars = 1;
            else if (fw_strcasecmp(mode, "OFF") == 0 || fw_strcasecmp(mode, "HIDE") == 0 || strcmp(mode, "0") == 0)
                app->prefs.tabbed_toolbars = 0;
            else if (fw_strcasecmp(mode, "TOGGLE") == 0)
                app->prefs.tabbed_toolbars = !app->prefs.tabbed_toolbars;
            else return 20;
            app->dirty_render = 1;
            fw_ui_sync_chrome(app);
            return 0;
        }
        if (fw_strcasecmp(which, "TAB") == 0) {
            if (fw_strcasecmp(mode, "ACTION") == 0) fw_exec_command(app, FW_CMD_TB_TAB_ACTION);
            else if (fw_strcasecmp(mode, "FORMAT") == 0) fw_exec_command(app, FW_CMD_TB_TAB_FORMAT);
            else if (fw_strcasecmp(mode, "DRAW") == 0 || fw_strcasecmp(mode, "DRAWING") == 0) fw_exec_command(app, FW_CMD_TB_TAB_DRAW);
            else return 20;
            return 0;
        }
        if (fw_strcasecmp(mode, "ON") == 0 || fw_strcasecmp(mode, "SHOW") == 0 || strcmp(mode, "1") == 0) set_val = 1;
        else if (fw_strcasecmp(mode, "OFF") == 0 || fw_strcasecmp(mode, "HIDE") == 0 || strcmp(mode, "0") == 0) set_val = 0;
        else if (fw_strcasecmp(mode, "TOGGLE") == 0) set_val = -1;
        else return 20;
        if (fw_strcasecmp(which, "ACTION") == 0) {
            app->prefs.show_tb_action = (uint8_t)(set_val < 0 ? !app->prefs.show_tb_action : set_val);
        } else if (fw_strcasecmp(which, "FORMAT") == 0) {
            app->prefs.show_tb_format = (uint8_t)(set_val < 0 ? !app->prefs.show_tb_format : set_val);
        } else if (fw_strcasecmp(which, "DRAW") == 0 || fw_strcasecmp(which, "DRAWING") == 0) {
            app->prefs.show_tb_draw = (uint8_t)(set_val < 0 ? !app->prefs.show_tb_draw : set_val);
        } else if (fw_strcasecmp(which, "ALL") == 0) {
            uint8_t v = (uint8_t)(set_val < 0 ? !(app->prefs.show_tb_action && app->prefs.show_tb_format && app->prefs.show_tb_draw) : set_val);
            app->prefs.show_tb_action = v;
            app->prefs.show_tb_format = v;
            app->prefs.show_tb_draw = v;
        } else {
            return 20;
        }
        app->dirty_render = 1;
        fw_ui_sync_chrome(app);
        return 0;
    }
    if (fw_strcasecmp(cmd, "STATISTICS") == 0 || fw_strcasecmp(cmd, "STATS") == 0) {
        FwDocStats st;
        has_stem = extract_stem_opt(arg, stem, sizeof(stem));
        fw_layout_compute(&app->layout, &app->doc);
        fw_doc_compute_stats(&app->doc, &app->layout, &st);
        if (has_stem) {
            set_stem_int(app, stem, "PAGES", st.pages);
            set_stem_int(app, stem, "PARAS", st.paragraphs);
            set_stem_int(app, stem, "LINES", st.lines);
            set_stem_int(app, stem, "WORDS", st.words);
            set_stem_int(app, stem, "CHARS", st.chars_with_spaces);
            set_stem_int(app, stem, "GRAPHICS", st.graphics);
        }
        if (reply && reply_cap) {
            snprintf(reply, reply_cap, "Pages=%d Paras=%d Lines=%d Words=%d Chars=%d Graphics=%d",
                     st.pages, st.paragraphs, st.lines, st.words, st.chars_with_spaces, st.graphics);
        }
        return 0;
    }

    /* -------- Speller & Thesaurus -------- */
    if (fw_strcasecmp(cmd, "SPELLCHECK") == 0) {
        int p, c, l;
        char w[64];
        if (!app->dict.loaded) fw_spell_load_default(&app->dict);
        if (fw_spell_find_next(&app->dict, &app->doc, 0, 0, &p, &c, &l, w, sizeof(w))) {
            if (reply && reply_cap) snprintf(reply, reply_cap, "MISS %s %d:%d", w, p, c);
            return 5;
        }
        if (reply && reply_cap) fw_strlcpy(reply, "OK", reply_cap);
        return 0;
    }
    if (fw_strcasecmp(cmd, "SPELLCOUNT") == 0) {
        int cnt;
        if (!app->dict.loaded) fw_spell_load_default(&app->dict);
        cnt = fw_spell_count_errors(&app->dict, &app->doc);
        if (reply && reply_cap) snprintf(reply, reply_cap, "%d", cnt);
        return 0;
    }
    if (fw_strcasecmp(cmd, "ADDWORD") == 0) {
        strip_quotes(arg);
        if (!arg[0]) return 20;
        if (!app->dict.loaded) fw_spell_load_default(&app->dict);
        return fw_spell_add_user(&app->dict, arg) ? 0 : 10;
    }
    if (fw_strcasecmp(cmd, "SUGGEST") == 0) {
        char sug[5][48];
        int sc, i;
        strip_quotes(arg);
        if (!arg[0]) return 20;
        if (!app->dict.loaded) fw_spell_load_default(&app->dict);
        sc = fw_spell_suggest(&app->dict, arg, sug, 5);
        if (sc == 0) return 5;
        if (reply && reply_cap) {
            reply[0] = '\0';
            for (i = 0; i < sc; i++) {
                if (i > 0 && strlen(reply) + 2 < reply_cap) strcat(reply, " ");
                if (strlen(reply) + strlen(sug[i]) < reply_cap) strcat(reply, sug[i]);
            }
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "THESAURUS") == 0) {
        char syn[6][48];
        int tc, i;
        strip_quotes(arg);
        if (!arg[0]) return 20;
        if (!app->dict.loaded) fw_spell_load_default(&app->dict);
        tc = fw_thesaurus_lookup(&app->dict, arg, syn, 6);
        if (tc == 0) return 5;
        if (reply && reply_cap) {
            reply[0] = '\0';
            for (i = 0; i < tc; i++) {
                if (i > 0 && strlen(reply) + 2 < reply_cap) strcat(reply, " ");
                if (strlen(reply) + strlen(syn[i]) < reply_cap) strcat(reply, syn[i]);
            }
        }
        return 0;
    }
    if (fw_strcasecmp(cmd, "LIVESPELL") == 0) {
        if (fw_strcasecmp(arg, "ON") == 0 || strcmp(arg, "1") == 0) {
            app->prefs.live_spell = 1;
            app->spell_marks_active = 0;
        } else if (fw_strcasecmp(arg, "OFF") == 0 || strcmp(arg, "0") == 0) {
            app->prefs.live_spell = 0;
            app->spell_marks_active = 0;
        } else if (fw_strcasecmp(arg, "TOGGLE") == 0 || !arg[0]) {
            fw_exec_command(app, FW_CMD_TOGGLE_LIVE_SPELL);
            if (reply && reply_cap) snprintf(reply, reply_cap, "%s", app->prefs.live_spell ? "ON" : "OFF");
            return 0;
        } else {
            return 20;
        }
        app->dirty_render = 1;
        fw_ui_sync_chrome(app);
        if (reply && reply_cap) snprintf(reply, reply_cap, "%s", app->prefs.live_spell ? "ON" : "OFF");
        return 0;
    }
    if (fw_strcasecmp(cmd, "CHECKINLINE") == 0) {
        int cnt;
        fw_exec_command(app, FW_CMD_SPELL_CHECK_NOW);
        cnt = fw_spell_count_errors(&app->dict, &app->doc);
        if (reply && reply_cap) snprintf(reply, reply_cap, "ISSUES %d", cnt);
        return cnt > 0 ? 5 : 0;
    }
    if (fw_strcasecmp(cmd, "CLEARSPELL") == 0) {
        fw_exec_command(app, FW_CMD_SPELL_CLEAR_MARKS);
        if (reply && reply_cap) fw_strlcpy(reply, "OK", reply_cap);
        return 0;
    }
    if (fw_strcasecmp(cmd, "QUIT") == 0 || fw_strcasecmp(cmd, "EXIT") == 0) {
        app->running = 0;
        return 0;
    }

    if (reply && reply_cap) snprintf(reply, reply_cap, "Unknown ARexx command: %s", cmd);
    return 100;
}

/* ==================== Built-in ARexx Script Interpreter ==================== */
typedef struct RxExprCtx {
    FwApp      *app;
    const char *p;
} RxExprCtx;

static void rx_skip_ws(RxExprCtx *c)
{
    while (*c->p && (*c->p == ' ' || *c->p == '\t')) c->p++;
}

static int rx_is_int(const char *s, long *out)
{
    const char *p = s;
    char *end = NULL;
    long v;
    if (!s || !*s) return 0;
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) return 0;
    v = strtol(p, &end, 10);
    if (end == p) return 0;
    while (*end && isspace((unsigned char)*end)) end++;
    if (*end != '\0') return 0;
    if (out) *out = v;
    return 1;
}

static int rx_truth(const char *s)
{
    long v = 0;
    if (rx_is_int(s, &v)) return v != 0;
    return 0;
}

static int rx_word_count(const char *s)
{
    int cnt = 0;
    const char *p = s;
    while (*p) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        cnt++;
        while (*p && !isspace((unsigned char)*p)) p++;
    }
    return cnt;
}

static void rx_word_n(const char *s, int n, char *out, size_t cap)
{
    int cur = 0;
    const char *p = s;
    out[0] = '\0';
    if (n < 1) return;
    while (*p) {
        const char *st;
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        cur++;
        st = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        if (cur == n) {
            size_t len = (size_t)(p - st);
            if (len >= cap) len = cap - 1;
            memcpy(out, st, len);
            out[len] = '\0';
            return;
        }
    }
}

static void rx_resolve_sym(FwApp *app, const char *raw, char *out_name, size_t out_cap)
{
    const char *dot = strchr(raw, '.');
    if (!dot) {
        upper_copy(out_name, out_cap, raw);
    } else {
        char head[48], tail[48], tval[64];
        size_t hl = (size_t)(dot - raw);
        if (hl >= sizeof(head)) hl = sizeof(head) - 1;
        memcpy(head, raw, hl); head[hl] = '\0';
        upper_copy(head, sizeof(head), head);
        fw_strlcpy(tail, dot + 1, sizeof(tail));
        if (tail[0] && isalpha((unsigned char)tail[0]) && fw_arexx_get_var(app, tail, tval, sizeof(tval))) {
            snprintf(out_name, out_cap, "%.40s.%.40s", head, tval);
        } else {
            upper_copy(tail, sizeof(tail), tail);
            snprintf(out_name, out_cap, "%.40s.%.40s", head, tail);
        }
    }
}

static void rx_eval_or(RxExprCtx *c, char *out, size_t cap);

static void rx_call_func(FwApp *app, const char *fn, char args[][192], int nargs, char *out, size_t cap)
{
    char ufn[32];
    upper_copy(ufn, sizeof(ufn), fn);
    out[0] = '\0';
    if (strcmp(ufn, "LENGTH") == 0 && nargs >= 1) {
        snprintf(out, cap, "%lu", (unsigned long)strlen(args[0]));
    } else if (strcmp(ufn, "UPPER") == 0 && nargs >= 1) {
        upper_copy(out, cap, args[0]);
    } else if (strcmp(ufn, "LOWER") == 0 && nargs >= 1) {
        size_t i;
        for (i = 0; args[0][i] && i + 1 < cap; i++) out[i] = (char)tolower((unsigned char)args[0][i]);
        out[i] = '\0';
    } else if (strcmp(ufn, "SUBSTR") == 0 && nargs >= 2) {
        int st = atoi(args[1]) - 1;
        int slen = (int)strlen(args[0]);
        int n = (nargs >= 3) ? atoi(args[2]) : (slen - st);
        if (st < 0) st = 0;
        if (st < slen && n > 0) {
            if (n > slen - st) n = slen - st;
            if ((size_t)n >= cap) n = (int)cap - 1;
            memcpy(out, args[0] + st, (size_t)n);
            out[n] = '\0';
        }
    } else if (strcmp(ufn, "LEFT") == 0 && nargs >= 2) {
        int n = atoi(args[1]);
        if (n > 0) {
            if ((size_t)n >= cap) n = (int)cap - 1;
            fw_strlcpy(out, args[0], (size_t)n + 1);
        }
    } else if (strcmp(ufn, "RIGHT") == 0 && nargs >= 2) {
        int n = atoi(args[1]);
        int slen = (int)strlen(args[0]);
        if (n > 0) {
            int st = (n >= slen) ? 0 : (slen - n);
            fw_strlcpy(out, args[0] + st, cap);
        }
    } else if (strcmp(ufn, "STRIP") == 0 && nargs >= 1) {
        fw_strlcpy(out, args[0], cap);
        trim_inplace(out);
    } else if (strcmp(ufn, "WORD") == 0 && nargs >= 2) {
        rx_word_n(args[0], atoi(args[1]), out, cap);
    } else if (strcmp(ufn, "WORDS") == 0 && nargs >= 1) {
        snprintf(out, cap, "%d", rx_word_count(args[0]));
    } else if ((strcmp(ufn, "POS") == 0 || strcmp(ufn, "INDEX") == 0) && nargs >= 2) {
        const char *needle = (strcmp(ufn, "POS") == 0) ? args[0] : args[1];
        const char *hay    = (strcmp(ufn, "POS") == 0) ? args[1] : args[0];
        const char *f = strstr(hay, needle);
        snprintf(out, cap, "%d", f ? (int)(f - hay) + 1 : 0);
    } else if (strcmp(ufn, "ABS") == 0 && nargs >= 1) {
        long v = strtol(args[0], NULL, 10);
        snprintf(out, cap, "%ld", v < 0 ? -v : v);
    } else if (strcmp(ufn, "MAX") == 0 && nargs >= 1) {
        long m = strtol(args[0], NULL, 10);
        int i;
        for (i = 1; i < nargs; i++) { long v = strtol(args[i], NULL, 10); if (v > m) m = v; }
        snprintf(out, cap, "%ld", m);
    } else if (strcmp(ufn, "MIN") == 0 && nargs >= 1) {
        long m = strtol(args[0], NULL, 10);
        int i;
        for (i = 1; i < nargs; i++) { long v = strtol(args[i], NULL, 10); if (v < m) m = v; }
        snprintf(out, cap, "%ld", m);
    } else if (strcmp(ufn, "DATATYPE") == 0 && nargs >= 1) {
        long v = 0;
        if (nargs >= 2 && (args[1][0] == 'N' || args[1][0] == 'n')) {
            fw_strlcpy(out, rx_is_int(args[0], &v) ? "1" : "0", cap);
        } else {
            fw_strlcpy(out, rx_is_int(args[0], &v) ? "NUM" : "CHAR", cap);
        }
    } else if (strcmp(ufn, "COPIES") == 0 && nargs >= 2) {
        int n = atoi(args[1]), i;
        size_t pos = 0, sl = strlen(args[0]);
        for (i = 0; i < n && pos + sl + 1 < cap; i++) {
            memcpy(out + pos, args[0], sl);
            pos += sl;
        }
        out[pos] = '\0';
    } else if (strcmp(ufn, "REVERSE") == 0 && nargs >= 1) {
        size_t n = strlen(args[0]), i;
        if (n >= cap) n = cap - 1;
        for (i = 0; i < n; i++) out[i] = args[0][n - 1 - i];
        out[n] = '\0';
    }
    (void)app;
}

static void rx_eval_primary(RxExprCtx *c, char *out, size_t cap)
{
    rx_skip_ws(c);
    out[0] = '\0';
    if (*c->p == '(') {
        c->p++;
        rx_eval_or(c, out, cap);
        rx_skip_ws(c);
        if (*c->p == ')') c->p++;
        return;
    }
    if (*c->p == '\'' || *c->p == '"') {
        char q = *c->p++;
        size_t i = 0;
        while (*c->p && i + 1 < cap) {
            if (*c->p == q) {
                if (c->p[1] == q) { out[i++] = q; c->p += 2; continue; }
                c->p++;
                break;
            }
            out[i++] = *c->p++;
        }
        out[i] = '\0';
        return;
    }
    if (isdigit((unsigned char)*c->p)) {
        size_t i = 0;
        while ((isdigit((unsigned char)*c->p) || *c->p == '.') && i + 1 < cap) out[i++] = *c->p++;
        out[i] = '\0';
        return;
    }
    if (isalpha((unsigned char)*c->p) || *c->p == '_') {
        char raw[64];
        size_t i = 0;
        while ((isalnum((unsigned char)*c->p) || *c->p == '_' || *c->p == '.') && i + 1 < sizeof(raw)) {
            raw[i++] = *c->p++;
        }
        raw[i] = '\0';
        if (*c->p == '(') {
            char args[4][192];
            int nargs = 0;
            c->p++;
            rx_skip_ws(c);
            if (*c->p != ')') {
                while (nargs < 4) {
                    rx_eval_or(c, args[nargs], sizeof(args[0]));
                    nargs++;
                    rx_skip_ws(c);
                    if (*c->p == ',') { c->p++; continue; }
                    break;
                }
            }
            rx_skip_ws(c);
            if (*c->p == ')') c->p++;
            rx_call_func(c->app, raw, args, nargs, out, cap);
            return;
        }
        {
            char key[96];
            rx_resolve_sym(c->app, raw, key, sizeof(key));
            if (!fw_arexx_get_var(c->app, key, out, cap)) {
                upper_copy(out, cap, key);
            }
        }
    }
}

static void rx_eval_unary(RxExprCtx *c, char *out, size_t cap)
{
    rx_skip_ws(c);
    if (*c->p == '~' || *c->p == '\\') {
        char tmp[192];
        c->p++;
        rx_eval_unary(c, tmp, sizeof(tmp));
        fw_strlcpy(out, rx_truth(tmp) ? "0" : "1", cap);
        return;
    }
    if (*c->p == '-' || *c->p == '+') {
        char op = *c->p++;
        char tmp[192];
        long v = 0;
        rx_eval_unary(c, tmp, sizeof(tmp));
        if (rx_is_int(tmp, &v)) snprintf(out, cap, "%ld", op == '-' ? -v : v);
        else fw_strlcpy(out, tmp, cap);
        return;
    }
    rx_eval_primary(c, out, cap);
}

static void rx_eval_mul(RxExprCtx *c, char *out, size_t cap)
{
    char lhs[192], rhs[192];
    rx_eval_unary(c, lhs, sizeof(lhs));
    for (;;) {
        int op = 0;
        rx_skip_ws(c);
        if (*c->p == '*') { op = '*'; c->p++; }
        else if (c->p[0] == '/' && c->p[1] == '/') { op = 'm'; c->p += 2; }
        else if (*c->p == '%') { op = '%'; c->p++; }
        else if (*c->p == '/') { op = '/'; c->p++; }
        else break;
        rx_eval_unary(c, rhs, sizeof(rhs));
        {
            long a = strtol(lhs, NULL, 10), b = strtol(rhs, NULL, 10), r = 0;
            if (op == '*') r = a * b;
            else if (b != 0) {
                if (op == '/' || op == '%') r = a / b;
                else r = a % b;
            }
            snprintf(lhs, sizeof(lhs), "%ld", r);
        }
    }
    fw_strlcpy(out, lhs, cap);
}

static void rx_eval_add(RxExprCtx *c, char *out, size_t cap)
{
    char lhs[192], rhs[192];
    rx_eval_mul(c, lhs, sizeof(lhs));
    for (;;) {
        char op;
        rx_skip_ws(c);
        if (*c->p == '+' || *c->p == '-') op = *c->p++;
        else break;
        rx_eval_mul(c, rhs, sizeof(rhs));
        {
            long a = strtol(lhs, NULL, 10), b = strtol(rhs, NULL, 10);
            snprintf(lhs, sizeof(lhs), "%ld", op == '+' ? (a + b) : (a - b));
        }
    }
    fw_strlcpy(out, lhs, cap);
}

static void rx_eval_concat(RxExprCtx *c, char *out, size_t cap)
{
    char lhs[256], rhs[192];
    rx_eval_add(c, lhs, sizeof(lhs));
    for (;;) {
        int had_space = 0;
        const char *save = c->p;
        if (*c->p == ' ' || *c->p == '\t') { had_space = 1; rx_skip_ws(c); }
        if (c->p[0] == '|' && c->p[1] == '|') {
            c->p += 2;
            rx_eval_add(c, rhs, sizeof(rhs));
            if (strlen(lhs) + strlen(rhs) + 1 < sizeof(lhs)) strcat(lhs, rhs);
            continue;
        }
        /* Implicit space concatenation (when next token begins a value) */
        if (had_space && (*c->p == '\'' || *c->p == '"' || *c->p == '(' || isalnum((unsigned char)*c->p))) {
            if (fw_strncasecmp(c->p, "THEN", 4) == 0 && !isalnum((unsigned char)c->p[4])) { c->p = save; break; }
            if (fw_strncasecmp(c->p, "ELSE", 4) == 0 && !isalnum((unsigned char)c->p[4])) { c->p = save; break; }
            if (fw_strncasecmp(c->p, "TO", 2) == 0 && !isalnum((unsigned char)c->p[2])) { c->p = save; break; }
            if (fw_strncasecmp(c->p, "BY", 2) == 0 && !isalnum((unsigned char)c->p[2])) { c->p = save; break; }
            if (fw_strncasecmp(c->p, "WHILE", 5) == 0 && !isalnum((unsigned char)c->p[5])) { c->p = save; break; }
            if (fw_strncasecmp(c->p, "UNTIL", 5) == 0 && !isalnum((unsigned char)c->p[5])) { c->p = save; break; }
            if (fw_strncasecmp(c->p, "DO", 2) == 0 && !isalnum((unsigned char)c->p[2])) { c->p = save; break; }
            rx_eval_add(c, rhs, sizeof(rhs));
            if (strlen(lhs) + 1 + strlen(rhs) + 1 < sizeof(lhs)) {
                strcat(lhs, " ");
                strcat(lhs, rhs);
            }
            continue;
        }
        c->p = save;
        break;
    }
    fw_strlcpy(out, lhs, cap);
}

static void rx_eval_cmp(RxExprCtx *c, char *out, size_t cap)
{
    char lhs[256], rhs[256];
    rx_eval_concat(c, lhs, sizeof(lhs));
    rx_skip_ws(c);
    {
        int op = 0;
        if (c->p[0] == '=' && c->p[1] == '=') { op = 1; c->p += 2; }
        else if (c->p[0] == '=') { op = 2; c->p += 1; }
        else if ((c->p[0] == '~' || c->p[0] == '\\') && c->p[1] == '=') { op = 3; c->p += 2; }
        else if (c->p[0] == '<' && c->p[1] == '>') { op = 3; c->p += 2; }
        else if (c->p[0] == '<' && c->p[1] == '=') { op = 4; c->p += 2; }
        else if (c->p[0] == '>' && c->p[1] == '=') { op = 5; c->p += 2; }
        else if (c->p[0] == '<') { op = 6; c->p += 1; }
        else if (c->p[0] == '>') { op = 7; c->p += 1; }
        if (op) {
            long a = 0, b = 0;
            int both_num, res = 0;
            rx_eval_concat(c, rhs, sizeof(rhs));
            both_num = (rx_is_int(lhs, &a) && rx_is_int(rhs, &b));
            if (op == 1) res = (strcmp(lhs, rhs) == 0);
            else if (op == 2) res = both_num ? (a == b) : (fw_strcasecmp(lhs, rhs) == 0);
            else if (op == 3) res = both_num ? (a != b) : (fw_strcasecmp(lhs, rhs) != 0);
            else {
                int cmp = both_num ? ((a < b) ? -1 : ((a > b) ? 1 : 0)) : strcmp(lhs, rhs);
                if (op == 4) res = (cmp <= 0);
                else if (op == 5) res = (cmp >= 0);
                else if (op == 6) res = (cmp < 0);
                else if (op == 7) res = (cmp > 0);
            }
            fw_strlcpy(out, res ? "1" : "0", cap);
            return;
        }
    }
    fw_strlcpy(out, lhs, cap);
}

static void rx_eval_and(RxExprCtx *c, char *out, size_t cap)
{
    char lhs[256], rhs[256];
    rx_eval_cmp(c, lhs, sizeof(lhs));
    for (;;) {
        rx_skip_ws(c);
        if (c->p[0] == '&' && c->p[1] != '&') {
            c->p++;
            rx_eval_cmp(c, rhs, sizeof(rhs));
            fw_strlcpy(lhs, (rx_truth(lhs) && rx_truth(rhs)) ? "1" : "0", sizeof(lhs));
        } else break;
    }
    fw_strlcpy(out, lhs, cap);
}

static void rx_eval_or(RxExprCtx *c, char *out, size_t cap)
{
    char lhs[256], rhs[256];
    rx_eval_and(c, lhs, sizeof(lhs));
    for (;;) {
        rx_skip_ws(c);
        if (c->p[0] == '|' && c->p[1] != '|') {
            c->p++;
            rx_eval_and(c, rhs, sizeof(rhs));
            fw_strlcpy(lhs, (rx_truth(lhs) || rx_truth(rhs)) ? "1" : "0", sizeof(lhs));
        } else break;
    }
    fw_strlcpy(out, lhs, cap);
}

static void rx_eval(FwApp *app, const char *expr, char *out, size_t cap)
{
    RxExprCtx c;
    c.app = app;
    c.p = expr;
    rx_eval_or(&c, out, cap);
}

/* Strip ARexx block comments (supports nesting) */
static char *rx_strip_comments(const char *src)
{
    size_t n = strlen(src);
    char *out = (char *)malloc(n + 1);
    size_t i = 0, o = 0;
    int depth = 0;
    char quote = 0;
    if (!out) return NULL;
    while (i < n) {
        if (depth > 0) {
            if (src[i] == '/' && i + 1 < n && src[i + 1] == '*') { depth++; i += 2; continue; }
            if (src[i] == '*' && i + 1 < n && src[i + 1] == '/') { depth--; i += 2; continue; }
            if (src[i] == '\n') out[o++] = '\n';
            i++;
            continue;
        }
        if (quote) {
            out[o++] = src[i];
            if (src[i] == quote) {
                if (i + 1 < n && src[i + 1] == quote) { out[o++] = src[i + 1]; i += 2; continue; }
                quote = 0;
            }
            i++;
            continue;
        }
        if (src[i] == '\'' || src[i] == '"') {
            quote = src[i];
            out[o++] = src[i++];
            continue;
        }
        if (src[i] == '/' && i + 1 < n && src[i + 1] == '*') {
            depth = 1;
            i += 2;
            continue;
        }
        out[o++] = src[i++];
    }
    out[o] = '\0';
    return out;
}

static void rx_expand_host_cmd(FwApp *app, const char *clause, char *out, size_t cap)
{
    /* If clause starts with a quote or contains '||', evaluate as a full REXX expression */
    const char *p = clause;
    int in_q = 0, has_concat = 0;
    char q = 0;
    if (*p == '\'' || *p == '"') {
        rx_eval(app, clause, out, cap);
        return;
    }
    for (p = clause; *p; p++) {
        if (in_q) { if (*p == q) in_q = 0; continue; }
        if (*p == '\'' || *p == '"') { in_q = 1; q = *p; continue; }
        if (p[0] == '|' && p[1] == '|') { has_concat = 1; break; }
    }
    if (has_concat) {
        rx_eval(app, clause, out, cap);
        return;
    }
    /* Bare host command: keep quoted strings intact, expand defined bare variable tokens */
    {
        size_t o = 0;
        int skip_next_var = 0;
        int first_tok = 1;
        p = clause;
        while (*p && o + 1 < cap) {
            if (*p == ' ' || *p == '\t') {
                out[o++] = *p++;
                continue;
            }
            if (*p == '"' || *p == '\'') {
                char qc = *p++;
                out[o++] = qc;
                while (*p && *p != qc && o + 1 < cap) out[o++] = *p++;
                if (*p == qc && o + 1 < cap) out[o++] = *p++;
                first_tok = 0;
                skip_next_var = 0;
                continue;
            }
            {
                char tok[96], val[192];
                size_t tl = 0;
                while (*p && !isspace((unsigned char)*p) && tl + 1 < sizeof(tok)) tok[tl++] = *p++;
                tok[tl] = '\0';
                if (!first_tok && !skip_next_var && isalpha((unsigned char)tok[0]) &&
                    fw_arexx_get_var(app, tok, val, sizeof(val))) {
                    size_t vl = strlen(val);
                    if (o + vl + 1 < cap) { memcpy(out + o, val, vl); o += vl; }
                } else {
                    if (o + tl + 1 < cap) { memcpy(out + o, tok, tl); o += tl; }
                }
                skip_next_var = (fw_strcasecmp(tok, "STEM") == 0);
                first_tok = 0;
            }
        }
        out[o] = '\0';
    }
}

/* Split a stripped script into trimmed clauses (newlines & ';' outside quotes),
 * also splitting inline "IF cond THEN action" and "ELSE action" cleanly. */
static int rx_split_clauses(const char *clean, char **clauses, int max_clauses)
{
    int cnt = 0;
    const char *p = clean;
    while (*p && cnt < max_clauses) {
        char buf[512];
        size_t i = 0;
        char q = 0;
        while (*p && (*p == '\n' || *p == '\r' || *p == ';')) p++;
        while (*p && i + 1 < sizeof(buf)) {
            if (q) {
                buf[i++] = *p;
                if (*p == q) {
                    if (p[1] == q) { buf[i++] = *p++; }
                    else q = 0;
                }
                p++;
                continue;
            }
            if (*p == '\'' || *p == '"') { q = *p; buf[i++] = *p++; continue; }
            if (*p == '\n' || *p == '\r' || *p == ';') { p++; break; }
            buf[i++] = *p++;
        }
        buf[i] = '\0';
        trim_inplace(buf);
        if (!buf[0]) continue;
        clauses[cnt++] = fw_strdup(buf);
    }
    return cnt;
}

typedef struct RxInterpState {
    FwApp  *app;
    char  **clauses;
    int     count;
    int     opt_results;
    int     failat;
    int     steps;
    int     ran;
    int     last_rc;
    int     exited;
    int     ctrl_leave;
    int     ctrl_iterate;
    char    last_reply[160];
} RxInterpState;

static int rx_find_matching_end(RxInterpState *st, int start_do)
{
    int depth = 1, i;
    for (i = start_do + 1; i < st->count; i++) {
        const char *cl = st->clauses[i];
        if (fw_strcasecmp(cl, "DO") == 0 ||
            fw_strncasecmp(cl, "DO ", 3) == 0 ||
            fw_strncasecmp(cl, "DO\t", 3) == 0) {
            depth++;
        } else if (fw_strcasecmp(cl, "END") == 0 ||
                   fw_strncasecmp(cl, "END ", 4) == 0) {
            depth--;
            if (depth == 0) return i;
        }
    }
    return st->count;
}

static int rx_is_assign(const char *cl, char *lhs, size_t lcap, const char **rhs_out)
{
    const char *p = cl;
    size_t i = 0;
    if (!isalpha((unsigned char)*p) && *p != '_') return 0;
    while ((isalnum((unsigned char)*p) || *p == '_' || *p == '.') && i + 1 < lcap) {
        lhs[i++] = *p++;
    }
    lhs[i] = '\0';
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '=' && p[1] != '=') {
        *rhs_out = p + 1;
        return 1;
    }
    return 0;
}

static const char *rx_find_kw(const char *cl, const char *kw)
{
    size_t kl = strlen(kw);
    const char *p = cl;
    char q = 0;
    while (*p) {
        if (q) { if (*p == q) q = 0; p++; continue; }
        if (*p == '\'' || *p == '"') { q = *p++; continue; }
        if (fw_strncasecmp(p, kw, kl) == 0) {
            int left_ok = (p == cl || isspace((unsigned char)p[-1]));
            int right_ok = (p[kl] == '\0' || isspace((unsigned char)p[kl]));
            if (left_ok && right_ok) return p;
        }
        p++;
    }
    return NULL;
}

static int rx_exec_range(RxInterpState *st, int from, int to);

static int rx_exec_one(RxInterpState *st, int *idx, int limit)
{
    const char *cl;
    char lhs[64];
    const char *rhs = NULL;

    if (*idx >= limit || st->exited) return 0;
    if (++st->steps > FW_AREXX_MAX_STEPS) {
        fw_strlcpy(st->last_reply, "Execution limit reached", sizeof(st->last_reply));
        st->last_rc = 10;
        st->exited = 1;
        return 10;
    }
    cl = st->clauses[*idx];

    if (fw_strcasecmp(cl, "NOP") == 0) { (*idx)++; return 0; }
    if (fw_strcasecmp(cl, "LEAVE") == 0) { st->ctrl_leave = 1; (*idx)++; return 0; }
    if (fw_strcasecmp(cl, "ITERATE") == 0) { st->ctrl_iterate = 1; (*idx)++; return 0; }
    if (fw_strcasecmp(cl, "END") == 0 || fw_strcasecmp(cl, "ELSE") == 0) { (*idx)++; return 0; }

    if (fw_strncasecmp(cl, "OPTIONS ", 8) == 0 || fw_strncasecmp(cl, "OPTIONS\t", 8) == 0) {
        const char *o = cl + 8;
        while (*o && isspace((unsigned char)*o)) o++;
        if (fw_strncasecmp(o, "RESULTS", 7) == 0) st->opt_results = 1;
        else if (fw_strncasecmp(o, "FAILAT", 6) == 0) st->failat = atoi(o + 6);
        (*idx)++;
        return 0;
    }
    if (fw_strcasecmp(cl, "ADDRESS") == 0 || fw_strncasecmp(cl, "ADDRESS ", 8) == 0) {
        (*idx)++;
        return 0;
    }
    if (fw_strcasecmp(cl, "SAY") == 0 || fw_strncasecmp(cl, "SAY ", 4) == 0 || fw_strncasecmp(cl, "SAY\t", 4) == 0) {
        char val[256] = "";
        if (cl[3]) rx_eval(st->app, cl + 4, val, sizeof(val));
        printf("%s\n", val);
        fw_arexx_log_add(st->app, "SAY", 0, val);
        fw_strlcpy(st->last_reply, val, sizeof(st->last_reply));
        (*idx)++;
        return 0;
    }
    if (fw_strcasecmp(cl, "EXIT") == 0 || fw_strncasecmp(cl, "EXIT ", 5) == 0 || fw_strncasecmp(cl, "EXIT\t", 5) == 0) {
        if (cl[4]) {
            char val[64];
            rx_eval(st->app, cl + 5, val, sizeof(val));
            st->last_rc = atoi(val);
        }
        st->exited = 1;
        (*idx)++;
        return st->last_rc;
    }
    if (fw_strncasecmp(cl, "PARSE ", 6) == 0) {
        const char *p = cl + 6;
        char kw[16], srcname[48], srcval[256], vname[48];
        if (next_tok(&p, kw, sizeof(kw)) && fw_strcasecmp(kw, "VAR") == 0 &&
            next_tok(&p, srcname, sizeof(srcname))) {
            const char *vp;
            fw_arexx_get_var(st->app, srcname, srcval, sizeof(srcval));
            vp = srcval;
            while (next_tok(&p, vname, sizeof(vname))) {
                char peek[48];
                const char *psave = p;
                char word[192];
                while (*vp && isspace((unsigned char)*vp)) vp++;
                if (!next_tok(&psave, peek, sizeof(peek))) {
                    /* Last variable gets remainder */
                    fw_strlcpy(word, vp, sizeof(word));
                    trim_inplace(word);
                    fw_arexx_set_var(st->app, vname, word);
                    break;
                } else {
                    size_t wl = 0;
                    while (*vp && !isspace((unsigned char)*vp) && wl + 1 < sizeof(word)) word[wl++] = *vp++;
                    word[wl] = '\0';
                    fw_arexx_set_var(st->app, vname, word);
                }
            }
        }
        (*idx)++;
        return 0;
    }

    /* IF cond THEN action [ELSE action] */
    if (fw_strncasecmp(cl, "IF ", 3) == 0 || fw_strncasecmp(cl, "IF\t", 3) == 0) {
        const char *thenp = rx_find_kw(cl + 3, "THEN");
        if (thenp) {
            char cond[256], val[64], act[256];
            size_t clen = (size_t)(thenp - (cl + 3));
            int is_true, body_start, body_end, next_i;
            if (clen >= sizeof(cond)) clen = sizeof(cond) - 1;
            memcpy(cond, cl + 3, clen); cond[clen] = '\0';
            trim_inplace(cond);
            rx_eval(st->app, cond, val, sizeof(val));
            is_true = rx_truth(val);

            fw_strlcpy(act, thenp + 4, sizeof(act));
            trim_inplace(act);

            if (act[0] && fw_strcasecmp(act, "DO") != 0) {
                const char *elsep = rx_find_kw(act, "ELSE");
                char then_cl[256], else_cl[256] = "";
                if (elsep) {
                    size_t tl = (size_t)(elsep - act);
                    if (tl >= sizeof(then_cl)) tl = sizeof(then_cl) - 1;
                    memcpy(then_cl, act, tl); then_cl[tl] = '\0';
                    trim_inplace(then_cl);
                    fw_strlcpy(else_cl, elsep + 4, sizeof(else_cl));
                    trim_inplace(else_cl);
                } else {
                    fw_strlcpy(then_cl, act, sizeof(then_cl));
                }
                if (is_true) {
                    char *saved = st->clauses[*idx];
                    int tmp = *idx;
                    st->clauses[*idx] = then_cl;
                    rx_exec_one(st, &tmp, *idx + 1);
                    st->clauses[*idx] = saved;
                } else if (else_cl[0]) {
                    char *saved = st->clauses[*idx];
                    int tmp = *idx;
                    st->clauses[*idx] = else_cl;
                    rx_exec_one(st, &tmp, *idx + 1);
                    st->clauses[*idx] = saved;
                }
                (*idx)++;
                /* Optional next-line ELSE when inline THEN had no ELSE */
                if (!elsep && *idx < limit &&
                    (fw_strcasecmp(st->clauses[*idx], "ELSE") == 0 ||
                     fw_strncasecmp(st->clauses[*idx], "ELSE ", 5) == 0)) {
                    const char *ecl = st->clauses[*idx];
                    if (fw_strcasecmp(ecl, "ELSE") == 0) {
                        int es = *idx + 1;
                        if (es < limit && fw_strcasecmp(st->clauses[es], "DO") == 0) {
                            int ee = rx_find_matching_end(st, es);
                            if (!is_true) rx_exec_range(st, es + 1, ee);
                            *idx = (ee < limit) ? ee + 1 : limit;
                        } else {
                            if (!is_true) { int t = es; rx_exec_one(st, &t, limit); }
                            *idx = es + 1;
                        }
                    } else {
                        char ebody[256];
                        fw_strlcpy(ebody, ecl + 5, sizeof(ebody));
                        trim_inplace(ebody);
                        if (!is_true && ebody[0]) {
                            char *saved = st->clauses[*idx];
                            int t = *idx;
                            st->clauses[*idx] = ebody;
                            rx_exec_one(st, &t, *idx + 1);
                            st->clauses[*idx] = saved;
                        }
                        (*idx)++;
                    }
                }
                return st->last_rc;
            }

            /* Block form: IF cond THEN DO ... END [ELSE ...] */
            if (fw_strcasecmp(act, "DO") == 0) {
                body_start = *idx + 1;
                body_end = rx_find_matching_end(st, *idx);
                next_i = (body_end < limit) ? body_end + 1 : limit;
            } else {
                body_start = *idx + 1;
                if (body_start < limit && fw_strcasecmp(st->clauses[body_start], "DO") == 0) {
                    body_end = rx_find_matching_end(st, body_start);
                    body_start++;
                    next_i = (body_end < limit) ? body_end + 1 : limit;
                } else {
                    body_end = (body_start < limit) ? body_start + 1 : body_start;
                    next_i = body_end;
                }
            }
            if (is_true) rx_exec_range(st, body_start, body_end);
            *idx = next_i;
            if (*idx < limit &&
                (fw_strcasecmp(st->clauses[*idx], "ELSE") == 0 ||
                 fw_strncasecmp(st->clauses[*idx], "ELSE ", 5) == 0)) {
                const char *ecl = st->clauses[*idx];
                if (fw_strcasecmp(ecl, "ELSE") == 0) {
                    int es = *idx + 1;
                    if (es < limit && fw_strcasecmp(st->clauses[es], "DO") == 0) {
                        int ee = rx_find_matching_end(st, es);
                        if (!is_true) rx_exec_range(st, es + 1, ee);
                        *idx = (ee < limit) ? ee + 1 : limit;
                    } else {
                        if (!is_true) { int t = es; rx_exec_one(st, &t, limit); }
                        *idx = es + 1;
                    }
                } else {
                    char ebody[256];
                    fw_strlcpy(ebody, ecl + 5, sizeof(ebody));
                    trim_inplace(ebody);
                    if (!is_true && ebody[0]) {
                        if (fw_strcasecmp(ebody, "DO") == 0) {
                            int ee = rx_find_matching_end(st, *idx);
                            rx_exec_range(st, *idx + 1, ee);
                            *idx = (ee < limit) ? ee + 1 : limit;
                        } else {
                            char *saved = st->clauses[*idx];
                            int t = *idx;
                            st->clauses[*idx] = ebody;
                            rx_exec_one(st, &t, *idx + 1);
                            st->clauses[*idx] = saved;
                            (*idx)++;
                        }
                    } else {
                        if (fw_strcasecmp(ebody, "DO") == 0) {
                            int ee = rx_find_matching_end(st, *idx);
                            *idx = (ee < limit) ? ee + 1 : limit;
                        } else {
                            (*idx)++;
                        }
                    }
                }
            }
            return st->last_rc;
        }
        (*idx)++;
        return 0;
    }

    /* DO ... END */
    if (fw_strcasecmp(cl, "DO") == 0 || fw_strncasecmp(cl, "DO ", 3) == 0 || fw_strncasecmp(cl, "DO\t", 3) == 0) {
        int end_i = rx_find_matching_end(st, *idx);
        int body_s = *idx + 1;
        const char *hdr = cl[2] ? (cl + 3) : "";
        char hdr_buf[256];
        fw_strlcpy(hdr_buf, hdr, sizeof(hdr_buf));
        trim_inplace(hdr_buf);

        if (!hdr_buf[0]) {
            rx_exec_range(st, body_s, end_i);
        } else if (fw_strncasecmp(hdr_buf, "WHILE ", 6) == 0) {
            while (!st->exited) {
                char cv[64];
                rx_eval(st->app, hdr_buf + 6, cv, sizeof(cv));
                if (!rx_truth(cv)) break;
                st->ctrl_iterate = 0;
                rx_exec_range(st, body_s, end_i);
                if (st->ctrl_leave) { st->ctrl_leave = 0; break; }
                if (st->steps > FW_AREXX_MAX_STEPS) break;
            }
        } else if (fw_strncasecmp(hdr_buf, "UNTIL ", 6) == 0) {
            while (!st->exited) {
                char cv[64];
                st->ctrl_iterate = 0;
                rx_exec_range(st, body_s, end_i);
                if (st->ctrl_leave) { st->ctrl_leave = 0; break; }
                rx_eval(st->app, hdr_buf + 6, cv, sizeof(cv));
                if (rx_truth(cv)) break;
                if (st->steps > FW_AREXX_MAX_STEPS) break;
            }
        } else {
            char var[48];
            const char *eq = NULL;
            if (rx_is_assign(hdr_buf, var, sizeof(var), &eq)) {
                const char *top = rx_find_kw(eq, "TO");
                const char *byp = top ? rx_find_kw(top + 2, "BY") : NULL;
                char start_e[64], end_e[64], step_e[64] = "1";
                char vstr[64];
                long cur, last, step = 1;
                if (top) {
                    size_t sl = (size_t)(top - eq);
                    if (sl >= sizeof(start_e)) sl = sizeof(start_e) - 1;
                    memcpy(start_e, eq, sl); start_e[sl] = '\0'; trim_inplace(start_e);
                    if (byp) {
                        size_t el = (size_t)(byp - (top + 2));
                        if (el >= sizeof(end_e)) el = sizeof(end_e) - 1;
                        memcpy(end_e, top + 2, el); end_e[el] = '\0'; trim_inplace(end_e);
                        fw_strlcpy(step_e, byp + 2, sizeof(step_e)); trim_inplace(step_e);
                    } else {
                        fw_strlcpy(end_e, top + 2, sizeof(end_e)); trim_inplace(end_e);
                    }
                    rx_eval(st->app, start_e, vstr, sizeof(vstr)); cur = strtol(vstr, NULL, 10);
                    rx_eval(st->app, end_e, vstr, sizeof(vstr));   last = strtol(vstr, NULL, 10);
                    rx_eval(st->app, step_e, vstr, sizeof(vstr));  step = strtol(vstr, NULL, 10);
                    if (step == 0) step = 1;
                    while (!st->exited && ((step > 0 && cur <= last) || (step < 0 && cur >= last))) {
                        snprintf(vstr, sizeof(vstr), "%ld", cur);
                        fw_arexx_set_var(st->app, var, vstr);
                        st->ctrl_iterate = 0;
                        rx_exec_range(st, body_s, end_i);
                        if (st->ctrl_leave) { st->ctrl_leave = 0; break; }
                        cur += step;
                        if (st->steps > FW_AREXX_MAX_STEPS) break;
                    }
                }
            } else {
                char cv[64];
                long n, k;
                rx_eval(st->app, hdr_buf, cv, sizeof(cv));
                n = strtol(cv, NULL, 10);
                for (k = 0; k < n && !st->exited; k++) {
                    st->ctrl_iterate = 0;
                    rx_exec_range(st, body_s, end_i);
                    if (st->ctrl_leave) { st->ctrl_leave = 0; break; }
                    if (st->steps > FW_AREXX_MAX_STEPS) break;
                }
            }
        }
        *idx = (end_i < limit) ? end_i + 1 : limit;
        return st->last_rc;
    }

    /* Variable assignment: name = expr */
    if (rx_is_assign(cl, lhs, sizeof(lhs), &rhs)) {
        char key[96], val[256];
        rx_resolve_sym(st->app, lhs, key, sizeof(key));
        rx_eval(st->app, rhs, val, sizeof(val));
        fw_arexx_set_var(st->app, key, val);
        (*idx)++;
        return 0;
    }

    /* Host command */
    {
        char expanded[512], rep[192], rcs[16];
        int rc;
        rx_expand_host_cmd(st->app, cl, expanded, sizeof(expanded));
        rc = fw_arexx_exec(st->app, expanded, rep, sizeof(rep));
        fw_arexx_log_add(st->app, expanded, rc, rep);
        snprintf(rcs, sizeof(rcs), "%d", rc);
        fw_arexx_set_var(st->app, "RC", rcs);
        if (st->opt_results && rc == 0) {
            fw_arexx_set_var(st->app, "RESULT", rep);
        }
        st->ran++;
        st->last_rc = rc;
        fw_strlcpy(st->last_reply, rep, sizeof(st->last_reply));
        if (rc >= st->failat) {
            st->exited = 1;
        }
    }
    (*idx)++;
    return st->last_rc;
}

static int rx_exec_range(RxInterpState *st, int from, int to)
{
    int i = from;
    while (i < to && !st->exited && !st->ctrl_leave && !st->ctrl_iterate) {
        rx_exec_one(st, &i, to);
    }
    return st->last_rc;
}

int fw_arexx_run_string(FwApp *app, const char *script_text, char *summary, size_t summary_cap)
{
    char *clean;
    char *clauses[FW_AREXX_MAX_CLAUSES];
    int n, i;
    RxInterpState st;

    if (!app || !script_text) return 20;
    if (g_rx_depth >= FW_AREXX_MAX_DEPTH) {
        if (summary && summary_cap) fw_strlcpy(summary, "ARexx max nesting depth", summary_cap);
        return 10;
    }
    clean = rx_strip_comments(script_text);
    if (!clean) return 10;

    n = rx_split_clauses(clean, clauses, FW_AREXX_MAX_CLAUSES);
    free(clean);

    memset(&st, 0, sizeof(st));
    st.app = app;
    st.clauses = clauses;
    st.count = n;
    st.failat = 10;

    g_rx_depth++;
    rx_exec_range(&st, 0, n);
    g_rx_depth--;

    for (i = 0; i < n; i++) free(clauses[i]);

    if (st.last_rc >= st.failat && st.last_reply[0]) {
        if (summary && summary_cap) snprintf(summary, summary_cap, "Script error RC=%d: %s", st.last_rc, st.last_reply);
    } else if (summary && summary_cap) {
        snprintf(summary, summary_cap, "ARexx ran %d cmd(s), RC=%d", st.ran, st.last_rc);
    }
    return st.last_rc;
}

int fw_arexx_run_script(FwApp *app, const char *path, char *summary, size_t summary_cap)
{
    FILE *fp = fopen(path, "rb");
    long sz;
    char *buf;
    int rc;
    if (!fp) {
        if (summary && summary_cap) snprintf(summary, summary_cap, "Cannot open script %s", path);
        return 10;
    }
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 0 || sz > 256 * 1024) {
        fclose(fp);
        if (summary && summary_cap) snprintf(summary, summary_cap, "Invalid script size: %s", path);
        return 10;
    }
    buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return 10; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf); fclose(fp);
        return 10;
    }
    buf[sz] = '\0';
    fclose(fp);
    rc = fw_arexx_run_string(app, buf, summary, summary_cap);
    free(buf);
    return rc;
}

int fw_arexx_dispatch_file(FwApp *app, const char *path, char *summary, size_t summary_cap)
{
    if (fw_plat_arexx_launch(app, path, 0)) {
        if (summary && summary_cap) snprintf(summary, summary_cap, "Launched via RexxMast: %s", path);
        return 0;
    }
    return fw_arexx_run_script(app, path, summary, summary_cap);
}
