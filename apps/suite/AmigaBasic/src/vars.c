#include "amigabasic.h"
#include "math68060.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

AbType ab_default_type_for(const AbState *st, const char *name)
{
    size_t n;
    if (!name || !*name) return AB_TYPE_SNG;
    n = strlen(name);
    switch (name[n - 1]) {
    case '%': return AB_TYPE_INT;
    case '&': return AB_TYPE_LNG;
    case '!': return AB_TYPE_SNG;
    case '#': return AB_TYPE_DBL;
    case '$': return AB_TYPE_STR;
    default: break;
    }
    if (isalpha((unsigned char)name[0])) {
        int idx = toupper((unsigned char)name[0]) - 'A';
        if (idx >= 0 && idx < 26 && st && st->def_types[idx] != AB_TYPE_NONE) {
            return st->def_types[idx];
        }
    }
    return AB_TYPE_SNG;
}

void ab_str_init(AbString *s)
{
    s->data = (char *)malloc(1);
    if (s->data) s->data[0] = '\0';
    s->len = 0;
    s->cap = s->data ? 1 : 0;
    s->is_field = 0;
    s->field_file = 0;
    s->field_off = 0;
    s->field_len = 0;
}

void ab_str_free(AbString *s)
{
    if (!s->is_field && s->data) free(s->data);
    s->data = NULL;
    s->len = 0;
    s->cap = 0;
    s->is_field = 0;
}

int ab_str_assign(AbState *st, AbString *s, const char *data, uint16_t len)
{
    char *nb;
    if (s->is_field) return ab_str_assign_field(st, s, data, len, 0);
    if (len > AB_MAX_STR_LEN) { ab_raise_error(st, AB_ERR_STR_TOO_LONG); return -1; }
    if (s->cap < len + 1) {
        uint16_t nc = (uint16_t)(len + 1);
        if (nc < 32) nc = 32;
        nb = (char *)realloc(s->data, nc);
        if (!nb) { ab_raise_error(st, AB_ERR_OUT_OF_STRING); return -1; }
        s->data = nb;
        s->cap = nc;
    }
    if (len > 0 && data) memcpy(s->data, data, len);
    s->data[len] = '\0';
    s->len = len;
    return 0;
}

int ab_str_assign_field(AbState *st, AbString *s, const char *data, uint16_t len, int rj)
{
    size_t tw, cp;
    if (s->is_field && s->field_file >= 1 && s->field_file <= AB_MAX_FILES) {
        AbFile *f = &st->files[s->field_file - 1];
        if (f->mode != AB_FMODE_RANDOM || !f->field_buf) { ab_raise_error(st, AB_ERR_BAD_FILE_NUM); return -1; }
        tw = s->field_len;
        cp = len < tw ? len : tw;
        memset(f->field_buf + s->field_off, ' ', tw);
        if (rj) memcpy(f->field_buf + s->field_off + (tw - cp), data, cp);
        else memcpy(f->field_buf + s->field_off, data, cp);
        s->data = (char *)(f->field_buf + s->field_off);
        s->len = (uint16_t)tw;
        return 0;
    }
    tw = s->len;
    if (tw == 0) return ab_str_assign(st, s, data, len);
    cp = len < tw ? len : tw;
    memset(s->data, ' ', tw);
    if (rj) memcpy(s->data + (tw - cp), data, cp);
    else memcpy(s->data, data, cp);
    s->data[tw] = '\0';
    return 0;
}

void ab_val_free(AbValue *v)
{
    if (v && v->type == AB_TYPE_STR && v->v.s.data) {
        free(v->v.s.data);
        v->v.s.data = NULL;
        v->v.s.len = 0;
    }
}

