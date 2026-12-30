#include "abasic.h"
#include <stdio.h>
#include <string.h>

const char *ab_error_message(int code)
{
    switch (code) {
    case ERR_UNDEFINED:       return "Undefined error";
    case ERR_SYNTAX:          return "Syntax error";
    case ERR_RETURN_NO_GOSUB: return "RETURN without GOSUB";
    case ERR_OUT_OF_DATA:     return "Out of data";
    case ERR_ILLEGAL_FUNC:    return "Illegal function call";
    case ERR_OVERFLOW:        return "Number too large";
    case ERR_OUT_OF_MEMORY:   return "Out of work space";
    case ERR_UNDEF_LINE:      return "Undefined line number";
    case ERR_SUBSCRIPT:       return "Subscript out of range";
    case ERR_DUP_ARRAY:       return "Array was defined more than once";
    case ERR_DIV_ZERO:        return "Divide by zero";
    case ERR_ILLEGAL_DIRECT:  return "Statement illegal in direct mode";
    case ERR_TYPE_MISMATCH:   return "Type mismatch";
    case ERR_STRING_TOO_LONG: return "String too long";
    case ERR_CONT_ONLY_BREAK: return "CONT works only in Break mode";
    case ERR_UNDEF_FUNC:      return "Undefined function";
    case ERR_RESUME_NO_TRAP:  return "RESUME outside error trap";
    case ERR_OPERAND_MISSING: return "Operand missing";
    case ERR_LINE_TOO_LONG:   return "Program line too long";
    case ERR_FIELD_OVERFLOW:  return "Field overflow";
    case ERR_BAD_FILE_NUM:    return "Invalid file number";
    case ERR_FILE_NOT_FOUND:  return "File not found";
    case ERR_BAD_FILE_MODE:   return "Invalid file mode";
    case ERR_FILE_OPEN:       return "You cannot OPEN or SCRATCH a file already open";
    case ERR_DISK_IO:         return "Disk input/output error";
    case ERR_FILE_EXISTS:     return "File exists";
    case ERR_EOF:             return "End of file";
    case ERR_BAD_RECORD:      return "Invalid record number";
    case ERR_BAD_FILE_NAME:   return "Invalid file name";
    case ERR_BAD_CHAR_FILE:   return "Invalid character in program file";
    case ERR_NO_LINE_NUM:     return "Statement with no line number";
    case ERR_BREAK:           return "-Break-";
    case ERR_PROG_TOO_LARGE:  return "Program too large";
    case ERR_BAD_LINE_NUM:    return "Invalid line number";
    case ERR_VAR_REQUIRED:    return "Variable required";
    case ERR_EXPR_COMPLEX:    return "Expression too complex";
    case ERR_INT_OVERFLOW:    return "Number too large for an integer";
    case ERR_REDO_FROM_START: return "Input data is not valid; restart input from first item";
    case ERR_STOP:            return "Stop";
    case ERR_GOSUB_DEEP:      return "Subroutine calls nested too deep";
    case ERR_BAD_BLOAD:       return "Invalid BLOAD file";
    case ERR_CMD_NOT_ALLOWED: return "Command not allowed";
    case ERR_LINE_NUM_REQ:    return "Line number required";
    case ERR_FOR_NO_NEXT:     return "FOR without NEXT or WHILE without WEND";
    case ERR_NEXT_NO_FOR:     return "NEXT without FOR or WEND without WHILE";
    case ERR_COMMA_REQ:       return "Comma required";
    case ERR_PAREN_REQ:       return "Parenthesis required";
    case ERR_BAD_OPT_BASE:    return "OPTION BASE must be 0 or 1";
    case ERR_TOO_MANY_ARGS:   return "Too many arguments";
    case ERR_DUP_FUNC:        return "Function defined more than once";
    case ERR_JUMP_INTO_LOOP:  return "Jump into loop attempted";
    case ERR_DUP_LINE_NUM:    return "Duplicate line number";
    case ERR_SYSTEM_ERROR:    return "System error";
    case ERR_PROG_WONT_RUN:   return "Program will not run";
    case ERR_TOO_MANY_FOR:    return "Too many FOR loops";
    default:                  return "Undefined error";
    }
}

