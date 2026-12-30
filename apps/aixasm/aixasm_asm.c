#include "aixasm.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* =========================================================================
 * Clean-Room Two-Pass MC68000-MC68060 + FPU + MMU Assembler (aixasm_asm.c)
 * Strict portable C11 (zero VLAs, endian-independent big-endian emitter).
 * ========================================================================= */

#define MAX_MACRO_LINES 64
#define MAX_LINE_LEN    256
#define MAX_EXPAND_LINES 8192

typedef struct macro_def {
    char name[40];
    int  line_count;
    char lines[MAX_MACRO_LINES][128];
} macro_def_t;

typedef struct exp_line {
    int  src_line;
    char text[MAX_LINE_LEN];
} exp_line_t;

typedef struct asm_ctx {
    aixasm_asm_result_t *res;
    const aixasm_asm_opts_t *opts;
    int      pass;
    int      cur_sec;
    uint32_t rs_off;
    int      pic_mode;
    int      macro_uid;
    char     proc_scope[40];
    char     proc_regs[48];
    int      in_proc;
    int      cur_line;
    uint32_t line_pc;       /* PC at start of current instruction */
    size_t   log_pos;

    macro_def_t *macros;
    int          macro_count;
} asm_ctx_t;

static void asm_err(asm_ctx_t *c, int line, const char *fmt, ...) {
    if (!c || !c->res) return;
    c->res->error_count++;
    if (!c->res->first_err_line && line > 0) c->res->first_err_line = line;
    if (c->log_pos + 160 >= sizeof(c->res->log)) return;
    c->log_pos += (size_t)snprintf(c->res->log + c->log_pos, sizeof(c->res->log) - c->log_pos,
                                   "Error L%d: ", line);
    va_list ap;
    va_start(ap, fmt);
    c->log_pos += (size_t)vsnprintf(c->res->log + c->log_pos, sizeof(c->res->log) - c->log_pos, fmt, ap);
    va_end(ap);
    if (c->log_pos + 2 < sizeof(c->res->log)) {
        c->res->log[c->log_pos++] = '\n';
        c->res->log[c->log_pos] = 0;
    }
}

static char *trim_ws(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    size_t l = strlen(s);
    while (l > 0 && isspace((unsigned char)s[l - 1])) s[--l] = 0;
    return s;
}

static void strip_comment(char *s) {
    if (*s == '*') { *s = 0; return; }
    int in_q = 0;
    char qc = 0;
    for (int i = 0; s[i]; i++) {
        if (in_q) {
            if (s[i] == '\\' && s[i + 1]) { i++; continue; }
            if (s[i] == qc) in_q = 0;
        } else {
            if (s[i] == '"' || s[i] == '\'') { in_q = 1; qc = s[i]; }
            else if (s[i] == ';') { s[i] = 0; return; }
        }
    }
}

static int ensure_sec(asm_ctx_t *c, const char *name, aixasm_sec_type_t type, uint32_t mflags) {
    for (int i = 0; i < c->res->sec_count; i++) {
        if (name && name[0] && strcasecmp(c->res->secs[i].name, name) == 0) {
            c->cur_sec = i;
            return i;
        }
        if ((!name || !name[0]) && c->res->secs[i].type == type) {
            c->cur_sec = i;
            return i;
        }
    }
    if (c->res->sec_count >= AIXASM_MAX_SECS) {
        asm_err(c, c->cur_line, "Too many sections (max %d)", AIXASM_MAX_SECS);
        return -1;
    }
    int idx = c->res->sec_count++;
    aixasm_sec_t *sec = &c->res->secs[idx];
    memset(sec, 0, sizeof(*sec));
    snprintf(sec->name, sizeof(sec->name), "%s", (name && name[0]) ? name :
             (type == AIXASM_SEC_DATA ? "data" : (type == AIXASM_SEC_BSS ? "bss" : "code")));
    sec->type = type;
    sec->mem_flags = mflags;
    c->cur_sec = idx;
    return idx;
}

static aixasm_sec_t *cur_sec(asm_ctx_t *c) {
    if (c->cur_sec < 0 || c->cur_sec >= c->res->sec_count) {
        ensure_sec(c, "code", AIXASM_SEC_CODE, 0);
    }
    return &c->res->secs[c->cur_sec];
}

static uint32_t cur_pc(asm_ctx_t *c) {
    aixasm_sec_t *s = cur_sec(c);
    return (s->has_org ? s->org_addr : 0U) + s->size;
}

static void emit_byte(asm_ctx_t *c, uint8_t b) {
    aixasm_sec_t *s = cur_sec(c);
    if (s->type == AIXASM_SEC_BSS) { s->size++; return; }
    if (c->pass == 2) {
        if (s->size + 1 > s->cap) {
            uint32_t nc = s->cap ? s->cap * 2U : 1024U;
            if (nc > AIXASM_MAX_SEC_BYTES) { asm_err(c, c->cur_line, "Section overflow"); return; }
            uint8_t *nb = (uint8_t *)realloc(s->data, nc);
            if (!nb) return;
            s->data = nb; s->cap = nc;
        }
        s->data[s->size] = b;
    }
    s->size++;
}

static void emit_w(asm_ctx_t *c, uint16_t w) {
    emit_byte(c, (uint8_t)((w >> 8) & 0xFFU));
    emit_byte(c, (uint8_t)(w & 0xFFU));
}

static void emit_l(asm_ctx_t *c, uint32_t v) {
    emit_w(c, (uint16_t)((v >> 16) & 0xFFFFU));
    emit_w(c, (uint16_t)(v & 0xFFFFU));
}

static void emit_align(asm_ctx_t *c, uint32_t align) {
    aixasm_sec_t *s = cur_sec(c);
    while ((s->size % align) != 0) emit_byte(c, 0);
}

static void add_reloc(asm_ctx_t *c, uint32_t off, int tgt_sec, int sym_idx, uint8_t sz, uint8_t pcrel) {
    if (c->pass != 2) return;
    if (c->res->reloc_count >= AIXASM_MAX_RELOCS) return;
    aixasm_reloc_t *r = &c->res->relocs[c->res->reloc_count++];
    r->sec_idx = c->cur_sec;
    r->offset = off;
    r->target_sec = tgt_sec;
    r->sym_idx = sym_idx;
    r->size = sz;
    r->pc_rel = pcrel;
}

static void mangle_local(asm_ctx_t *c, const char *name, char *out, size_t cap) {
    if (name[0] == '.' && c->proc_scope[0]) {
        snprintf(out, cap, "%s@%s", c->proc_scope, name + 1);
    } else {
        strncpy(out, name, cap - 1);
        out[cap - 1] = 0;
    }
}

static int sym_find(asm_ctx_t *c, const char *name) {
    char mn[64];
    mangle_local(c, name, mn, sizeof(mn));
    for (int i = 0; i < c->res->sym_count; i++) {
        if (strcmp(c->res->syms[i].name, mn) == 0) return i;
    }
    if (name[0] == '.') {
        for (int i = 0; i < c->res->sym_count; i++) {
            if (strcmp(c->res->syms[i].name, name) == 0) return i;
        }
    }
    return -1;
}

static int sym_get_or_add(asm_ctx_t *c, const char *name) {
    int idx = sym_find(c, name);
    if (idx >= 0) return idx;
    if (c->res->sym_count >= AIXASM_MAX_SYMS) { asm_err(c, c->cur_line, "Symbol table full"); return -1; }
    char mn[64];
    mangle_local(c, name, mn, sizeof(mn));
    idx = c->res->sym_count++;
    memset(&c->res->syms[idx], 0, sizeof(c->res->syms[idx]));
    strncpy(c->res->syms[idx].name, mn, sizeof(c->res->syms[idx].name) - 1);
    c->res->syms[idx].sec_idx = -1;
    c->res->syms[idx].is_local = (name[0] == '.') ? 1 : 0;
    return idx;
}

static void sym_define(asm_ctx_t *c, const char *name, uint32_t val, int sec_idx, int is_equ, int is_proc) {
    int idx = sym_get_or_add(c, name);
    if (idx < 0) return;
    aixasm_sym_t *s = &c->res->syms[idx];
    s->value = val;
    s->sec_idx = sec_idx;
    s->defined = 1;
    s->is_equ = (uint8_t)is_equ;
    if (is_proc) s->is_proc = 1;
}

/* ==================== Expression Evaluator ==================== */
typedef struct expr_p {
    asm_ctx_t  *c;
    const char *p;
    int         reloc_sec;   /* -1 = ABS, >=0 = section of label */
    int         ext_sym;     /* >=0 = XREF symbol index */
    int         undef;
} expr_p_t;

static int64_t parse_or(expr_p_t *ep);

static void ep_ws(expr_p_t *ep) {
    while (*ep->p && isspace((unsigned char)*ep->p)) ep->p++;
}

