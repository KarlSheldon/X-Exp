/* Clean-room bignum.library v37.28 (arbitrary-precision multi-limb unsigned integer arithmetic).
 * Pure 32-bit limbs (up to 64 limbs = 2048 bits), zero 64-bit / or %.
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-120 (16 functions).
 */
#include "aminet_lib_common.h"

#define BN_LIMBS 64

typedef struct {
    ULONG d[BN_LIMBS];
    int   n; /* active limbs */
} bn_t;

struct Library *bn_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 37;
    lib->lib_Revision = 28;
    return lib;
}

static void bn_norm(bn_t *a) {
    while (a->n > 0 && a->d[a->n - 1] == 0) a->n--;
}

bn_t *c_BN_Alloc(void) {
    return (bn_t *)am_AllocMem(sizeof(bn_t), MEMF_PUBLIC | MEMF_CLEAR);
}
void c_BN_Free(bn_t *a) { if (a) am_FreeMem(a, sizeof(bn_t)); }
void c_BN_Copy(bn_t *dst, const bn_t *src) {
    if (dst && src && dst != src) memcpy(dst, src, sizeof(bn_t));
}
void c_BN_SetU32(bn_t *a, ULONG v) {
    if (!a) return;
    memset(a, 0, sizeof(*a));
    if (v) { a->d[0] = v; a->n = 1; }
}
ULONG c_BN_BitLen(const bn_t *a) {
    if (!a || a->n <= 0) return 0;
    ULONG top = a->d[a->n - 1];
    ULONG bits = (ULONG)(a->n - 1) * 32UL;
    while (top) { bits++; top >>= 1; }
    return bits;
}
LONG c_BN_Compare(const bn_t *a, const bn_t *b) {
    if (!a || !b) return 0;
    if (a->n != b->n) return (a->n > b->n) ? 1 : -1;
    for (int i = a->n - 1; i >= 0; i--) {
        if (a->d[i] != b->d[i]) return (a->d[i] > b->d[i]) ? 1 : -1;
    }
    return 0;
}
void c_BN_Add(bn_t *r, const bn_t *a, const bn_t *b) {
    if (!r || !a || !b) return;
    ULONG carry = 0;
    int mx = (a->n > b->n) ? a->n : b->n;
    if (mx >= BN_LIMBS) mx = BN_LIMBS - 1;
    bn_t tmp; memset(&tmp, 0, sizeof(tmp));
    for (int i = 0; i < mx || (carry && i < BN_LIMBS); i++) {
        ULONG av = (i < a->n) ? a->d[i] : 0;
        ULONG bv = (i < b->n) ? b->d[i] : 0;
        ULONG s1 = av + bv;
        ULONG c1 = (s1 < av) ? 1U : 0U;
        ULONG s2 = s1 + carry;
        ULONG c2 = (s2 < s1) ? 1U : 0U;
        tmp.d[i] = s2;
        carry = c1 + c2;
        tmp.n = i + 1;
    }
    bn_norm(&tmp);
    *r = tmp;
}
void c_BN_Sub(bn_t *r, const bn_t *a, const bn_t *b) {
    if (!r || !a || !b) return;
    if (c_BN_Compare(a, b) <= 0) { c_BN_SetU32(r, 0); return; }
    ULONG borrow = 0;
    bn_t tmp; memset(&tmp, 0, sizeof(tmp));
    for (int i = 0; i < a->n; i++) {
        ULONG av = a->d[i];
        ULONG bv = (i < b->n) ? b->d[i] : 0;
        ULONG d1 = av - bv;
        ULONG b1 = (av < bv) ? 1U : 0U;
        ULONG d2 = d1 - borrow;
        ULONG b2 = (d1 < borrow) ? 1U : 0U;
        tmp.d[i] = d2;
        borrow = b1 + b2;
    }
    tmp.n = a->n;
    bn_norm(&tmp);
    *r = tmp;
}

/* Pure 32-bit half-word multiply: (hi:lo) = x * y */
static void mul32(ULONG x, ULONG y, ULONG *hi, ULONG *lo) {
    ULONG xl = x & 0xFFFFU, xh = x >> 16;
    ULONG yl = y & 0xFFFFU, yh = y >> 16;
    ULONG p0 = xl * yl;
    ULONG p1 = xl * yh;
    ULONG p2 = xh * yl;
    ULONG p3 = xh * yh;
    ULONG mid = (p0 >> 16) + (p1 & 0xFFFFU) + (p2 & 0xFFFFU);
    *lo = (p0 & 0xFFFFU) | (mid << 16);
    *hi = p3 + (p1 >> 16) + (p2 >> 16) + (mid >> 16);
}