AbValue ab_val_int(int16_t x) { AbValue v; v.type = AB_TYPE_INT; v.v.i = x; return v; }
AbValue ab_val_lng(int32_t x) { AbValue v; v.type = AB_TYPE_LNG; v.v.l = x; return v; }
AbValue ab_val_sng(float x)   { AbValue v; v.type = AB_TYPE_SNG; v.v.f = x; return v; }
AbValue ab_val_dbl(double x)  { AbValue v; v.type = AB_TYPE_DBL; v.v.d = x; return v; }
AbValue ab_val_str(const char *data, uint16_t len)
{
    AbValue v;
    v.type = AB_TYPE_STR;
    v.v.s.len = len;
    v.v.s.data = (char *)malloc((size_t)len + 1);
    if (v.v.s.data) {
        if (len > 0 && data) memcpy(v.v.s.data, data, len);
        v.v.s.data[len] = '\0';
    } else v.v.s.len = 0;
    return v;
}

double ab_val_to_double(AbState *st, const AbValue *v)
{
    switch (v->type) {
    case AB_TYPE_INT: return (double)v->v.i;
    case AB_TYPE_LNG: return (double)v->v.l;
    case AB_TYPE_SNG: return (double)v->v.f;
    case AB_TYPE_DBL: return v->v.d;
    default: ab_raise_error(st, AB_ERR_TYPE_MISMATCH); return 0.0;
    }
}

int32_t ab_val_to_lng(AbState *st, const AbValue *v)
{
    double d = ab_val_to_double(st, v);
    if (d > 2147483647.5 || d < -2147483648.5) { ab_raise_error(st, AB_ERR_OVERFLOW); return 0; }
    return (int32_t)(d >= 0.0 ? ab_floor(d + 0.5) : ab_ceil(d - 0.5));
}

int16_t ab_val_to_int(AbState *st, const AbValue *v)
{
    int32_t l = ab_val_to_lng(st, v);
    if (l > 32767 || l < -32768) { ab_raise_error(st, AB_ERR_OVERFLOW); return 0; }
    return (int16_t)l;
}

float ab_val_to_sng(AbState *st, const AbValue *v)
{
    return (float)ab_val_to_double(st, v);
}

static size_t elem_sz(AbType t)
{
    switch (t) {
    case AB_TYPE_INT: return sizeof(int16_t);
    case AB_TYPE_LNG: return sizeof(int32_t);
    case AB_TYPE_SNG: return sizeof(float);
    case AB_TYPE_DBL: return sizeof(double);
    case AB_TYPE_STR: return sizeof(AbString);
    default:          return sizeof(float);
    }
}

static void free_one_var(AbVar *v)
{
    if (v->is_array && v->arr_data) {
        if (v->type == AB_TYPE_STR) {
            AbString *a = (AbString *)v->arr_data;
            size_t i;
            for (i = 0; i < v->total_elems; ++i) ab_str_free(&a[i]);
        }
        free(v->arr_data);
    } else if (!v->is_array && v->type == AB_TYPE_STR) {
        ab_str_free(&v->scalar.s);
    }
    free(v->name);
    free(v);
}

void ab_vars_free_list(AbVar *list)
{
    while (list) {
        AbVar *nx = list->next;
        free_one_var(list);
        list = nx;
    }
}

void ab_vars_clear_all(AbState *st, int keep_common)
{
    AbVar **pp = &st->globals;
    while (*pp) {
        AbVar *v = *pp;
        if (keep_common && v->is_common) pp = &v->next;
        else { *pp = v->next; free_one_var(v); }
    }
    while (st->call_sp > 0) {
        st->call_sp--;
        ab_vars_free_list(st->call_stack[st->call_sp].locals);
        ab_val_free(&st->call_stack[st->call_sp].func_ret);
    }
}

void ab_fns_clear(AbState *st)
{
    AbUserFn *fn = st->fns;
    while (fn) {
        AbUserFn *nx = fn->next;
        int i;
        free(fn->name);
        for (i = 0; i < fn->num_args; ++i) free(fn->args[i]);
        free(fn->expr);
        free(fn);
        fn = nx;
    }
    st->fns = NULL;
}

static AbVar *find_in_list(AbVar *list, const char *key)
{
    while (list) {
        if (ab_str_icmp(list->name, key) == 0) return list;
        list = list->next;
    }
    return NULL;
}