static int64_t parse_primary(expr_p_t *ep) {
    ep_ws(ep);
    if (*ep->p == '(') {
        ep->p++;
        int64_t v = parse_or(ep);
        ep_ws(ep);
        if (*ep->p == ')') ep->p++;
        return v;
    }
    if (*ep->p == '-') { ep->p++; return -parse_primary(ep); }
    if (*ep->p == '+') { ep->p++; return parse_primary(ep); }
    if (*ep->p == '~') { ep->p++; return ~parse_primary(ep); }
    if (*ep->p == '!') { ep->p++; return !parse_primary(ep); }
    if (*ep->p == '*') {
        ep->p++;
        ep->reloc_sec = ep->c->cur_sec;
        return (int64_t)ep->c->line_pc;
    }
    if (*ep->p == '$') {
        ep->p++;
        char *end = NULL;
        uint64_t v = strtoull(ep->p, &end, 16);
        ep->p = end;
        return (int64_t)v;
    }
    if (*ep->p == '%') {
        ep->p++;
        int64_t v = 0;
        while (*ep->p == '0' || *ep->p == '1') { v = (v << 1) | (*ep->p - '0'); ep->p++; }
        return v;
    }
    if (*ep->p == '\'' || *ep->p == '"') {
        char q = *ep->p++;
        int64_t v = 0;
        while (*ep->p && *ep->p != q) { v = (v << 8) | (uint8_t)*ep->p++; }
        if (*ep->p == q) ep->p++;
        return v;
    }
    if (isdigit((unsigned char)*ep->p)) {
        char *end = NULL;
        if (ep->p[0] == '0' && (ep->p[1] == 'x' || ep->p[1] == 'X')) {
            uint64_t v = strtoull(ep->p + 2, &end, 16); ep->p = end; return (int64_t)v;
        }
        int64_t v = strtoll(ep->p, &end, 10); ep->p = end; return v;
    }
    if (isalpha((unsigned char)*ep->p) || *ep->p == '_' || *ep->p == '.') {
        char id[64];
        size_t n = 0;
        while ((isalnum((unsigned char)*ep->p) || *ep->p == '_' || *ep->p == '.' || *ep->p == '@') && n < 63) {
            id[n++] = *ep->p++;
        }
        id[n] = 0;
        int idx = sym_find(ep->c, id);
        if (idx >= 0) {
            aixasm_sym_t *s = &ep->c->res->syms[idx];
            if (s->is_xref) { ep->ext_sym = idx; ep->reloc_sec = -1; return 0; }
            if (s->defined) {
                if (!s->is_equ && s->sec_idx >= 0) {
                    if (ep->reloc_sec < 0) ep->reloc_sec = s->sec_idx;
                    return (int64_t)s->value;
                }
                return (int64_t)(int32_t)s->value;
            }
        }
        ep->undef = 1;
        return 0;
    }
    return 0;
}

static int64_t parse_mul(expr_p_t *ep) {
    int64_t l = parse_primary(ep);
    for (;;) {
        ep_ws(ep);
        if (*ep->p == '*') { ep->p++; l *= parse_primary(ep); }
        else if (*ep->p == '/') { ep->p++; int64_t r = parse_primary(ep); l = r ? l / r : 0; }
        else if (*ep->p == '%' && !isdigit((unsigned char)ep->p[1])) { ep->p++; int64_t r = parse_primary(ep); l = r ? l % r : 0; }
        else break;
    }
    return l;
}
static int64_t parse_add(expr_p_t *ep) {
    int64_t l = parse_mul(ep);
    for (;;) {
        ep_ws(ep);
        if (*ep->p == '+') { ep->p++; l += parse_mul(ep); }
        else if (*ep->p == '-') {
            int rs1 = ep->reloc_sec;
            ep->p++;
            expr_p_t r_ep = *ep; r_ep.reloc_sec = -1; r_ep.ext_sym = -1;
            int64_t r = parse_mul(&r_ep);
            ep->p = r_ep.p; ep->undef |= r_ep.undef;
            if (rs1 >= 0 && r_ep.reloc_sec == rs1) ep->reloc_sec = -1; /* label-label = ABS! */
            l -= r;
        } else break;
    }
    return l;
}
static int64_t parse_shift(expr_p_t *ep) {
    int64_t l = parse_add(ep);
    for (;;) {
        ep_ws(ep);
        if (ep->p[0] == '<' && ep->p[1] == '<') { ep->p += 2; l <<= (parse_add(ep) & 63); }
        else if (ep->p[0] == '>' && ep->p[1] == '>') { ep->p += 2; l >>= (parse_add(ep) & 63); }
        else break;
    }
    return l;
}
static int64_t parse_and(expr_p_t *ep) {
    int64_t l = parse_shift(ep);
    for (;;) { ep_ws(ep); if (*ep->p == '&') { ep->p++; l &= parse_shift(ep); } else break; }
    return l;
}
static int64_t parse_xor(expr_p_t *ep) {
    int64_t l = parse_and(ep);
    for (;;) { ep_ws(ep); if (*ep->p == '^') { ep->p++; l ^= parse_and(ep); } else break; }
    return l;
}
static int64_t parse_or(expr_p_t *ep) {
    int64_t l = parse_xor(ep);
    for (;;) { ep_ws(ep); if (*ep->p == '|') { ep->p++; l |= parse_xor(ep); } else break; }
    return l;
}

static int64_t eval_expr(asm_ctx_t *c, const char *s, int *out_sec, int *out_ext, int *out_undef) {
    expr_p_t ep;
    ep.c = c; ep.p = s; ep.reloc_sec = -1; ep.ext_sym = -1; ep.undef = 0;
    int64_t v = parse_or(&ep);
    if (out_sec) *out_sec = ep.reloc_sec;
    if (out_ext) *out_ext = ep.ext_sym;
    if (out_undef) *out_undef = ep.undef;
    return v;
}

/* ==================== Register & EA Parsing ==================== */
static int parse_dreg(const char *s) {
    if ((s[0] == 'd' || s[0] == 'D') && s[1] >= '0' && s[1] <= '7' && !isalnum((unsigned char)s[2])) return s[1] - '0';
    return -1;
}
static int parse_areg(const char *s) {
    if (strcasecmp(s, "sp") == 0) return 7;
    if ((s[0] == 'a' || s[0] == 'A') && s[1] >= '0' && s[1] <= '7' && !isalnum((unsigned char)s[2])) return s[1] - '0';
    return -1;
}
static int parse_fpreg(const char *s) {
    if ((s[0] == 'f' || s[0] == 'F') && (s[1] == 'p' || s[1] == 'P') && s[2] >= '0' && s[2] <= '7' && !isalnum((unsigned char)s[3])) return s[2] - '0';
    return -1;
}
static int parse_creg(const char *s) {
    if (strcasecmp(s, "sfc") == 0) return 0x000;
    if (strcasecmp(s, "dfc") == 0) return 0x001;
    if (strcasecmp(s, "cacr") == 0) return 0x002;
    if (strcasecmp(s, "tc") == 0) return 0x003;
    if (strcasecmp(s, "itt0") == 0) return 0x004;
    if (strcasecmp(s, "itt1") == 0) return 0x005;
    if (strcasecmp(s, "dtt0") == 0) return 0x006;
    if (strcasecmp(s, "dtt1") == 0) return 0x007;
    if (strcasecmp(s, "buscr") == 0) return 0x008;
    if (strcasecmp(s, "usp") == 0) return 0x800;
    if (strcasecmp(s, "vbr") == 0) return 0x801;
    if (strcasecmp(s, "msp") == 0) return 0x803;
    if (strcasecmp(s, "isp") == 0) return 0x804;
    if (strcasecmp(s, "urp") == 0) return 0x806;
    if (strcasecmp(s, "srp") == 0) return 0x807;
    if (strcasecmp(s, "pcr") == 0) return 0x808;
    return -1;
}

static uint16_t parse_reglist(const char *s, int predec) {
    uint16_t mask = 0;
    char tmp[64];
    strncpy(tmp, s, sizeof(tmp) - 1); tmp[sizeof(tmp) - 1] = 0;
    char *tok = strtok(tmp, "/");
    while (tok) {
        tok = trim_ws(tok);
        char *dash = strchr(tok, '-');
        if (dash) {
            *dash = 0;
            char *a = trim_ws(tok), *b = trim_ws(dash + 1);
            int ra = (parse_dreg(a) >= 0) ? parse_dreg(a) : (parse_areg(a) >= 0 ? 8 + parse_areg(a) : -1);
            int rb = (parse_dreg(b) >= 0) ? parse_dreg(b) : (parse_areg(b) >= 0 ? 8 + parse_areg(b) : -1);
            if (ra >= 0 && rb >= 0 && ra <= rb) {
                for (int r = ra; r <= rb; r++) mask |= (uint16_t)(1U << (predec ? (15 - r) : r));
            }
        } else {
            int r = (parse_dreg(tok) >= 0) ? parse_dreg(tok) : (parse_areg(tok) >= 0 ? 8 + parse_areg(tok) : -1);
            if (r >= 0) mask |= (uint16_t)(1U << (predec ? (15 - r) : r));
        }
        tok = strtok(NULL, "/");
    }
    return mask;
}

typedef struct ea_val {
    int      mode;
    int      reg;
    int      nwords;
    uint16_t ext[3];
    int      reloc_word;    /* index into ext[] for reloc (-1 none) */
    int      reloc_sec;
    int      reloc_ext;
    int      reloc_sz;
    int      reloc_pcrel;
    uint32_t pcrel_target;
    int      is_pcrel_target;
} ea_val_t;

