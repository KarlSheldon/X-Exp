#include "rs_common.h"
#include <ctype.h>

typedef struct cg_var {
    char name[64];
    rs_type_t ty;
    int depth;
} cg_var_t;

typedef struct cg_state {
    FILE     *out;
    rs_ctx_t *ctx;
    cg_var_t  vars[RS_MAX_SYMS];
    int       nvars;
    int       depth;
    int       tmp_id;
    int       indent;
    char      cur_owner[64];
    rs_type_t cur_ret;
} cg_state_t;

static void emit_ind(cg_state_t *G) {
    for (int i = 0; i < G->indent; i++) fputs("    ", G->out);
}

static void emit_c_str(FILE *out, const char *s) {
    fputc('"', out);
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"' || *p == '\\') { fputc('\\', out); fputc(*p, out); }
        else if (*p == '\n') fputs("\\n", out);
        else if (*p == '\r') fputs("\\r", out);
        else if (*p == '\t') fputs("\\t", out);
        else fputc(*p, out);
    }
    fputc('"', out);
}

static void var_add(cg_state_t *G, const char *name, rs_type_t ty) {
    if (!name || !*name || strcmp(name, "_") == 0 || G->nvars >= RS_MAX_SYMS) return;
    cg_var_t *v = &G->vars[G->nvars++];
    snprintf(v->name, sizeof(v->name), "%s", name);
    v->ty = ty; v->depth = G->depth;
}

static cg_var_t *var_find(cg_state_t *G, const char *name) {
    for (int i = G->nvars - 1; i >= 0; i--)
        if (strcmp(G->vars[i].name, name) == 0) return &G->vars[i];
    return NULL;
}

static void var_pop(cg_state_t *G) {
    while (G->nvars > 0 && G->vars[G->nvars - 1].depth == G->depth) G->nvars--;
    if (G->depth > 0) G->depth--;
}

static void c_type_str(const rs_type_t *t, char *out, size_t cap) {
    if (!t) { snprintf(out, cap, "int64_t"); return; }
    switch (t->kind) {
        case TY_UNIT:   snprintf(out, cap, "void"); break;
        case TY_I64:    snprintf(out, cap, "int64_t"); break;
        case TY_U64:    snprintf(out, cap, "uint64_t"); break;
        case TY_F64:    snprintf(out, cap, "double"); break;
        case TY_BOOL:   snprintf(out, cap, "int"); break;
        case TY_CHAR:   snprintf(out, cap, "uint32_t"); break;
        case TY_STR:    snprintf(out, cap, "const char*"); break;
        case TY_STRING: snprintf(out, cap, "RsString"); break;
        case TY_VEC:    snprintf(out, cap, "RsVec"); break;
        case TY_MAP:    snprintf(out, cap, "RsHashMap"); break;
        case TY_OPTION:
            if (strstr(t->name, "str") || strstr(t->name, "String")) snprintf(out, cap, "RsOptStr");
            else if (strstr(t->name, "f64") || strstr(t->name, "f32")) snprintf(out, cap, "RsOptF64");
            else snprintf(out, cap, "RsOptI64");
            break;
        case TY_RESULT:
            if (strstr(t->name, "str") || strstr(t->name, "String")) snprintf(out, cap, "RsResStr");
            else if (strstr(t->name, "f64") || strstr(t->name, "f32")) snprintf(out, cap, "RsResF64");
            else snprintf(out, cap, "RsResI64");
            break;
        case TY_STRUCT:
        case TY_ENUM:
        case TY_REF:
        case TY_MUT_REF:
            if (t->name[0]) {
                const char *nm = t->name;
                while (*nm == '&') nm++;
                if (strncmp(nm, "mut ", 4) == 0) nm += 4;
                if (strcmp(nm, "str") == 0) { snprintf(out, cap, "const char*"); return; }
                snprintf(out, cap, "RsUser_%s", nm);
            } else {
                snprintf(out, cap, "int64_t");
            }
            break;
        default:
            snprintf(out, cap, "int64_t");
            break;
    }
}

static rs_type_t infer_cg_type(cg_state_t *G, const rs_node_t *n) {
    rs_type_t t; memset(&t, 0, sizeof(t)); t.kind = TY_I64;
    if (!n) return t;
    if (n->kind == RN_INT)   { t.kind = TY_I64; return t; }
    if (n->kind == RN_FLOAT) { t.kind = TY_F64; return t; }
    if (n->kind == RN_STR)   { t.kind = TY_STR; return t; }
    if (n->kind == RN_CHAR)  { t.kind = TY_CHAR; return t; }
    if (n->kind == RN_BOOL)  { t.kind = TY_BOOL; return t; }
    if (n->kind == RN_UNIT)  { t.kind = TY_UNIT; return t; }
    if (n->kind == RN_IDENT) {
        cg_var_t *v = var_find(G, n->name);
        if (v) return v->ty;
        if (n->ty.kind != TY_UNKNOWN) return n->ty;
        return t;
    }
    if (n->kind == RN_STRUCT_LIT) return rs_parse_type_name(n->name);
    if (n->kind == RN_ARRAY_LIT) { t.kind = TY_VEC; return t; }
    if (n->kind == RN_MACRO) {
        if (strcmp(n->name, "format") == 0) { t.kind = TY_STRING; return t; }
        if (strcmp(n->name, "vec") == 0) { t.kind = TY_VEC; return t; }
        if (strcmp(n->name, "matches") == 0) { t.kind = TY_BOOL; return t; }
        t.kind = TY_UNIT; return t;
    }
    if (n->kind == RN_UNOP && (strcmp(n->op, "&") == 0 || strcmp(n->op, "&mut") == 0)) {
        return infer_cg_type(G, n->a);
    }
    if (n->kind == RN_PATH) {
        if (strcmp(n->name, "None") == 0) { t.kind = TY_OPTION; strcpy(t.name, "Option<i64>"); return t; }
        /* Enum unit variant */
        char tmp[128]; snprintf(tmp, sizeof(tmp), "%s", n->name);
        char *cc = strstr(tmp, "::");
        if (cc) {
            *cc = '\0';
            if (rs_find_enum(G->ctx, tmp)) { t.kind = TY_ENUM; snprintf(t.name, 64, "%s", tmp); return t; }
        }
    }
    if (n->kind == RN_CALL && n->a) {
        if (n->a->kind == RN_PATH) {
            const char *nm = n->a->name;
            if (strcmp(nm, "String::from") == 0 || strcmp(nm, "String::new") == 0 ||
                strcmp(nm, "arexx::send") == 0 || strcmp(nm, "arexx::exec") == 0 || strcmp(nm, "arexx::ports") == 0 ||
                strcmp(nm, "amiga::clip_read") == 0 || strcmp(nm, "amiga::sys_info") == 0 ||
                strcmp(nm, "amiga_sys::cpu_info") == 0 || strcmp(nm, "amiga_sys::mem_summary") == 0 ||
                strcmp(nm, "amiga_sys::dt_probe") == 0 || strcmp(nm, "amiga_sys::net_info") == 0 ||
                strcmp(nm, "amiga_sys::printer_status") == 0 || strcmp(nm, "amiga_sys::downloads_dir") == 0 ||
                strcmp(nm, "amiga_sys::clip_read") == 0 || strcmp(nm, "amiga_gfx::gpu_info") == 0 ||
                strcmp(nm, "sha2::sha256") == 0 || strcmp(nm, "chrono::now") == 0 ||
                strcmp(nm, "clap::opt") == 0 || strcmp(nm, "serde_json::escape") == 0 ||
                strcmp(nm, "serde_json::kv_str") == 0 || strcmp(nm, "serde_json::kv_i64") == 0) {
                t.kind = TY_STRING; return t;
            }
            if (strcmp(nm, "Vec::new") == 0) { t.kind = TY_VEC; return t; }
            if (strcmp(nm, "HashMap::new") == 0) { t.kind = TY_MAP; return t; }
            if (strcmp(nm, "rand::f64") == 0 || strcmp(nm, "amiga_sound::note_freq") == 0) { t.kind = TY_F64; return t; }
            if (strcmp(nm, "rand::u64") == 0 || strcmp(nm, "crc32::hash") == 0 ||
                strcmp(nm, "amiga_sys::cpu_cycles") == 0 || strcmp(nm, "amiga_sys::sysbase") == 0 ||
                strcmp(nm, "amiga_sys::open_library") == 0 ||
                strcmp(nm, "amiga_gfx::spr_collisions") == 0 || strcmp(nm, "amiga_gfx::bob_collisions") == 0 ||
                strcmp(nm, "flate2::adler32") == 0 || strcmp(nm, "flate2::crc32") == 0) { t.kind = TY_U64; return t; }
            if (strcmp(nm, "serde_json::is_valid") == 0 || strcmp(nm, "regex::is_match") == 0 ||
                strcmp(nm, "clap::has_flag") == 0 || strcmp(nm, "amiga::clip_write") == 0 ||
                strcmp(nm, "amiga_sys::clip_write") == 0 || strcmp(nm, "amiga_gfx::scr_is_front") == 0 ||
                strcmp(nm, "amiga_sound::midi_online") == 0) { t.kind = TY_BOOL; return t; }
            if (strcmp(nm, "serde_json::get_str") == 0 || strcmp(nm, "regex::find") == 0) {
                t.kind = TY_OPTION; strcpy(t.name, "Option<String>"); return t;
            }
            if (strcmp(nm, "serde_json::get_i64") == 0) { t.kind = TY_OPTION; strcpy(t.name, "Option<i64>"); return t; }
            if (strcmp(nm, "std::fs::read_to_string") == 0) { t.kind = TY_RESULT; strcpy(t.name, "Result<String>"); return t; }
            if (strcmp(nm, "std::fs::write") == 0) { t.kind = TY_RESULT; strcpy(t.name, "Result<i64>"); return t; }
            if (strcmp(nm, "std::fs::exists") == 0) { t.kind = TY_BOOL; return t; }
            if (strcmp(nm, "std::env::arg") == 0 || strcmp(nm, "std::env::current_dir") == 0) { t.kind = TY_STRING; return t; }
            if (strcmp(nm, "std::env::var") == 0) { t.kind = TY_OPTION; strcpy(t.name, "Option<String>"); return t; }
            if (strcmp(nm, "std::time::now_ms") == 0) { t.kind = TY_U64; return t; }
            if (strcmp(nm, "chrono::timestamp") == 0) { t.kind = TY_I64; return t; }
            if (strcmp(nm, "Some") == 0) { t.kind = TY_OPTION; return t; }
            if (strcmp(nm, "Ok") == 0 || strcmp(nm, "Err") == 0) { t.kind = TY_RESULT; return t; }
            rs_fn_sig_t *fs = rs_find_func(G->ctx, nm);
            if (fs) return fs->ret_ty;
            char tmp[128]; snprintf(tmp, sizeof(tmp), "%s", nm);
            char *cc = strstr(tmp, "::");
            if (cc) {
                *cc = '\0';
                if (rs_find_enum(G->ctx, tmp)) { t.kind = TY_ENUM; snprintf(t.name, 64, "%s", tmp); return t; }
            }
        } else if (n->a->kind == RN_IDENT) {
            if (strcmp(n->a->name, "Some") == 0) { t.kind = TY_OPTION; return t; }
            if (strcmp(n->a->name, "Ok") == 0 || strcmp(n->a->name, "Err") == 0) { t.kind = TY_RESULT; return t; }
            rs_fn_sig_t *fs = rs_find_func(G->ctx, n->a->name);
            if (fs) return fs->ret_ty;
        }
    }
    if (n->kind == RN_METHOD) {
        if (strcmp(n->name, "len") == 0 || strcmp(n->name, "sum") == 0) { t.kind = TY_I64; return t; }
        if (strcmp(n->name, "is_empty") == 0 || strcmp(n->name, "contains") == 0 ||
            strcmp(n->name, "contains_key") == 0 || strcmp(n->name, "starts_with") == 0 ||
            strcmp(n->name, "ends_with") == 0 || strcmp(n->name, "is_some") == 0 ||
            strcmp(n->name, "is_none") == 0 || strcmp(n->name, "is_ok") == 0 || strcmp(n->name, "is_err") == 0) {
            t.kind = TY_BOOL; return t;
        }
        if (strcmp(n->name, "to_string") == 0 || strcmp(n->name, "trim") == 0 ||
            strcmp(n->name, "to_uppercase") == 0 || strcmp(n->name, "to_lowercase") == 0 ||
            strcmp(n->name, "replace") == 0 || strcmp(n->name, "as_str") == 0 ||
            strcmp(n->name, "join") == 0 || strcmp(n->name, "repeat") == 0) {
            t.kind = TY_STRING; return t;
        }
        if (strcmp(n->name, "clone") == 0) return infer_cg_type(G, n->a);
        if (strcmp(n->name, "parse") == 0) { t.kind = TY_RESULT; strcpy(t.name, "Result<i64>"); return t; }
        rs_type_t rt = infer_cg_type(G, n->a);
        if (rt.name[0]) {
            char q[128]; snprintf(q, sizeof(q), "%s::%s", rt.name, n->name);
            rs_fn_sig_t *fs = rs_find_func(G->ctx, q);
            if (fs) return fs->ret_ty;
        }
    }
    if (n->kind == RN_BINOP) {
        if (strcmp(n->op, "==") == 0 || strcmp(n->op, "!=") == 0 ||
            strcmp(n->op, "<") == 0 || strcmp(n->op, "<=") == 0 ||
            strcmp(n->op, ">") == 0 || strcmp(n->op, ">=") == 0 ||
            strcmp(n->op, "&&") == 0 || strcmp(n->op, "||") == 0) {
            t.kind = TY_BOOL; return t;
        }
        rs_type_t lt = infer_cg_type(G, n->a);
        if (lt.kind == TY_F64) return lt;
        return lt;
    }
    if (n->kind == RN_CAST) return n->ty;
    if (n->kind == RN_FIELD && n->a) {
        rs_type_t rt = infer_cg_type(G, n->a);
        rs_struct_info_t *si = rs_find_struct(G->ctx, rt.name);
        if (si) {
            for (int i = 0; i < si->nfields; i++)
                if (strcmp(si->fields[i].name, n->name) == 0) return si->fields[i].ty;
        }
    }
    if (n->ty.kind != TY_UNKNOWN) return n->ty;
    return t;
}