AbVar *ab_var_find_scoped(AbState *st, const char *name, int is_array)
{
    char key[136];
    AbVar *v;
    if (is_array) snprintf(key, sizeof(key), "%.128s()", name);
    else snprintf(key, sizeof(key), "%.132s", name);

    if (st->call_sp > 0) {
        v = find_in_list(st->call_stack[st->call_sp - 1].locals, key);
        if (v) return v;
    }
    v = find_in_list(st->globals, key);
    if (v && (st->call_sp == 0 || v->is_shared || v->is_const || is_array)) return v;
    return NULL;
}

AbVar *ab_var_create_local(AbState *st, const char *name, AbType type)
{
    AbVar *v;
    if (type == AB_TYPE_NONE) type = ab_default_type_for(st, name);
    v = (AbVar *)calloc(1, sizeof(AbVar));
    if (!v) { ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return NULL; }
    v->name = ab_strdup(name);
    v->type = type;
    if (type == AB_TYPE_STR) ab_str_init(&v->scalar.s);
    if (st->call_sp > 0) {
        v->next = st->call_stack[st->call_sp - 1].locals;
        st->call_stack[st->call_sp - 1].locals = v;
    } else {
        v->next = st->globals;
        st->globals = v;
    }
    return v;
}

AbVar *ab_var_get_or_create(AbState *st, const char *name, AbType type)
{
    AbVar *v = ab_var_find_scoped(st, name, 0);
    if (v) return v;
    return ab_var_create_local(st, name, type);
}

int ab_var_dim(AbState *st, const char *name, AbType type, int ndims,
               const int32_t *lb, const int32_t *ub, int is_shared)
{
    char key[136];
    AbVar *v;
    size_t total = 1;
    int d;
    if (ndims < 1 || ndims > AB_MAX_DIMS) { ab_raise_error(st, AB_ERR_SUBSCRIPT); return -1; }
    snprintf(key, sizeof(key), "%.128s()", name);
    if (ab_var_find_scoped(st, name, 1) != NULL) { ab_raise_error(st, AB_ERR_DUP_DEF); return -1; }
    if (type == AB_TYPE_NONE) type = ab_default_type_for(st, name);
    v = (AbVar *)calloc(1, sizeof(AbVar));
    if (!v) { ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }
    v->name = ab_strdup(key);
    v->type = type;
    v->is_array = 1;
    v->is_shared = (uint8_t)is_shared;
    v->num_dims = ndims;
    for (d = 0; d < ndims; ++d) {
        int32_t cnt = ub[d] - lb[d] + 1;
        if (cnt <= 0 || total > (16UL * 1024UL * 1024UL) / (size_t)cnt) {
            free(v->name); free(v);
            ab_raise_error(st, AB_ERR_SUBSCRIPT);
            return -1;
        }
        v->lbounds[d] = lb[d];
        v->ubounds[d] = ub[d];
        v->counts[d] = cnt;
        total *= (size_t)cnt;
    }
    v->total_elems = total;
    v->arr_data = calloc(total, elem_sz(type));
    if (!v->arr_data) { free(v->name); free(v); ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }
    if (type == AB_TYPE_STR) {
        AbString *a = (AbString *)v->arr_data;
        size_t i;
        for (i = 0; i < total; ++i) ab_str_init(&a[i]);
    }
    if (is_shared || st->call_sp == 0) {
        v->next = st->globals;
        st->globals = v;
    } else {
        v->next = st->call_stack[st->call_sp - 1].locals;
        st->call_stack[st->call_sp - 1].locals = v;
    }
    return 0;
}

int ab_var_erase(AbState *st, const char *name)
{
    char key[136];
    AbVar **pp;
    snprintf(key, sizeof(key), "%.128s()", name);
    pp = (st->call_sp > 0) ? &st->call_stack[st->call_sp - 1].locals : &st->globals;
    while (*pp) {
        if (ab_str_icmp((*pp)->name, key) == 0) {
            AbVar *v = *pp; *pp = v->next; free_one_var(v); return 0;
        }
        pp = &(*pp)->next;
    }
    pp = &st->globals;
    while (*pp) {
        if (ab_str_icmp((*pp)->name, key) == 0) {
            AbVar *v = *pp; *pp = v->next; free_one_var(v); return 0;
        }
        pp = &(*pp)->next;
    }
    ab_raise_error(st, AB_ERR_ILLEGAL_FUNC);
    return -1;
}