static int parse_ea(asm_ctx_t *c, const char *raw, int sz_bytes, int allow_pic_auto, ea_val_t *out) {
    memset(out, 0, sizeof(*out));
    out->reloc_word = -1; out->reloc_sec = -1; out->reloc_ext = -1;
    char s[128];
    strncpy(s, raw, sizeof(s) - 1); s[sizeof(s) - 1] = 0;
    char *t = trim_ws(s);

    int r;
    if ((r = parse_dreg(t)) >= 0) { out->mode = 0; out->reg = r; return 0; }
    if ((r = parse_areg(t)) >= 0) { out->mode = 1; out->reg = r; return 0; }
    if (t[0] == '#') {
        int rs = -1, rx = -1, u = 0;
        int64_t v = eval_expr(c, t + 1, &rs, &rx, &u);
        out->mode = 7; out->reg = 4;
        if (sz_bytes == 4) {
            out->ext[0] = (uint16_t)((v >> 16) & 0xFFFFU);
            out->ext[1] = (uint16_t)(v & 0xFFFFU);
            out->nwords = 2;
            if (rs >= 0 || rx >= 0) { out->reloc_word = 0; out->reloc_sec = rs; out->reloc_ext = rx; out->reloc_sz = 4; }
        } else {
            out->ext[0] = (uint16_t)(v & (sz_bytes == 1 ? 0xFFU : 0xFFFFU));
            out->nwords = 1;
        }
        return 0;
    }
    if (t[0] == '-' && t[1] == '(') {
        char inner[16]; strncpy(inner, t + 2, 15); inner[15] = 0;
        char *cp = strchr(inner, ')'); if (cp) *cp = 0;
        if ((r = parse_areg(trim_ws(inner))) >= 0) { out->mode = 4; out->reg = r; return 0; }
    }
    if (t[0] == '(') {
        char *cp = strchr(t, ')');
        if (cp && cp[1] == '+' && cp[2] == 0) {
            char inner[16]; size_t l = (size_t)(cp - (t + 1)); if (l > 15) l = 15;
            memcpy(inner, t + 1, l); inner[l] = 0;
            if ((r = parse_areg(trim_ws(inner))) >= 0) { out->mode = 3; out->reg = r; return 0; }
        }
        if (cp && cp[1] == 0 && !strchr(t, ',')) {
            char inner[16]; size_t l = (size_t)(cp - (t + 1)); if (l > 15) l = 15;
            memcpy(inner, t + 1, l); inner[l] = 0;
            if ((r = parse_areg(trim_ws(inner))) >= 0) { out->mode = 2; out->reg = r; return 0; }
        }
    }
    /* Displacement: d16(An), d16(PC), d8(An,Xn.s*scale) */
    char *lp = strchr(t, '(');
    if (lp) {
        char disp_s[64];
        size_t dl = (size_t)(lp - t); if (dl > 63) dl = 63;
        memcpy(disp_s, t, dl); disp_s[dl] = 0;
        char inside[64];
        strncpy(inside, lp + 1, 63); inside[63] = 0;
        char *rp = strchr(inside, ')'); if (rp) *rp = 0;
        char *comma = strchr(inside, ',');
        if (!comma) {
            char *base_s = trim_ws(inside);
            int rs = -1, rx = -1, u = 0;
            int64_t dv = disp_s[0] ? eval_expr(c, disp_s, &rs, &rx, &u) : 0;
            if (strcasecmp(base_s, "pc") == 0) {
                out->mode = 7; out->reg = 2; out->nwords = 1;
                out->is_pcrel_target = 1;
                out->pcrel_target = (uint32_t)dv;
                out->ext[0] = (uint16_t)(dv & 0xFFFFU);
                return 0;
            }
            if ((r = parse_areg(base_s)) >= 0) {
                out->mode = 5; out->reg = r; out->nwords = 1;
                out->ext[0] = (uint16_t)(dv & 0xFFFFU);
                return 0;
            }
        } else {
            *comma = 0;
            char *base_s = trim_ws(inside);
            char *idx_s = trim_ws(comma + 1);
            int rs = -1, rx = -1, u = 0;
            int64_t dv = disp_s[0] ? eval_expr(c, disp_s, &rs, &rx, &u) : 0;
            int is_a = (idx_s[0] == 'a' || idx_s[0] == 'A');
            int xreg = (idx_s[1] >= '0' && idx_s[1] <= '7') ? (idx_s[1] - '0') : 0;
            int is_l = (strstr(idx_s, ".l") || strstr(idx_s, ".L")) ? 1 : 0;
            int sc = 0;
            char *st = strchr(idx_s, '*');
            if (st) { int sv = atoi(st + 1); sc = (sv == 8) ? 3 : (sv == 4) ? 2 : (sv == 2) ? 1 : 0; }
            uint16_t extw = (uint16_t)((is_a ? 0x8000U : 0U) | ((uint16_t)xreg << 12) |
                                       (is_l ? 0x0800U : 0U) | ((uint16_t)sc << 9) | (uint16_t)(dv & 0xFFU));
            if (strcasecmp(base_s, "pc") == 0) { out->mode = 7; out->reg = 3; out->ext[0] = extw; out->nwords = 1; return 0; }
            if ((r = parse_areg(base_s)) >= 0) { out->mode = 6; out->reg = r; out->ext[0] = extw; out->nwords = 1; return 0; }
        }
    }
    /* xxx.w / xxx.l / label */
    size_t tl = strlen(t);
    int force_w = 0, force_l = 0;
    if (tl > 2 && strcasecmp(t + tl - 2, ".w") == 0) { force_w = 1; t[tl - 2] = 0; }
    else if (tl > 2 && strcasecmp(t + tl - 2, ".l") == 0) { force_l = 1; t[tl - 2] = 0; }
    int rs = -1, rx = -1, u = 0;
    int64_t v = eval_expr(c, t, &rs, &rx, &u);
    if (force_w || (!force_l && rs < 0 && rx < 0 && !u && v >= -32768 && v <= 32767 && c->pass == 2)) {
        out->mode = 7; out->reg = 0; out->ext[0] = (uint16_t)(v & 0xFFFFU); out->nwords = 1;
        return 0;
    }
    if (allow_pic_auto && c->pic_mode && (rs == c->cur_sec || u) && rx < 0) {
        out->mode = 7; out->reg = 2; out->nwords = 1;
        out->is_pcrel_target = 1;
        out->pcrel_target = (uint32_t)v;
        out->ext[0] = 0;
        return 0;
    }
    out->mode = 7; out->reg = 1;
    out->ext[0] = (uint16_t)((v >> 16) & 0xFFFFU);
    out->ext[1] = (uint16_t)(v & 0xFFFFU);
    out->nwords = 2;
    if (rs >= 0 || rx >= 0) {
        out->reloc_word = 0; out->reloc_sec = rs; out->reloc_ext = rx; out->reloc_sz = 4;
        if (c->pic_mode && c->pass == 2 && rx < 0) {
            asm_err(c, c->cur_line, "PIC violation: non-relative ref '%s' generates relocation", raw);
        }
    }
    return 0;
}

static void emit_ea_ext(asm_ctx_t *c, const ea_val_t *ea) {
    for (int i = 0; i < ea->nwords; i++) {
        uint32_t off = cur_sec(c)->size;
        if (i == 0 && ea->is_pcrel_target) {
            int32_t disp = (int32_t)ea->pcrel_target - (int32_t)cur_pc(c);
            if (c->pass == 2 && (disp < -32768 || disp > 32767)) {
                asm_err(c, c->cur_line, "PC-relative displacement out of range (%d)", disp);
            }
            emit_w(c, (uint16_t)(disp & 0xFFFFU));
        } else {
            if (i == ea->reloc_word && (ea->reloc_sec >= 0 || ea->reloc_ext >= 0)) {
                add_reloc(c, off, ea->reloc_sec, ea->reloc_ext, (uint8_t)ea->reloc_sz, 0);
            }
            emit_w(c, ea->ext[i]);
        }
    }
}

static int split_ops(char *s, char *ops[], int max_ops) {
    int n = 0;
    int depth = 0, in_q = 0;
    char qc = 0;
    char *start = s;
    if (!s || !*s) return 0;
    for (char *p = s; ; p++) {
        if (*p == 0 || (*p == ',' && depth == 0 && !in_q)) {
            char saved = *p;
            *p = 0;
            if (n < max_ops) ops[n++] = trim_ws(start);
            if (!saved) break;
            start = p + 1;
        } else if (in_q) {
            if (*p == '\\' && p[1]) p++;
            else if (*p == qc) in_q = 0;
        } else {
            if (*p == '"' || *p == '\'') { in_q = 1; qc = *p; }
            else if (*p == '(' || *p == '{') depth++;
            else if (*p == ')' || *p == '}') { if (depth > 0) depth--; }
        }
    }
    return n;
}

static int cond_code(const char *s) {
    static const char *const cc[16] = {
        "t","f","hi","ls","cc","cs","ne","eq","vc","vs","pl","mi","ge","lt","gt","le"
    };
    if (strcasecmp(s, "hs") == 0) return 4;
    if (strcasecmp(s, "lo") == 0) return 5;
    if (strcasecmp(s, "ra") == 0) return 0;
    for (int i = 0; i < 16; i++) if (strcasecmp(s, cc[i]) == 0) return i;
    return -1;
}

static void emit_movem_str(asm_ctx_t *c, const char *op1, const char *op2, int is_l) {
    ea_val_t ea;
    int to_reg = (strchr(op1, '(') != NULL);
    uint16_t mask;
    if (to_reg) {
        parse_ea(c, op1, is_l ? 4 : 2, 0, &ea);
        mask = parse_reglist(op2, 0);
        emit_w(c, (uint16_t)(0x4C80U | (is_l ? 0x40U : 0U) | (ea.mode << 3) | ea.reg));
    } else {
        parse_ea(c, op2, is_l ? 4 : 2, 0, &ea);
        mask = parse_reglist(op1, ea.mode == 4);
        emit_w(c, (uint16_t)(0x4880U | (is_l ? 0x40U : 0U) | (ea.mode << 3) | ea.reg));
    }
    emit_w(c, mask);
    emit_ea_ext(c, &ea);
}

