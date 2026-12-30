/* Clean-room Borland Pascal 7.0 + Free Pascal type/symbol/scope system. */
#include "pas_common.h"

pas_type_t *pas_type_new(pas_ctx_t *ctx, pas_type_kind_t k, const char *name, uint32_t size) {
    pas_type_t *t = (pas_type_t *)pas_zalloc(sizeof(pas_type_t));
    t->kind = k;
    if (name) pas_strncpy(t->name, name, sizeof(t->name));
    t->size = size;
    t->next = ctx->all_types;
    ctx->all_types = t;
    return t;
}

static uint32_t align4(uint32_t n) { return (n + 3U) & ~3U; }

static pas_type_t *reg_builtin_type(pas_ctx_t *ctx, pas_type_kind_t k, const char *name,
                                    uint32_t size, bool is_signed) {
    pas_type_t *t = pas_type_new(ctx, k, name, size);
    t->is_signed = is_signed;
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, name, t);
    return t;
}

void pas_types_init(pas_ctx_t *ctx) {
    ctx->global_scope = (pas_scope_t *)pas_zalloc(sizeof(pas_scope_t));
    ctx->cur_scope = ctx->global_scope;

    ctx->ty_void     = pas_type_new(ctx, TY_VOID, "void", 0);
    ctx->ty_bool     = reg_builtin_type(ctx, TY_BOOL, "Boolean", 1, false);
    ctx->ty_char     = reg_builtin_type(ctx, TY_CHAR, "Char", 1, false);
    ctx->ty_byte     = reg_builtin_type(ctx, TY_BYTE, "Byte", 1, false);
    ctx->ty_shortint = reg_builtin_type(ctx, TY_SHORTINT, "ShortInt", 1, true);
    ctx->ty_smallint = reg_builtin_type(ctx, TY_SMALLINT, "SmallInt", 2, true);
    ctx->ty_word     = reg_builtin_type(ctx, TY_WORD, "Word", 2, false);
    ctx->ty_longint  = reg_builtin_type(ctx, TY_LONGINT, "LongInt", 4, true);
    ctx->ty_cardinal = reg_builtin_type(ctx, TY_CARDINAL, "Cardinal", 4, false);
    ctx->ty_single   = reg_builtin_type(ctx, TY_SINGLE, "Single", 4, true);
    ctx->ty_double   = reg_builtin_type(ctx, TY_DOUBLE, "Double", 8, true);
    ctx->ty_shortstr = pas_type_shortstr(ctx, 255);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "ShortString", ctx->ty_shortstr);
    ctx->ty_ansistr  = reg_builtin_type(ctx, TY_ANSISTRING, "AnsiString", 4, false);
    ctx->ty_pchar    = reg_builtin_type(ctx, TY_PCHAR, "PChar", 4, false);
    ctx->ty_pchar->base = ctx->ty_char;
    ctx->ty_pointer  = reg_builtin_type(ctx, TY_POINTER, "Pointer", 4, false);
    ctx->ty_pointer->base = ctx->ty_void;
    ctx->ty_text     = reg_builtin_type(ctx, TY_TEXT, "Text", 288, false);
    ctx->ty_file     = reg_builtin_type(ctx, TY_FILE_UNTYPED, "File", 288, false);
    ctx->ty_charset  = pas_type_set(ctx, ctx->ty_char);
    ctx->ty_intset   = pas_type_set(ctx, ctx->ty_byte);

    /* Type aliases for BP7 + FPC compatibility */
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "Integer", ctx->ty_longint);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "Int64", ctx->ty_longint);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "LongWord", ctx->ty_cardinal);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "DWord", ctx->ty_cardinal);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "UInt32", ctx->ty_cardinal);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "Int32", ctx->ty_longint);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "PtrUInt", ctx->ty_cardinal);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "PtrInt", ctx->ty_longint);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "Real", ctx->ty_double);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "Extended", ctx->ty_double);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "TextFile", ctx->ty_text);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "ByteBool", ctx->ty_bool);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "LongBool", ctx->ty_bool);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "AnsiChar", ctx->ty_char);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "PAnsiChar", ctx->ty_pchar);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "Comp", ctx->ty_double);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "TDateTime", ctx->ty_double);

    /* Built-in standard boolean/pointer constants */
    pas_sym_t *s_maxint = pas_sym_add(ctx, ctx->global_scope, SYM_CONST, "MaxInt", ctx->ty_longint);
    s_maxint->c_ival = 2147483647;
    pas_sym_t *s_maxlong = pas_sym_add(ctx, ctx->global_scope, SYM_CONST, "MaxLongInt", ctx->ty_longint);
    s_maxlong->c_ival = 2147483647;
    pas_sym_t *s_pi = pas_sym_add(ctx, ctx->global_scope, SYM_CONST, "Pi", ctx->ty_double);
    s_pi->is_const_real = true;
    s_pi->c_fval = 3.14159265358979323846;

    /* Pre-built FPC base classes TObject & Exception so RTTI/try..except always work */
    ctx->ty_tobject = pas_type_object(ctx, "TObject", NULL, true);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "TObject", ctx->ty_tobject);

    ctx->ty_exception = pas_type_object(ctx, "Exception", ctx->ty_tobject, true);
    pas_type_add_field(ctx->ty_exception, "Message", ctx->ty_ansistr);
    pas_sym_add(ctx, ctx->global_scope, SYM_TYPE, "Exception", ctx->ty_exception);
}

