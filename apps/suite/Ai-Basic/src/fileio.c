#include "abasic.h"
#include "gfx.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int valid_fnum(AbState *st, int fnum)
{
    if (fnum < 1 || fnum > ABASIC_MAX_FILES) {
        ab_raise_error(st, ERR_BAD_FILE_NUM);
        return 0;
    }
    return 1;
}

AbFile *ab_file_get(AbState *st, int fnum)
{
    if (!valid_fnum(st, fnum)) return NULL;
    return &st->files[fnum - 1];
}

int ab_file_close(AbState *st, int fnum)
{
    AbFile *f;
    AbVar *v;
    if (!valid_fnum(st, fnum)) return -1;
    f = &st->files[fnum - 1];
    if (f->mode == AB_FMODE_CLOSED) return 0;

    /* Detach any FIELD strings bound to this file */
    for (v = st->vars; v; v = v->next) {
        if (!v->is_array && v->type == AB_TYPE_STR && v->scalar.s.is_field &&
            v->scalar.s.field_file == (uint8_t)fnum) {
            v->scalar.s.is_field = 0;
            v->scalar.s.hdr.data = (char *)malloc(1);
            if (v->scalar.s.hdr.data) v->scalar.s.hdr.data[0] = '\0';
            v->scalar.s.hdr.len = 0;
            v->scalar.s.cap = v->scalar.s.hdr.data ? 1 : 0;
        }
    }
    if (f->mode == AB_FMODE_WINDOW && st->gfx && f->win_id > 0) {
        gfx_close_window(st->gfx, f->win_id);
    }
    if (f->fp) fclose(f->fp);
    free(f->path);
    free(f->field_buf);
    memset(f, 0, sizeof(*f));
    if (st->cmd_file == fnum) st->cmd_file = 0;
    return 0;
}

void ab_files_close_all(AbState *st)
{
    int i;
    for (i = 1; i <= ABASIC_MAX_FILES; ++i) {
        ab_file_close(st, i);
    }
}

int ab_file_open(AbState *st, int fnum, const char *mode, const char *path,
                 int32_t reclen)
{
    AbFile *f;
    char resolved[512];
    char m = 0;
    const char *fmode = "r";
    if (!valid_fnum(st, fnum)) return -1;
    f = &st->files[fnum - 1];
    if (f->mode != AB_FMODE_CLOSED) {
        ab_raise_error(st, ERR_FILE_OPEN);
        return -1;
    }
    if (!path || !*path) {
        ab_raise_error(st, ERR_BAD_FILE_NAME);
        return -1;
    }
    if (mode && *mode) m = (char)toupper((unsigned char)mode[0]);
    else {
        ab_raise_error(st, ERR_BAD_FILE_MODE);
        return -1;
    }
    ab_prog_resolve_path(st, path, resolved, sizeof(resolved), 0);

    if (m == 'I') { f->mode = AB_FMODE_INPUT; fmode = "rb"; }
    else if (m == 'O') { f->mode = AB_FMODE_OUTPUT; fmode = "wb"; }
    else if (m == 'A') { f->mode = AB_FMODE_APPEND; fmode = "ab"; }
    else if (m == 'R') {
        f->mode = AB_FMODE_RANDOM;
        if (reclen <= 0) reclen = 128;
        if (reclen > 32767) {
            f->mode = AB_FMODE_CLOSED;
            ab_raise_error(st, ERR_FIELD_OVERFLOW);
            return -1;
        }
        f->reclen = reclen;
        f->rec_num = 1;
        f->field_buf = (uint8_t *)malloc((size_t)reclen);
        if (!f->field_buf) {
            f->mode = AB_FMODE_CLOSED;
            ab_raise_error(st, ERR_OUT_OF_MEMORY);
            return -1;
        }
        memset(f->field_buf, ' ', (size_t)reclen);
        f->fp = fopen(resolved, "r+b");
        if (!f->fp) f->fp = fopen(resolved, "w+b");
        if (!f->fp) {
            free(f->field_buf);
            memset(f, 0, sizeof(*f));
            ab_raise_error(st, ERR_DISK_IO);
            return -1;
        }
        f->path = ab_strdup(resolved);
        return 0;
    } else {
        ab_raise_error(st, ERR_BAD_FILE_MODE);
        return -1;
    }

    f->fp = fopen(resolved, fmode);
    if (!f->fp) {
        int err = (m == 'I') ? ERR_FILE_NOT_FOUND : ERR_DISK_IO;
        memset(f, 0, sizeof(*f));
        ab_raise_error(st, err);
        return -1;
    }
    f->path = ab_strdup(resolved);
    f->seq_pos = 0;
    if (m == 'A') {
        fseek(f->fp, 0, SEEK_END);
        f->seq_pos = (int32_t)ftell(f->fp);
    }
    return 0;
}