static void assemble_insn(asm_ctx_t *c, const char *mnem_raw, char *argstr) {
    char mnem[32], sfx = 0;
    strncpy(mnem, mnem_raw, 31); mnem[31] = 0;
    char *dot = strchr(mnem, '.');
    if (dot) { sfx = (char)tolower((unsigned char)dot[1]); *dot = 0; }
    int sz = (sfx == 'b') ? 0 : (sfx == 'l') ? 2 : (sfx == 'w') ? 1 : 2;
    int szb = (sz == 0) ? 1 : (sz == 1) ? 2 : 4;
    if (c->pass == 2 && c->cur_sec >= 0 && c->cur_line > 0 && c->res->lmap_count < AIXASM_MAX_LINEMAP) {
        aixasm_linemap_t *lm = &c->res->lmap[c->res->lmap_count++];
        lm->line = c->cur_line; lm->sec_idx = c->cur_sec; lm->offset = cur_sec(c)->size; lm->size = 0;
    }

    char *ops[6] = {0};
    int nops = split_ops(argstr, ops, 6);
    ea_val_t s, d;

    /* Directives */
    if (strcasecmp(mnem, "even") == 0 || strcasecmp(mnem, "align") == 0) { emit_align(c, 2); return; }
    if (strcasecmp(mnem, "cnop") == 0 && nops >= 2) {
        uint32_t off = (uint32_t)eval_expr(c, ops[0], NULL, NULL, NULL);
        uint32_t al  = (uint32_t)eval_expr(c, ops[1], NULL, NULL, NULL);
        if (al > 1) { while ((cur_sec(c)->size % al) != (off % al)) emit_byte(c, 0); }
        return;
    }
    if (strcasecmp(mnem, "dc") == 0) {
        int bsz = (sfx == 'b') ? 1 : (sfx == 'l') ? 4 : 2;
        for (int i = 0; i < nops; i++) {
            char *op = ops[i];
            if (bsz == 1 && (op[0] == '"' || op[0] == '\'')) {
                char q = *op++;
                while (*op && *op != q) emit_byte(c, (uint8_t)*op++);
            } else {
                int rs = -1, rx = -1, u = 0;
                int64_t v = eval_expr(c, op, &rs, &rx, &u);
                if (bsz == 1) emit_byte(c, (uint8_t)(v & 0xFFU));
                else if (bsz == 2) emit_w(c, (uint16_t)(v & 0xFFFFU));
                else {
                    if (rs >= 0 || rx >= 0) add_reloc(c, cur_sec(c)->size, rs, rx, 4, 0);
                    emit_l(c, (uint32_t)v);
                }
            }
        }
        return;
    }
    if (strcasecmp(mnem, "ds") == 0) {
        int bsz = (sfx == 'b') ? 1 : (sfx == 'l') ? 4 : 2;
        int64_t cnt = nops > 0 ? eval_expr(c, ops[0], NULL, NULL, NULL) : 0;
        for (int64_t i = 0; i < cnt * bsz; i++) emit_byte(c, 0);
        return;
    }
    if (strcasecmp(mnem, "dcb") == 0 && nops >= 2) {
        int bsz = (sfx == 'b') ? 1 : (sfx == 'l') ? 4 : 2;
        int64_t cnt = eval_expr(c, ops[0], NULL, NULL, NULL);
        int64_t val = eval_expr(c, ops[1], NULL, NULL, NULL);
        for (int64_t i = 0; i < cnt; i++) {
            if (bsz == 1) emit_byte(c, (uint8_t)val);
            else if (bsz == 2) emit_w(c, (uint16_t)val);
            else emit_l(c, (uint32_t)val);
        }
        return;
    }
    if (strcasecmp(mnem, "rsreset") == 0) { c->rs_off = 0; return; }
    if (strcasecmp(mnem, "rsset") == 0 && nops > 0) { c->rs_off = (uint32_t)eval_expr(c, ops[0], NULL, NULL, NULL); return; }
    if (strcasecmp(mnem, "section") == 0) {
        aixasm_sec_type_t st = AIXASM_SEC_CODE;
        uint32_t mf = 0;
        if (nops >= 2) {
            if (strncasecmp(ops[1], "data", 4) == 0) st = AIXASM_SEC_DATA;
            else if (strncasecmp(ops[1], "bss", 3) == 0) st = AIXASM_SEC_BSS;
        }
        if (nops >= 3) {
            if (strcasecmp(ops[2], "chip") == 0) mf = AIX_HUNKF_CHIP;
            else if (strcasecmp(ops[2], "fast") == 0) mf = AIX_HUNKF_FAST;
        }
        ensure_sec(c, nops >= 1 ? ops[0] : "code", st, mf);
        return;
    }
    if (strcasecmp(mnem, "org") == 0 && nops > 0) {
        aixasm_sec_t *sec = cur_sec(c);
        sec->org_addr = (uint32_t)eval_expr(c, ops[0], NULL, NULL, NULL);
        sec->has_org = 1;
        return;
    }
    if (strcasecmp(mnem, "opt") == 0 && nops > 0) {
        if (strcasecmp(ops[0], "pic") == 0) c->pic_mode = 1;
        else if (strcasecmp(ops[0], "fixed") == 0 || strcasecmp(ops[0], "reloc") == 0) c->pic_mode = 0;
        return;
    }
    if (strcasecmp(mnem, "xdef") == 0 || strcasecmp(mnem, "public") == 0 || strcasecmp(mnem, "global") == 0) {
        for (int i = 0; i < nops; i++) {
            int si = sym_get_or_add(c, ops[i]);
            if (si >= 0) c->res->syms[si].is_xdef = 1;
        }
        return;
    }
    if (strcasecmp(mnem, "xref") == 0) {
        for (int i = 0; i < nops; i++) {
            int si = sym_get_or_add(c, ops[i]);
            if (si >= 0) c->res->syms[si].is_xref = 1;
        }
        return;
    }
    if (strcasecmp(mnem, "end") == 0) return;

    /* Simple single-word instructions */
    if (strcasecmp(mnem, "nop") == 0)     { emit_w(c, 0x4E71U); return; }
    if (strcasecmp(mnem, "rts") == 0)     { emit_w(c, 0x4E75U); return; }
    if (strcasecmp(mnem, "rte") == 0)     { emit_w(c, 0x4E73U); return; }
    if (strcasecmp(mnem, "rtr") == 0)     { emit_w(c, 0x4E77U); return; }
    if (strcasecmp(mnem, "reset") == 0)   { emit_w(c, 0x4E70U); return; }
    if (strcasecmp(mnem, "trapv") == 0)   { emit_w(c, 0x4E76U); return; }
    if (strcasecmp(mnem, "illegal") == 0) { emit_w(c, 0x4AFCU); return; }
    if (strcasecmp(mnem, "fnop") == 0)    { emit_w(c, 0xF280U); emit_w(c, 0x0000U); return; }
    if (strcasecmp(mnem, "stop") == 0 && nops == 1) {
        emit_w(c, 0x4E72U); emit_w(c, (uint16_t)eval_expr(c, ops[0][0] == '#' ? ops[0] + 1 : ops[0], NULL, NULL, NULL)); return;
    }
    if (strcasecmp(mnem, "trap") == 0 && nops == 1) {
        emit_w(c, (uint16_t)(0x4E40U | (eval_expr(c, ops[0][0] == '#' ? ops[0] + 1 : ops[0], NULL, NULL, NULL) & 15))); return;
    }
    if (strcasecmp(mnem, "lpstop") == 0 && nops == 1) {
        emit_w(c, 0xF800U); emit_w(c, (uint16_t)eval_expr(c, ops[0][0] == '#' ? ops[0] + 1 : ops[0], NULL, NULL, NULL)); return;
    }
    if (strcasecmp(mnem, "link") == 0 && nops == 2) {
        emit_w(c, (uint16_t)(0x4E50U | (parse_areg(ops[0]) & 7)));
        emit_w(c, (uint16_t)eval_expr(c, ops[1][0] == '#' ? ops[1] + 1 : ops[1], NULL, NULL, NULL)); return;
    }
    if (strcasecmp(mnem, "unlk") == 0 && nops == 1) { emit_w(c, (uint16_t)(0x4E58U | (parse_areg(ops[0]) & 7))); return; }
    if (strcasecmp(mnem, "swap") == 0 && nops == 1) { emit_w(c, (uint16_t)(0x4840U | (parse_dreg(ops[0]) & 7))); return; }
    if (strcasecmp(mnem, "ext") == 0 && nops == 1)  { emit_w(c, (uint16_t)((sfx == 'l' ? 0x48C0U : 0x4880U) | (parse_dreg(ops[0]) & 7))); return; }
    if (strcasecmp(mnem, "extb") == 0 && nops == 1) { emit_w(c, (uint16_t)(0x49C0U | (parse_dreg(ops[0]) & 7))); return; }
    if (strcasecmp(mnem, "pflusha") == 0)  { emit_w(c, 0xF518U); return; }
    if (strcasecmp(mnem, "pflushan") == 0) { emit_w(c, 0xF510U); return; }
    if ((strcasecmp(mnem, "cinva") == 0 || strcasecmp(mnem, "cpusha") == 0) && nops == 1) {
        int kind = (tolower((unsigned char)mnem[1]) == 'p') ? 1 : 0;
        int ca = strcasecmp(ops[0], "dc") == 0 ? 1 : strcasecmp(ops[0], "ic") == 0 ? 2 : 3;
        emit_w(c, (uint16_t)(0xF418U | (ca << 6) | (kind << 5)));
        return;
    }
    if (strcasecmp(mnem, "move16") == 0 && nops == 2) {
        int ar1 = ops[0][2] - '0', ar2 = ops[1][2] - '0';
        emit_w(c, (uint16_t)(0xF620U | (ar1 & 7)));
        emit_w(c, (uint16_t)((ar2 & 7) << 12));
        return;
    }
    if (strcasecmp(mnem, "movec") == 0 && nops == 2) {
        int cr1 = parse_creg(ops[0]), cr2 = parse_creg(ops[1]);
        if (cr1 >= 0) {
            int da = parse_areg(ops[1]) >= 0 ? 1 : 0;
            int rn = da ? parse_areg(ops[1]) : parse_dreg(ops[1]);
            emit_w(c, 0x4E7AU);
            emit_w(c, (uint16_t)((da << 15) | ((rn & 7) << 12) | cr1));
        } else if (cr2 >= 0) {
            int da = parse_areg(ops[0]) >= 0 ? 1 : 0;
            int rn = da ? parse_areg(ops[0]) : parse_dreg(ops[0]);
            emit_w(c, 0x4E7BU);
            emit_w(c, (uint16_t)((da << 15) | ((rn & 7) << 12) | cr2));
        }
        return;
    }

    /* MOVEQ */
    if (strcasecmp(mnem, "moveq") == 0 && nops == 2) {
        int64_t imm = eval_expr(c, ops[0][0] == '#' ? ops[0] + 1 : ops[0], NULL, NULL, NULL);
        int dn = parse_dreg(ops[1]);
        emit_w(c, (uint16_t)(0x7000U | ((dn & 7) << 9) | (uint16_t)(imm & 0xFFU)));
        return;
    }
    /* MOVEM */
    if (strcasecmp(mnem, "movem") == 0 && nops == 2) { emit_movem_str(c, ops[0], ops[1], sfx != 'w'); return; }
    /* MOVE / MOVEA */
    if ((strcasecmp(mnem, "move") == 0 || strcasecmp(mnem, "movea") == 0) && nops == 2) {
        uint16_t szbits = (sfx == 'b') ? 0x1000U : (sfx == 'w') ? 0x3000U : 0x2000U;
        parse_ea(c, ops[0], szb, 1, &s);
        parse_ea(c, ops[1], szb, 0, &d);
        emit_w(c, (uint16_t)(szbits | ((d.reg & 7) << 9) | ((d.mode & 7) << 6) | ((s.mode & 7) << 3) | (s.reg & 7)));
        emit_ea_ext(c, &s);
        emit_ea_ext(c, &d);
        return;
    }
    /* LEA / PEA / JMP / JSR */
    if (strcasecmp(mnem, "lea") == 0 && nops == 2) {
        parse_ea(c, ops[0], 4, 1, &s);
        int an = parse_areg(ops[1]);
        emit_w(c, (uint16_t)(0x41C0U | ((an & 7) << 9) | (s.mode << 3) | s.reg));
        emit_ea_ext(c, &s); return;
    }
    if (strcasecmp(mnem, "pea") == 0 && nops == 1) {
        parse_ea(c, ops[0], 4, 1, &s);
        emit_w(c, (uint16_t)(0x4840U | (s.mode << 3) | s.reg));
        emit_ea_ext(c, &s); return;
    }
    if ((strcasecmp(mnem, "jsr") == 0 || strcasecmp(mnem, "jmp") == 0) && nops == 1) {
        parse_ea(c, ops[0], 4, 1, &s);
        emit_w(c, (uint16_t)(((tolower((unsigned char)mnem[1]) == 's') ? 0x4E80U : 0x4EC0U) | (s.mode << 3) | s.reg));
        emit_ea_ext(c, &s); return;
    }
    /* Unary CLR/TST/NEG/NOT */
    if ((strcasecmp(mnem, "clr") == 0 || strcasecmp(mnem, "tst") == 0 ||
         strcasecmp(mnem, "neg") == 0 || strcasecmp(mnem, "not") == 0) && nops == 1) {
        uint16_t base = strcasecmp(mnem, "clr") == 0 ? 0x4200U : strcasecmp(mnem, "tst") == 0 ? 0x4A00U :
                        strcasecmp(mnem, "neg") == 0 ? 0x4400U : 0x4600U;
        parse_ea(c, ops[0], szb, 0, &d);
        emit_w(c, (uint16_t)(base | (sz << 6) | (d.mode << 3) | d.reg));
        emit_ea_ext(c, &d); return;
    }
    /* ADDQ / SUBQ */
    if ((strcasecmp(mnem, "addq") == 0 || strcasecmp(mnem, "subq") == 0) && nops == 2) {
        int q = (int)eval_expr(c, ops[0][0] == '#' ? ops[0] + 1 : ops[0], NULL, NULL, NULL) & 7;
        parse_ea(c, ops[1], szb, 0, &d);
        emit_w(c, (uint16_t)((strcasecmp(mnem, "subq") == 0 ? 0x5100U : 0x5000U) | (q << 9) | (sz << 6) | (d.mode << 3) | d.reg));
        emit_ea_ext(c, &d); return;
    }
    /* Immediate ORI/ANDI/SUBI/ADDI/EORI/CMPI */
    if ((strcasecmp(mnem, "ori") == 0 || strcasecmp(mnem, "andi") == 0 || strcasecmp(mnem, "subi") == 0 ||
         strcasecmp(mnem, "addi") == 0 || strcasecmp(mnem, "eori") == 0 || strcasecmp(mnem, "cmpi") == 0) && nops == 2) {
        uint16_t base = strcasecmp(mnem, "ori") == 0 ? 0x0000U : strcasecmp(mnem, "andi") == 0 ? 0x0200U :
                        strcasecmp(mnem, "subi") == 0 ? 0x0400U : strcasecmp(mnem, "addi") == 0 ? 0x0600U :
                        strcasecmp(mnem, "eori") == 0 ? 0x0A00U : 0x0C00U;
        int64_t imm = eval_expr(c, ops[0][0] == '#' ? ops[0] + 1 : ops[0], NULL, NULL, NULL);
        parse_ea(c, ops[1], szb, 0, &d);
        emit_w(c, (uint16_t)(base | (sz << 6) | (d.mode << 3) | d.reg));
        if (szb == 4) emit_l(c, (uint32_t)imm);
        else emit_w(c, (uint16_t)(imm & (szb == 1 ? 0xFFU : 0xFFFFU)));
        emit_ea_ext(c, &d); return;
    }
    /* Branches BRA/BSR/Bcc */
    if ((mnem[0] == 'b' || mnem[0] == 'B') && nops == 1) {
        int cc = -1;
        if (strcasecmp(mnem, "bra") == 0) cc = 0;
        else if (strcasecmp(mnem, "bsr") == 0) cc = 1;
        else cc = cond_code(mnem + 1);
        if (cc >= 0 && mnem[1]) {
            int rs = -1, rx = -1, u = 0;
            int64_t tgt = eval_expr(c, ops[0], &rs, &rx, &u);
            uint32_t base_pc = cur_pc(c) + 2U;
            int32_t disp = (int32_t)tgt - (int32_t)base_pc;
            uint16_t op = (uint16_t)(0x6000U | (cc << 8));
            if (sfx == 's' || sfx == 'b') { emit_w(c, (uint16_t)(op | (disp & 0xFFU))); return; }
            if (sfx == 'l') { emit_w(c, (uint16_t)(op | 0xFFU)); emit_l(c, (uint32_t)disp); return; }
            emit_w(c, op); emit_w(c, (uint16_t)(disp & 0xFFFFU)); return;
        }
    }
    /* DBcc */
    if (strncasecmp(mnem, "db", 2) == 0 && nops == 2) {
        int cc = (strcasecmp(mnem, "dbra") == 0) ? 1 : cond_code(mnem + 2);
        if (cc >= 0) {
            int dn = parse_dreg(ops[0]);
            int64_t tgt = eval_expr(c, ops[1], NULL, NULL, NULL);
            int32_t disp = (int32_t)tgt - (int32_t)(cur_pc(c) + 2U);
            emit_w(c, (uint16_t)(0x50C8U | (cc << 8) | (dn & 7)));
            emit_w(c, (uint16_t)(disp & 0xFFFFU)); return;
        }
    }
    /* MULS.L / MULU.L / DIVS.L / DIVU.L (68020-68060 32-bit!) */
    if ((strcasecmp(mnem, "muls") == 0 || strcasecmp(mnem, "mulu") == 0 ||
         strcasecmp(mnem, "divs") == 0 || strcasecmp(mnem, "divu") == 0) && nops == 2) {
        int is_div = (tolower((unsigned char)mnem[0]) == 'd');
        int is_sgn = (tolower((unsigned char)mnem[3]) == 's');
        int dq = parse_dreg(ops[1]);
        parse_ea(c, ops[0], (sfx == 'l') ? 4 : 2, 0, &s);
        if (sfx == 'l') {
            emit_w(c, (uint16_t)((is_div ? 0x4C40U : 0x4C00U) | (s.mode << 3) | s.reg));
            emit_w(c, (uint16_t)(((dq & 7) << 12) | (is_sgn ? 0x0800U : 0U) | (dq & 7)));
            emit_ea_ext(c, &s); return;
        }
        uint16_t base = is_div ? 0x8000U : 0xC000U;
        emit_w(c, (uint16_t)(base | ((dq & 7) << 9) | (is_sgn ? 0x01C0U : 0x00C0U) | (s.mode << 3) | s.reg));
        emit_ea_ext(c, &s); return;
    }
    /* ADD/SUB/CMP/AND/OR/EOR/ADDA/SUBA/CMPA */
    if ((strcasecmp(mnem, "add") == 0 || strcasecmp(mnem, "sub") == 0 || strcasecmp(mnem, "cmp") == 0 ||
         strcasecmp(mnem, "and") == 0 || strcasecmp(mnem, "or") == 0 || strcasecmp(mnem, "eor") == 0 ||
         strcasecmp(mnem, "adda") == 0 || strcasecmp(mnem, "suba") == 0 || strcasecmp(mnem, "cmpa") == 0) && nops == 2) {
        int is_a = (parse_areg(ops[1]) >= 0) || (strlen(mnem) == 4 && tolower((unsigned char)mnem[3]) == 'a');
        uint16_t grp = (mnem[0] == 'o' || mnem[0] == 'O') ? 0x8000U :
                       (mnem[0] == 's' || mnem[0] == 'S') ? 0x9000U :
                       (mnem[0] == 'c' || mnem[0] == 'C' || mnem[0] == 'e' || mnem[0] == 'E') ? 0xB000U :
                       (mnem[1] == 'n' || mnem[1] == 'N') ? 0xC000U : 0xD000U;
        if (is_a && (grp == 0x9000U || grp == 0xB000U || grp == 0xD000U)) {
            parse_ea(c, ops[0], (sfx == 'w') ? 2 : 4, 0, &s);
            int an = parse_areg(ops[1]);
            emit_w(c, (uint16_t)(grp | ((an & 7) << 9) | (sfx == 'w' ? 0x00C0U : 0x01C0U) | (s.mode << 3) | s.reg));
            emit_ea_ext(c, &s); return;
        }
        int sd = parse_dreg(ops[0]), dd = parse_dreg(ops[1]);
        if (strcasecmp(mnem, "eor") == 0 && sd >= 0) {
            parse_ea(c, ops[1], szb, 0, &d);
            emit_w(c, (uint16_t)(0xB100U | ((sd & 7) << 9) | (sz << 6) | (d.mode << 3) | d.reg));
            emit_ea_ext(c, &d); return;
        }
        if (dd >= 0) {
            parse_ea(c, ops[0], szb, 0, &s);
            emit_w(c, (uint16_t)(grp | ((dd & 7) << 9) | (sz << 6) | (s.mode << 3) | s.reg));
            emit_ea_ext(c, &s); return;
        }
        if (sd >= 0) {
            parse_ea(c, ops[1], szb, 0, &d);
            emit_w(c, (uint16_t)(grp | ((sd & 7) << 9) | 0x0100U | (sz << 6) | (d.mode << 3) | d.reg));
            emit_ea_ext(c, &d); return;
        }
    }
    /* Shifts & Rotates */
    if ((strcasecmp(mnem, "asl") == 0 || strcasecmp(mnem, "asr") == 0 ||
         strcasecmp(mnem, "lsl") == 0 || strcasecmp(mnem, "lsr") == 0 ||
         strcasecmp(mnem, "rol") == 0 || strcasecmp(mnem, "ror") == 0) && nops == 2) {
        int dir = (tolower((unsigned char)mnem[2]) == 'l') ? 1 : 0;
        int kind = (tolower((unsigned char)mnem[0]) == 'a') ? 0 : (tolower((unsigned char)mnem[0]) == 'l') ? 1 : 3;
        int dn = parse_dreg(ops[1]);
        if (ops[0][0] == '#') {
            int cnt = (int)eval_expr(c, ops[0] + 1, NULL, NULL, NULL) & 7;
            emit_w(c, (uint16_t)(0xE000U | (cnt << 9) | (dir << 8) | (sz << 6) | (kind << 3) | (dn & 7)));
        } else {
            int cr = parse_dreg(ops[0]);
            emit_w(c, (uint16_t)(0xE020U | ((cr & 7) << 9) | (dir << 8) | (sz << 6) | (kind << 3) | (dn & 7)));
        }
        return;
    }
    /* Bitfield BFEXTU / BFEXTS / BFTST / BFCLR / BFSET / BFCHG / BFFFO / BFINS */
    if (strncasecmp(mnem, "bf", 2) == 0 && nops >= 1) {
        static const char *const bfn[8] = { "bftst","bfextu","bfchg","bfexts","bfclr","bfffo","bfset","bfins" };
        int bi = -1;
        for (int i = 0; i < 8; i++) if (strcasecmp(mnem, bfn[i]) == 0) { bi = i; break; }
        if (bi >= 0) {
            const char *spec = (bi == 7 && nops == 2) ? ops[1] : ops[0];
            char base[32] = ""; int off = 0, wid = 32;
            const char *lb = strchr(spec, '{');
            if (lb) {
                size_t bl = (size_t)(lb - spec); if (bl > 31) bl = 31;
                memcpy(base, spec, bl); base[bl] = 0;
                sscanf(lb + 1, "%d:%d", &off, &wid);
            }
            parse_ea(c, base, 4, 0, &s);
            int reg = (bi == 1 || bi == 3 || bi == 5) ? (nops > 1 ? parse_dreg(ops[1]) : 0) :
                      (bi == 7) ? parse_dreg(ops[0]) : 0;
            emit_w(c, (uint16_t)(0xE8C0U | (bi << 8) | (s.mode << 3) | s.reg));
            emit_w(c, (uint16_t)(((reg & 7) << 12) | ((off & 31) << 6) | (wid & 31)));
            emit_ea_ext(c, &s); return;
        }
    }
    /* Bit ops BTST/BCHG/BCLR/BSET */
    if ((strcasecmp(mnem, "btst") == 0 || strcasecmp(mnem, "bchg") == 0 ||
         strcasecmp(mnem, "bclr") == 0 || strcasecmp(mnem, "bset") == 0) && nops == 2) {
        int bi = strcasecmp(mnem, "btst") == 0 ? 0 : strcasecmp(mnem, "bchg") == 0 ? 1 :
                 strcasecmp(mnem, "bclr") == 0 ? 2 : 3;
        parse_ea(c, ops[1], 1, 0, &d);
        if (ops[0][0] == '#') {
            uint16_t bit = (uint16_t)eval_expr(c, ops[0] + 1, NULL, NULL, NULL);
            emit_w(c, (uint16_t)(0x0800U | (bi << 6) | (d.mode << 3) | d.reg));
            emit_w(c, bit & 0xFFU);
        } else {
            int dn = parse_dreg(ops[0]);
            emit_w(c, (uint16_t)(0x0100U | ((dn & 7) << 9) | (bi << 6) | (d.mode << 3) | d.reg));
        }
        emit_ea_ext(c, &d); return;
    }
    /* 68060 FPU (FMOVE, FADD, FSUB, FMUL, FDIV, FSQRT, FABS, FNEG, FCMP, FTST, FINT, FINTRZ) */
    if (mnem[0] == 'f' || mnem[0] == 'F') {
        static const struct { const char *n; uint16_t op; } fops[] = {
            { "fmove",0x00 },{ "fint",0x01 },{ "fintrz",0x03 },{ "fsqrt",0x04 },
            { "fabs",0x18 },{ "fneg",0x1A },{ "fdiv",0x20 },{ "fadd",0x22 },
            { "fmul",0x23 },{ "fsub",0x28 },{ "fcmp",0x38 },{ "ftst",0x3A },{ NULL,0 }
        };
        uint16_t fcode = 0xFFFFU;
        for (int i = 0; fops[i].n; i++) if (strcasecmp(mnem, fops[i].n) == 0) { fcode = fops[i].op; break; }
        if (fcode != 0xFFFFU && nops >= 1) {
            int fmt = (sfx == 'l') ? 0 : (sfx == 's') ? 1 : (sfx == 'w') ? 4 : (sfx == 'd') ? 5 : (sfx == 'b') ? 6 : 2;
            int fsz = (fmt == 0 || fmt == 1) ? 4 : (fmt == 4) ? 2 : (fmt == 6) ? 1 : (fmt == 5) ? 8 : 12;
            if (nops == 2) {
                int f1 = parse_fpreg(ops[0]), f2 = parse_fpreg(ops[1]);
                if (f1 >= 0 && f2 >= 0) {
                    emit_w(c, 0xF200U);
                    emit_w(c, (uint16_t)((f1 << 10) | (f2 << 7) | fcode));
                    return;
                }
                if (f2 >= 0) {
                    parse_ea(c, ops[0], fsz, 0, &s);
                    emit_w(c, (uint16_t)(0xF200U | (s.mode << 3) | s.reg));
                    emit_w(c, (uint16_t)(0x4000U | (fmt << 10) | (f2 << 7) | fcode));
                    emit_ea_ext(c, &s);
                    return;
                }
                if (f1 >= 0 && fcode == 0x00) {
                    parse_ea(c, ops[1], fsz, 0, &d);
                    emit_w(c, (uint16_t)(0xF200U | (d.mode << 3) | d.reg));
                    emit_w(c, (uint16_t)(0x6000U | (fmt << 10) | (f1 << 7)));
                    emit_ea_ext(c, &d);
                    return;
                }
            } else if (fcode == 0x3A) {
                int f1 = parse_fpreg(ops[0]);
                emit_w(c, 0xF200U);
                emit_w(c, (uint16_t)((f1 << 10) | fcode));
                return;
            }
        }
    }

    if (c->pass == 2) asm_err(c, c->cur_line, "Unknown or unsupported instruction '%s %s'", mnem_raw, argstr);
}