void ab_print_len(AbState *st, const char *s, size_t len)
{
    size_t i;
    if (!s || len == 0) {
        return;
    }
    if (st->cmd_file >= 1 && st->cmd_file <= ABASIC_MAX_FILES) {
        AbFile *f = &st->files[st->cmd_file - 1];
        if (f->mode != AB_FMODE_CLOSED) {
            ab_file_write_str(st, st->cmd_file, s, len);
            return;
        }
    }
    if (st->out_fn) {
        st->out_fn(st->io_ctx, s, len);
    } else {
        (void)fwrite(s, 1, len, stdout);
        fflush(stdout);
    }
    for (i = 0; i < len; ++i) {
        if (s[i] == '\n' || s[i] == '\r') {
            st->col = 0;
        } else if (s[i] == '\b') {
            if (st->col > 0) st->col--;
        } else {
            st->col++;
        }
    }
}

void ab_print_text(AbState *st, const char *s)
{
    if (s) {
        ab_print_len(st, s, strlen(s));
    }
}

void ab_clear_error(AbState *st)
{
    st->active_err_code = -1;
    st->err_trapped = 0;
}

void ab_print_error(AbState *st, int code, uint32_t lineno)
{
    char buf[256];
    const char *msg = ab_error_message(code);
    if (code == ERR_BREAK || code == ERR_STOP) {
        if (lineno > 0) {
            snprintf(buf, sizeof(buf), "\n%s in %lu\n",
                     msg, (unsigned long)lineno);
        } else {
            snprintf(buf, sizeof(buf), "\n%s\n", msg);
        }
    } else if (lineno > 0) {
        snprintf(buf, sizeof(buf), "?%s in %lu\n",
                 msg, (unsigned long)lineno);
    } else {
        snprintf(buf, sizeof(buf), "?%s\n", msg);
    }
    if (!st->suppress_stderr) {
        ab_print_text(st, buf);
    }
}

void ab_raise_error(AbState *st, int code)
{
    uint32_t lineno = 0;
    if (st->err_trapped) {
        return; /* keep first error in statement */
    }
    if (!st->direct_mode && st->cur_line_idx >= 0 &&
        (size_t)st->cur_line_idx < st->line_count) {
        lineno = st->lines[st->cur_line_idx].lineno;
    }
    st->last_err = code;
    st->last_erl = lineno;
    st->active_err_code = code;
    st->err_trapped = 1;
    snprintf(st->last_err_msg, sizeof(st->last_err_msg), "%s",
             ab_error_message(code));

    /* Check ON ERROR trap if executing a program and not already inside handler */
    if (!st->direct_mode && st->running && code != ERR_BREAK &&
        code != ERR_STOP && st->on_error_line != 0 && !st->in_error_handler) {
        int target = ab_prog_find_line(st, st->on_error_line);
        if (target >= 0) {
            st->resume_line_idx = st->cur_line_idx;
            st->resume_stmt_off = st->cur_stmt_off;
            if (st->on_error_is_gosub) {
                if (st->gosub_sp < ABASIC_MAX_GOSUB) {
                    st->gosub_stack[st->gosub_sp].line_idx = st->cur_line_idx;
                    st->gosub_stack[st->gosub_sp].stmt_off = st->next_stmt_off;
                    st->gosub_stack[st->gosub_sp].is_error_handler = 1;
                    st->gosub_sp++;
                }
            }
            st->in_error_handler = 1;
            st->next_line_idx = target;
            st->next_stmt_off = 0;
            st->jump_taken = 1;
            return;
        }
    }

    if (code == ERR_BREAK || code == ERR_STOP) {
        st->paused = 1;
        st->running = 0;
        st->resume_line_idx = st->cur_line_idx;
        st->resume_stmt_off = (code == ERR_STOP) ? st->next_stmt_off
                                                 : st->cur_stmt_off;
        ab_print_error(st, code, lineno);
        return;
    }

    st->running = 0;
    st->paused = 0;
    st->return_code = 10;
    ab_print_error(st, code, lineno);
}
