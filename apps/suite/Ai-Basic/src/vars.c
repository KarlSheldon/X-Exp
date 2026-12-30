#include "abasic.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ab_str_init(AbString *s)
{
    s->hdr.len = 0;
    s->hdr.data = (char *)malloc(1);
    if (s->hdr.data) s->hdr.data[0] = '\0';
    s->cap = s->hdr.data ? 1 : 0;
    s->is_field = 0;
    s->field_file = 0;
    s->field_off = 0;
    s->field_len = 0;
}

void ab_str_free(AbString *s)
{
    if (!s->is_field && s->hdr.data) {
        free(s->hdr.data);
    }
    s->hdr.data = NULL;
    s->hdr.len = 0;
    s->cap = 0;
    s->is_field = 0;
}

int ab_str_assign(AbState *st, AbString *s, const char *data, uint16_t len)
{
    char *nbuf;
    if (s->is_field) {
        return ab_str_assign_field_mode(st, s, data, len, 0);
    }
    if (len > ABASIC_MAX_STR_LEN) {
        ab_raise_error(st, ERR_STRING_TOO_LONG);
        return -1;
    }
    if (s->cap < len + 1) {
        uint16_t new_cap = (uint16_t)(len + 1);
        if (new_cap < 32) new_cap = 32;
        nbuf = (char *)realloc(s->hdr.data, new_cap);
        if (!nbuf) {
            ab_raise_error(st, ERR_OUT_OF_MEMORY);
            return -1;
        }
        s->hdr.data = nbuf;
        s->cap = new_cap;
    }
    if (len > 0 && data) {
        memcpy(s->hdr.data, data, len);
    }
    s->hdr.data[len] = '\0';
    s->hdr.len = len;
    return 0;
}