pas_type_t *pas_type_shortstr(pas_ctx_t *ctx, uint32_t max_len) {
    if (max_len == 0) max_len = 255;
    if (max_len > 255) max_len = 255;
    char nm[32];
    snprintf(nm, sizeof(nm), "string[%u]", (unsigned)max_len);
    pas_type_t *t = pas_type_new(ctx, TY_SHORTSTRING, nm, max_len + 1);
    t->str_max = max_len;
    return t;
}

pas_type_t *pas_type_ptr(pas_ctx_t *ctx, pas_type_t *base) {
    pas_type_t *t = pas_type_new(ctx, TY_POINTER, "Pointer", 4);
    t->base = base ? base : ctx->ty_void;
    return t;
}

pas_type_t *pas_type_array(pas_ctx_t *ctx, int32_t lo, int32_t hi, pas_type_t *elem) {
    int32_t cnt = (hi >= lo) ? (hi - lo + 1) : 1;
    uint32_t esz = elem ? elem->size : 4;
    if (esz == 0) esz = 4;
    pas_type_t *t = pas_type_new(ctx, TY_ARRAY, "array", (uint32_t)cnt * esz);
    t->arr_lo = lo;
    t->arr_hi = hi;
    t->base = elem;
    return t;
}

pas_type_t *pas_type_file(pas_ctx_t *ctx, pas_type_t *elem) {
    pas_type_t *t = pas_type_new(ctx, elem ? TY_FILE_TYPED : TY_FILE_UNTYPED, "file", 288);
    t->base = elem;
    return t;
}

pas_type_t *pas_type_set(pas_ctx_t *ctx, pas_type_t *elem) {
    pas_type_t *t = pas_type_new(ctx, TY_SET, "set", 32);
    t->base = elem;
    return t;
}

pas_type_t *pas_type_object(pas_ctx_t *ctx, const char *name, pas_type_t *parent, bool is_class) {
    pas_type_t *t = pas_type_new(ctx, is_class ? TY_CLASS : TY_OBJECT, name, is_class ? 4 : 0);
    t->parent = parent;
    snprintf(t->c_label, sizeof(t->c_label), "_bp7_vmt_%s_%d",
             (name && name[0]) ? name : "anon", (int)++ctx->sym_seq);

    if (parent) {
        /* Copy inherited fields */
        for (int32_t i = 0; i < parent->field_cnt; i++) {
            if (t->field_cnt >= t->field_cap) {
                int32_t nc = t->field_cap ? t->field_cap * 2 : 16;
                t->fields = (pas_field_t *)realloc(t->fields, (size_t)nc * sizeof(pas_field_t));
                t->field_cap = nc;
            }
            t->fields[t->field_cnt++] = parent->fields[i];
        }
        /* Copy inherited methods (same VMT slots!) */
        for (int32_t i = 0; i < parent->method_cnt; i++) {
            if (t->method_cnt >= t->method_cap) {
                int32_t nc = t->method_cap ? t->method_cap * 2 : 16;
                t->methods = (pas_method_t *)realloc(t->methods, (size_t)nc * sizeof(pas_method_t));
                t->method_cap = nc;
            }
            t->methods[t->method_cnt++] = parent->methods[i];
        }
        /* Copy inherited properties */
        for (int32_t i = 0; i < parent->prop_cnt; i++) {
            if (t->prop_cnt >= t->prop_cap) {
                int32_t nc = t->prop_cap ? t->prop_cap * 2 : 16;
                t->props = (pas_prop_t *)realloc(t->props, (size_t)nc * sizeof(pas_prop_t));
                t->prop_cap = nc;
            }
            t->props[t->prop_cnt++] = parent->props[i];
        }
        t->has_vmt = parent->has_vmt;
        t->vmt_slot_count = parent->vmt_slot_count;
        t->instance_size = parent->instance_size;
        if (!is_class) t->size = parent->size;
    } else {
        if (is_class) {
            t->has_vmt = true;
            t->instance_size = 4; /* offset 0 = VMT pointer */
        } else {
            t->instance_size = 0;
            t->size = 0;
        }
    }
    return t;
}