void c_BN_Mul(bn_t *r, const bn_t *a, const bn_t *b) {
    if (!r || !a || !b) return;
    bn_t tmp; memset(&tmp, 0, sizeof(tmp));
    for (int i = 0; i < a->n; i++) {
        ULONG carry = 0;
        for (int j = 0; j < b->n && i + j < BN_LIMBS; j++) {
            ULONG hi, lo;
            mul32(a->d[i], b->d[j], &hi, &lo);
            ULONG s1 = tmp.d[i + j] + lo;
            ULONG c1 = (s1 < lo) ? 1U : 0U;
            ULONG s2 = s1 + carry;
            ULONG c2 = (s2 < s1) ? 1U : 0U;
            tmp.d[i + j] = s2;
            carry = hi + c1 + c2;
        }
        if (i + b->n < BN_LIMBS) tmp.d[i + b->n] += carry;
    }
    tmp.n = (a->n + b->n < BN_LIMBS) ? (a->n + b->n) : BN_LIMBS;
    bn_norm(&tmp);
    *r = tmp;
}

static void bn_shl1(bn_t *a) {
    ULONG carry = 0;
    for (int i = 0; i < a->n; i++) {
        ULONG nc = a->d[i] >> 31;
        a->d[i] = (a->d[i] << 1) | carry;
        carry = nc;
    }
    if (carry && a->n < BN_LIMBS) a->d[a->n++] = 1;
}

void c_BN_DivMod(bn_t *q, bn_t *rem, const bn_t *a, const bn_t *b) {
    if (!a || !b || b->n == 0) {
        if (q) c_BN_SetU32(q, 0);
        if (rem) c_BN_SetU32(rem, 0);
        return;
    }
    bn_t qq, rr;
    memset(&qq, 0, sizeof(qq));
    memset(&rr, 0, sizeof(rr));
    ULONG bits = c_BN_BitLen(a);
    for (LONG bi = (LONG)bits - 1; bi >= 0; bi--) {
        bn_shl1(&rr);
        int limb = (int)((ULONG)bi >> 5);
        int bit  = (int)((ULONG)bi & 31U);
        if ((a->d[limb] >> bit) & 1U) {
            if (rr.n == 0) rr.n = 1;
            rr.d[0] |= 1U;
        }
        if (c_BN_Compare(&rr, b) >= 0) {
            c_BN_Sub(&rr, &rr, b);
            if (qq.n <= limb) qq.n = limb + 1;
            qq.d[limb] |= (1UL << bit);
        }
    }
    bn_norm(&qq); bn_norm(&rr);
    if (q) *q = qq;
    if (rem) *rem = rr;
}

void c_BN_ModExp(bn_t *r, const bn_t *base, const bn_t *exp, const bn_t *mod) {
    if (!r || !base || !exp || !mod || mod->n == 0) return;
    bn_t res, b, prod;
    c_BN_SetU32(&res, 1);
    c_BN_DivMod(NULL, &b, base, mod);
    ULONG bits = c_BN_BitLen(exp);
    for (ULONG bi = 0; bi < bits; bi++) {
        int limb = (int)(bi >> 5), bit = (int)(bi & 31U);
        if ((exp->d[limb] >> bit) & 1U) {
            c_BN_Mul(&prod, &res, &b);
            c_BN_DivMod(NULL, &res, &prod, mod);
        }
        if (bi + 1 < bits) {
            c_BN_Mul(&prod, &b, &b);
            c_BN_DivMod(NULL, &b, &prod, mod);
        }
    }
    *r = res;
}

void c_BN_GCD(bn_t *r, const bn_t *a, const bn_t *b) {
    if (!r || !a || !b) return;
    bn_t x = *a, y = *b, t;
    while (y.n > 0) {
        c_BN_DivMod(NULL, &t, &x, &y);
        x = y; y = t;
    }
    *r = x;
}

LONG c_BN_FromHex(bn_t *a, CONST_STRPTR hex) {
    if (!a || !hex) return -1;
    c_BN_SetU32(a, 0);
    if (hex[0] == '0' && (hex[1] == 'x' || hex[1] == 'X')) hex += 2;
    for (; *hex; hex++) {
        ULONG nib;
        if (*hex >= '0' && *hex <= '9') nib = (ULONG)(*hex - '0');
        else if (*hex >= 'a' && *hex <= 'f') nib = (ULONG)(*hex - 'a' + 10);
        else if (*hex >= 'A' && *hex <= 'F') nib = (ULONG)(*hex - 'A' + 10);
        else break;
        ULONG carry = nib;
        for (int i = 0; i < a->n; i++) {
            ULONG nc = a->d[i] >> 28;
            a->d[i] = (a->d[i] << 4) | carry;
            carry = nc;
        }
        if (carry && a->n < BN_LIMBS) a->d[a->n++] = carry;
    }
    bn_norm(a);
    return 0;
}