/* ==================== File Search for INCLUDE / INCBIN ==================== */
static uint8_t *find_include_file(const aixasm_asm_opts_t *opts, const char *name, size_t *out_sz) {
    char cand[320];
    const char *dirs[16];
    int nd = 0;
    if (opts && opts->base_dir && opts->base_dir[0]) dirs[nd++] = opts->base_dir;
    if (opts) {
        for (int i = 0; i < opts->inc_count && nd < 16; i++) dirs[nd++] = opts->inc_dirs[i];
    }
    dirs[nd++] = "ndk/include_asm";
    dirs[nd++] = "/sys/NDK/Include_I";
    dirs[nd++] = "/sys/Include/Asm";
    dirs[nd++] = "SYS:NDK/Include_I";
    dirs[nd++] = "SYS:Include/Asm";
    uint8_t *b = aixasm_read_file(name, out_sz);
    if (b) return b;
    for (int i = 0; i < nd; i++) {
        if (!dirs[i] || !dirs[i][0]) continue;
        snprintf(cand, sizeof(cand), "%s/%s", dirs[i], name);
        b = aixasm_read_file(cand, out_sz);
        if (b) return b;
    }
    return NULL;
}

static void unquote(const char *in, char *out, size_t cap) {
    while (*in && isspace((unsigned char)*in)) in++;
    char q = (*in == '"' || *in == '\'') ? *in++ : 0;
    size_t i = 0;
    while (*in && i + 1 < cap) {
        if (q && *in == q) break;
        if (!q && isspace((unsigned char)*in)) break;
        out[i++] = *in++;
    }
    out[i] = 0;
}