int ab_file_write_str(AbState *st, int fnum, const char *s, size_t len)
{
    AbFile *f = ab_file_get(st, fnum);
    if (!f || f->mode == AB_FMODE_CLOSED) {
        ab_raise_error(st, ERR_BAD_FILE_NUM);
        return -1;
    }
    if (f->mode == AB_FMODE_WINDOW) {
        int prev = st->gfx->active_win;
        st->gfx->active_win = f->win_id;
        gfx_print_str(st->gfx, s, len);
        st->gfx->active_win = prev;
        st->has_graphics_output = 1;
        return 0;
    }
    if (f->mode != AB_FMODE_OUTPUT && f->mode != AB_FMODE_APPEND) {
        ab_raise_error(st, ERR_BAD_FILE_MODE);
        return -1;
    }
    if (fwrite(s, 1, len, f->fp) != len) {
        ab_raise_error(st, ERR_DISK_IO);
        return -1;
    }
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
        ab_raise_error(st, f && f->mode != AB_FMODE_CLOSED ? ERR_BAD_FILE_MODE : ERR_BAD_FILE_NUM);
        return -1;
    }
    ch = fgetc(f->fp);
    if (ch == EOF) {
        ab_raise_error(st, ERR_EOF);
        return -1;
    }
    while (ch != EOF && ch != '\n' && ch != '\r') {
        if (len + 1 < cap) buf[len++] = (char)ch;
        f->seq_pos++;
        ch = fgetc(f->fp);
    }
    if (ch == '\r') {
        int next = fgetc(f->fp);
        f->seq_pos++;
        if (next == '\n') f->seq_pos++;
        else if (next != EOF) ungetc(next, f->fp);
    } else if (ch == '\n') {
        f->seq_pos++;
    }
    buf[len] = '\0';
    return (int)len;
}

int ab_file_read_token(AbState *st, int fnum, char *buf, size_t cap)
{
    AbFile *f = ab_file_get(st, fnum);
    size_t len = 0;
    int ch;
    if (!f || f->mode != AB_FMODE_INPUT) {
        ab_raise_error(st, f && f->mode != AB_FMODE_CLOSED ? ERR_BAD_FILE_MODE : ERR_BAD_FILE_NUM);
        return -1;
    }
    do {
        ch = fgetc(f->fp);
        if (ch != EOF) f->seq_pos++;
    } while (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n');

    if (ch == EOF) {
        ab_raise_error(st, ERR_EOF);
        return -1;
    }
    if (ch == '"') {
        while ((ch = fgetc(f->fp)) != EOF) {
            f->seq_pos++;
            if (ch == '"') break;
            if (len + 1 < cap) buf[len++] = (char)ch;
        }
        /* consume trailing comma/whitespace */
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
            int next = fgetc(f->fp);
            if (next == '\n') f->seq_pos++;
            else if (next != EOF) ungetc(next, f->fp);
        }
    }
    buf[len] = '\0';
    return (int)len;
}

int ab_file_rget(AbState *st, int fnum, int32_t rec_num)
{
    AbFile *f = ab_file_get(st, fnum);
    long offset;
    size_t got;
    if (!f || f->mode != AB_FMODE_RANDOM) {
        ab_raise_error(st, ERR_BAD_FILE_MODE);
        return -1;
    }
    if (rec_num <= 0) rec_num = f->rec_num;
    if (rec_num <= 0) { ab_raise_error(st, ERR_BAD_RECORD); return -1; }
    offset = (long)(rec_num - 1) * (long)f->reclen;
    fseek(f->fp, offset, SEEK_SET);
    memset(f->field_buf, ' ', (size_t)f->reclen);
    got = fread(f->field_buf, 1, (size_t)f->reclen, f->fp);
    (void)got;
    f->rec_num = rec_num + 1;
    return 0;
}