static void emit_expr(cg_state_t *G, const rs_node_t *n);
static void emit_stmt(cg_state_t *G, const rs_node_t *n, int as_return);

static void emit_fmt_arg(cg_state_t *G, const rs_node_t *arg) {
    rs_type_t t = infer_cg_type(G, arg);
    switch (t.kind) {
        case TY_STRING: fputs("rs_arg_S(", G->out); emit_expr(G, arg); fputs(")", G->out); break;
        case TY_STR:    fputs("rs_arg_s(", G->out); emit_expr(G, arg); fputs(")", G->out); break;
        case TY_F64:    fputs("rs_arg_f(", G->out); emit_expr(G, arg); fputs(")", G->out); break;
        case TY_BOOL:   fputs("rs_arg_b(", G->out); emit_expr(G, arg); fputs(")", G->out); break;
        case TY_CHAR:   fputs("rs_arg_c(", G->out); emit_expr(G, arg); fputs(")", G->out); break;
        case TY_U64:    fputs("rs_arg_u(", G->out); emit_expr(G, arg); fputs(")", G->out); break;
        case TY_VEC:    fputs("({ RsVec _tv = ", G->out); emit_expr(G, arg); fputs("; rs_arg_v(&_tv); })", G->out); break;
        default:        fputs("rs_arg_i((int64_t)(", G->out); emit_expr(G, arg); fputs("))", G->out); break;
    }
}

static void emit_as_cstr(cg_state_t *G, const rs_node_t *arg) {
    rs_type_t t = infer_cg_type(G, arg);
    if (t.kind == TY_STRING) { fputs("(", G->out); emit_expr(G, arg); fputs(").data", G->out); }
    else emit_expr(G, arg);
}

static void emit_macro(cg_state_t *G, const rs_node_t *m) {
    if (strcmp(m->name, "println") == 0 || strcmp(m->name, "print") == 0 ||
        strcmp(m->name, "eprintln") == 0 || strcmp(m->name, "eprint") == 0 ||
        strcmp(m->name, "format") == 0) {
        const char *fn = "rs_println";
        if (strcmp(m->name, "print") == 0) fn = "rs_print";
        else if (strcmp(m->name, "eprintln") == 0) fn = "rs_eprintln";
        else if (strcmp(m->name, "eprint") == 0) fn = "rs_eprint";
        else if (strcmp(m->name, "format") == 0) fn = "rs_format";
        if (m->nkids == 0) {
            fprintf(G->out, "%s(\"\", 0, NULL)", fn);
            return;
        }
        fprintf(G->out, "%s(", fn);
        emit_expr(G, m->kids[0]);
        fprintf(G->out, ", %d, ", m->nkids - 1);
        if (m->nkids == 1) {
            fputs("NULL)", G->out);
        } else {
            fputs("(const RsFmtArg[]){", G->out);
            for (int i = 1; i < m->nkids; i++) {
                if (i > 1) fputs(", ", G->out);
                emit_fmt_arg(G, m->kids[i]);
            }
            fputs("})", G->out);
        }
        return;
    }
    if (strcmp(m->name, "vec") == 0) {
        fputs("({ RsVec _v = rs_vec_new(); ", G->out);
        for (int i = 0; i < m->nkids; i++) {
            rs_type_t et = infer_cg_type(G, m->kids[i]);
            if (et.kind == TY_STR) { fputs("rs_vec_push_str(&_v, ", G->out); emit_expr(G, m->kids[i]); fputs("); ", G->out); }
            else if (et.kind == TY_STRING) { fputs("rs_vec_push_str(&_v, (", G->out); emit_expr(G, m->kids[i]); fputs(").data); ", G->out); }
            else if (et.kind == TY_F64) { fputs("rs_vec_push_f64(&_v, ", G->out); emit_expr(G, m->kids[i]); fputs("); ", G->out); }
            else { fputs("rs_vec_push_i64(&_v, (int64_t)(", G->out); emit_expr(G, m->kids[i]); fputs(")); ", G->out); }
        }
        fputs("_v; })", G->out);
        return;
    }
    if (strcmp(m->name, "assert") == 0 && m->nkids >= 1) {
        fputs("RS_ASSERT(", G->out); emit_expr(G, m->kids[0]); fputs(")", G->out); return;
    }
    if ((strcmp(m->name, "assert_eq") == 0 || strcmp(m->name, "assert_ne") == 0) && m->nkids >= 2) {
        int eq = (strcmp(m->name, "assert_eq") == 0);
        rs_type_t lt = infer_cg_type(G, m->kids[0]);
        if (lt.kind == TY_STR || lt.kind == TY_STRING) {
            fprintf(G->out, "%s(", eq ? "RS_ASSERT_EQ_S" : "RS_ASSERT_NE_S");
            emit_as_cstr(G, m->kids[0]); fputs(", ", G->out); emit_as_cstr(G, m->kids[1]); fputs(")", G->out);
        } else if (lt.kind == TY_F64 && eq) {
            fputs("RS_ASSERT_EQ_F(", G->out); emit_expr(G, m->kids[0]); fputs(", ", G->out); emit_expr(G, m->kids[1]); fputs(")", G->out);
        } else {
            fprintf(G->out, "%s(", eq ? "RS_ASSERT_EQ_I" : "RS_ASSERT_NE_I");
            emit_expr(G, m->kids[0]); fputs(", ", G->out); emit_expr(G, m->kids[1]); fputs(")", G->out);
        }
        return;
    }
    if (strcmp(m->name, "panic") == 0 || strcmp(m->name, "todo") == 0) {
        fputs("rs_panic(__FILE__, __LINE__, ", G->out);
        if (m->nkids >= 1) emit_expr(G, m->kids[0]);
        else emit_c_str(G->out, strcmp(m->name, "todo") == 0 ? "not yet implemented" : "explicit panic");
        fputs(")", G->out); return;
    }
    if (strcmp(m->name, "dbg") == 0 && m->nkids >= 1) {
        rs_type_t t = infer_cg_type(G, m->kids[0]);
        fputs("({ ", G->out);
        char ct[64]; c_type_str(&t, ct, sizeof(ct));
        fprintf(G->out, "%s _d = ", ct); emit_expr(G, m->kids[0]);
        fputs("; rs_eprintln(\"[dbg] {}\", 1, (const RsFmtArg[]){ ", G->out);
        if (t.kind == TY_STRING) fputs("rs_arg_S(_d)", G->out);
        else if (t.kind == TY_STR) fputs("rs_arg_s(_d)", G->out);
        else if (t.kind == TY_F64) fputs("rs_arg_f(_d)", G->out);
        else if (t.kind == TY_BOOL) fputs("rs_arg_b(_d)", G->out);
        else fputs("rs_arg_i((int64_t)_d)", G->out);
        fputs(" }); _d; })", G->out);
        return;
    }
    if (strcmp(m->name, "cfg") == 0) { fputs("1", G->out); return; }
    if (strcmp(m->name, "env") == 0 && m->nkids >= 1) { fputs("\"amix64\"", G->out); return; }
    fputs("0", G->out);
}

