#include "rustide.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int is_kw(const char *s) {
    static const char *const kws[] = {
        "as", "async", "await", "break", "const", "continue", "crate", "dyn",
        "else", "enum", "extern", "false", "fn", "for", "if", "impl", "in",
        "let", "loop", "match", "mod", "move", "mut", "pub", "ref", "return",
        "static", "struct", "super", "trait", "true", "type", "unsafe", "use",
        "where", "while", NULL
    };
    for (int i = 0; kws[i]; i++) if (strcmp(s, kws[i]) == 0) return 1;
    return 0;
}

static int is_type_name(const char *s) {
    static const char *const tys[] = {
        "i8", "i16", "i32", "i64", "i128", "isize",
        "u8", "u16", "u32", "u64", "u128", "usize",
        "f32", "f64", "bool", "char", "str",
        "String", "Vec", "HashMap", "Option", "Result",
        "Some", "None", "Ok", "Err", "Box", "Mutex", "AtomicI64", NULL
    };
    for (int i = 0; tys[i]; i++) if (strcmp(s, tys[i]) == 0) return 1;
    return 0;
}

void rs_highlight_line(const char *line, int len, int *block_comment_depth,
                       uint8_t *out_kinds) {
    if (!line || !out_kinds || len <= 0) return;
    int depth = block_comment_depth ? *block_comment_depth : 0;
    int i = 0;
    int expect_def = 0;

    /* Leading attribute line #[...] */
    int lead = 0;
    while (lead < len && (line[lead] == ' ' || line[lead] == '\t')) lead++;
    if (depth == 0 && lead + 1 < len && line[lead] == '#' &&
        (line[lead + 1] == '[' || line[lead + 1] == '!')) {
        for (int k = 0; k < len; k++) out_kinds[k] = RS_TOK_ATTR;
        return;
    }

    while (i < len) {
        if (depth > 0) {
            if (line[i] == '/' && i + 1 < len && line[i + 1] == '*') {
                depth++;
                out_kinds[i] = out_kinds[i + 1] = RS_TOK_COMMENT;
                i += 2; continue;
            }
            if (line[i] == '*' && i + 1 < len && line[i + 1] == '/') {
                depth--;
                out_kinds[i] = out_kinds[i + 1] = RS_TOK_COMMENT;
                i += 2; continue;
            }
            out_kinds[i++] = RS_TOK_COMMENT;
            continue;
        }

        if (line[i] == '/' && i + 1 < len && line[i + 1] == '/') {
            uint8_t kind = (i + 2 < len && (line[i + 2] == '/' || line[i + 2] == '!'))
                           ? RS_TOK_DOC_COMMENT : RS_TOK_COMMENT;
            while (i < len) out_kinds[i++] = kind;
            break;
        }

        if (line[i] == '/' && i + 1 < len && line[i + 1] == '*') {
            depth++;
            out_kinds[i] = out_kinds[i + 1] = RS_TOK_COMMENT;
            i += 2; continue;
        }

        /* Raw string r#"..."# */
        if (line[i] == 'r' && i + 1 < len && (line[i + 1] == '"' || line[i + 1] == '#')) {
            int s = i++;
            int hashes = 0;
            while (i < len && line[i] == '#') { hashes++; i++; }
            if (i < len && line[i] == '"') {
                i++;
                while (i < len) {
                    if (line[i] == '"') {
                        int ok = 1;
                        for (int h = 0; h < hashes; h++) {
                            if (i + 1 + h >= len || line[i + 1 + h] != '#') { ok = 0; break; }
                        }
                        if (ok) { i += 1 + hashes; break; }
                    }
                    i++;
                }
                for (int k = s; k < i && k < len; k++) out_kinds[k] = RS_TOK_STRING;
                continue;
            }
            i = s;
        }

        if (line[i] == '"') {
            out_kinds[i++] = RS_TOK_STRING;
            while (i < len) {
                if (line[i] == '\\' && i + 1 < len) {
                    out_kinds[i] = out_kinds[i + 1] = RS_TOK_STRING;
                    i += 2; continue;
                }
                out_kinds[i] = RS_TOK_STRING;
                if (line[i++] == '"') break;
            }
            continue;
        }

        if (line[i] == '\'') {
            if (i + 1 < len && (isalpha((unsigned char)line[i + 1]) || line[i + 1] == '_') &&
                !(i + 2 < len && line[i + 2] == '\'')) {
                out_kinds[i++] = RS_TOK_LIFETIME;
                while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '_'))
                    out_kinds[i++] = RS_TOK_LIFETIME;
                continue;
            }
            out_kinds[i++] = RS_TOK_STRING;
            while (i < len) {
                if (line[i] == '\\' && i + 1 < len) {
                    out_kinds[i] = out_kinds[i + 1] = RS_TOK_STRING;
                    i += 2; continue;
                }
                out_kinds[i] = RS_TOK_STRING;
                if (line[i++] == '\'') break;
            }
            continue;
        }

        if (isdigit((unsigned char)line[i])) {
            while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '.' || line[i] == '_'))
                out_kinds[i++] = RS_TOK_NUMBER;
            continue;
        }

        if (isalpha((unsigned char)line[i]) || line[i] == '_') {
            int s = i;
            char word[64]; int wi = 0;
            while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '_')) {
                if (wi < 63) word[wi++] = line[i];
                i++;
            }
            word[wi] = '\0';
            uint8_t k = RS_TOK_PLAIN;
            if (i < len && line[i] == '!' && !is_kw(word)) {
                k = RS_TOK_MACRO;
                out_kinds[i++] = RS_TOK_MACRO;
            } else if (expect_def) {
                k = RS_TOK_DEFNAME;
                expect_def = 0;
            } else if (strcmp(word, "self") == 0 || strcmp(word, "Self") == 0) {
                k = RS_TOK_SELF;
            } else if (is_kw(word)) {
                k = RS_TOK_KEYWORD;
                if (strcmp(word, "fn") == 0 || strcmp(word, "struct") == 0 ||
                    strcmp(word, "enum") == 0 || strcmp(word, "trait") == 0) expect_def = 1;
            } else if (is_type_name(word) || (wi > 0 && isupper((unsigned char)word[0]))) {
                k = RS_TOK_TYPE;
            }
            int end = (k == RS_TOK_MACRO) ? i - 1 : i;
            for (int j = s; j < end; j++) out_kinds[j] = k;
            continue;
        }

        if (strchr("+-*/%=<>!&|^?:;.,", line[i])) {
            out_kinds[i++] = RS_TOK_OPERATOR;
            continue;
        }

        out_kinds[i++] = RS_TOK_PLAIN;
    }

    if (block_comment_depth) *block_comment_depth = depth;
}