static void object_ensure_vmt_slot0(pas_type_t *t) {
    if (t->has_vmt) return;
    t->has_vmt = true;
    /* Reserve offset 0 for VMT pointer; shift existing fields up by 4 */
    for (int32_t i = 0; i < t->field_cnt; i++) {
        t->fields[i].offset += 4;
    }
    t->instance_size += 4;
    if (t->kind == TY_OBJECT) t->size = align4(t->instance_size);
}

void pas_type_add_field(pas_type_t *t, const char *name, pas_type_t *ft) {
    if (t->field_cnt >= t->field_cap) {
        int32_t nc = t->field_cap ? t->field_cap * 2 : 16;
        t->fields = (pas_field_t *)realloc(t->fields, (size_t)nc * sizeof(pas_field_t));
        t->field_cap = nc;
    }
    uint32_t fsz = ft ? ft->size : 4;
    if (fsz >= 2 && (t->instance_size & 1U)) t->instance_size++;
    if (fsz >= 4 && (t->instance_size & 3U)) t->instance_size = align4(t->instance_size);
    pas_field_t *f = &t->fields[t->field_cnt++];
    pas_strncpy(f->name, name, sizeof(f->name));
    f->type = ft;
    f->offset = (t->kind == TY_RECORD) ? t->size : t->instance_size;
    if (t->kind == TY_RECORD) {
        if (fsz >= 2 && (t->size & 1U)) t->size++;
        if (fsz >= 4 && (t->size & 3U)) t->size = align4(t->size);
        f->offset = t->size;
        t->size += fsz;
        t->instance_size = t->size;
    } else {
        t->instance_size += fsz;
        if (t->kind == TY_OBJECT) t->size = align4(t->instance_size);
    }
}

pas_field_t *pas_type_find_field(pas_type_t *t, const char *name) {
    if (!t) return NULL;
    for (int32_t i = 0; i < t->field_cnt; i++) {
        if (pas_stricmp(t->fields[i].name, name) == 0) return &t->fields[i];
    }
    return NULL;
}

pas_method_t *pas_type_find_method_in(pas_type_t *t, const char *name) {
    if (!t) return NULL;
    for (int32_t i = t->method_cnt - 1; i >= 0; i--) {
        if (t->methods[i].owner == t && pas_stricmp(t->methods[i].name, name) == 0) {
            return &t->methods[i];
        }
    }
    return NULL;
}

pas_method_t *pas_type_find_method(pas_type_t *t, const char *name) {
    if (!t) return NULL;
    for (int32_t i = t->method_cnt - 1; i >= 0; i--) {
        if (pas_stricmp(t->methods[i].name, name) == 0) return &t->methods[i];
    }
    return NULL;
}

pas_method_t *pas_type_add_method(pas_type_t *t, const char *name, pas_sym_t *sym,
                                  bool is_virt, bool is_ctor, bool is_dtor, bool is_override) {
    if (is_virt || is_override) object_ensure_vmt_slot0(t);
    /* Check if overriding an existing virtual slot */
    int32_t slot = -1;
    pas_method_t *prev = pas_type_find_method(t, name);
    if (prev && prev->is_virtual && (is_override || is_virt || (t->kind == TY_OBJECT && prev->owner != t))) {
        slot = prev->vmt_slot;
        is_virt = true;
    } else if (is_virt) {
        slot = t->vmt_slot_count++;
    }
    /* Reuse entry if overriding in same type, else append */
    pas_method_t *m = NULL;
    if (prev && prev->owner == t) {
        m = prev;
    } else if (prev && slot >= 0) {
        m = prev; /* Update inherited slot pointer to derived override */
    } else {
        if (t->method_cnt >= t->method_cap) {
            int32_t nc = t->method_cap ? t->method_cap * 2 : 16;
            t->methods = (pas_method_t *)realloc(t->methods, (size_t)nc * sizeof(pas_method_t));
            t->method_cap = nc;
        }
        m = &t->methods[t->method_cnt++];
    }
    pas_strncpy(m->name, name, sizeof(m->name));
    m->sym = sym;
    m->vmt_slot = slot;
    m->is_virtual = is_virt;
    m->is_ctor = is_ctor;
    m->is_dtor = is_dtor;
    m->is_override = is_override;
    m->owner = t;
    return m;
}