/* ==================== Preprocessor (INCLUDE, MACRO, REPT, IF) ==================== */
static int preprocess_text(asm_ctx_t *c, const char *text, exp_line_t *out, int *out_n, int max_n, int depth) {
    if (depth > 12) { asm_err(c, c->cur_line, "INCLUDE/MACRO nesting too deep"); return -1; }
    const char *p = text;
    int lno = 0;
    int if_stack[16]; int if_sp = 0;
    int skip = 0;
    macro_def_t *cur_mac = NULL;

    while (*p && *out_n < max_n) {
        lno++;
        char raw[MAX_LINE_LEN];
        size_t rl = 0;
        while (*p && *p != '\n' && rl + 1 < sizeof(raw)) {
            if (*p != '\r') raw[rl++] = *p;
            p++;
        }
        raw[rl] = 0;
        if (*p == '\n') p++;

        char work[MAX_LINE_LEN];
        strncpy(work, raw, sizeof(work) - 1); work[sizeof(work) - 1] = 0;
        strip_comment(work);
        char *t = trim_ws(work);
        if (!t[0]) continue;

        /* Tokenize first two words */
        char w1[64] = "", w2[64] = "";
        char *q = t;
        size_t i = 0;
        while (*q && !isspace((unsigned char)*q) && i < 63) w1[i++] = *q++;
        w1[i] = 0;
        while (*q && isspace((unsigned char)*q)) q++;
        char *rest1 = q;
        i = 0;
        while (*q && !isspace((unsigned char)*q) && i < 63) w2[i++] = *q++;
        w2[i] = 0;
        while (*q && isspace((unsigned char)*q)) q++;
        char *rest2 = q;

        if (cur_mac) {
            if (strcasecmp(w1, "endm") == 0 || strcasecmp(w2, "endm") == 0) {
                cur_mac = NULL;
            } else if (cur_mac->line_count < MAX_MACRO_LINES) {
                strncpy(cur_mac->lines[cur_mac->line_count++], raw, 127);
            }
            continue;
        }
        if (strcasecmp(w2, "macro") == 0 && !skip) {
            if (c->macro_count < AIXASM_MAX_MACROS) {
                cur_mac = &c->macros[c->macro_count++];
                memset(cur_mac, 0, sizeof(*cur_mac));
                strncpy(cur_mac->name, w1, sizeof(cur_mac->name) - 1);
            }
            continue;
        }
        if (strcasecmp(w1, "endc") == 0 || strcasecmp(w1, "endif") == 0) {
            if (if_sp > 0) if_sp--;
            skip = 0;
            for (int k = 0; k < if_sp; k++) if (!if_stack[k]) skip = 1;
            continue;
        }
        if (strcasecmp(w1, "else") == 0) {
            if (if_sp > 0) if_stack[if_sp - 1] = !if_stack[if_sp - 1];
            skip = 0;
            for (int k = 0; k < if_sp; k++) if (!if_stack[k]) skip = 1;
            continue;
        }
        if (strcasecmp(w1, "ifne") == 0 || strcasecmp(w1, "if") == 0 || strcasecmp(w1, "ifeq") == 0 ||
            strcasecmp(w1, "ifgt") == 0 || strcasecmp(w1, "iflt") == 0 || strcasecmp(w1, "ifge") == 0 ||
            strcasecmp(w1, "ifle") == 0 || strcasecmp(w1, "ifd") == 0 || strcasecmp(w1, "ifnd") == 0) {
            int cond = 1;
            if (!skip) {
                if (strcasecmp(w1, "ifd") == 0) cond = (sym_find(c, rest1) >= 0);
                else if (strcasecmp(w1, "ifnd") == 0) cond = (sym_find(c, rest1) < 0);
                else {
                    int64_t v = eval_expr(c, rest1, NULL, NULL, NULL);
                    if (strcasecmp(w1, "ifeq") == 0) cond = (v == 0);
                    else if (strcasecmp(w1, "ifne") == 0 || strcasecmp(w1, "if") == 0) cond = (v != 0);
                    else if (strcasecmp(w1, "ifgt") == 0) cond = (v > 0);
                    else if (strcasecmp(w1, "iflt") == 0) cond = (v < 0);
                    else if (strcasecmp(w1, "ifge") == 0) cond = (v >= 0);
                    else if (strcasecmp(w1, "ifle") == 0) cond = (v <= 0);
                }
            } else cond = 0;
            if (if_sp < 16) if_stack[if_sp++] = cond;
            skip = !cond || skip;
            continue;
        }
        if (skip) continue;

        /* Pre-track simple EQU during preprocessing so IFNE works! */
        if (strcasecmp(w2, "equ") == 0 || strcmp(w2, "=") == 0) {
            int64_t v = eval_expr(c, rest2, NULL, NULL, NULL);
            sym_define(c, w1, (uint32_t)v, -1, 1, 0);
            continue;
        }

        if (strcasecmp(w1, "include") == 0) {
            char incname[128];
            unquote(rest1, incname, sizeof(incname));
            size_t isz = 0;
            uint8_t *ibuf = find_include_file(c->opts, incname, &isz);
            if (!ibuf) { asm_err(c, lno, "Cannot open INCLUDE '%s'", incname); return -1; }
            (void)preprocess_text(c, (const char *)ibuf, out, out_n, max_n, depth + 1);
            free(ibuf);
            continue;
        }
        if (strcasecmp(w1, "rept") == 0) {
            int64_t cnt = eval_expr(c, rest1, NULL, NULL, NULL);
            if (cnt < 0) cnt = 0;
            if (cnt > 256) cnt = 256;
            char body[2048]; size_t bp = 0; body[0] = 0;
            while (*p) {
                char rl2[MAX_LINE_LEN]; size_t l2 = 0;
                while (*p && *p != '\n' && l2 + 1 < sizeof(rl2)) { if (*p != '\r') rl2[l2++] = *p; p++; }
                rl2[l2] = 0; if (*p == '\n') p++;
                char tc[MAX_LINE_LEN]; strncpy(tc, rl2, sizeof(tc) - 1); tc[sizeof(tc) - 1] = 0;
                strip_comment(tc);
                if (strcasecmp(trim_ws(tc), "endr") == 0) break;
                if (bp + l2 + 2 < sizeof(body)) { memcpy(body + bp, rl2, l2); bp += l2; body[bp++] = '\n'; body[bp] = 0; }
            }
            for (int64_t k = 0; k < cnt; k++) {
                (void)preprocess_text(c, body, out, out_n, max_n, depth + 1);
            }
            continue;
        }

        /* Macro invocation check (strip optional .b/.w/.l suffix for \0) */
        char mbase[64], msfx[8] = "";
        strncpy(mbase, w1, 63); mbase[63] = 0;
        char *mdot = strchr(mbase, '.');
        if (mdot) { snprintf(msfx, sizeof(msfx), "%s", mdot); *mdot = 0; }
        macro_def_t *md = NULL;
        for (int mi = 0; mi < c->macro_count; mi++) {
            if (strcasecmp(c->macros[mi].name, mbase) == 0) { md = &c->macros[mi]; break; }
        }
        if (md) {
            char argbuf[MAX_LINE_LEN];
            strncpy(argbuf, rest1, sizeof(argbuf) - 1); argbuf[sizeof(argbuf) - 1] = 0;
            char *mops[10] = {0};
            int mn = split_ops(argbuf, mops, 9);
            int uid = ++c->macro_uid;
            char mbody[4096]; size_t mbp = 0; mbody[0] = 0;
            for (int li = 0; li < md->line_count; li++) {
                const char *ml = md->lines[li];
                char exp[MAX_LINE_LEN]; size_t eo = 0;
                for (size_t ci = 0; ml[ci] && eo + 16 < sizeof(exp); ci++) {
                    if (ml[ci] == '\\' && ml[ci + 1]) {
                        ci++;
                        if (ml[ci] == '@') { eo += (size_t)snprintf(exp + eo, sizeof(exp) - eo, "%04d", uid); }
                        else if (ml[ci] == '0') { eo += (size_t)snprintf(exp + eo, sizeof(exp) - eo, "%s", msfx); }
                        else if (ml[ci] >= '1' && ml[ci] <= '9') {
                            int ai = ml[ci] - '1';
                            if (ai < mn && mops[ai]) eo += (size_t)snprintf(exp + eo, sizeof(exp) - eo, "%s", mops[ai]);
                        }
                    } else exp[eo++] = ml[ci];
                }
                exp[eo] = 0;
                if (mbp + eo + 2 < sizeof(mbody)) { memcpy(mbody + mbp, exp, eo); mbp += eo; mbody[mbp++] = '\n'; mbody[mbp] = 0; }
            }
            (void)preprocess_text(c, mbody, out, out_n, max_n, depth + 1);
            continue;
        }

        if (*out_n < max_n) {
            out[*out_n].src_line = (depth == 0) ? lno : c->cur_line;
            strncpy(out[*out_n].text, work, MAX_LINE_LEN - 1);
            out[*out_n].text[MAX_LINE_LEN - 1] = 0;
            (*out_n)++;
        }
    }
    return 0;
}