void *ab_var_elem_ptr(AbState *st, AbVar *var, int ndims, const int32_t *idxs)
{
    size_t idx = 0;
    int d;
    if (!var->is_array) return &var->scalar;
    if (ndims != var->num_dims) { ab_raise_error(st, AB_ERR_SUBSCRIPT); return NULL; }
    for (d = 0; d < ndims; ++d) {
        int32_t rel = idxs[d] - var->lbounds[d];
        if (rel < 0 || rel >= var->counts[d]) { ab_raise_error(st, AB_ERR_SUBSCRIPT); return NULL; }
        idx = idx * (size_t)var->counts[d] + (size_t)rel;
    }
    return (uint8_t *)var->arr_data + idx * elem_sz(var->type);
}

int ab_assign_value(AbState *st, AbVar *var, void *eptr, const AbValue *val)
{
    if (!var || !eptr || !val) return -1;
    switch (var->type) {
    case AB_TYPE_INT: *(int16_t *)eptr = ab_val_to_int(st, val); return st->err_trapped ? -1 : 0;
    case AB_TYPE_LNG: *(int32_t *)eptr = ab_val_to_lng(st, val); return st->err_trapped ? -1 : 0;
    case AB_TYPE_SNG: *(float *)eptr   = ab_val_to_sng(st, val); return st->err_trapped ? -1 : 0;
    case AB_TYPE_DBL: *(double *)eptr  = ab_val_to_double(st, val); return st->err_trapped ? -1 : 0;
    case AB_TYPE_STR:
        if (val->type != AB_TYPE_STR) { ab_raise_error(st, AB_ERR_TYPE_MISMATCH); return -1; }
        return ab_str_assign(st, (AbString *)eptr, val->v.s.data, val->v.s.len);
    default: return -1;
    }
}

AbValue ab_read_elem(AbVar *var, void *eptr)
{
    switch (var->type) {
    case AB_TYPE_INT: return ab_val_int(*(int16_t *)eptr);
    case AB_TYPE_LNG: return ab_val_lng(*(int32_t *)eptr);
    case AB_TYPE_SNG: return ab_val_sng(*(float *)eptr);
    case AB_TYPE_DBL: return ab_val_dbl(*(double *)eptr);
    case AB_TYPE_STR: {
        AbString *s = (AbString *)eptr;
        return ab_val_str(s->data ? s->data : "", s->len);
    }
    default: return ab_val_sng(0.0f);
    }
}

AbUserFn *ab_fn_find(AbState *st, const char *name)
{
    AbUserFn *fn = st->fns;
    while (fn) {
        if (ab_str_icmp(fn->name, name) == 0) return fn;
        fn = fn->next;
    }
    return NULL;
}

int ab_fn_define(AbState *st, const char *name, AbType ret_type, int na,
                 char **args, AbType *atypes, const char *expr)
{
    AbUserFn *fn = ab_fn_find(st, name);
    int i;
    if (!fn) {
        fn = (AbUserFn *)calloc(1, sizeof(AbUserFn));
        if (!fn) { ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }
        fn->name = ab_strdup(name);
        fn->next = st->fns;
        st->fns = fn;
    } else {
        for (i = 0; i < fn->num_args; ++i) free(fn->args[i]);
        free(fn->expr);
    }
    fn->ret_type = ret_type == AB_TYPE_NONE ? ab_default_type_for(st, name) : ret_type;
    fn->num_args = na;
    for (i = 0; i < na; ++i) {
        fn->args[i] = ab_strdup(args[i]);
        fn->arg_types[i] = atypes[i] == AB_TYPE_NONE ? ab_default_type_for(st, args[i]) : atypes[i];
    }
    fn->expr = ab_strdup(expr);
    return 0;
}