pas_prop_t *pas_type_find_prop(pas_type_t *t, const char *name) {
    if (!t) return NULL;
    for (int32_t i = t->prop_cnt - 1; i >= 0; i--) {
        if (pas_stricmp(t->props[i].name, name) == 0) return &t->props[i];
    }
    return NULL;
}

bool pas_type_is_int(const pas_type_t *t) {
    if (!t) return false;
    return t->kind == TY_BYTE || t->kind == TY_SHORTINT || t->kind == TY_SMALLINT ||
           t->kind == TY_WORD || t->kind == TY_LONGINT || t->kind == TY_CARDINAL ||
           t->kind == TY_ENUM || t->kind == TY_SUBRANGE;
}

bool pas_type_is_real(const pas_type_t *t) {
    return t && (t->kind == TY_SINGLE || t->kind == TY_DOUBLE);
}

bool pas_type_is_str(const pas_type_t *t) {
    return t && (t->kind == TY_SHORTSTRING || t->kind == TY_ANSISTRING);
}

bool pas_type_is_num(const pas_type_t *t) {
    return pas_type_is_int(t) || pas_type_is_real(t);
}

bool pas_type_is_ord(const pas_type_t *t) {
    return pas_type_is_int(t) || (t && (t->kind == TY_BOOL || t->kind == TY_CHAR));
}

bool pas_type_is_ptr_like(const pas_type_t *t) {
    return t && (t->kind == TY_POINTER || t->kind == TY_PCHAR || t->kind == TY_CLASS || t->kind == TY_PROC);
}

bool pas_type_compat_class(const pas_type_t *sub, const pas_type_t *sup) {
    if (!sub || !sup) return false;
    const pas_type_t *c = sub;
    while (c) {
        if (c == sup) return true;
        c = c->parent;
    }
    return false;
}

pas_scope_t *pas_scope_push(pas_ctx_t *ctx, pas_sym_t *owner_proc) {
    pas_scope_t *sc = (pas_scope_t *)pas_zalloc(sizeof(pas_scope_t));
    sc->parent = ctx->cur_scope;
    sc->owner_proc = owner_proc;
    sc->depth = ctx->cur_scope ? (ctx->cur_scope->depth + 1) : 0;
    ctx->cur_scope = sc;
    return sc;
}

void pas_scope_pop(pas_ctx_t *ctx) {
    if (ctx->cur_scope && ctx->cur_scope->parent) {
        ctx->cur_scope = ctx->cur_scope->parent;
    }
}

pas_sym_t *pas_sym_add(pas_ctx_t *ctx, pas_scope_t *sc, pas_sym_kind_t k, const char *name, pas_type_t *t) {
    (void)ctx;
    pas_sym_t *s = (pas_sym_t *)pas_zalloc(sizeof(pas_sym_t));
    s->kind = k;
    pas_strncpy(s->name, name, sizeof(s->name));
    s->type = t;
    s->depth = sc->depth;
    s->vmt_slot = -1;
    s->next = sc->syms;
    sc->syms = s;
    return s;
}

pas_sym_t *pas_sym_find_in(pas_scope_t *sc, const char *name) {
    for (pas_sym_t *s = sc ? sc->syms : NULL; s; s = s->next) {
        if (pas_stricmp(s->name, name) == 0) return s;
    }
    return NULL;
}

pas_sym_t *pas_sym_find(pas_ctx_t *ctx, const char *name) {
    for (pas_scope_t *sc = ctx->cur_scope; sc; sc = sc->parent) {
        pas_sym_t *s = pas_sym_find_in(sc, name);
        if (s) return s;
    }
    return NULL;
}

void pas_track_global(pas_ctx_t *ctx, pas_sym_t *s) {
    if (ctx->glob_cnt >= ctx->glob_cap) {
        int32_t nc = ctx->glob_cap ? ctx->glob_cap * 2 : 64;
        ctx->glob_list = (pas_sym_t **)realloc(ctx->glob_list, (size_t)nc * sizeof(pas_sym_t *));
        ctx->glob_cap = nc;
    }
    ctx->glob_list[ctx->glob_cnt++] = s;
}

