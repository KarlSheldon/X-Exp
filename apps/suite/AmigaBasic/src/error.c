#include "amigabasic.h"
#include <stdio.h>
#include <string.h>

const char *ab_error_message(int code)
{
    switch (code) {
    case AB_ERR_NEXT_NO_FOR:     return "NEXT without FOR";
    case AB_ERR_SYNTAX:          return "Syntax error";
    case AB_ERR_RETURN_NO_GOSUB: return "RETURN without GOSUB";
    case AB_ERR_OUT_OF_DATA:     return "Out of DATA";
    case AB_ERR_ILLEGAL_FUNC:    return "Illegal function call";
    case AB_ERR_OVERFLOW:        return "Overflow";
    case AB_ERR_OUT_OF_MEMORY:   return "Out of memory";
    case AB_ERR_UNDEF_LABEL:     return "Undefined label";
    case AB_ERR_SUBSCRIPT:       return "Subscript out of range";
    case AB_ERR_DUP_DEF:         return "Duplicate definition";
    case AB_ERR_DIV_ZERO:        return "Division by zero";
    case AB_ERR_ILLEGAL_DIRECT:  return "Illegal direct";
    case AB_ERR_TYPE_MISMATCH:   return "Type mismatch";
    case AB_ERR_OUT_OF_STRING:   return "Out of string space";
    case AB_ERR_STR_TOO_LONG:    return "String too long";
    case AB_ERR_CANT_CONT:       return "Can't continue";
    case AB_ERR_UNDEF_FN:        return "Undefined user function";
    case AB_ERR_NO_RESUME:       return "No RESUME";
    case AB_ERR_RESUME_NO_ERR:   return "RESUME without error";
    case AB_ERR_FOR_NO_NEXT:     return "FOR without NEXT";
    case AB_ERR_WHILE_NO_WEND:   return "WHILE without WEND";
    case AB_ERR_WEND_NO_WHILE:   return "WEND without WHILE";
    case AB_ERR_UNDEF_SUB:       return "Undefined subprogram";
    case AB_ERR_SUB_IN_USE:      return "Subprogram already in use";
    case AB_ERR_ARG_COUNT:       return "Argument count mismatch";
    case AB_ERR_FIELD_OVERFLOW:  return "FIELD overflow";
    case AB_ERR_INTERNAL:        return "Internal error";
    case AB_ERR_BAD_FILE_NUM:    return "Bad file number";
    case AB_ERR_FILE_NOT_FOUND:  return "File not found";
    case AB_ERR_BAD_FILE_MODE:   return "Bad file mode";
    case AB_ERR_FILE_OPEN:       return "File already open";
    case AB_ERR_DISK_IO:         return "Device I/O error";
    case AB_ERR_FILE_EXISTS:     return "File already exists";
    case AB_ERR_INPUT_PAST_END:  return "Input past end";
    case AB_ERR_BAD_RECORD_NUM:  return "Bad record number";
    case AB_ERR_BAD_FILE_NAME:   return "Bad file name";
    case AB_ERR_BREAK:           return "Break";
    default:                     return "Unprintable error";
    }
}

void ab_print_len(AbState *st, const char *s, size_t len)
{
    size_t i;
    if (!s || len == 0) return;
    if (st->out_fn) {
        st->out_fn(st->io_ctx, s, len);
    } else {
        (void)fwrite(s, 1, len, stdout);
        fflush(stdout);
    }
    for (i = 0; i < len; ++i) {
        if (s[i] == '\n' || s[i] == '\r') {
            st->col = 0;
            st->row++;
        } else if (s[i] == '\b') {
            if (st->col > 0) st->col--;
        } else {
            st->col++;
        }
    }
}

void ab_print_text(AbState *st, const char *s)
{
    if (s) ab_print_len(st, s, strlen(s));
}

void ab_clear_error(AbState *st)
{
    st->err_trapped = 0;
}

void ab_print_error(AbState *st, int code, int line_idx)
{
    char buf[256];
    const char *msg = ab_error_message(code);
    if (line_idx >= 0 && (size_t)line_idx < st->line_count) {
        uint32_t ln = st->lines[line_idx].lineno;
        if (ln > 0) snprintf(buf, sizeof(buf), "%s in %lu\n", msg, (unsigned long)ln);
        else snprintf(buf, sizeof(buf), "%s in line %d\n", msg, line_idx + 1);
    } else {
        snprintf(buf, sizeof(buf), "%s\n", msg);
    }
    if (!st->suppress_stderr) {
        ab_print_text(st, buf);
    }
}

void ab_raise_error(AbState *st, int code)
{
    if (st->err_trapped) return;
    st->last_err = code;
    st->last_erl = (st->cur_line_idx >= 0 && (size_t)st->cur_line_idx < st->line_count)
                       ? (st->lines[st->cur_line_idx].lineno
                              ? st->lines[st->cur_line_idx].lineno
                              : (uint32_t)(st->cur_line_idx + 1))
                       : 0;
    st->err_trapped = 1;
    snprintf(st->last_err_msg, sizeof(st->last_err_msg), "%s", ab_error_message(code));

    if (!st->direct_mode && st->running && code != AB_ERR_BREAK &&
        st->on_error_target[0] != '\0' && !st->in_error_handler) {
        int target = ab_prog_find_target(st, st->on_error_target);
        if (target >= 0) {
            st->resume_line_idx = st->cur_line_idx;
            st->resume_stmt_off = st->cur_stmt_off;
            st->in_error_handler = 1;
            st->next_line_idx = target;
            st->next_stmt_off = 0;
            st->jump_taken = 1;
            return;
        }
    }

    if (code == AB_ERR_BREAK) {
        st->paused = 1;
        st->running = 0;
        st->resume_line_idx = st->cur_line_idx;
        st->resume_stmt_off = st->cur_stmt_off;
        ab_print_error(st, code, st->cur_line_idx);
        return;
    }

    st->running = 0;
    st->paused = 0;
    st->return_code = 10;
    ab_print_error(st, code, st->cur_line_idx);
}