/* LSET (right_justify == 0) / RSET (right_justify == 1) on FIELD or normal strings */
int ab_str_assign_field_mode(AbState *st, AbString *s, const char *data,
                             uint16_t len, int right_justify)
{
    size_t target_len;
    size_t copy_len;
    if (s->is_field && s->field_file >= 1 && s->field_file <= ABASIC_MAX_FILES) {
        AbFile *f = &st->files[s->field_file - 1];
        if (f->mode != AB_FMODE_RANDOM || !f->field_buf) {
            ab_raise_error(st, ERR_BAD_FILE_NUM);
            return -1;
        }
        target_len = s->field_len;
        copy_len = len < target_len ? len : target_len;
        memset(f->field_buf + s->field_off, ' ', target_len);
        if (right_justify) {
            memcpy(f->field_buf + s->field_off + (target_len - copy_len),
                   data, copy_len);
        } else {
            memcpy(f->field_buf + s->field_off, data, copy_len);
        }
        s->hdr.data = (char *)(f->field_buf + s->field_off);
        s->hdr.len = (uint16_t)target_len;
        return 0;
    }
    /* Non-field string: overwrite within current length, padded with spaces */
    target_len = s->hdr.len;
    if (target_len == 0) {
        return ab_str_assign(st, s, data, len);
    }
    copy_len = len < target_len ? len : target_len;
    memset(s->hdr.data, ' ', target_len);
    if (right_justify) {
        memcpy(s->hdr.data + (target_len - copy_len), data, copy_len);
    } else {
        memcpy(s->hdr.data, data, copy_len);
    }
    s->hdr.data[target_len] = '\0';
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

AbValue ab_val_int(int32_t x)
{
    AbValue v;
    v.type = AB_TYPE_INT;
    v.v.i = x;
    return v;
}

AbValue ab_val_sng(float x)
{
    AbValue v;
    v.type = AB_TYPE_SNG;
    v.v.f = x;
    return v;
}

AbValue ab_val_dbl(double x)
{
    AbValue v;
    v.type = AB_TYPE_DBL;
    v.v.d = x;
    return v;
}

AbValue ab_val_str_copy(const char *data, uint16_t len)
{
    AbValue v;
    v.type = AB_TYPE_STR;
    v.v.s.len = len;
    v.v.s.data = (char *)malloc((size_t)len + 1);
    if (v.v.s.data) {
        if (len > 0 && data) memcpy(v.v.s.data, data, len);
        v.v.s.data[len] = '\0';
    } else {
        v.v.s.len = 0;
    }
    return v;
}

double ab_val_to_double(AbState *st, const AbValue *v)
{
    switch (v->type) {
    case AB_TYPE_INT: return (double)v->v.i;
    case AB_TYPE_SNG: return (double)v->v.f;
    case AB_TYPE_DBL: return v->v.d;
    default:
        ab_raise_error(st, ERR_TYPE_MISMATCH);
        return 0.0;
    }
}

float ab_val_to_sng(AbState *st, const AbValue *v)
{
    return (float)ab_val_to_double(st, v);
}

int32_t ab_val_to_int(AbState *st, const AbValue *v)
{
    double d = ab_val_to_double(st, v);
    if (d > 2147483647.5 || d < -2147483648.5) {
        ab_raise_error(st, ERR_INT_OVERFLOW);
        return 0;
    }
    /* ABasiC rounds to nearest integer when assigning to % */
    if (d >= 0.0) return (int32_t)floor(d + 0.5);
    return (int32_t)ceil(d - 0.5);
}

static void free_var_storage(AbVar *var)
{
    if (var->is_array && var->arr_data) {
        if (var->type == AB_TYPE_STR) {
            AbString *arr = (AbString *)var->arr_data;
            size_t i;
            for (i = 0; i < var->total_elems; ++i) ab_str_free(&arr[i]);
        }
        free(var->arr_data);
        var->arr_data = NULL;
    } else if (!var->is_array && var->type == AB_TYPE_STR) {
        ab_str_free(&var->scalar.s);
    }
    free(var->name);
    free(var);
}

void ab_vars_clear(AbState *st, int keep_common)
{
    AbVar **pp = &st->vars;
    while (*pp) {
        AbVar *v = *pp;
        if (keep_common && v->is_common) {
            pp = &v->next;
        } else {
            *pp = v->next;
            free_var_storage(v);
        }
    }
}

void ab_fns_clear(AbState *st)
{
    AbUserFn *fn = st->fns;
    while (fn) {
        AbUserFn *next = fn->next;
        int i;
        free(fn->name);
        for (i = 0; i < fn->num_args; ++i) free(fn->args[i]);
        free(fn->expr);
        free(fn);
        fn = next;
    }
    st->fns = NULL;
}

AbVar *ab_var_find(AbState *st, const char *name)
{
    AbVar *v = st->vars;
    while (v) {
        if (ab_str_icmp(v->name, name) == 0) return v;
        v = v->next;
    }
    return NULL;
}

static AbType infer_default_type(const char *name)
{
    size_t n = strlen(name);
    if (n == 0) return AB_TYPE_SNG;
    switch (name[n - 1]) {
    case '%': return AB_TYPE_INT;
    case '!': return AB_TYPE_SNG;
    case '#': return AB_TYPE_DBL;
    case '$': return AB_TYPE_STR;
    default:  return AB_TYPE_SNG; /* ABasiC default is single-precision */
    }
}

/* Normalizes scalar/array lookup key so X and X! map to the same type if explicit */
AbVar *ab_var_get_or_create(AbState *st, const char *name, AbType type)
{
    AbVar *v = ab_var_find(st, name);
    if (v) return v;
    if (type == AB_TYPE_NONE) type = infer_default_type(name);
    v = (AbVar *)calloc(1, sizeof(AbVar));
    if (!v) {
        ab_raise_error(st, ERR_OUT_OF_MEMORY);
        return NULL;
    }
    v->name = ab_strdup(name);
    v->type = type;
    if (type == AB_TYPE_STR) {
        ab_str_init(&v->scalar.s);
    }
    v->next = st->vars;
    st->vars = v;
    return v;
}

static size_t elem_size(AbType t)
{
    switch (t) {
    case AB_TYPE_INT: return sizeof(int32_t);
    case AB_TYPE_SNG: return sizeof(float);
    case AB_TYPE_DBL: return sizeof(double);
    case AB_TYPE_STR: return sizeof(AbString);
    default:          return sizeof(float);
    }
}

int ab_var_dim(AbState *st, const char *name, AbType type,
               int num_dims, const int32_t *ubounds)
{
    char arr_key[128];
    AbVar *v;
    size_t total = 1;
    int d;
    if (num_dims < 1 || num_dims > ABASIC_MAX_DIMS) {
        ab_raise_error(st, ERR_SUBSCRIPT);
        return -1;
    }
    /* Arrays live in separate namespace suffixing "(A)" to distinguish A from A() */
    snprintf(arr_key, sizeof(arr_key), "%s()", name);
    if (ab_var_find(st, arr_key) != NULL) {
        ab_raise_error(st, ERR_DUP_ARRAY);
        return -1;
    }
    if (type == AB_TYPE_NONE) type = infer_default_type(name);
    v = (AbVar *)calloc(1, sizeof(AbVar));
    if (!v) {
        ab_raise_error(st, ERR_OUT_OF_MEMORY);
        return -1;
    }
    v->name = ab_strdup(arr_key);
    v->type = type;
    v->is_array = 1;
    v->num_dims = num_dims;
    for (d = 0; d < num_dims; ++d) {
        int32_t count;
        if (ubounds[d] < st->option_base) {
            free(v->name);
            free(v);
            ab_raise_error(st, ERR_SUBSCRIPT);
            return -1;
        }
        count = ubounds[d] - st->option_base + 1;
        if (count <= 0 || total > (1024UL * 1024UL * 16UL) / (size_t)count) {
            free(v->name);
            free(v);
            ab_raise_error(st, ERR_OUT_OF_MEMORY);
            return -1;
        }
        v->dims[d] = count;
        total *= (size_t)count;
    }
    v->total_elems = total;
    v->arr_data = calloc(total, elem_size(type));
    if (!v->arr_data) {
        free(v->name);
        free(v);
        ab_raise_error(st, ERR_OUT_OF_MEMORY);
        return -1;
    }
    if (type == AB_TYPE_STR) {
        AbString *arr = (AbString *)v->arr_data;
        size_t i;
        for (i = 0; i < total; ++i) ab_str_init(&arr[i]);
    }
    v->next = st->vars;
    st->vars = v;
    return 0;
}

int ab_var_erase(AbState *st, const char *name)
{
    char arr_key[128];
    AbVar **pp = &st->vars;
    snprintf(arr_key, sizeof(arr_key), "%s()", name);
    while (*pp) {
        AbVar *v = *pp;
        if (ab_str_icmp(v->name, arr_key) == 0) {
            *pp = v->next;
            free_var_storage(v);
            return 0;
        }
        pp = &v->next;
    }
    ab_raise_error(st, ERR_ILLEGAL_FUNC);
    return -1;
}

void *ab_var_elem_ptr(AbState *st, AbVar *var, int num_dims,
                      const int32_t *indices, int auto_dim)
{
    size_t idx = 0;
    int d;
    if (!var->is_array) return &var->scalar;
    if (!var->arr_data) {
        if (!auto_dim) {
            ab_raise_error(st, ERR_SUBSCRIPT);
            return NULL;
        }
    }
    if (num_dims != var->num_dims) {
        ab_raise_error(st, ERR_SUBSCRIPT);
        return NULL;
    }
    for (d = 0; d < num_dims; ++d) {
        int32_t rel = indices[d] - st->option_base;
        if (rel < 0 || rel >= var->dims[d]) {
            ab_raise_error(st, ERR_SUBSCRIPT);
            return NULL;
        }
        idx = idx * (size_t)var->dims[d] + (size_t)rel;
    }
    return (uint8_t *)var->arr_data + idx * elem_size(var->type);
}

int ab_assign_value(AbState *st, AbVar *var, void *elem_ptr, const AbValue *val)
{
    if (!var || !elem_ptr || !val) return -1;
    switch (var->type) {
    case AB_TYPE_INT:
        *(int32_t *)elem_ptr = ab_val_to_int(st, val);
        return st->err_trapped ? -1 : 0;
    case AB_TYPE_SNG:
        *(float *)elem_ptr = ab_val_to_sng(st, val);
        return st->err_trapped ? -1 : 0;
    case AB_TYPE_DBL:
        *(double *)elem_ptr = ab_val_to_double(st, val);
        return st->err_trapped ? -1 : 0;
    case AB_TYPE_STR:
        if (val->type != AB_TYPE_STR) {
            ab_raise_error(st, ERR_TYPE_MISMATCH);
            return -1;
        }
        return ab_str_assign(st, (AbString *)elem_ptr,
                             val->v.s.data, val->v.s.len);
    default:
        return -1;
    }
}

AbValue ab_read_elem(AbVar *var, void *elem_ptr)
{
    switch (var->type) {
    case AB_TYPE_INT: return ab_val_int(*(int32_t *)elem_ptr);
    case AB_TYPE_SNG: return ab_val_sng(*(float *)elem_ptr);
    case AB_TYPE_DBL: return ab_val_dbl(*(double *)elem_ptr);
    case AB_TYPE_STR: {
        AbString *s = (AbString *)elem_ptr;
        return ab_val_str_copy(s->hdr.data ? s->hdr.data : "", s->hdr.len);
    }
    default:
        return ab_val_sng(0.0f);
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

int ab_fn_define(AbState *st, const char *name, AbType ret_type,
                 int num_args, char **args, AbType *arg_types,
                 const char *expr)
{
    AbUserFn *fn;
    int i;
    if (ab_fn_find(st, name) != NULL) {
        ab_raise_error(st, ERR_DUP_FUNC);
        return -1;
    }
    fn = (AbUserFn *)calloc(1, sizeof(AbUserFn));
    if (!fn) {
        ab_raise_error(st, ERR_OUT_OF_MEMORY);
        return -1;
    }
    fn->name = ab_strdup(name);
    fn->ret_type = ret_type == AB_TYPE_NONE ? infer_default_type(name) : ret_type;
    fn->num_args = num_args;
    for (i = 0; i < num_args; ++i) {
        fn->args[i] = ab_strdup(args[i]);
        fn->arg_types[i] = arg_types[i] == AB_TYPE_NONE
                               ? infer_default_type(args[i])
                               : arg_types[i];
    }
    fn->expr = ab_strdup(expr);
    fn->next = st->fns;
    st->fns = fn;
    return 0;
}

void ab_vars_follow_print(AbState *st, const char *unused)
{
    int i;
    char buf[256];
    (void)unused;
    for (i = 0; i < st->follow_count; ++i) {
        AbVar *v = ab_var_find(st, st->follow_vars[i]);
        if (!v || v->is_array) continue;
        if (v->type == AB_TYPE_STR) {
            snprintf(buf, sizeof(buf), "[%s=\"%s\"] ",
                     v->name, v->scalar.s.hdr.data ? v->scalar.s.hdr.data : "");
        } else {
            char nbuf[64];
            AbValue val = ab_read_elem(v, &v->scalar);
            ab_format_number(ab_val_to_double(st, &val), v->type, nbuf, sizeof(nbuf));
            snprintf(buf, sizeof(buf), "[%s=%s] ", v->name, nbuf);
        }
        ab_print_text(st, buf);
    }
}