int ab_file_rput(AbState *st, int fnum, int32_t rec_num)
{
    AbFile *f = ab_file_get(st, fnum);
    long offset;
    if (!f || f->mode != AB_FMODE_RANDOM) {
        ab_raise_error(st, ERR_BAD_FILE_MODE);
        return -1;
    }
    if (rec_num <= 0) rec_num = f->rec_num;
    if (rec_num <= 0) { ab_raise_error(st, ERR_BAD_RECORD); return -1; }
    offset = (long)(rec_num - 1) * (long)f->reclen;
    if (fseek(f->fp, offset, SEEK_SET) != 0) {
        ab_raise_error(st, ERR_DISK_IO);
        return -1;
    }
    if (fwrite(f->field_buf, 1, (size_t)f->reclen, f->fp) != (size_t)f->reclen) {
        ab_raise_error(st, ERR_DISK_IO);
        return -1;
    }
    fflush(f->fp);
    f->rec_num = rec_num + 1;
    return 0;
}

int ab_file_eof(AbState *st, int fnum)
{
    AbFile *f = ab_file_get(st, fnum);
    int ch;
    if (!f || f->mode == AB_FMODE_CLOSED || !f->fp) {
        ab_raise_error(st, ERR_BAD_FILE_NUM);
        return -1;
    }
    if (f->mode == AB_FMODE_RANDOM) {
        int32_t lof = ab_file_lof(st, fnum);
        return (f->rec_num > lof) ? -1 : 0;
    }
    ch = fgetc(f->fp);
    if (ch == EOF) return -1;
    ungetc(ch, f->fp);
    return 0;
}

int32_t ab_file_loc(AbState *st, int fnum)
{
    AbFile *f = ab_file_get(st, fnum);
    if (!f || f->mode == AB_FMODE_CLOSED) {
        ab_raise_error(st, ERR_BAD_FILE_NUM);
        return 0;
    }
    if (f->mode == AB_FMODE_RANDOM) return f->rec_num > 1 ? f->rec_num - 1 : 0;
    return f->seq_pos;
}

int32_t ab_file_lof(AbState *st, int fnum)
{
    AbFile *f = ab_file_get(st, fnum);
    long cur, end;
    if (!f || f->mode == AB_FMODE_CLOSED || !f->fp) {
        ab_raise_error(st, ERR_BAD_FILE_NUM);
        return 0;
    }
    cur = ftell(f->fp);
    fseek(f->fp, 0, SEEK_END);
    end = ftell(f->fp);
    fseek(f->fp, cur, SEEK_SET);
    if (f->mode == AB_FMODE_RANDOM && f->reclen > 0) {
        return (int32_t)(end / f->reclen);
    }
    return (int32_t)end;
}

/* BSAVE/BLOAD 12-byte header: 'ABAS' + big-endian addr + big-endian length */
int ab_file_bsave(AbState *st, const char *path, uintptr_t addr, uint32_t length)
{
    char resolved[512];
    FILE *fp;
    uint8_t hdr[12];
    const uint8_t *src = (const uint8_t *)addr;
    ab_prog_resolve_path(st, path, resolved, sizeof(resolved), 0);
    fp = fopen(resolved, "wb");
    if (!fp) { ab_raise_error(st, ERR_DISK_IO); return -1; }
    hdr[0] = 'A'; hdr[1] = 'B'; hdr[2] = 'A'; hdr[3] = 'S';
    ab_be_encode_i32((int32_t)(uint32_t)addr, hdr + 4);
    ab_be_encode_i32((int32_t)length, hdr + 8);
    if (fwrite(hdr, 1, 12, fp) != 12 ||
        (length > 0 && fwrite(src, 1, length, fp) != length)) {
        fclose(fp);
        ab_raise_error(st, ERR_DISK_IO);
        return -1;
    }
    fclose(fp);
    return 0;
}