void pas_track_proc(pas_ctx_t *ctx, pas_sym_t *s) {
    if (!ctx->all_procs) {
        ctx->all_procs = ctx->all_procs_tail = s;
    } else {
        ctx->all_procs_tail->all_proc_next = s;
        ctx->all_procs_tail = s;
    }
}

#ifdef __unix__
#include <sys/stat.h>
#endif

static bool file_readable(const char *p) {
#ifdef __unix__
    struct stat st;
    if (stat(p, &st) != 0) return false;
    if (!S_ISREG(st.st_mode)) return false;
#endif
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

char *pas_find_file(pas_ctx_t *ctx, const char *name, const char *ext, const char *cur_file, char *out, size_t cap) {
    char cand[PAS_MAX_STR + 256];
    if (file_readable(name)) { pas_strncpy(out, name, cap); return out; }

    /* Same directory as current file */
    if (cur_file) {
        const char *sl = strrchr(cur_file, '/');
        if (sl) {
            size_t dl = (size_t)(sl - cur_file);
            char dir[PAS_MAX_STR];
            if (dl >= sizeof(dir)) dl = sizeof(dir) - 1;
            memcpy(dir, cur_file, dl); dir[dl] = '\0';
            snprintf(cand, sizeof(cand), "%s/%s", dir, name);
            if (file_readable(cand)) { pas_strncpy(out, cand, cap); return out; }
            if (ext) {
                snprintf(cand, sizeof(cand), "%s/%s%s", dir, name, ext);
                if (file_readable(cand)) { pas_strncpy(out, cand, cap); return out; }
                /* Lowercase variant */
                char lc[128]; size_t j = 0;
                while (name[j] && j + 1 < sizeof(lc)) { lc[j] = (char)tolower((unsigned char)name[j]); j++; }
                lc[j] = '\0';
                snprintf(cand, sizeof(cand), "%s/%s%s", dir, lc, ext);
                if (file_readable(cand)) { pas_strncpy(out, cand, cap); return out; }
            }
        }
    }

    /* Search -Fu / unit_paths */
    for (int i = 0; i < ctx->unit_path_cnt; i++) {
        snprintf(cand, sizeof(cand), "%s/%s", ctx->unit_paths[i], name);
        if (file_readable(cand)) { pas_strncpy(out, cand, cap); return out; }
        if (ext) {
            snprintf(cand, sizeof(cand), "%s/%s%s", ctx->unit_paths[i], name, ext);
            if (file_readable(cand)) { pas_strncpy(out, cand, cap); return out; }
            char lc[128]; size_t j = 0;
            while (name[j] && j + 1 < sizeof(lc)) { lc[j] = (char)tolower((unsigned char)name[j]); j++; }
            lc[j] = '\0';
            snprintf(cand, sizeof(cand), "%s/%s%s", ctx->unit_paths[i], lc, ext);
            if (file_readable(cand)) { pas_strncpy(out, cand, cap); return out; }
        }
    }

    /* Search -Fi / inc_paths */
    for (int i = 0; i < ctx->inc_path_cnt; i++) {
        snprintf(cand, sizeof(cand), "%s/%s", ctx->inc_paths[i], name);
        if (file_readable(cand)) { pas_strncpy(out, cand, cap); return out; }
        if (ext) {
            snprintf(cand, sizeof(cand), "%s/%s%s", ctx->inc_paths[i], name, ext);
            if (file_readable(cand)) { pas_strncpy(out, cand, cap); return out; }
            char lc[128]; size_t j = 0;
            while (name[j] && j + 1 < sizeof(lc)) { lc[j] = (char)tolower((unsigned char)name[j]); j++; }
            lc[j] = '\0';
            snprintf(cand, sizeof(cand), "%s/%s%s", ctx->inc_paths[i], lc, ext);
            if (file_readable(cand)) { pas_strncpy(out, cand, cap); return out; }
        }
    }
    return NULL;
}

pas_node_t *pas_node_new(pas_node_kind_t k, int32_t line) {
    pas_node_t *n = (pas_node_t *)pas_zalloc(sizeof(pas_node_t));
    n->kind = k;
    n->line = line;
    return n;
}

void pas_node_push(pas_node_t *n, pas_node_t *child) {
    if (n->list_cnt >= n->list_cap) {
        int32_t nc = n->list_cap ? n->list_cap * 2 : 8;
        n->list = (pas_node_t **)realloc(n->list, (size_t)nc * sizeof(pas_node_t *));
        n->list_cap = nc;
    }
    n->list[n->list_cnt++] = child;
}
