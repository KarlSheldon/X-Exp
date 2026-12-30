#include "amigabasic.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int valid_f(AbState *st, int fn)
{
    if (fn < 1 || fn > AB_MAX_FILES) { ab_raise_error(st, AB_ERR_BAD_FILE_NUM); return 0; }
    return 1;
}

AbFile *ab_file_get(AbState *st, int fn)
{
    if (!valid_f(st, fn)) return NULL;
    return &st->files[fn - 1];
}

static void detach_fields(AbVar *list, int fnum)
{
    for (; list; list = list->next) {
        if (!list->is_array && list->type == AB_TYPE_STR &&
            list->scalar.s.is_field && list->scalar.s.field_file == (uint8_t)fnum) {
            list->scalar.s.is_field = 0;
            list->scalar.s.data = (char *)malloc(1);
            if (list->scalar.s.data) list->scalar.s.data[0] = '\0';
            list->scalar.s.len = 0;
            list->scalar.s.cap = list->scalar.s.data ? 1 : 0;
        }
    }
}

int ab_file_close(AbState *st, int fnum)
{
    AbFile *f;
    int i;
    if (!valid_f(st, fnum)) return -1;
    f = &st->files[fnum - 1];
    if (f->mode == AB_FMODE_CLOSED) return 0;
    detach_fields(st->globals, fnum);
    for (i = 0; i < st->call_sp; ++i) detach_fields(st->call_stack[i].locals, fnum);
    if (f->fp) fclose(f->fp);
    free(f->path);
    free(f->field_buf);
    memset(f, 0, sizeof(*f));
    return 0;
}

void ab_files_close_all(AbState *st)
{
    int i;
    for (i = 1; i <= AB_MAX_FILES; ++i) ab_file_close(st, i);
}

int ab_file_open(AbState *st, int fnum, const char *mode, const char *path, int32_t reclen)
{
    AbFile *f;
    char res[512];
    char m;
    if (!valid_f(st, fnum)) return -1;
    f = &st->files[fnum - 1];
    if (f->mode != AB_FMODE_CLOSED) { ab_raise_error(st, AB_ERR_FILE_OPEN); return -1; }
    if (!path || !*path) { ab_raise_error(st, AB_ERR_BAD_FILE_NAME); return -1; }
    m = mode && *mode ? (char)toupper((unsigned char)mode[0]) : 0;
    ab_resolve_path(st, path, res, sizeof(res), 0);

    if (m == 'R') {
        f->mode = AB_FMODE_RANDOM;
        f->reclen = reclen > 0 ? reclen : 128;
        if (f->reclen > 32767) { f->mode = AB_FMODE_CLOSED; ab_raise_error(st, AB_ERR_FIELD_OVERFLOW); return -1; }
        f->rec_num = 1;
        f->field_buf = (uint8_t *)malloc((size_t)f->reclen);
        if (!f->field_buf) { f->mode = AB_FMODE_CLOSED; ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }
        memset(f->field_buf, ' ', (size_t)f->reclen);
        f->fp = fopen(res, "r+b");
        if (!f->fp) f->fp = fopen(res, "w+b");
        if (!f->fp) { free(f->field_buf); memset(f, 0, sizeof(*f)); ab_raise_error(st, AB_ERR_DISK_IO); return -1; }
        f->path = ab_strdup(res);
        return 0;
    }
    const char *fm = (m == 'I') ? "rb" : (m == 'O' ? "wb" : (m == 'A' ? "ab" : NULL));
    if (!fm) { ab_raise_error(st, AB_ERR_BAD_FILE_MODE); return -1; }
    f->mode = (m == 'I') ? AB_FMODE_INPUT : (m == 'O' ? AB_FMODE_OUTPUT : AB_FMODE_APPEND);
    f->fp = fopen(res, fm);
    if (!f->fp) {
        int e = (m == 'I') ? AB_ERR_FILE_NOT_FOUND : AB_ERR_DISK_IO;
        memset(f, 0, sizeof(*f));
        ab_raise_error(st, e);
        return -1;
    }
    f->path = ab_strdup(res);
    f->seq_pos = 0;
    if (m == 'A') { fseek(f->fp, 0, SEEK_END); f->seq_pos = (int32_t)ftell(f->fp); }
    return 0;
}

int ab_file_write(AbState *st, int fnum, const char *s, size_t len)
{
    AbFile *f = ab_file_get(st, fnum);
    if (!f || (f->mode != AB_FMODE_OUTPUT && f->mode != AB_FMODE_APPEND)) {
        ab_raise_error(st, f && f->mode != AB_FMODE_CLOSED ? AB_ERR_BAD_FILE_MODE : AB_ERR_BAD_FILE_NUM);
        return -1;
    }
    if (fwrite(s, 1, len, f->fp) != len) { ab_raise_error(st, AB_ERR_DISK_IO); return -1; }
    fflush(f->fp);
    f->seq_pos += (int32_t)len;
    return 0;
}