static void emit_path_fn(cg_state_t *G, const char *p) {
    char tmp[128];
    int j = 0;
    for (int i = 0; p[i] && j < 126; i++) {
        if (p[i] == ':' && p[i + 1] == ':') { tmp[j++] = '_'; i++; }
        else if (p[i] == ':') tmp[j++] = '_';
        else tmp[j++] = p[i];
    }
    tmp[j] = '\0';
    fprintf(G->out, "rs_fn_%s", tmp);
}

static void emit_call(cg_state_t *G, const rs_node_t *n) {
    if (!n->a) { fputs("0", G->out); return; }
    if (n->a->kind == RN_PATH) {
        const char *nm = n->a->name;
        if (strcmp(nm, "String::new") == 0) { fputs("rs_string_new()", G->out); return; }
        if (strcmp(nm, "String::from") == 0 && n->nkids >= 1) {
            fputs("rs_string_from(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "Vec::new") == 0) { fputs("rs_vec_new()", G->out); return; }
        if (strcmp(nm, "HashMap::new") == 0) { fputs("rs_map_new()", G->out); return; }
        if (strcmp(nm, "Some") == 0 && n->nkids >= 1) {
            rs_type_t et = infer_cg_type(G, n->kids[0]);
            if (et.kind == TY_STR || et.kind == TY_STRING) { fputs("rs_opt_str_some(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); }
            else if (et.kind == TY_F64) { fputs("rs_opt_f64_some(", G->out); emit_expr(G, n->kids[0]); fputs(")", G->out); }
            else { fputs("rs_opt_i64_some((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); }
            return;
        }
        if (strcmp(nm, "Ok") == 0 && n->nkids >= 1) {
            rs_type_t et = infer_cg_type(G, n->kids[0]);
            if (et.kind == TY_STR || et.kind == TY_STRING) { fputs("rs_res_str_ok(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); }
            else { fputs("rs_res_i64_ok((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); }
            return;
        }
        if (strcmp(nm, "Err") == 0 && n->nkids >= 1) {
            fputs("rs_res_i64_err(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return;
        }
        /* Bundled crates */
        if (strcmp(nm, "arexx::send") == 0 && n->nkids >= 2) {
            fputs("rs_arexx_send(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", ", G->out); emit_as_cstr(G, n->kids[1]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "arexx::exec") == 0 && n->nkids >= 1) {
            fputs("rs_arexx_exec(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "arexx::ports") == 0) { fputs("rs_arexx_ports()", G->out); return; }
        if (strcmp(nm, "amiga::clip_read") == 0) { fputs("rs_amiga_clip_read()", G->out); return; }
        if (strcmp(nm, "amiga::clip_write") == 0 && n->nkids >= 1) {
            fputs("rs_amiga_clip_write(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "amiga::sys_info") == 0) { fputs("rs_amiga_sys_info()", G->out); return; }
        /* Bundled Crate: amiga_sys */
        if (strcmp(nm, "amiga_sys::cpu_info") == 0) { fputs("rs_amiga_sys_cpu_info()", G->out); return; }
        if (strcmp(nm, "amiga_sys::cpu_profile") == 0) { fputs("rs_amiga_sys_cpu_profile()", G->out); return; }
        if (strcmp(nm, "amiga_sys::cpu_cycles") == 0) { fputs("rs_amiga_sys_cpu_cycles()", G->out); return; }
        if (strcmp(nm, "amiga_sys::mem_free") == 0) { fputs("rs_amiga_sys_mem_free()", G->out); return; }
        if (strcmp(nm, "amiga_sys::mem_fast") == 0) { fputs("rs_amiga_sys_mem_fast()", G->out); return; }
        if (strcmp(nm, "amiga_sys::hmem_free_mib") == 0) { fputs("rs_amiga_sys_hmem_free_mib()", G->out); return; }
        if (strcmp(nm, "amiga_sys::mem_summary") == 0) { fputs("rs_amiga_sys_mem_summary()", G->out); return; }
        if (strcmp(nm, "amiga_sys::task_count") == 0) { fputs("rs_amiga_sys_task_count()", G->out); return; }
        if (strcmp(nm, "amiga_sys::sysbase") == 0) { fputs("rs_amiga_sys_sysbase()", G->out); return; }
        if (strcmp(nm, "amiga_sys::open_library") == 0 && n->nkids >= 2) {
            fputs("rs_amiga_sys_open_library(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_sys::close_library") == 0 && n->nkids >= 1) {
            fputs("rs_amiga_sys_close_library((uint64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_sys::dt_probe") == 0 && n->nkids >= 1) {
            fputs("rs_amiga_sys_dt_probe(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "amiga_sys::usb_count") == 0) { fputs("rs_amiga_sys_usb_count()", G->out); return; }
        if (strcmp(nm, "amiga_sys::net_info") == 0) { fputs("rs_amiga_sys_net_info()", G->out); return; }
        if (strcmp(nm, "amiga_sys::printer_status") == 0) { fputs("rs_amiga_sys_printer_status()", G->out); return; }
        if (strcmp(nm, "amiga_sys::downloads_dir") == 0) { fputs("rs_amiga_sys_downloads_dir()", G->out); return; }
        if (strcmp(nm, "amiga_sys::clip_read") == 0) { fputs("rs_amiga_sys_clip_read()", G->out); return; }
        if (strcmp(nm, "amiga_sys::clip_write") == 0 && n->nkids >= 1) {
            fputs("rs_amiga_sys_clip_write(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "amiga_sys::clip_clear") == 0) { fputs("rs_amiga_sys_clip_clear()", G->out); return; }
        if (strcmp(nm, "amiga_sys::wb_open_file") == 0 && n->nkids >= 1) {
            fputs("rs_amiga_sys_wb_open_file(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "amiga_sys::wb_open_drawer") == 0 && n->nkids >= 1) {
            fputs("rs_amiga_sys_wb_open_drawer(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "amiga_sys::print_file") == 0 && n->nkids >= 1) {
            fputs("rs_amiga_sys_print_file(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return;
        }
        /* Bundled Crate: amiga_gfx */
        if (strcmp(nm, "amiga_gfx::rgb") == 0 && n->nkids >= 3) {
            fputs("rs_amiga_gfx_rgb((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_gfx::argb") == 0 && n->nkids >= 4) {
            fputs("rs_amiga_gfx_argb((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_gfx::win_open") == 0 && n->nkids >= 3) {
            fputs("rs_amiga_gfx_win_open(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_gfx::win_close") == 0 && n->nkids >= 1) { fputs("rs_amiga_gfx_win_close((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::win_set_title") == 0 && n->nkids >= 2) { fputs("rs_amiga_gfx_win_set_title((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), ", G->out); emit_as_cstr(G, n->kids[1]); fputs(")", G->out); return; }
        if (strcmp(nm, "amiga_gfx::win_clear") == 0 && n->nkids >= 2) { fputs("rs_amiga_gfx_win_clear((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::win_pixel") == 0 && n->nkids >= 4) {
            fputs("rs_amiga_gfx_win_pixel((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_gfx::win_line") == 0 && n->nkids >= 6) {
            fputs("rs_amiga_gfx_win_line((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[4]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[5]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_gfx::win_rect") == 0 && n->nkids >= 6) {
            fputs("rs_amiga_gfx_win_rect((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[4]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[5]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_gfx::win_fill_rect") == 0 && n->nkids >= 6) {
            fputs("rs_amiga_gfx_win_fill_rect((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[4]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[5]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_gfx::win_circle") == 0 && n->nkids >= 5) {
            fputs("rs_amiga_gfx_win_circle((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[4]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_gfx::win_fill_circle") == 0 && n->nkids >= 5) {
            fputs("rs_amiga_gfx_win_fill_circle((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[4]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_gfx::win_text") == 0 && n->nkids >= 5) {
            fputs("rs_amiga_gfx_win_text((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), ", G->out); emit_as_cstr(G, n->kids[3]); fputs(", (int64_t)(", G->out); emit_expr(G, n->kids[4]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_gfx::win_present") == 0 && n->nkids >= 1) { fputs("rs_amiga_gfx_win_present((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::win_poll_event") == 0 && n->nkids >= 2) { fputs("rs_amiga_gfx_win_poll_event((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::win_event_x") == 0) { fputs("rs_amiga_gfx_win_event_x()", G->out); return; }
        if (strcmp(nm, "amiga_gfx::win_event_y") == 0) { fputs("rs_amiga_gfx_win_event_y()", G->out); return; }
        if (strcmp(nm, "amiga_gfx::win_event_code") == 0) { fputs("rs_amiga_gfx_win_event_code()", G->out); return; }
        if (strcmp(nm, "amiga_gfx::scr_open") == 0 && n->nkids >= 4) {
            fputs("rs_amiga_gfx_scr_open(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "amiga_gfx::scr_close") == 0 && n->nkids >= 1) { fputs("rs_amiga_gfx_scr_close((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::scr_to_front") == 0 && n->nkids >= 1) { fputs("rs_amiga_gfx_scr_to_front((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::scr_to_back") == 0 && n->nkids >= 1) { fputs("rs_amiga_gfx_scr_to_back((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::scr_move") == 0 && n->nkids >= 3) { fputs("rs_amiga_gfx_scr_move((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::scr_count") == 0) { fputs("rs_amiga_gfx_scr_count()", G->out); return; }
        if (strcmp(nm, "amiga_gfx::scr_is_front") == 0 && n->nkids >= 1) { fputs("rs_amiga_gfx_scr_is_front((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::spr_alloc") == 0 && n->nkids >= 4) { fputs("rs_amiga_gfx_spr_alloc((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::spr_free") == 0 && n->nkids >= 1) { fputs("rs_amiga_gfx_spr_free((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::spr_fill_circle") == 0 && n->nkids >= 2) { fputs("rs_amiga_gfx_spr_fill_circle((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::spr_move") == 0 && n->nkids >= 3) { fputs("rs_amiga_gfx_spr_move((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::spr_show") == 0 && n->nkids >= 2) { fputs("rs_amiga_gfx_spr_show((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int)(", G->out); emit_expr(G, n->kids[1]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::spr_collisions") == 0 && n->nkids >= 1) { fputs("rs_amiga_gfx_spr_collisions((int)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::bob_create") == 0 && n->nkids >= 4) { fputs("rs_amiga_gfx_bob_create((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::bob_destroy") == 0 && n->nkids >= 1) { fputs("rs_amiga_gfx_bob_destroy((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::bob_fill_rect") == 0 && n->nkids >= 2) { fputs("rs_amiga_gfx_bob_fill_rect((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::bob_update") == 0 && n->nkids >= 5) { fputs("rs_amiga_gfx_bob_update((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("), (int)(", G->out); emit_expr(G, n->kids[4]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::bob_draw_all") == 0 && n->nkids >= 1) { fputs("rs_amiga_gfx_bob_draw_all((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_gfx::bob_collisions") == 0) { fputs("rs_amiga_gfx_bob_collisions()", G->out); return; }
        if (strcmp(nm, "amiga_gfx::gpu_info") == 0) { fputs("rs_amiga_gfx_gpu_info()", G->out); return; }
        /* Bundled Crate: amiga_sound */
        if (strcmp(nm, "amiga_sound::play_tone") == 0 && n->nkids >= 4) { fputs("rs_amiga_sound_play_tone((double)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_sound::play_beep") == 0 && n->nkids >= 2) { fputs("rs_amiga_sound_play_beep((double)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_sound::play_boing") == 0 && n->nkids >= 1) { fputs("rs_amiga_sound_play_boing((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_sound::play_chord") == 0 && n->nkids >= 5) { fputs("rs_amiga_sound_play_chord((double)(", G->out); emit_expr(G, n->kids[0]); fputs("), (double)(", G->out); emit_expr(G, n->kids[1]); fputs("), (double)(", G->out); emit_expr(G, n->kids[2]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[3]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[4]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_sound::play_melody") == 0 && n->nkids >= 2) { fputs("rs_amiga_sound_play_melody(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_sound::midi_note") == 0 && n->nkids >= 3) { fputs("rs_amiga_sound_midi_note((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[2]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_sound::midi_online") == 0) { fputs("rs_amiga_sound_midi_online()", G->out); return; }
        if (strcmp(nm, "amiga_sound::capture_level") == 0 && n->nkids >= 1) { fputs("rs_amiga_sound_capture_level((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "amiga_sound::sample_rate") == 0) { fputs("rs_amiga_sound_sample_rate()", G->out); return; }
        if (strcmp(nm, "amiga_sound::note_freq") == 0 && n->nkids >= 1) { fputs("rs_amiga_sound_note_freq((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "serde_json::is_valid") == 0 && n->nkids >= 1) {
            fputs("rs_json_is_valid(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "serde_json::escape") == 0 && n->nkids >= 1) {
            fputs("rs_json_escape(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "serde_json::get_str") == 0 && n->nkids >= 2) {
            fputs("rs_json_get_str(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", ", G->out); emit_as_cstr(G, n->kids[1]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "serde_json::get_i64") == 0 && n->nkids >= 2) {
            fputs("rs_json_get_i64(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", ", G->out); emit_as_cstr(G, n->kids[1]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "serde_json::kv_str") == 0 && n->nkids >= 2) {
            fputs("rs_json_kv_str(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", ", G->out); emit_as_cstr(G, n->kids[1]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "serde_json::kv_i64") == 0 && n->nkids >= 2) {
            fputs("rs_json_kv_i64(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "rand::seed") == 0 && n->nkids >= 1) { fputs("rs_rand_seed((uint64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "rand::u64") == 0) { fputs("rs_rand_u64()", G->out); return; }
        if (strcmp(nm, "rand::range") == 0 && n->nkids >= 2) { fputs("rs_rand_range((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("), (int64_t)(", G->out); emit_expr(G, n->kids[1]); fputs("))", G->out); return; }
        if (strcmp(nm, "rand::f64") == 0) { fputs("rs_rand_f64()", G->out); return; }
        if (strcmp(nm, "sha2::sha256") == 0 && n->nkids >= 1) { fputs("rs_sha256_hex(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return; }
        if (strcmp(nm, "crc32::hash") == 0 && n->nkids >= 1) { fputs("rs_crc32(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return; }
        if (strcmp(nm, "regex::is_match") == 0 && n->nkids >= 2) { fputs("rs_regex_is_match(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", ", G->out); emit_as_cstr(G, n->kids[1]); fputs(")", G->out); return; }
        if (strcmp(nm, "regex::find") == 0 && n->nkids >= 2) { fputs("rs_regex_find(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", ", G->out); emit_as_cstr(G, n->kids[1]); fputs(")", G->out); return; }
        if (strcmp(nm, "chrono::now") == 0) { fputs("rs_chrono_now_rfc3339()", G->out); return; }
        if (strcmp(nm, "chrono::timestamp") == 0) { fputs("rs_chrono_timestamp()", G->out); return; }
        if (strcmp(nm, "flate2::adler32") == 0 && n->nkids >= 1) { fputs("rs_flate2_adler32(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return; }
        if (strcmp(nm, "flate2::crc32") == 0 && n->nkids >= 1) { fputs("rs_flate2_crc32(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return; }
        if (strcmp(nm, "clap::has_flag") == 0 && n->nkids >= 1) { fputs("rs_clap_has_flag(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return; }
        if (strcmp(nm, "clap::opt") == 0 && n->nkids >= 2) { fputs("rs_clap_opt(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", ", G->out); emit_as_cstr(G, n->kids[1]); fputs(")", G->out); return; }
        if (strcmp(nm, "std::fs::read_to_string") == 0 && n->nkids >= 1) { fputs("rs_fs_read_to_string(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return; }
        if (strcmp(nm, "std::fs::write") == 0 && n->nkids >= 2) { fputs("rs_fs_write(", G->out); emit_as_cstr(G, n->kids[0]); fputs(", ", G->out); emit_as_cstr(G, n->kids[1]); fputs(")", G->out); return; }
        if (strcmp(nm, "std::fs::exists") == 0 && n->nkids >= 1) { fputs("rs_fs_exists(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return; }
        if (strcmp(nm, "std::time::now_ms") == 0) { fputs("rs_time_now_ms()", G->out); return; }
        if (strcmp(nm, "std::thread::sleep_ms") == 0 && n->nkids >= 1) { fputs("rs_thread_sleep_ms((uint64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "std::env::arg") == 0 && n->nkids >= 1) { fputs("rs_env_arg((int)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }
        if (strcmp(nm, "std::env::args_len") == 0) { fputs("rs_env_args_len()", G->out); return; }
        if (strcmp(nm, "std::env::var") == 0 && n->nkids >= 1) { fputs("rs_env_var(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return; }
        if (strcmp(nm, "std::env::current_dir") == 0) { fputs("rs_env_current_dir()", G->out); return; }
        if (strcmp(nm, "std::process::run") == 0 && n->nkids >= 1) { fputs("rs_process_run(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return; }
        if (strcmp(nm, "std::process::exit") == 0 && n->nkids >= 1) { fputs("rs_process_exit((int)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); return; }

        /* Enum tuple variant constructor: Enum::Var(val) */
        char tmp[128]; snprintf(tmp, sizeof(tmp), "%s", nm);
        char *cc = strstr(tmp, "::");
        if (cc) {
            *cc = '\0';
            const char *vname = cc + 2;
            rs_enum_info_t *ei = rs_find_enum(G->ctx, tmp);
            if (ei) {
                fprintf(G->out, "((RsUser_%s){ .tag = %s_%s", tmp, tmp, vname);
                if (n->nkids >= 1) {
                    fputs(", .val = (int64_t)(", G->out);
                    emit_expr(G, n->kids[0]);
                    fputs(")", G->out);
                }
                fputs(" })", G->out);
                return;
            }
        }
        /* Associated function Type::fn(...) */
        emit_path_fn(G, nm);
        fputc('(', G->out);
        for (int i = 0; i < n->nkids; i++) { if (i > 0) fputs(", ", G->out); emit_expr(G, n->kids[i]); }
        fputc(')', G->out);
        return;
    }
    if (n->a->kind == RN_IDENT) {
        if (strcmp(n->a->name, "Some") == 0 && n->nkids >= 1) {
            rs_type_t et = infer_cg_type(G, n->kids[0]);
            if (et.kind == TY_STR || et.kind == TY_STRING) { fputs("rs_opt_str_some(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); }
            else if (et.kind == TY_F64) { fputs("rs_opt_f64_some(", G->out); emit_expr(G, n->kids[0]); fputs(")", G->out); }
            else { fputs("rs_opt_i64_some((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); }
            return;
        }
        if (strcmp(n->a->name, "Ok") == 0 && n->nkids >= 1) {
            rs_type_t et = infer_cg_type(G, n->kids[0]);
            if (et.kind == TY_STR || et.kind == TY_STRING) { fputs("rs_res_str_ok(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); }
            else { fputs("rs_res_i64_ok((int64_t)(", G->out); emit_expr(G, n->kids[0]); fputs("))", G->out); }
            return;
        }
        if (strcmp(n->a->name, "Err") == 0 && n->nkids >= 1) {
            fputs("rs_res_i64_err(", G->out); emit_as_cstr(G, n->kids[0]); fputs(")", G->out); return;
        }
        fprintf(G->out, "rs_fn_%s(", n->a->name);
        for (int i = 0; i < n->nkids; i++) { if (i > 0) fputs(", ", G->out); emit_expr(G, n->kids[i]); }
        fputc(')', G->out);
        return;
    }
    emit_expr(G, n->a);
    fputc('(', G->out);
    for (int i = 0; i < n->nkids; i++) { if (i > 0) fputs(", ", G->out); emit_expr(G, n->kids[i]); }
    fputc(')', G->out);
}

static void emit_method(cg_state_t *G, const rs_node_t *m) {
    rs_type_t rt = infer_cg_type(G, m->a);
    const char *nm = m->name;

    /* String / &str methods */
    if (rt.kind == TY_STRING || rt.kind == TY_STR) {
        if (strcmp(nm, "len") == 0) {
            if (rt.kind == TY_STRING) { fputs("rs_string_len(&(", G->out); emit_expr(G, m->a); fputs("))", G->out); }
            else { fputs("strlen(", G->out); emit_expr(G, m->a); fputs(")", G->out); }
            return;
        }
        if (strcmp(nm, "is_empty") == 0) { fputs("(strlen(", G->out); emit_as_cstr(G, m->a); fputs(") == 0)", G->out); return; }
        if (strcmp(nm, "trim") == 0) { fputs("rs_string_trim(", G->out); emit_as_cstr(G, m->a); fputs(")", G->out); return; }
        if (strcmp(nm, "to_uppercase") == 0) { fputs("rs_string_to_uppercase(", G->out); emit_as_cstr(G, m->a); fputs(")", G->out); return; }
        if (strcmp(nm, "to_lowercase") == 0) { fputs("rs_string_to_lowercase(", G->out); emit_as_cstr(G, m->a); fputs(")", G->out); return; }
        if (strcmp(nm, "to_string") == 0) { fputs("rs_string_from(", G->out); emit_as_cstr(G, m->a); fputs(")", G->out); return; }
        if (strcmp(nm, "clone") == 0) { fputs("rs_string_from(", G->out); emit_as_cstr(G, m->a); fputs(")", G->out); return; }
        if (strcmp(nm, "as_str") == 0) { emit_as_cstr(G, m->a); return; }
        if (strcmp(nm, "contains") == 0 && m->nkids >= 1) {
            fputs("rs_string_contains(", G->out); emit_as_cstr(G, m->a); fputs(", ", G->out); emit_as_cstr(G, m->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "starts_with") == 0 && m->nkids >= 1) {
            fputs("rs_string_starts_with(", G->out); emit_as_cstr(G, m->a); fputs(", ", G->out); emit_as_cstr(G, m->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "ends_with") == 0 && m->nkids >= 1) {
            fputs("rs_string_ends_with(", G->out); emit_as_cstr(G, m->a); fputs(", ", G->out); emit_as_cstr(G, m->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "replace") == 0 && m->nkids >= 2) {
            fputs("rs_string_replace(", G->out); emit_as_cstr(G, m->a); fputs(", ", G->out);
            emit_as_cstr(G, m->kids[0]); fputs(", ", G->out); emit_as_cstr(G, m->kids[1]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "push_str") == 0 && m->nkids >= 1) {
            fputs("rs_string_push_str(&(", G->out); emit_expr(G, m->a); fputs("), ", G->out); emit_as_cstr(G, m->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "push") == 0 && m->nkids >= 1) {
            fputs("rs_string_push(&(", G->out); emit_expr(G, m->a); fputs("), (char)(", G->out); emit_expr(G, m->kids[0]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "repeat") == 0 && m->nkids >= 1) {
            fputs("rs_string_repeat(", G->out); emit_as_cstr(G, m->a); fputs(", (int64_t)(", G->out); emit_expr(G, m->kids[0]); fputs("))", G->out); return;
        }
        if (strcmp(nm, "parse") == 0) {
            fputs("rs_parse_i64(", G->out); emit_as_cstr(G, m->a); fputs(")", G->out); return;
        }
    }

    /* Vec methods */
    if (rt.kind == TY_VEC) {
        if (strcmp(nm, "push") == 0 && m->nkids >= 1) {
            rs_type_t et = infer_cg_type(G, m->kids[0]);
            if (et.kind == TY_STR || et.kind == TY_STRING) {
                fputs("rs_vec_push_str(&(", G->out); emit_expr(G, m->a); fputs("), ", G->out); emit_as_cstr(G, m->kids[0]); fputs(")", G->out);
            } else if (et.kind == TY_F64) {
                fputs("rs_vec_push_f64(&(", G->out); emit_expr(G, m->a); fputs("), ", G->out); emit_expr(G, m->kids[0]); fputs(")", G->out);
            } else {
                fputs("rs_vec_push_i64(&(", G->out); emit_expr(G, m->a); fputs("), (int64_t)(", G->out); emit_expr(G, m->kids[0]); fputs("))", G->out);
            }
            return;
        }
        if (strcmp(nm, "pop") == 0) { fputs("rs_vec_pop_opt_i64(&(", G->out); emit_expr(G, m->a); fputs("))", G->out); return; }
        if (strcmp(nm, "len") == 0) { fputs("rs_vec_len(&(", G->out); emit_expr(G, m->a); fputs("))", G->out); return; }
        if (strcmp(nm, "is_empty") == 0) { fputs("rs_vec_is_empty(&(", G->out); emit_expr(G, m->a); fputs("))", G->out); return; }
        if (strcmp(nm, "sort") == 0) { fputs("rs_vec_sort_i64(&(", G->out); emit_expr(G, m->a); fputs("))", G->out); return; }
        if (strcmp(nm, "reverse") == 0) { fputs("rs_vec_reverse_i64(&(", G->out); emit_expr(G, m->a); fputs("))", G->out); return; }
        if (strcmp(nm, "clear") == 0) { fputs("rs_vec_clear(&(", G->out); emit_expr(G, m->a); fputs("))", G->out); return; }
        if (strcmp(nm, "sum") == 0) { fputs("rs_vec_sum_i64(&(", G->out); emit_expr(G, m->a); fputs("))", G->out); return; }
        if (strcmp(nm, "join") == 0 && m->nkids >= 1) {
            fputs("rs_vec_join(&(", G->out); emit_expr(G, m->a); fputs("), ", G->out); emit_as_cstr(G, m->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "clone") == 0) { fputs("rs_vec_clone(&(", G->out); emit_expr(G, m->a); fputs("))", G->out); return; }
    }

    /* HashMap methods */
    if (rt.kind == TY_MAP) {
        if (strcmp(nm, "insert") == 0 && m->nkids >= 2) {
            rs_type_t vt = infer_cg_type(G, m->kids[1]);
            if (vt.kind == TY_STR || vt.kind == TY_STRING) {
                fputs("rs_map_insert_str(&(", G->out); emit_expr(G, m->a); fputs("), ", G->out);
                emit_as_cstr(G, m->kids[0]); fputs(", ", G->out); emit_as_cstr(G, m->kids[1]); fputs(")", G->out);
            } else {
                fputs("rs_map_insert_i64(&(", G->out); emit_expr(G, m->a); fputs("), ", G->out);
                emit_as_cstr(G, m->kids[0]); fputs(", (int64_t)(", G->out); emit_expr(G, m->kids[1]); fputs("))", G->out);
            }
            return;
        }
        if (strcmp(nm, "len") == 0) { fputs("rs_map_len(&(", G->out); emit_expr(G, m->a); fputs("))", G->out); return; }
        if (strcmp(nm, "contains_key") == 0 && m->nkids >= 1) {
            fputs("rs_map_contains_key(&(", G->out); emit_expr(G, m->a); fputs("), ", G->out); emit_as_cstr(G, m->kids[0]); fputs(")", G->out); return;
        }
        if (strcmp(nm, "get") == 0 && m->nkids >= 1) {
            fputs("rs_map_get_i64(&(", G->out); emit_expr(G, m->a); fputs("), ", G->out); emit_as_cstr(G, m->kids[0]); fputs(")", G->out); return;
        }
    }

    /* Option / Result methods */
    if (rt.kind == TY_OPTION) {
        if (strcmp(nm, "is_some") == 0) { fputs("((", G->out); emit_expr(G, m->a); fputs(").is_some)", G->out); return; }
        if (strcmp(nm, "is_none") == 0) { fputs("(!(", G->out); emit_expr(G, m->a); fputs(").is_some)", G->out); return; }
        if (strcmp(nm, "unwrap") == 0) {
            if (strstr(rt.name, "str") || strstr(rt.name, "String")) { fputs("rs_opt_str_unwrap(", G->out); emit_expr(G, m->a); fputs(", __FILE__, __LINE__)", G->out); }
            else if (strstr(rt.name, "f64")) { fputs("rs_opt_f64_unwrap(", G->out); emit_expr(G, m->a); fputs(", __FILE__, __LINE__)", G->out); }
            else { fputs("rs_opt_i64_unwrap(", G->out); emit_expr(G, m->a); fputs(", __FILE__, __LINE__)", G->out); }
            return;
        }
        if (strcmp(nm, "unwrap_or") == 0 && m->nkids >= 1) {
            if (strstr(rt.name, "str") || strstr(rt.name, "String")) { fputs("rs_opt_str_unwrap_or(", G->out); emit_expr(G, m->a); fputs(", ", G->out); emit_as_cstr(G, m->kids[0]); fputs(")", G->out); }
            else { fputs("rs_opt_i64_unwrap_or(", G->out); emit_expr(G, m->a); fputs(", (int64_t)(", G->out); emit_expr(G, m->kids[0]); fputs("))", G->out); }
            return;
        }
    }
    if (rt.kind == TY_RESULT) {
        if (strcmp(nm, "is_ok") == 0) { fputs("((", G->out); emit_expr(G, m->a); fputs(").is_ok)", G->out); return; }
        if (strcmp(nm, "is_err") == 0) { fputs("(!(", G->out); emit_expr(G, m->a); fputs(").is_ok)", G->out); return; }
        if (strcmp(nm, "unwrap") == 0) {
            if (strstr(rt.name, "str") || strstr(rt.name, "String")) { fputs("rs_res_str_unwrap(", G->out); emit_expr(G, m->a); fputs(", __FILE__, __LINE__)", G->out); }
            else { fputs("rs_res_i64_unwrap(", G->out); emit_expr(G, m->a); fputs(", __FILE__, __LINE__)", G->out); }
            return;
        }
        if (strcmp(nm, "unwrap_or") == 0 && m->nkids >= 1) {
            if (strstr(rt.name, "str") || strstr(rt.name, "String")) { fputs("rs_res_str_unwrap_or(", G->out); emit_expr(G, m->a); fputs(", ", G->out); emit_as_cstr(G, m->kids[0]); fputs(")", G->out); }
            else { fputs("rs_res_i64_unwrap_or(", G->out); emit_expr(G, m->a); fputs(", (int64_t)(", G->out); emit_expr(G, m->kids[0]); fputs("))", G->out); }
            return;
        }
    }

    /* Numeric helpers */
    if (strcmp(nm, "abs") == 0) { fputs("rs_i64_abs((int64_t)(", G->out); emit_expr(G, m->a); fputs("))", G->out); return; }
    if (strcmp(nm, "pow") == 0 && m->nkids >= 1) {
        fputs("rs_i64_pow((int64_t)(", G->out); emit_expr(G, m->a); fputs("), (int64_t)(", G->out); emit_expr(G, m->kids[0]); fputs("))", G->out); return;
    }
    if (strcmp(nm, "to_string") == 0) {
        if (rt.kind == TY_F64) { fputs("rs_to_string_f64(", G->out); emit_expr(G, m->a); fputs(")", G->out); }
        else if (rt.kind == TY_BOOL) { fputs("rs_to_string_bool(", G->out); emit_expr(G, m->a); fputs(")", G->out); }
        else { fputs("rs_to_string_i64((int64_t)(", G->out); emit_expr(G, m->a); fputs("))", G->out); }
        return;
    }
    if (strcmp(nm, "clone") == 0) { emit_expr(G, m->a); return; }

    /* User-defined struct/enum impl method */
    if (rt.name[0]) {
        fprintf(G->out, "rs_fn_%s_%s(", rt.name, nm);
        char q[128]; snprintf(q, sizeof(q), "%s::%s", rt.name, nm);
        rs_fn_sig_t *fs = rs_find_func(G->ctx, q);
        if (fs && fs->self_mut) fputc('&', G->out);
        emit_expr(G, m->a);
        for (int i = 0; i < m->nkids; i++) { fputs(", ", G->out); emit_expr(G, m->kids[i]); }
        fputc(')', G->out);
        return;
    }
    fputs("0", G->out);
}

static void emit_expr(cg_state_t *G, const rs_node_t *n) {
    if (!n) { fputs("0", G->out); return; }
    switch (n->kind) {
        case RN_INT:   fprintf(G->out, "%lldLL", (long long)n->ival); break;
        case RN_FLOAT: fprintf(G->out, "%g", n->fval); break;
        case RN_STR:   emit_c_str(G->out, n->name); break;
        case RN_CHAR:  fprintf(G->out, "%lldU", (long long)n->ival); break;
        case RN_BOOL:  fprintf(G->out, "%d", n->ival ? 1 : 0); break;
        case RN_UNIT:  fputs("0", G->out); break;
        case RN_IDENT:
            if (strcmp(n->name, "None") == 0) fputs("rs_opt_i64_none()", G->out);
            else if (strcmp(n->name, "self") == 0 && G->cur_owner[0]) {
                /* check if self is mut ref */
                cg_var_t *sv = var_find(G, "self");
                if (sv && sv->ty.kind == TY_MUT_REF) fputs("(*self)", G->out);
                else fputs("self", G->out);
            } else fputs(n->name, G->out);
            break;
        case RN_PATH: {
            if (strcmp(n->name, "None") == 0) { fputs("rs_opt_i64_none()", G->out); break; }
            char tmp[128]; snprintf(tmp, sizeof(tmp), "%s", n->name);
            char *cc = strstr(tmp, "::");
            if (cc) {
                *cc = '\0';
                if (rs_find_enum(G->ctx, tmp)) {
                    fprintf(G->out, "((RsUser_%s){ .tag = %s_%s, .val = 0 })", tmp, tmp, cc + 2);
                    break;
                }
            }
            emit_path_fn(G, n->name);
            break;
        }
        case RN_UNOP:
            if (strcmp(n->op, "&") == 0 || strcmp(n->op, "&mut") == 0) { emit_expr(G, n->a); }
            else { fprintf(G->out, "(%s(", n->op); emit_expr(G, n->a); fputs("))", G->out); }
            break;
        case RN_BINOP: {
            rs_type_t lt = infer_cg_type(G, n->a);
            rs_type_t rt = infer_cg_type(G, n->b);
            if ((lt.kind == TY_STR || lt.kind == TY_STRING) && (rt.kind == TY_STR || rt.kind == TY_STRING)) {
                if (strcmp(n->op, "==") == 0) { fputs("(rs_string_eq(", G->out); emit_as_cstr(G, n->a); fputs(", ", G->out); emit_as_cstr(G, n->b); fputs("))", G->out); break; }
                if (strcmp(n->op, "!=") == 0) { fputs("(!rs_string_eq(", G->out); emit_as_cstr(G, n->a); fputs(", ", G->out); emit_as_cstr(G, n->b); fputs("))", G->out); break; }
                if (strcmp(n->op, "+") == 0) { fputs("rs_string_concat(", G->out); emit_as_cstr(G, n->a); fputs(", ", G->out); emit_as_cstr(G, n->b); fputs(")", G->out); break; }
            }
            fputc('(', G->out);
            emit_expr(G, n->a);
            fprintf(G->out, " %s ", n->op);
            emit_expr(G, n->b);
            fputc(')', G->out);
            break;
        }
        case RN_ASSIGN:
            emit_expr(G, n->a);
            fprintf(G->out, " %s ", n->op);
            emit_expr(G, n->b);
            break;
        case RN_CAST: {
            char ct[64]; c_type_str(&n->ty, ct, sizeof(ct));
            fprintf(G->out, "((%s)(", ct); emit_expr(G, n->a); fputs("))", G->out);
            break;
        }
        case RN_TRY:
            emit_expr(G, n->a);
            break;
        case RN_CALL:   emit_call(G, n); break;
        case RN_METHOD: emit_method(G, n); break;
        case RN_MACRO:  emit_macro(G, n); break;
        case RN_FIELD: {
            rs_type_t rt = infer_cg_type(G, n->a);
            if (rt.kind == TY_MUT_REF) { emit_expr(G, n->a); fprintf(G->out, ".%s", n->name); }
            else { emit_expr(G, n->a); fprintf(G->out, ".%s", n->name); }
            break;
        }
        case RN_INDEX: {
            rs_type_t rt = infer_cg_type(G, n->a);
            if (rt.kind == TY_VEC) {
                fputs("rs_vec_get_i64(&(", G->out); emit_expr(G, n->a); fputs("), (size_t)(", G->out); emit_expr(G, n->b); fputs("))", G->out);
            } else {
                emit_expr(G, n->a); fputc('[', G->out); emit_expr(G, n->b); fputc(']', G->out);
            }
            break;
        }
        case RN_STRUCT_LIT: {
            fprintf(G->out, "((RsUser_%s){ ", n->name);
            for (int i = 0; i < n->nkids; i++) {
                if (i > 0) fputs(", ", G->out);
                fprintf(G->out, ".%s = ", n->kids[i]->name);
                emit_expr(G, n->kids[i]->a);
            }
            fputs(" })", G->out);
            break;
        }
        case RN_ARRAY_LIT: {
            fputs("({ RsVec _a = rs_vec_new(); ", G->out);
            for (int i = 0; i < n->nkids; i++) {
                fputs("rs_vec_push_i64(&_a, (int64_t)(", G->out); emit_expr(G, n->kids[i]); fputs(")); ", G->out);
            }
            fputs("_a; })", G->out);
            break;
        }
        case RN_IF:
            /* Expression-form if using GNU statement expression for full value support */
            fputs("(", G->out); emit_expr(G, n->a); fputs(" ? (", G->out);
            if (n->b && n->b->kind == RN_BLOCK && n->b->nkids == 1 && n->b->ret_tail)
                emit_expr(G, n->b->kids[0]);
            else fputs("0", G->out);
            fputs(") : (", G->out);
            if (n->c && n->c->kind == RN_BLOCK && n->c->nkids == 1 && n->c->ret_tail)
                emit_expr(G, n->c->kids[0]);
            else if (n->c && n->c->kind == RN_IF) emit_expr(G, n->c);
            else fputs("0", G->out);
            fputs("))", G->out);
            break;
        case RN_MATCH: {
            /* Match expression via GCC statement expression */
            int tid = G->tmp_id++;
            rs_type_t st = infer_cg_type(G, n->a);
            char ct[64]; c_type_str(&st, ct, sizeof(ct));
            fputs("({ ", G->out);
            fprintf(G->out, "%s _m%d = ", ct, tid); emit_expr(G, n->a); fputs("; ", G->out);
            rs_type_t arm_t; memset(&arm_t, 0, sizeof(arm_t)); arm_t.kind = TY_I64;
            if (n->nkids > 0 && n->kids[0]->a) arm_t = infer_cg_type(G, n->kids[0]->a);
            char rt[64]; c_type_str(&arm_t, rt, sizeof(rt));
            int is_void = (arm_t.kind == TY_UNIT);
            if (!is_void) fprintf(G->out, "%s _r%d = {0}; ", rt, tid);
            for (int i = 0; i < n->nkids; i++) {
                rs_node_t *arm = n->kids[i];
                int is_wild = (arm->nkids == 1 && strcmp(arm->kids[0]->name, "_") == 0);
                if (i > 0) fputs(" else ", G->out);
                if (is_wild) {
                    fputs("{ ", G->out);
                } else {
                    fputs("if (", G->out);
                    for (int k = 0; k < arm->nkids; k++) {
                        if (k > 0) fputs(" || ", G->out);
                        rs_node_t *pat = arm->kids[k];
                        if (pat->kind == RN_INT || pat->kind == RN_CHAR || pat->kind == RN_BOOL) {
                            fprintf(G->out, "(_m%d == %lldLL)", tid, (long long)pat->ival);
                        } else if (pat->kind == RN_STR) {
                            fprintf(G->out, "rs_string_eq(_m%d, ", tid); emit_c_str(G->out, pat->name); fputc(')', G->out);
                        } else if (pat->kind == RN_RANGE) {
                            fprintf(G->out, "(_m%d >= ", tid); emit_expr(G, pat->a);
                            fprintf(G->out, " && _m%d %s ", tid, pat->flag_inclusive ? "<=" : "<");
                            emit_expr(G, pat->b); fputc(')', G->out);
                        } else if (pat->kind == RN_PATH) {
                            if (strcmp(pat->name, "Some") == 0 || strcmp(pat->name, "Ok") == 0)
                                fprintf(G->out, "(_m%d.%s)", tid, strcmp(pat->name, "Some") == 0 ? "is_some" : "is_ok");
                            else if (strcmp(pat->name, "None") == 0 || strcmp(pat->name, "Err") == 0)
                                fprintf(G->out, "(!_m%d.%s)", tid, strcmp(pat->name, "None") == 0 ? "is_some" : "is_ok");
                            else {
                                char tmp[128]; snprintf(tmp, sizeof(tmp), "%s", pat->name);
                                char *cc = strstr(tmp, "::");
                                if (cc) { *cc = '\0'; fprintf(G->out, "(_m%d.tag == %s_%s)", tid, tmp, cc + 2); }
                                else fputs("1", G->out);
                            }
                        } else {
                            fputs("1", G->out);
                        }
                    }
                    fputs(") { ", G->out);
                }
                /* Bind pattern variable if present */
                G->depth++;
                if (arm->nkids >= 1 && arm->kids[0]->kind == RN_PATH && arm->kids[0]->params_raw[0]) {
                    const char *bv = arm->kids[0]->params_raw;
                    if (strcmp(arm->kids[0]->name, "Some") == 0) {
                        if (strstr(st.name, "str") || strstr(st.name, "String")) {
                            fprintf(G->out, "RsString %s = _m%d.val; ", bv, tid);
                            var_add(G, bv, rs_parse_type_name("String"));
                        } else {
                            fprintf(G->out, "int64_t %s = _m%d.val; ", bv, tid);
                            var_add(G, bv, rs_parse_type_name("i64"));
                        }
                    } else if (strcmp(arm->kids[0]->name, "Ok") == 0) {
                        if (strstr(st.name, "str") || strstr(st.name, "String")) {
                            fprintf(G->out, "RsString %s = _m%d.ok; ", bv, tid);
                            var_add(G, bv, rs_parse_type_name("String"));
                        } else {
                            fprintf(G->out, "int64_t %s = _m%d.ok; ", bv, tid);
                            var_add(G, bv, rs_parse_type_name("i64"));
                        }
                    } else if (strcmp(arm->kids[0]->name, "Err") == 0) {
                        fprintf(G->out, "RsString %s = _m%d.err; ", bv, tid);
                        var_add(G, bv, rs_parse_type_name("String"));
                    } else {
                        fprintf(G->out, "int64_t %s = _m%d.val; ", bv, tid);
                        var_add(G, bv, rs_parse_type_name("i64"));
                    }
                }
                if (is_void) {
                    emit_stmt(G, arm->a, 0);
                } else {
                    fprintf(G->out, "_r%d = (", tid); emit_expr(G, arm->a); fputs("); ", G->out);
                }
                var_pop(G);
                fputs("}", G->out);
            }
            if (!is_void) fprintf(G->out, " _r%d; })", tid);
            else fputs(" 0; })", G->out);
            break;
        }
        case RN_BLOCK:
            if (n->nkids == 1 && n->ret_tail) emit_expr(G, n->kids[0]);
            else fputs("0", G->out);
            break;
        default:
            fputs("0", G->out);
            break;
    }
}

static void emit_block(cg_state_t *G, const rs_node_t *blk, int as_return) {
    if (!blk) return;
    emit_ind(G); fputs("{\n", G->out);
    G->indent++;
    G->depth++;
    for (int i = 0; i < blk->nkids; i++) {
        int is_last = (i == blk->nkids - 1);
        emit_stmt(G, blk->kids[i], (as_return && is_last && blk->ret_tail));
    }
    var_pop(G);
    G->indent--;
    emit_ind(G); fputs("}\n", G->out);
}

static void emit_stmt(cg_state_t *G, const rs_node_t *n, int as_return) {
    if (!n) return;
    if (n->kind == RN_BLOCK) { emit_block(G, n, as_return); return; }
    if (n->kind == RN_LET) {
        rs_type_t t = n->ty.kind != TY_UNKNOWN ? n->ty : infer_cg_type(G, n->a);
        char ct[64]; c_type_str(&t, ct, sizeof(ct));
        if (strcmp(n->name, "_") == 0) {
            emit_ind(G); fputs("(void)(", G->out); emit_expr(G, n->a); fputs(");\n", G->out);
            return;
        }
        emit_ind(G);
        fprintf(G->out, "%s %s", ct, n->name);
        if (n->a) { fputs(" = ", G->out); emit_expr(G, n->a); }
        else fputs(" = {0}", G->out);
        fputs(";\n", G->out);
        var_add(G, n->name, t);
        return;
    }
    if (n->kind == RN_CONST) {
        rs_type_t t = n->ty.kind != TY_UNKNOWN ? n->ty : infer_cg_type(G, n->a);
        char ct[64]; c_type_str(&t, ct, sizeof(ct));
        emit_ind(G); fprintf(G->out, "const %s %s = ", ct, n->name); emit_expr(G, n->a); fputs(";\n", G->out);
        var_add(G, n->name, t);
        return;
    }
    if (n->kind == RN_RETURN) {
        emit_ind(G);
        if (n->a && G->cur_ret.kind != TY_UNIT) { fputs("return ", G->out); emit_expr(G, n->a); fputs(";\n", G->out); }
        else fputs("return;\n", G->out);
        return;
    }
    if (n->kind == RN_BREAK) { emit_ind(G); fputs("break;\n", G->out); return; }
    if (n->kind == RN_CONTINUE) { emit_ind(G); fputs("continue;\n", G->out); return; }
    if (n->kind == RN_IF) {
        emit_ind(G); fputs("if (", G->out); emit_expr(G, n->a); fputs(")\n", G->out);
        emit_block(G, n->b, as_return);
        if (n->c) {
            emit_ind(G); fputs("else\n", G->out);
            emit_stmt(G, n->c, as_return);
        }
        return;
    }
    if (n->kind == RN_IF_LET) {
        int tid = G->tmp_id++;
        rs_type_t st = infer_cg_type(G, n->a);
        char ct[64]; c_type_str(&st, ct, sizeof(ct));
        emit_ind(G); fprintf(G->out, "%s _il%d = ", ct, tid); emit_expr(G, n->a); fputs(";\n", G->out);
        emit_ind(G);
        if (strcmp(n->name, "Some") == 0) fprintf(G->out, "if (_il%d.is_some) {\n", tid);
        else if (strcmp(n->name, "Ok") == 0) fprintf(G->out, "if (_il%d.is_ok) {\n", tid);
        else fprintf(G->out, "if (!_il%d.is_ok) {\n", tid);
        G->indent++; G->depth++;
        if (n->params_raw[0]) {
            emit_ind(G);
            if (strstr(st.name, "str") || strstr(st.name, "String")) {
                const char *fld = strcmp(n->name, "Some") == 0 ? "val" : (strcmp(n->name, "Ok") == 0 ? "ok" : "err");
                fprintf(G->out, "RsString %s = _il%d.%s;\n", n->params_raw, tid, fld);
                var_add(G, n->params_raw, rs_parse_type_name("String"));
            } else {
                const char *fld = strcmp(n->name, "Some") == 0 ? "val" : "ok";
                fprintf(G->out, "int64_t %s = _il%d.%s;\n", n->params_raw, tid, fld);
                var_add(G, n->params_raw, rs_parse_type_name("i64"));
            }
        }
        emit_block(G, n->b, as_return);
        var_pop(G); G->indent--;
        emit_ind(G); fputs("}\n", G->out);
        if (n->c) { emit_ind(G); fputs("else\n", G->out); emit_stmt(G, n->c, as_return); }
        return;
    }
    if (n->kind == RN_WHILE) {
        emit_ind(G); fputs("while (", G->out); emit_expr(G, n->a); fputs(")\n", G->out);
        emit_block(G, n->b, 0);
        return;
    }
    if (n->kind == RN_LOOP) {
        emit_ind(G); fputs("for (;;)\n", G->out);
        emit_block(G, n->a, 0);
        return;
    }
    if (n->kind == RN_FOR) {
        if (n->a && n->a->kind == RN_RANGE) {
            emit_ind(G);
            fprintf(G->out, "for (int64_t %s = (int64_t)(", n->name); emit_expr(G, n->a->a);
            fprintf(G->out, "); %s %s (int64_t)(", n->name, n->a->flag_inclusive ? "<=" : "<");
            emit_expr(G, n->a->b);
            fprintf(G->out, "); %s++)\n", n->name);
            G->depth++;
            var_add(G, n->name, rs_parse_type_name("i64"));
            emit_block(G, n->b, 0);
            var_pop(G);
        } else {
            int tid = G->tmp_id++;
            emit_ind(G); fprintf(G->out, "{ RsVec _fv%d = ", tid);
            if (n->a && n->a->kind == RN_UNOP) emit_expr(G, n->a->a);
            else emit_expr(G, n->a);
            fputs(";\n", G->out);
            G->indent++;
            emit_ind(G); fprintf(G->out, "for (size_t _fi%d = 0; _fi%d < rs_vec_len(&_fv%d); _fi%d++) {\n", tid, tid, tid, tid);
            G->indent++; G->depth++;
            emit_ind(G); fprintf(G->out, "int64_t %s = rs_vec_get_i64(&_fv%d, _fi%d);\n", n->name, tid, tid);
            var_add(G, n->name, rs_parse_type_name("i64"));
            emit_block(G, n->b, 0);
            var_pop(G); G->indent--;
            emit_ind(G); fputs("}\n", G->out);
            G->indent--;
            emit_ind(G); fputs("}\n", G->out);
        }
        return;
    }
    if (n->kind == RN_MATCH) {
        emit_ind(G); emit_expr(G, n); fputs(";\n", G->out);
        return;
    }
    if (n->kind == RN_EXPR_STMT) {
        if (n->a && (n->a->kind == RN_FOR || n->a->kind == RN_WHILE || n->a->kind == RN_LOOP ||
                     n->a->kind == RN_IF || n->a->kind == RN_IF_LET ||
                     n->a->kind == RN_RETURN || n->a->kind == RN_BREAK || n->a->kind == RN_CONTINUE)) {
            emit_stmt(G, n->a, as_return);
            return;
        }
        emit_ind(G); emit_expr(G, n->a); fputs(";\n", G->out);
        return;
    }
    if (as_return && G->cur_ret.kind != TY_UNIT) {
        emit_ind(G); fputs("return ", G->out); emit_expr(G, n); fputs(";\n", G->out);
    } else {
        emit_ind(G); emit_expr(G, n); fputs(";\n", G->out);
    }
}

static void emit_fn_proto(cg_state_t *G, const rs_node_t *fn, const char *owner, int is_decl) {
    char rt[64]; c_type_str(&fn->ty, rt, sizeof(rt));
    if (owner && *owner) fprintf(G->out, "%s rs_fn_%s_%s(", rt, owner, fn->name);
    else fprintf(G->out, "%s rs_fn_%s(", rt, fn->name);
    if (fn->nkids == 0) fputs("void", G->out);
    for (int i = 0; i < fn->nkids; i++) {
        if (i > 0) fputs(", ", G->out);
        rs_node_t *pr = fn->kids[i];
        char pt[64]; c_type_str(&pr->ty, pt, sizeof(pt));
        if (strcmp(pr->name, "self") == 0 && pr->flag_mut)
            fprintf(G->out, "RsUser_%s *self", owner ? owner : "Self");
        else if (strcmp(pr->name, "self") == 0)
            fprintf(G->out, "RsUser_%s self", owner ? owner : "Self");
        else
            fprintf(G->out, "%s %s", pt, pr->name);
    }
    fputs(is_decl ? ");\n" : ")\n", G->out);
}

static void emit_fn_def(cg_state_t *G, const rs_node_t *fn, const char *owner) {
    if (!fn->a) return;
    emit_fn_proto(G, fn, owner, 0);
    G->nvars = 0; G->depth = 1;
    snprintf(G->cur_owner, sizeof(G->cur_owner), "%s", owner ? owner : "");
    G->cur_ret = fn->ty;
    for (int i = 0; i < fn->nkids; i++) {
        rs_type_t pt = fn->kids[i]->ty;
        if (strcmp(fn->kids[i]->name, "self") == 0 && fn->kids[i]->flag_mut) pt.kind = TY_MUT_REF;
        var_add(G, fn->kids[i]->name, pt);
    }
    emit_block(G, fn->a, (fn->ty.kind != TY_UNIT));
    fputc('\n', G->out);
}

int rs_codegen_c(rs_node_t *prog, rs_ctx_t *ctx, FILE *out) {
    cg_state_t G; memset(&G, 0, sizeof(G));
    G.out = out; G.ctx = ctx;

    fputs("/* Generated by AmI x64 rustc 1.78.0-amix64 (MC68060 & Host) */\n", out);
    fputs("#include \"rust_std.h\"\n\n", out);

    /* Forward typedefs for structs & enums */
    for (int i = 0; i < prog->nkids; i++) {
        rs_node_t *it = prog->kids[i];
        if (it->kind == RN_STRUCT) {
            fprintf(out, "typedef struct RsUser_%s {\n", it->name);
            for (int f = 0; f < it->nkids; f++) {
                char ct[64]; c_type_str(&it->kids[f]->ty, ct, sizeof(ct));
                fprintf(out, "    %s %s;\n", ct, it->kids[f]->name);
            }
            fprintf(out, "} RsUser_%s;\n\n", it->name);
        } else if (it->kind == RN_ENUM) {
            fprintf(out, "typedef enum RsEnumTag_%s {\n", it->name);
            for (int v = 0; v < it->nkids; v++) {
                fprintf(out, "    %s_%s = %d,\n", it->name, it->kids[v]->name, v);
            }
            fprintf(out, "} RsEnumTag_%s;\n", it->name);
            fprintf(out, "typedef struct RsUser_%s { int tag; int64_t val; } RsUser_%s;\n\n", it->name, it->name);
        } else if (it->kind == RN_CONST) {
            char ct[64]; c_type_str(&it->ty, ct, sizeof(ct));
            fprintf(out, "static const %s %s = ", ct, it->name);
            emit_expr(&G, it->a);
            fputs(";\n", out);
        }
    }
    fputc('\n', out);

    /* Prototypes */
    for (int i = 0; i < prog->nkids; i++) {
        rs_node_t *it = prog->kids[i];
        if (it->kind == RN_FN) emit_fn_proto(&G, it, NULL, 1);
        else if (it->kind == RN_IMPL) {
            for (int m = 0; m < it->nkids; m++)
                if (it->kids[m]->kind == RN_FN) emit_fn_proto(&G, it->kids[m], it->self_type, 1);
        }
    }
    fputc('\n', out);

    /* Function definitions */
    int test_count = 0;
    const char *tests[64];
    int has_main = 0;
    for (int i = 0; i < prog->nkids; i++) {
        rs_node_t *it = prog->kids[i];
        if (it->kind == RN_FN) {
            if (strcmp(it->name, "main") == 0) has_main = 1;
            if (it->flag_test && test_count < 64) tests[test_count++] = it->name;
            emit_fn_def(&G, it, NULL);
        } else if (it->kind == RN_IMPL) {
            for (int m = 0; m < it->nkids; m++)
                if (it->kids[m]->kind == RN_FN) emit_fn_def(&G, it->kids[m], it->self_type);
        }
    }

    /* Emit C main() entry point or #[test] harness */
    fputs("int main(int argc, char **argv) {\n", out);
    fputs("    rs_env_init(argc, argv);\n", out);
    if (ctx->test_mode) {
        fprintf(out, "    printf(\"running %d test(s)\\n\");\n", test_count);
        for (int i = 0; i < test_count; i++) {
            fprintf(out, "    printf(\"test %s ... \"); fflush(stdout);\n", tests[i]);
            fprintf(out, "    rs_fn_%s();\n", tests[i]);
            fprintf(out, "    printf(\"ok\\n\");\n");
        }
        fprintf(out, "    printf(\"\\ntest result: ok. %d passed; 0 failed; 0 ignored\\n\");\n", test_count);
        fputs("    return 0;\n}\n", out);
    } else if (has_main) {
        fputs("    rs_fn_main();\n    return 0;\n}\n", out);
    } else {
        fputs("    return 0;\n}\n", out);
    }
    return 0;
}