uint32_t rs_tok_color(const rs_color_theme_t *th, uint8_t kind) {
    if (!th) return 0xFFFFFFFFU;
    switch ((rs_hl_tok_t)kind) {
        case RS_TOK_KEYWORD:     return th->tok_kw;
        case RS_TOK_TYPE:        return th->tok_type;
        case RS_TOK_MACRO:       return th->tok_macro;
        case RS_TOK_LIFETIME:    return th->tok_life;
        case RS_TOK_ATTR:        return th->tok_attr;
        case RS_TOK_STRING:      return th->tok_str;
        case RS_TOK_COMMENT:     return th->tok_comment;
        case RS_TOK_DOC_COMMENT: return th->tok_doc;
        case RS_TOK_NUMBER:      return th->tok_num;
        case RS_TOK_DEFNAME:     return th->tok_def;
        case RS_TOK_OPERATOR:    return th->tok_op;
        case RS_TOK_SELF:        return th->tok_self;
        default:                 return th->fg;
    }
}

int rs_parse_error_line(const char *output, char *out_file, size_t file_cap) {
    if (!output) return 0;
    const char *arrow = strstr(output, "--> ");
    if (arrow) {
        arrow += 4;
        const char *c1 = strchr(arrow, ':');
        if (c1) {
            if (out_file && file_cap > 0) {
                size_t fl = (size_t)(c1 - arrow);
                if (fl >= file_cap) fl = file_cap - 1;
                memcpy(out_file, arrow, fl);
                out_file[fl] = '\0';
            }
            int ln = atoi(c1 + 1);
            if (ln > 0) return ln;
        }
    }
    const char *rs = strstr(output, ".rs:");
    if (rs) {
        const char *start = rs;
        while (start > output && start[-1] != ' ' && start[-1] != '\n' && start[-1] != '`') start--;
        if (out_file && file_cap > 0) {
            size_t fl = (size_t)((rs + 3) - start);
            if (fl >= file_cap) fl = file_cap - 1;
            memcpy(out_file, start, fl);
            out_file[fl] = '\0';
        }
        int ln = atoi(rs + 4);
        if (ln > 0) return ln;
    }
    return 0;
}