static void run_pass(asm_ctx_t *c, exp_line_t *lines, int nlines) {
    c->cur_sec = -1;
    c->rs_off = 0;
    c->proc_scope[0] = 0;
    c->in_proc = 0;
    for (int i = 0; i < c->res->sec_count; i++) {
        c->res->secs[i].size = 0;
    }

    for (int li = 0; li < nlines; li++) {
        c->cur_line = lines[li].src_line;
        c->line_pc = (c->cur_sec >= 0 && c->cur_sec < c->res->sec_count) ? cur_pc(c) : 0U;
        char line[MAX_LINE_LEN];
        strncpy(line, lines[li].text, sizeof(line) - 1);
        line[sizeof(line) - 1] = 0;
        char *p = line;

        /* Check leading label (ends with ':' or starts at col 0 without whitespace) */
        if (*p && !isspace((unsigned char)*p)) {
            char lbl[64]; size_t ll = 0;
            while (*p && !isspace((unsigned char)*p) && *p != ':' && ll < 63) lbl[ll++] = *p++;
            lbl[ll] = 0;
            if (*p == ':') {
                p++;
                (void)cur_sec(c);
                sym_define(c, lbl, cur_pc(c), c->cur_sec, 0, 0);
            } else {
                while (*p && isspace((unsigned char)*p)) p++;
                /* Label EQU/RS without colon */
                if (strncasecmp(p, "equ", 3) == 0 && isspace((unsigned char)p[3])) {
                    int64_t v = eval_expr(c, p + 4, NULL, NULL, NULL);
                    sym_define(c, lbl, (uint32_t)v, -1, 1, 0);
                    continue;
                }
                if (p[0] == '=') {
                    int64_t v = eval_expr(c, p + 1, NULL, NULL, NULL);
                    sym_define(c, lbl, (uint32_t)v, -1, 1, 0);
                    continue;
                }
                if (strncasecmp(p, "rs.", 3) == 0) {
                    int szb = (tolower((unsigned char)p[3]) == 'b') ? 1 : (tolower((unsigned char)p[3]) == 'l') ? 4 : 2;
                    sym_define(c, lbl, c->rs_off, -1, 1, 0);
                    c->rs_off += (uint32_t)eval_expr(c, p + 4, NULL, NULL, NULL) * (uint32_t)szb;
                    continue;
                }
                /* Otherwise it's a label without colon */
                sym_define(c, lbl, cur_pc(c), c->cur_sec, 0, 0);
            }
        }
        p = trim_ws(p);
        if (!*p) continue;

        char mnem[32]; size_t ml = 0;
        while (*p && !isspace((unsigned char)*p) && ml < 31) mnem[ml++] = *p++;
        mnem[ml] = 0;
        p = trim_ws(p);

        /* PROC / ENDP */
        if (strcasecmp(mnem, "proc") == 0 || strcasecmp(mnem, "beginproc") == 0) {
            char *pops[2] = {0};
            int pn = split_ops(p, pops, 2);
            if (pn >= 1) {
                strncpy(c->proc_scope, pops[0], sizeof(c->proc_scope) - 1);
                c->proc_regs[0] = 0;
                c->in_proc = 1;
                sym_define(c, pops[0], cur_pc(c), c->cur_sec, 0, 1);
                if (pn >= 2 && pops[1][0]) {
                    strncpy(c->proc_regs, pops[1], sizeof(c->proc_regs) - 1);
                    emit_movem_str(c, pops[1], "-(sp)", 1);
                }
            }
            continue;
        }
        if (strcasecmp(mnem, "endp") == 0 || strcasecmp(mnem, "endproc") == 0) {
            if (c->in_proc && c->proc_regs[0]) {
                emit_movem_str(c, "(sp)+", c->proc_regs, 1);
                emit_w(c, 0x4E75U); /* RTS */
            }
            c->proc_scope[0] = 0;
            c->proc_regs[0] = 0;
            c->in_proc = 0;
            continue;
        }

        assemble_insn(c, mnem, p);
    }
}