int ab_file_bload(AbState *st, const char *path, uintptr_t addr)
{
    char resolved[512];
    FILE *fp;
    uint8_t hdr[12];
    uint32_t saved_addr, len;
    uint8_t *dst;
    ab_prog_resolve_path(st, path, resolved, sizeof(resolved), 0);
    fp = fopen(resolved, "rb");
    if (!fp) { ab_raise_error(st, ERR_FILE_NOT_FOUND); return -1; }
    if (fread(hdr, 1, 12, fp) != 12 ||
        memcmp(hdr, "ABAS", 4) != 0) {
        fclose(fp);
        ab_raise_error(st, ERR_BAD_BLOAD);
        return -1;
    }
    saved_addr = (uint32_t)ab_be_decode_i32(hdr + 4);
    len = (uint32_t)ab_be_decode_i32(hdr + 8);
    dst = (uint8_t *)(addr ? addr : (uintptr_t)saved_addr);
    if (!dst) {
        fclose(fp);
        ab_raise_error(st, ERR_BAD_BLOAD);
        return -1;
    }
    if (len > 0 && fread(dst, 1, len, fp) != len) {
        fclose(fp);
        ab_raise_error(st, ERR_DISK_IO);
        return -1;
    }
    fclose(fp);
    return 0;
}

int ab_file_scratch(AbState *st, const char *path)
{
    char resolved[512];
    int i;
    ab_prog_resolve_path(st, path, resolved, sizeof(resolved), 0);
    for (i = 0; i < ABASIC_MAX_FILES; ++i) {
        if (st->files[i].mode != AB_FMODE_CLOSED && st->files[i].path &&
            ab_str_icmp(st->files[i].path, resolved) == 0) {
            ab_raise_error(st, ERR_FILE_OPEN);
            return -1;
        }
    }
    if (remove(resolved) != 0) {
        ab_raise_error(st, ERR_FILE_NOT_FOUND);
        return -1;
    }
    return 0;
}

int ab_file_rename(AbState *st, const char *old_name, const char *new_name)
{
    /* Errata R-175: do NOT auto-append .bas for RENAME */
    char old_res[512], new_res[512];
    ab_prog_resolve_path(st, old_name, old_res, sizeof(old_res), 0);
    ab_prog_resolve_path(st, new_name, new_res, sizeof(new_res), 0);
    if (rename(old_res, new_res) != 0) {
        ab_raise_error(st, ERR_FILE_NOT_FOUND);
        return -1;
    }
    return 0;
}

static void dir_print_cb(void *ctx, const char *name, int is_dir, uint32_t size)
{
    AbState *st = (AbState *)ctx;
    char buf[256];
    if (is_dir) {
        snprintf(buf, sizeof(buf), "  %-30s (dir)\n", name);
    } else {
        snprintf(buf, sizeof(buf), "  %-30s %8lu\n", name, (unsigned long)size);
    }
    ab_print_text(st, buf);
}

int ab_file_dir(AbState *st, const char *spec)
{
    const char *dir = (spec && *spec) ? spec : (st->orig_dir[0] ? st->orig_dir : ".");
    char hdr[560];
    snprintf(hdr, sizeof(hdr), "Directory of %s\n", dir);
    ab_print_text(st, hdr);
    if (ab_sys_list_dir(dir, dir_print_cb, st) < 0) {
        ab_raise_error(st, ERR_FILE_NOT_FOUND);
        return -1;
    }
    return 0;
}

int ab_file_chdir(AbState *st, const char *dir)
{
    /* Errata R-142: updates active directory for LOAD/SAVE/OPEN/etc. */
    if (!dir || !*dir) {
        ab_raise_error(st, ERR_BAD_FILE_NAME);
        return -1;
    }
    if (ab_sys_chdir(dir) < 0) {
        ab_raise_error(st, ERR_FILE_NOT_FOUND);
        return -1;
    }
    snprintf(st->current_dir, sizeof(st->current_dir), "%s", dir);
    return 0;
}