int ab_file_read_line(AbState *st, int fnum, char *buf, size_t cap)
{
    AbFile *f = ab_file_get(st, fnum);
    size_t len = 0;
    int ch;
    if (!f || f->mode != AB_FMODE_INPUT) {
        ab_raise_error(st, f && f->mode != AB_FMODE_CLOSED ? AB_ERR_BAD_FILE_MODE : AB_ERR_BAD_FILE_NUM);
        return -1;
    }
    ch = fgetc(f->fp);
    if (ch == EOF) { ab_raise_error(st, AB_ERR_INPUT_PAST_END); return -1; }
    while (ch != EOF && ch != '\n' && ch != '\r') {
        if (len + 1 < cap) buf[len++] = (char)ch;
        f->seq_pos++;
        ch = fgetc(f->fp);
    }
    if (ch == '\r') {
        int nx = fgetc(f->fp);
        f->seq_pos++;
        if (nx == '\n') f->seq_pos++;
        else if (nx != EOF) ungetc(nx, f->fp);
    } else if (ch == '\n') f->seq_pos++;
    buf[len] = '\0';
    return (int)len;
}

int ab_file_read_token(AbState *st, int fnum, char *buf, size_t cap)
{
    AbFile *f = ab_file_get(st, fnum);
    size_t len = 0;
    int ch;
    if (!f || f->mode != AB_FMODE_INPUT) {
        ab_raise_error(st, f && f->mode != AB_FMODE_CLOSED ? AB_ERR_BAD_FILE_MODE : AB_ERR_BAD_FILE_NUM);
        return -1;
    }
    do { ch = fgetc(f->fp); if (ch != EOF) f->seq_pos++; }
    while (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n');
    if (ch == EOF) { ab_raise_error(st, AB_ERR_INPUT_PAST_END); return -1; }
    if (ch == '"') {
        while ((ch = fgetc(f->fp)) != EOF) {
            f->seq_pos++;
            if (ch == '"') break;
            if (len + 1 < cap) buf[len++] = (char)ch;
        }
        while ((ch = fgetc(f->fp)) == ' ' || ch == '\t') f->seq_pos++;
        if (ch == ',') f->seq_pos++;
        else if (ch != EOF && ch != '\n' && ch != '\r') ungetc(ch, f->fp);
        else if (ch != EOF) f->seq_pos++;
    } else {
        while (ch != EOF && ch != ',' && ch != '\n' && ch != '\r') {
            if (len + 1 < cap) buf[len++] = (char)ch;
            ch = fgetc(f->fp);
            if (ch != EOF) f->seq_pos++;
        }
        while (len > 0 && (buf[len - 1] == ' ' || buf[len - 1] == '\t')) len--;
        if (ch == '\r') {
            int nx = fgetc(f->fp);
            if (nx == '\n') f->seq_pos++;
            else if (nx != EOF) ungetc(nx, f->fp);
        }
    }
    buf[len] = '\0';
    return (int)len;
}

int ab_file_read_chars(AbState *st, int fnum, int count, char *buf)
{
    AbFile *f = ab_file_get(st, fnum);
    size_t n;
    if (!f || f->mode != AB_FMODE_INPUT) { ab_raise_error(st, AB_ERR_BAD_FILE_MODE); return -1; }
    if (count < 0) { ab_raise_error(st, AB_ERR_ILLEGAL_FUNC); return -1; }
    n = fread(buf, 1, (size_t)count, f->fp);
    buf[n] = '\0';
    f->seq_pos += (int32_t)n;
    return (int)n;
}

int ab_file_get_rec(AbState *st, int fnum, int32_t rec)
{
    AbFile *f = ab_file_get(st, fnum);
    if (!f || f->mode != AB_FMODE_RANDOM) { ab_raise_error(st, AB_ERR_BAD_FILE_MODE); return -1; }
    if (rec <= 0) rec = f->rec_num;
    if (rec <= 0) { ab_raise_error(st, AB_ERR_BAD_RECORD_NUM); return -1; }
    fseek(f->fp, (long)(rec - 1) * (long)f->reclen, SEEK_SET);
    memset(f->field_buf, ' ', (size_t)f->reclen);
    { size_t nr = fread(f->field_buf, 1, (size_t)f->reclen, f->fp); (void)nr; }
    f->rec_num = rec + 1;
    return 0;
}

int ab_file_put_rec(AbState *st, int fnum, int32_t rec)
{
    AbFile *f = ab_file_get(st, fnum);
    if (!f || f->mode != AB_FMODE_RANDOM) { ab_raise_error(st, AB_ERR_BAD_FILE_MODE); return -1; }
    if (rec <= 0) rec = f->rec_num;
    if (rec <= 0) { ab_raise_error(st, AB_ERR_BAD_RECORD_NUM); return -1; }
    if (fseek(f->fp, (long)(rec - 1) * (long)f->reclen, SEEK_SET) != 0 ||
        fwrite(f->field_buf, 1, (size_t)f->reclen, f->fp) != (size_t)f->reclen) {
        ab_raise_error(st, AB_ERR_DISK_IO);
        return -1;
    }
    fflush(f->fp);
    f->rec_num = rec + 1;
    return 0;
}

int ab_file_eof(AbState *st, int fnum)
{
    AbFile *f = ab_file_get(st, fnum);
    int ch;
    if (!f || f->mode == AB_FMODE_CLOSED || !f->fp) { ab_raise_error(st, AB_ERR_BAD_FILE_NUM); return -1; }
    if (f->mode == AB_FMODE_RANDOM) return (f->rec_num > ab_file_lof(st, fnum)) ? -1 : 0;
    ch = fgetc(f->fp);
    if (ch == EOF) return -1;
    ungetc(ch, f->fp);
    return 0;
}

int32_t ab_file_loc(AbState *st, int fnum)
{
    AbFile *f = ab_file_get(st, fnum);
    if (!f || f->mode == AB_FMODE_CLOSED) { ab_raise_error(st, AB_ERR_BAD_FILE_NUM); return 0; }
    return (f->mode == AB_FMODE_RANDOM) ? (f->rec_num > 1 ? f->rec_num - 1 : 0) : f->seq_pos;
}

int32_t ab_file_lof(AbState *st, int fnum)
{
    AbFile *f = ab_file_get(st, fnum);
    long cur, end;
    if (!f || f->mode == AB_FMODE_CLOSED || !f->fp) { ab_raise_error(st, AB_ERR_BAD_FILE_NUM); return 0; }
    cur = ftell(f->fp);
    fseek(f->fp, 0, SEEK_END);
    end = ftell(f->fp);
    fseek(f->fp, cur, SEEK_SET);
    return (f->mode == AB_FMODE_RANDOM && f->reclen > 0) ? (int32_t)(end / f->reclen) : (int32_t)end;
}

int ab_file_kill(AbState *st, const char *path)
{
    char res[512];
    int i;
    ab_resolve_path(st, path, res, sizeof(res), 0);
    for (i = 0; i < AB_MAX_FILES; ++i) {
        if (st->files[i].mode != AB_FMODE_CLOSED && st->files[i].path &&
            ab_str_icmp(st->files[i].path, res) == 0) {
            ab_raise_error(st, AB_ERR_FILE_OPEN);
            return -1;
        }
    }
    if (remove(res) != 0) { ab_raise_error(st, AB_ERR_FILE_NOT_FOUND); return -1; }
    return 0;
}

int ab_file_name(AbState *st, const char *oldn, const char *newn)
{
    char ro[512], rn[512];
    ab_resolve_path(st, oldn, ro, sizeof(ro), 0);
    ab_resolve_path(st, newn, rn, sizeof(rn), 0);
    if (rename(ro, rn) != 0) { ab_raise_error(st, AB_ERR_FILE_NOT_FOUND); return -1; }
    return 0;
}

static void files_cb(void *ctx, const char *name, int is_dir, uint32_t size)
{
    AbState *st = (AbState *)ctx;
    char buf[160];
    if (is_dir) snprintf(buf, sizeof(buf), "  %-30s (dir)\n", name);
    else snprintf(buf, sizeof(buf), "  %-30s %8lu\n", name, (unsigned long)size);
    ab_print_text(st, buf);
}

int ab_file_files(AbState *st, const char *spec)
{
    const char *dir = (spec && *spec) ? spec : (st->current_dir[0] ? st->current_dir : ".");
    char hdr[560];
    snprintf(hdr, sizeof(hdr), "Files in %s\n", dir);
    ab_print_text(st, hdr);
    if (ab_sys_list_dir(dir, files_cb, st) < 0) {
        ab_raise_error(st, AB_ERR_FILE_NOT_FOUND);
        return -1;
    }
    return 0;
}

int ab_file_chdir(AbState *st, const char *dir)
{
    if (!dir || !*dir) { ab_raise_error(st, AB_ERR_BAD_FILE_NAME); return -1; }
    if (ab_sys_chdir(dir) < 0) { ab_raise_error(st, AB_ERR_FILE_NOT_FOUND); return -1; }
    snprintf(st->current_dir, sizeof(st->current_dir), "%.511s", dir);
    return 0;
}