void aixasm_result_init(aixasm_asm_result_t *res) {
    if (!res) return;
    memset(res, 0, sizeof(*res));
}

void aixasm_result_free(aixasm_asm_result_t *res) {
    if (!res) return;
    for (int i = 0; i < res->sec_count; i++) {
        free(res->secs[i].data);
        res->secs[i].data = NULL;
    }
    free(res->out_buf);
    res->out_buf = NULL;
    res->out_size = 0;
}

int aixasm_assemble(const char *src, const aixasm_asm_opts_t *opts, aixasm_asm_result_t *out) {
    if (!src || !out) return -1;
    aixasm_result_init(out);

    asm_ctx_t c;
    memset(&c, 0, sizeof(c));
    c.res = out;
    c.opts = opts;
    c.cur_sec = -1;
    c.pic_mode = (opts && opts->mode == AIXASM_MODE_PIC) ? 1 : 0;
    c.macros = (macro_def_t *)calloc(AIXASM_MAX_MACROS, sizeof(macro_def_t));
    exp_line_t *lines = (exp_line_t *)calloc(MAX_EXPAND_LINES, sizeof(exp_line_t));
    if (!c.macros || !lines) { free(c.macros); free(lines); return -1; }

    int nlines = 0;
    (void)preprocess_text(&c, src, lines, &nlines, MAX_EXPAND_LINES, 0);

    c.pass = 1;
    run_pass(&c, lines, nlines);
    c.pass = 1;
    run_pass(&c, lines, nlines);
    c.pass = 2;
    c.pic_mode = (opts && opts->mode == AIXASM_MODE_PIC) ? 1 : c.pic_mode;
    out->effective_mode = c.pic_mode ? AIXASM_MODE_PIC : (opts ? opts->mode : AIXASM_MODE_FIXED);
    run_pass(&c, lines, nlines);

    free(c.macros);
    free(lines);

    if (out->error_count == 0) {
        if (opts && opts->emit_obj) {
            (void)aixasm_emit_hunk_obj(out);
        } else if (opts && opts->mode == AIXASM_MODE_RAW) {
            if (out->sec_count > 0 && out->secs[0].data) {
                out->out_buf = (uint8_t *)malloc(out->secs[0].size);
                if (out->out_buf) {
                    memcpy(out->out_buf, out->secs[0].data, out->secs[0].size);
                    out->out_size = out->secs[0].size;
                }
            }
        } else {
            (void)aixasm_emit_hunk_exe(out, (!opts || opts->emit_syms) ? 1 : 0);
        }
        out->ok = (out->out_buf != NULL && out->error_count == 0);
        if (out->ok) {
            snprintf(out->log + c.log_pos, sizeof(out->log) - c.log_pos,
                     "ASM OK [%s]: %lu B, %d hunk(s), %d sym(s), %d reloc(s), %d warn(s)\n",
                     (opts && opts->emit_obj) ? "HUNK_OBJ" : (c.pic_mode ? "PIC" : "FIXED"),
                     (unsigned long)out->out_size, out->sec_count, out->sym_count,
                     out->reloc_count, out->warn_count);
        }
    }
    return out->ok ? 0 : -1;
}

int aixasm_assemble_file(const char *path, const aixasm_asm_opts_t *opts, aixasm_asm_result_t *out) {
    size_t sz = 0;
    uint8_t *buf = aixasm_read_file(path, &sz);
    if (!buf) {
        if (out) {
            aixasm_result_init(out);
            snprintf(out->log, sizeof(out->log), "Error: cannot open '%s'\n", path);
        }
        return -1;
    }
    char dir[256] = "";
    const char *sl = strrchr(path, '/');
    if (sl) { size_t l = (size_t)(sl - path); if (l > 255) l = 255; memcpy(dir, path, l); dir[l] = 0; }
    aixasm_asm_opts_t eff;
    if (opts) eff = *opts; else memset(&eff, 0, sizeof(eff));
    if (!eff.base_dir && dir[0]) eff.base_dir = dir;
    int rc = aixasm_assemble((const char *)buf, &eff, out);
    free(buf);
    return rc;
}

int aixasm_assemble_line(const char *line, uint32_t pc, uint8_t *out_bytes, int max_bytes) {
    if (!line || !out_bytes || max_bytes <= 0) return -1;
    char src[256];
    snprintf(src, sizeof(src), "        ORG $%08X\n        %s\n        END\n", pc, line);
    aixasm_asm_opts_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.mode = AIXASM_MODE_RAW;
    aixasm_asm_result_t *res = (aixasm_asm_result_t *)calloc(1, sizeof(*res));
    if (!res) return -1;
    int rc = aixasm_assemble(src, &opts, res);
    int n = -1;
    if (rc == 0 && res->out_buf && (int)res->out_size <= max_bytes) {
        memcpy(out_bytes, res->out_buf, res->out_size);
        n = (int)res->out_size;
    }
    aixasm_result_free(res);
    free(res);
    return n;
}