LONG c_BN_ToHex(const bn_t *a, STRPTR buf, ULONG cap) {
    static const char hx[] = "0123456789abcdef";
    if (!a || !buf || cap < 2) return 0;
    if (a->n == 0) { buf[0] = '0'; buf[1] = '\0'; return 1; }
    ULONG o = 0;
    int started = 0;
    for (int i = a->n - 1; i >= 0; i--) {
        for (int s = 28; s >= 0; s -= 4) {
            ULONG nib = (a->d[i] >> s) & 0x0FU;
            if (!started && !nib) continue;
            started = 1;
            if (o + 1 < cap) buf[o++] = hx[nib];
        }
    }
    buf[o] = '\0';
    return (LONG)o;
}

LONG c_BN_FromDec(bn_t *a, CONST_STRPTR dec) {
    if (!a || !dec) return -1;
    c_BN_SetU32(a, 0);
    bn_t ten, dig;
    c_BN_SetU32(&ten, 10);
    for (; *dec >= '0' && *dec <= '9'; dec++) {
        c_BN_Mul(a, a, &ten);
        c_BN_SetU32(&dig, (ULONG)(*dec - '0'));
        c_BN_Add(a, a, &dig);
    }
    return 0;
}

LONG c_BN_ToDec(const bn_t *a, STRPTR buf, ULONG cap) {
    if (!a || !buf || cap < 2) return 0;
    if (a->n == 0) { buf[0] = '0'; buf[1] = '\0'; return 1; }
    bn_t cur = *a, ten, q, rem;
    c_BN_SetU32(&ten, 10);
    char rev[256]; ULONG n = 0;
    while (cur.n > 0 && n < 255) {
        c_BN_DivMod(&q, &rem, &cur, &ten);
        rev[n++] = (char)('0' + (rem.n ? rem.d[0] : 0));
        cur = q;
    }
    ULONG o = 0;
    for (ULONG i = 0; i < n && o + 1 < cap; i++) buf[o++] = rev[n - 1 - i];
    buf[o] = '\0';
    return (LONG)o;
}

AMINET_LIB_BASE_STUBS(bn, bn_init)
LVO_FN0(_bn_alloc,  c_BN_Alloc)
LVO_FN1(_bn_free,   c_BN_Free,    "%a0")
LVO_FN2(_bn_setu,   c_BN_SetU32,  "%a0", "%d0")
LVO_FN2(_bn_fhex,   c_BN_FromHex, "%a0", "%a1")
LVO_FN3(_bn_thex,   c_BN_ToHex,   "%a0", "%a1", "%d0")
LVO_FN2(_bn_fdec,   c_BN_FromDec, "%a0", "%a1")
LVO_FN3(_bn_tdec,   c_BN_ToDec,   "%a0", "%a1", "%d0")
LVO_FN2(_bn_cmp,    c_BN_Compare, "%a0", "%a1")
LVO_FN3(_bn_add,    c_BN_Add,     "%a0", "%a1", "%a2")
LVO_FN3(_bn_sub,    c_BN_Sub,     "%a0", "%a1", "%a2")
LVO_FN3(_bn_mul,    c_BN_Mul,     "%a0", "%a1", "%a2")
LVO_FN4(_bn_divm,   c_BN_DivMod,  "%a0", "%a1", "%a2", "%a3")
LVO_FN4(_bn_mexp,   c_BN_ModExp,  "%a0", "%a1", "%a2", "%a3")
LVO_FN3(_bn_gcd,    c_BN_GCD,     "%a0", "%a1", "%a2")
LVO_FN1(_bn_bits,   c_BN_BitLen,  "%a0")
LVO_FN2(_bn_copy,   c_BN_Copy,    "%a0", "%a1")

static const ULONG g_bn_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_bn_open_entry, (ULONG)_bn_close_entry, (ULONG)_bn_expunge_entry, (ULONG)_bn_extfunc_entry,
    (ULONG)_bn_alloc, /* -30 */  (ULONG)_bn_free,  /* -36 */
    (ULONG)_bn_setu,  /* -42 */  (ULONG)_bn_fhex,  /* -48 */
    (ULONG)_bn_thex,  /* -54 */  (ULONG)_bn_fdec,  /* -60 */
    (ULONG)_bn_tdec,  /* -66 */  (ULONG)_bn_cmp,   /* -72 */
    (ULONG)_bn_add,   /* -78 */  (ULONG)_bn_sub,   /* -84 */
    (ULONG)_bn_mul,   /* -90 */  (ULONG)_bn_divm,  /* -96 */
    (ULONG)_bn_mexp,  /* -102 */ (ULONG)_bn_gcd,   /* -108 */
    (ULONG)_bn_bits,  /* -114 */ (ULONG)_bn_copy,  /* -120 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(bn, "bignum.library", "bignum 37.28 (Clean-Room)", 37)
