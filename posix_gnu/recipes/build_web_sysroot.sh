#!/usr/bin/env bash
set -euo pipefail

# Build upstream C web, TLS, HTTP/2, compression, HTML/CSS, font, image, and scripting
# libraries into build/m68k-sysroot for native MC68060 AmigaOS68k (dynamic glibc, static libs).
#
# Usage:
#   bash posix_gnu/recipes/build_web_sysroot.sh

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
SYSROOT="${REPO_ROOT}/build/m68k-sysroot"
SRC_DIR="/tmp/web_src"
BLD_DIR="/tmp/web_bld"
JOBS="$(nproc)"
if [ "${JOBS}" -gt 4 ]; then JOBS=4; fi

if [ ! -f "${SYSROOT}/lib/libc.so.6" ]; then
    echo "ERROR: ${SYSROOT}/lib/libc.so.6 not found. Run build_gnu_sysroot.sh first." >&2
    exit 1
fi

mkdir -p "${SYSROOT}/usr/lib" "${SYSROOT}/usr/include" "${SYSROOT}/usr/bin" \
         "${SYSROOT}/etc/ssl/certs" "${SYSROOT}/Devs/Certs" "${SRC_DIR}" "${BLD_DIR}"

HOST_TRIPLET="m68k-linux-gnu"
CROSS_CC="m68k-linux-gnu-gcc"
CROSS_CXX="m68k-linux-gnu-g++"
CROSS_AR="m68k-linux-gnu-ar"
CROSS_RANLIB="m68k-linux-gnu-ranlib"
CROSS_STRIP="m68k-linux-gnu-strip"

BASE_FLAGS="-m68060 -O2 -g0 -U_TIME_BITS -U_FILE_OFFSET_BITS -U_FORTIFY_SOURCE"
SYS_LINK="-B${SYSROOT}/usr/lib -L${SYSROOT}/usr/lib -L${SYSROOT}/lib"
SYS_CC="${CROSS_CC} ${BASE_FLAGS} --sysroot=${SYSROOT} ${SYS_LINK} -isystem ${SYSROOT}/usr/include"
SYS_CXX="${CROSS_CXX} ${BASE_FLAGS} --sysroot=${SYSROOT} ${SYS_LINK} -isystem ${SYSROOT}/usr/include"

TOOLCHAIN_CMAKE="${BLD_DIR}/m68k-toolchain.cmake"
cat > "${TOOLCHAIN_CMAKE}" <<EOF
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR m68k)
set(CMAKE_C_COMPILER ${CROSS_CC})
set(CMAKE_CXX_COMPILER ${CROSS_CXX})
set(CMAKE_AR ${CROSS_AR})
set(CMAKE_RANLIB ${CROSS_RANLIB})
set(CMAKE_SYSROOT ${SYSROOT})
set(CMAKE_C_FLAGS_INIT "${BASE_FLAGS} -isystem ${SYSROOT}/usr/include")
set(CMAKE_CXX_FLAGS_INIT "${BASE_FLAGS} -isystem ${SYSROOT}/usr/include")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${SYS_LINK} -Wl,-rpath-link,${SYSROOT}/lib -Wl,-rpath-link,${SYSROOT}/usr/lib")
set(CMAKE_FIND_ROOT_PATH ${SYSROOT} ${SYSROOT}/usr)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_POSITION_INDEPENDENT_CODE OFF)
EOF

CMAKE_COMMON=(
    -G Ninja
    -DCMAKE_TOOLCHAIN_FILE="${TOOLCHAIN_CMAKE}"
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_INSTALL_PREFIX=/usr
    -DCMAKE_INSTALL_LIBDIR=lib
)

download_and_extract() {
    local name="$1"
    local url="$2"
    local tarball="${SRC_DIR}/${name}-$(basename "${url}")"
    if [ ! -f "${tarball}" ]; then
        echo "[FETCH] ${url}"
        curl -fL --retry 3 --retry-delay 2 -o "${tarball}.part" "${url}"
        mv "${tarball}.part" "${tarball}"
    fi
    local outdir="${SRC_DIR}/${name}"
    rm -rf "${outdir}"
    mkdir -p "${outdir}"
    echo "[EXTRACT] ${tarball} -> ${outdir}"
    case "${tarball}" in
        *.tar.xz)  tar -xJf "${tarball}" -C "${outdir}" --strip-components=1 ;;
        *.tar.bz2) tar -xjf "${tarball}" -C "${outdir}" --strip-components=1 ;;
        *.tar.gz)  tar -xzf "${tarball}" -C "${outdir}" --strip-components=1 ;;
        *) echo "Unknown tarball format: ${tarball}" >&2; exit 1 ;;
    esac
}

# 1. Network config & Mozilla CA roots
if [ ! -f "${SYSROOT}/.stamp_web_certs" ]; then
    echo "=== [1/14] Network config & Mozilla CA roots ==="
    printf "127.0.0.1 localhost amiga060\n::1 localhost\n" > "${SYSROOT}/etc/hosts"
    printf "passwd: files\ngroup: files\nhosts: files dns\nservices: files\nprotocols: files\n" > "${SYSROOT}/etc/nsswitch.conf"
    cp -f /etc/ssl/certs/ca-certificates.crt "${SYSROOT}/etc/ssl/certs/ca-certificates.crt"
    cp -f /etc/ssl/certs/ca-certificates.crt "${SYSROOT}/Devs/Certs/cacert.pem"
    touch "${SYSROOT}/.stamp_web_certs"
fi

# 2. mbedTLS 3.6.2 (TLS 1.2 + TLS 1.3 + ALPN + SNI + PSA Crypto + MC68060 mulu.l & Curve25519 fast-path)
if [ ! -f "${SYSROOT}/.stamp_web_mbedtls" ]; then
    echo "=== [2/14] mbedTLS 3.6.2 ==="
    download_and_extract "mbedtls-3.6.2" "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.2/mbedtls-3.6.2.tar.bz2"
    python3 - "${SRC_DIR}/mbedtls-3.6.2" <<'PYEOF'
import os, sys

root = sys.argv[1]

# (a) library/bn_mul.h: enable branchless, zero-addx inline mulu.l MULADDC for MC68020-MC68060
bn_path = os.path.join(root, "library", "bn_mul.h")
with open(bn_path, "r") as f:
    bn = f.read()
start_tag = "#if defined(__mc68020__) || defined(__mcpu32__)"
end_tag = "#endif /* MC68000 */"
si = bn.find(start_tag)
ei = bn.find(end_tag, si)
assert si >= 0 and ei > si, "m68k MULADDC block not found in bn_mul.h"
new_m68k = r"""#if defined(__mc68020__) || defined(__mc68030__) || defined(__mc68040__) || \
    defined(__mc68060__) || defined(__mcpu32__)

/* Clean-room branchless MC68060-friendly MULADDC using mulu.l + scs/extb.l/sub.l
 * (avoids __muldi3 libgcc calls, avoids undefined-X bugs, 100% straight-line JIT). */
#define MULADDC_X1_INIT                                 \
    {                                                   \
        mbedtls_mpi_uint _h, _l, _t;

#define MULADDC_X1_CORE                                 \
        _l = *s++;                                      \
        __asm__ (                                       \
            "mulu.l %5, %0:%1\n\t"                      \
            "add.l  %2, %1\n\t"                         \
            "scs    %4\n\t"                             \
            "extb.l %4\n\t"                             \
            "sub.l  %4, %0\n\t"                         \
            "moveq  #0, %2\n\t"                         \
            "add.l  %1, (%3)+\n\t"                      \
            "scs    %4\n\t"                             \
            "extb.l %4\n\t"                             \
            "sub.l  %4, %2\n\t"                         \
            "add.l  %0, %2\n\t"                         \
            : "=&d" (_h), "+&d" (_l), "+&d" (c),        \
              "+a" (d), "=&d" (_t)                      \
            : "d" (b)                                   \
            : "cc", "memory"                            \
        );

#define MULADDC_X1_STOP                                 \
    }

#endif /* MC68000 */"""
bn = bn[:si] + new_m68k + bn[ei + len(end_tag):]
with open(bn_path, "w") as f:
    f.write(bn)

# (b) library/ecp.c: clean-room constant-time RFC 7748 Curve25519 (8x32-bit limbs + mulu.l)
ecp_path = os.path.join(root, "library", "ecp.c")
with open(ecp_path, "r") as f:
    ecp = f.read()

helper_anchor = "static int ecp_mul_mxz(mbedtls_ecp_group *grp, mbedtls_ecp_point *R,"
hi = ecp.find(helper_anchor)
assert hi >= 0, "ecp_mul_mxz not found in ecp.c"

c25519_code = r"""#if defined(MBEDTLS_ECP_DP_CURVE25519_ENABLED)
typedef uint32_t c25519_fe[8];

static inline void c25519_mul32(uint32_t a, uint32_t b, uint32_t *hi, uint32_t *lo)
{
#if defined(__mc68020__) || defined(__mc68030__) || defined(__mc68040__) || defined(__mc68060__)
    uint32_t h, l = a;
    __asm__("mulu.l %2,%0:%1" : "=d"(h), "+d"(l) : "d"(b));
    *hi = h;
    *lo = l;
#else
    uint64_t p = (uint64_t)a * (uint64_t)b;
    *hi = (uint32_t)(p >> 32);
    *lo = (uint32_t)p;
#endif
}

static void c25519_add(c25519_fe out, const c25519_fe a, const c25519_fe b)
{
    uint32_t c = 0;
    for (int i = 0; i < 8; i++) {
        uint32_t s = a[i] + b[i];
        uint32_t c1 = (s < a[i]);
        uint32_t s2 = s + c;
        uint32_t c2 = (s2 < s);
        out[i] = s2;
        c = c1 + c2;
    }
    uint32_t add = c * 38U;
    for (int i = 0; i < 8; i++) {
        uint32_t v = out[i] + add;
        add = (v < out[i]);
        out[i] = v;
    }
    out[0] += add * 38U;
}

static void c25519_sub(c25519_fe out, const c25519_fe a, const c25519_fe b)
{
    uint32_t brw = 0;
    for (int i = 0; i < 8; i++) {
        uint32_t d = a[i] - brw;
        uint32_t b1 = (a[i] < brw);
        uint32_t d2 = d - b[i];
        uint32_t b2 = (d < b[i]);
        out[i] = d2;
        brw = b1 + b2;
    }
    uint32_t sub = brw * 38U;
    for (int i = 0; i < 8; i++) {
        uint32_t d = out[i] - sub;
        sub = (out[i] < sub);
        out[i] = d;
    }
    out[0] -= sub * 38U;
}

static void c25519_mul(c25519_fe out, const c25519_fe a, const c25519_fe b)
{
    uint32_t t[16];
    memset(t, 0, sizeof(t));
    for (int i = 0; i < 8; i++) {
        uint32_t ai = a[i];
        uint32_t carry = 0;
        for (int j = 0; j < 8; j++) {
            uint32_t hi, lo;
            c25519_mul32(ai, b[j], &hi, &lo);
            lo += carry; hi += (lo < carry);
            uint32_t s = t[i + j] + lo;
            hi += (s < lo);
            t[i + j] = s;
            carry = hi;
        }
        t[i + 8] = carry;
    }
    uint32_t carry = 0;
    for (int i = 0; i < 8; i++) {
        uint32_t hi, lo;
        c25519_mul32(t[i + 8], 38U, &hi, &lo);
        lo += carry; hi += (lo < carry);
        uint32_t s = t[i] + lo;
        hi += (s < lo);
        out[i] = s;
        carry = hi;
    }
    uint32_t add = carry * 38U;
    for (int i = 0; i < 8; i++) {
        uint32_t s = out[i] + add;
        add = (s < out[i]);
        out[i] = s;
    }
    uint32_t add2 = add * 38U;
    for (int i = 0; i < 8; i++) {
        uint32_t s = out[i] + add2;
        add2 = (s < out[i]);
        out[i] = s;
    }
    out[0] += add2 * 38U;
}

static void c25519_mul121665(c25519_fe out, const c25519_fe a)
{
    uint32_t carry = 0;
    for (int i = 0; i < 8; i++) {
        uint32_t hi, lo;
        c25519_mul32(a[i], 121665U, &hi, &lo);
        lo += carry; hi += (lo < carry);
        out[i] = lo;
        carry = hi;
    }
    uint32_t hi, lo;
    c25519_mul32(carry, 38U, &hi, &lo);
    for (int i = 0; i < 8; i++) {
        uint32_t s = out[i] + lo;
        lo = (s < out[i]);
        out[i] = s;
    }
    out[0] += lo * 38U;
}

static void c25519_cswap(c25519_fe a, c25519_fe b, uint32_t swap)
{
    uint32_t mask = (uint32_t)0U - (swap & 1U);
    for (int i = 0; i < 8; i++) {
        uint32_t d = mask & (a[i] ^ b[i]);
        a[i] ^= d;
        b[i] ^= d;
    }
}

static void c25519_freeze(c25519_fe r)
{
    for (int k = 0; k < 2; k++) {
        uint32_t top = r[7] >> 31;
        r[7] &= 0x7FFFFFFFU;
        uint32_t add = top * 19U;
        for (int i = 0; i < 8; i++) {
            uint32_t s = r[i] + add;
            add = (s < r[i]);
            r[i] = s;
        }
    }
    static const uint32_t p[8] = {
        0xFFFFFFEDU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU,
        0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0x7FFFFFFFU
    };
    c25519_fe t;
    uint32_t brw = 0;
    for (int i = 0; i < 8; i++) {
        uint32_t d = r[i] - brw;
        uint32_t b1 = (r[i] < brw);
        uint32_t d2 = d - p[i];
        uint32_t b2 = (d < p[i]);
        t[i] = d2;
        brw = b1 + b2;
    }
    uint32_t take_t = 0U - (1U - brw);
    for (int i = 0; i < 8; i++) {
        r[i] ^= take_t & (r[i] ^ t[i]);
    }
}

static void c25519_inv(c25519_fe out, const c25519_fe z)
{
    c25519_fe r, t;
    memcpy(t, z, sizeof(t));
    memset(r, 0, sizeof(r));
    r[0] = 1U;
    for (int i = 0; i < 255; i++) {
        if (i != 2 && i != 4) {
            c25519_mul(r, r, t);
        }
        if (i < 254) {
            c25519_mul(t, t, t);
        }
    }
    memcpy(out, r, sizeof(r));
}

static int c25519_scalarmult(uint8_t out[32], const uint8_t k[32], const uint8_t u[32], int top_bit)
{
    c25519_fe x1, x2, z2, x3, z3, A, AA, B, BB, E, C, D, DA, CB, T;
    for (int i = 0; i < 8; i++) {
        x1[i] = (uint32_t)u[4 * i] | ((uint32_t)u[4 * i + 1] << 8) |
                ((uint32_t)u[4 * i + 2] << 16) | ((uint32_t)u[4 * i + 3] << 24);
    }
    memset(x2, 0, sizeof(x2)); x2[0] = 1U;
    memset(z2, 0, sizeof(z2));
    memcpy(x3, x1, sizeof(x3));
    memset(z3, 0, sizeof(z3)); z3[0] = 1U;
    uint32_t swap = 0;
    for (int t = top_bit; t >= 0; t--) {
        uint32_t kt = (t < 256) ? ((k[t >> 3] >> (t & 7)) & 1U) : 0U;
        swap ^= kt;
        c25519_cswap(x2, x3, swap);
        c25519_cswap(z2, z3, swap);
        swap = kt;
        c25519_add(A, x2, z2);
        c25519_mul(AA, A, A);
        c25519_sub(B, x2, z2);
        c25519_mul(BB, B, B);
        c25519_sub(E, AA, BB);
        c25519_add(C, x3, z3);
        c25519_sub(D, x3, z3);
        c25519_mul(DA, D, A);
        c25519_mul(CB, C, B);
        c25519_add(T, DA, CB);
        c25519_mul(x3, T, T);
        c25519_sub(T, DA, CB);
        c25519_mul(T, T, T);
        c25519_mul(z3, x1, T);
        c25519_mul(x2, AA, BB);
        c25519_mul121665(T, E);
        c25519_add(T, AA, T);
        c25519_mul(z2, E, T);
    }
    c25519_cswap(x2, x3, swap);
    c25519_cswap(z2, z3, swap);
    c25519_fe zc;
    memcpy(zc, z2, sizeof(zc));
    c25519_freeze(zc);
    uint32_t acc = 0;
    for (int i = 0; i < 8; i++) acc |= zc[i];
    if (acc == 0) return -1;
    c25519_inv(T, z2);
    c25519_mul(x2, x2, T);
    c25519_freeze(x2);
    for (int i = 0; i < 8; i++) {
        out[4 * i]     = (uint8_t)(x2[i] & 0xFFU);
        out[4 * i + 1] = (uint8_t)((x2[i] >> 8) & 0xFFU);
        out[4 * i + 2] = (uint8_t)((x2[i] >> 16) & 0xFFU);
        out[4 * i + 3] = (uint8_t)((x2[i] >> 24) & 0xFFU);
    }
    mbedtls_platform_zeroize(x2, sizeof(x2));
    mbedtls_platform_zeroize(x3, sizeof(x3));
    return 0;
}
#endif /* MBEDTLS_ECP_DP_CURVE25519_ENABLED */

"""

ecp = ecp[:hi] + c25519_code + ecp[hi:]
call_anchor = """    if (f_rng == NULL) {
        return MBEDTLS_ERR_ECP_BAD_INPUT_DATA;
    }"""
ci = ecp.find(call_anchor, hi)
assert ci >= 0, "f_rng guard not found in ecp_mul_mxz"
hook = call_anchor + r"""

#if defined(MBEDTLS_ECP_DP_CURVE25519_ENABLED)
    if (grp->id == MBEDTLS_ECP_DP_CURVE25519 &&
        m->s == 1 && P->X.s == 1 &&
        (int)grp->nbits <= 255 &&
        mbedtls_mpi_size(m) <= 32 &&
        mbedtls_mpi_size(&P->X) <= 32 &&
        (P->Z.n == 0 || mbedtls_mpi_cmp_int(&P->Z, 1) == 0)) {
        uint8_t k_in[32], u_in[32], u_out[32];
        if (mbedtls_mpi_write_binary_le(m, k_in, 32) == 0 &&
            mbedtls_mpi_write_binary_le(&P->X, u_in, 32) == 0 &&
            c25519_scalarmult(u_out, k_in, u_in, (int)grp->nbits) == 0) {
            mbedtls_mpi_free(&R->Y);
            ret = mbedtls_mpi_read_binary_le(&R->X, u_out, 32);
            if (ret == 0) {
                ret = mbedtls_mpi_lset(&R->Z, 1);
            }
            mbedtls_platform_zeroize(k_in, sizeof(k_in));
            mbedtls_platform_zeroize(u_out, sizeof(u_out));
            if (ret == 0) {
                return 0;
            }
        }
        mbedtls_platform_zeroize(k_in, sizeof(k_in));
    }
#endif"""
# Note: wait — we also need to NOT leak RP/PX/tmp initialized above if we return early!
# Move the fast-path right before returning? Even better, free RP/PX/tmp or goto cleanup!
hook = hook.replace("                return 0;", "                goto cleanup;")
ecp = ecp[:ci] + hook + ecp[ci + len(call_anchor):]

# (c) library/ecp.c: clean-room NIST P-256 (N=8) & P-384 (N=12) Montgomery Jacobian + Shamir's trick
nist_anchor = "static int ecp_mul_comb(mbedtls_ecp_group *grp, mbedtls_ecp_point *R,"
ni = ecp.find(nist_anchor)
assert ni >= 0, "ecp_mul_comb not found in ecp.c"

nist_code = r"""#if defined(MBEDTLS_ECP_DP_SECP256R1_ENABLED) || defined(MBEDTLS_ECP_DP_SECP384R1_ENABLED)
static inline void nist_mul_c(uint32_t *tj, uint32_t ai, uint32_t bj, uint32_t *carry)
{
#if defined(__mc68020__) || defined(__mc68030__) || defined(__mc68040__) || defined(__mc68060__)
    uint32_t c = *carry, hi, lo = ai, z;
    __asm__(
        "mulu.l %3,%0:%1\n\t"
        "add.l %4,%1\n\t"
        "scs %b2\n\t"
        "extb.l %2\n\t"
        "sub.l %2,%0"
        : "=&d"(hi), "+d"(lo), "=&d"(z)
        : "d"(bj), "d"(c)
    );
    *tj = lo;
    *carry = hi;
#else
    uint64_t p = (uint64_t)ai * (uint64_t)bj + (uint64_t)(*carry);
    *tj = (uint32_t)p;
    *carry = (uint32_t)(p >> 32);
#endif
}

static inline void nist_mac(uint32_t *tj, uint32_t ai, uint32_t bj, uint32_t *carry)
{
#if defined(__mc68020__) || defined(__mc68030__) || defined(__mc68040__) || defined(__mc68060__)
    uint32_t hi, lo = ai, z;
    __asm__(
        "mulu.l %3,%0:%1\n\t"
        "add.l %4,%1\n\t"
        "scs %b2\n\t"
        "extb.l %2\n\t"
        "sub.l %2,%0\n\t"
        "add.l %5,%1\n\t"
        "scs %b2\n\t"
        "extb.l %2\n\t"
        "sub.l %2,%0"
        : "=&d"(hi), "+d"(lo), "=&d"(z)
        : "d"(bj), "d"(*tj), "d"(*carry)
    );
    *tj = lo;
    *carry = hi;
#else
    uint64_t p = (uint64_t)ai * (uint64_t)bj + (uint64_t)(*tj) + (uint64_t)(*carry);
    *tj = (uint32_t)p;
    *carry = (uint32_t)(p >> 32);
#endif
}

typedef struct {
    int n;
    const uint32_t *p;
    const uint32_t *one;
    const uint32_t *rr;
    int bits;
} nist_curve_t;

#define NIST_MAX_N 12

#if defined(MBEDTLS_ECP_DP_SECP256R1_ENABLED)
static const uint32_t NIST_P256_P[8] = {
    0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0x00000000U,
    0x00000000U, 0x00000000U, 0x00000001U, 0xFFFFFFFFU
};
static const uint32_t NIST_P256_ONE[8] = {
    0x00000001U, 0x00000000U, 0x00000000U, 0xFFFFFFFFU,
    0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFEU, 0x00000000U
};
static const uint32_t NIST_P256_RR[8] = {
    0x00000003U, 0x00000000U, 0xFFFFFFFFU, 0xFFFFFFFBU,
    0xFFFFFFFEU, 0xFFFFFFFFU, 0xFFFFFFFDU, 0x00000004U
};
static const nist_curve_t NIST_P256 = { 8, NIST_P256_P, NIST_P256_ONE, NIST_P256_RR, 256 };
#endif

#if defined(MBEDTLS_ECP_DP_SECP384R1_ENABLED)
static const uint32_t NIST_P384_P[12] = {
    0xFFFFFFFFU, 0x00000000U, 0x00000000U, 0xFFFFFFFFU,
    0xFFFFFFFEU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU,
    0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU
};
static const uint32_t NIST_P384_ONE[12] = {
    0x00000001U, 0xFFFFFFFFU, 0xFFFFFFFFU, 0x00000000U,
    0x00000001U, 0x00000000U, 0x00000000U, 0x00000000U,
    0x00000000U, 0x00000000U, 0x00000000U, 0x00000000U
};
static const uint32_t NIST_P384_RR[12] = {
    0x00000001U, 0xFFFFFFFEU, 0x00000000U, 0x00000002U,
    0x00000000U, 0xFFFFFFFEU, 0x00000000U, 0x00000002U,
    0x00000001U, 0x00000000U, 0x00000000U, 0x00000000U
};
static const nist_curve_t NIST_P384 = { 12, NIST_P384_P, NIST_P384_ONE, NIST_P384_RR, 384 };
#endif

static const nist_curve_t *nist_curve_for_id(mbedtls_ecp_group_id id)
{
#if defined(MBEDTLS_ECP_DP_SECP256R1_ENABLED)
    if (id == MBEDTLS_ECP_DP_SECP256R1) return &NIST_P256;
#endif
#if defined(MBEDTLS_ECP_DP_SECP384R1_ENABLED)
    if (id == MBEDTLS_ECP_DP_SECP384R1) return &NIST_P384;
#endif
    return NULL;
}

static inline int nist_is_zero(const uint32_t *a, int n)
{
    uint32_t acc = 0;
    for (int i = 0; i < n; i++) acc |= a[i];
    return acc == 0;
}

static inline int nist_cmp(const uint32_t *a, const uint32_t *b, int n)
{
    for (int i = n - 1; i >= 0; i--) {
        if (a[i] != b[i]) return (a[i] < b[i]) ? -1 : 1;
    }
    return 0;
}

static inline void nist_copy(uint32_t *r, const uint32_t *a, int n)
{
    for (int i = 0; i < n; i++) r[i] = a[i];
}

static inline void nist_zero(uint32_t *r, int n)
{
    for (int i = 0; i < n; i++) r[i] = 0;
}

static void nist_add(uint32_t *r, const uint32_t *a, const uint32_t *b, const nist_curve_t *cv)
{
    int n = cv->n;
    const uint32_t *p = cv->p;
    uint32_t c = 0, t[NIST_MAX_N];
    for (int i = 0; i < n; i++) {
        uint32_t s = a[i] + b[i];
        uint32_t c1 = (s < a[i]);
        uint32_t s2 = s + c;
        uint32_t c2 = (s2 < s);
        t[i] = s2;
        c = c1 + c2;
    }
    if (c || nist_cmp(t, p, n) >= 0) {
        uint32_t brw = 0;
        for (int i = 0; i < n; i++) {
            uint32_t d = t[i] - brw;
            uint32_t b1 = (t[i] < brw);
            uint32_t d2 = d - p[i];
            uint32_t b2 = (d < p[i]);
            r[i] = d2;
            brw = b1 + b2;
        }
    } else {
        nist_copy(r, t, n);
    }
}

static void nist_sub(uint32_t *r, const uint32_t *a, const uint32_t *b, const nist_curve_t *cv)
{
    int n = cv->n;
    const uint32_t *p = cv->p;
    uint32_t brw = 0, t[NIST_MAX_N];
    for (int i = 0; i < n; i++) {
        uint32_t d = a[i] - brw;
        uint32_t b1 = (a[i] < brw);
        uint32_t d2 = d - b[i];
        uint32_t b2 = (d < b[i]);
        t[i] = d2;
        brw = b1 + b2;
    }
    if (brw) {
        uint32_t c = 0;
        for (int i = 0; i < n; i++) {
            uint32_t s = t[i] + p[i];
            uint32_t c1 = (s < t[i]);
            uint32_t s2 = s + c;
            uint32_t c2 = (s2 < s);
            r[i] = s2;
            c = c1 + c2;
        }
    } else {
        nist_copy(r, t, n);
    }
}

#if defined(MBEDTLS_ECP_DP_SECP256R1_ENABLED)
static inline void p256_red_step(uint32_t t[10])
{
    uint32_t m = t[0];
    if (m == 0) {
        for (int k = 0; k < 9; k++) t[k] = t[k + 1];
        t[9] = 0;
        return;
    }
    uint32_t s, s2, c, c1, c7, b, m_adj, c8a, c8b;
    t[0] = t[1];
    t[1] = t[2];
    s = t[3] + m; c = (s < m); t[2] = s;
    s = t[4] + c; c = (s < c); t[3] = s;
    s = t[5] + c; c = (s < c); t[4] = s;
    s = t[6] + c; c1 = (s < c);
    s2 = s + m; c = c1 + (s2 < m); t[5] = s2;
    s = t[7] + c; c7 = (s < c);
    b = (s < m); t[6] = s - m;
    m_adj = m - b; /* b==1 => m>=1, never underflows */
    s = t[8] + m_adj; c8a = (s < m_adj);
    s2 = s + c7; c8b = (s2 < c7);
    t[7] = s2;
    t[8] = t[9] + c8a + c8b;
    t[9] = 0;
}

/* Fixed-size CIOS Montgomery multiply for NIST P-256 (zero memset, multiply-free reduction) */
static void p256_mont_mul(uint32_t *r, const uint32_t *a, const uint32_t *b)
{
    uint32_t t[10];
    uint32_t carry = 0;
    uint32_t a0 = a[0];
    for (int j = 0; j < 8; j++) {
        nist_mul_c(&t[j], a0, b[j], &carry);
    }
    t[8] = carry;
    t[9] = 0;
    p256_red_step(t);

    for (int i = 1; i < 8; i++) {
        uint32_t ai = a[i];
        carry = 0;
        for (int j = 0; j < 8; j++) {
            nist_mac(&t[j], ai, b[j], &carry);
        }
        uint32_t s1 = t[8] + carry;
        t[9] = (s1 < carry);
        t[8] = s1;
        p256_red_step(t);
    }

    if (t[8] || nist_cmp(t, NIST_P256_P, 8) >= 0) {
        uint32_t brw = 0;
        for (int i = 0; i < 8; i++) {
            uint32_t d = t[i] - brw;
            uint32_t b1 = (t[i] < brw);
            uint32_t d2 = d - NIST_P256_P[i];
            uint32_t b2 = (d < NIST_P256_P[i]);
            r[i] = d2;
            brw = b1 + b2;
        }
    } else {
        nist_copy(r, t, 8);
    }
}
#endif

#if defined(MBEDTLS_ECP_DP_SECP384R1_ENABLED)
static inline void p384_red_step(uint32_t t[14])
{
    uint32_t m = t[0];
    if (m == 0) {
        for (int k = 0; k < 13; k++) t[k] = t[k + 1];
        t[13] = 0;
        return;
    }
    uint32_t s, c, c2, b2, c3, b3a, b3b, brw, m_adj, c11;
    s = t[1] + m; c = (s < m); t[0] = s;
    s = t[2] + c; c = (s < c); t[1] = s;
    s = t[3] + c; c2 = (s < c);
    b2 = (s < m); t[2] = s - m;
    s = t[4] + c2; c3 = (s < c2);
    b3a = (s < b2); s -= b2;
    b3b = (s < m); t[3] = s - m;
    brw = (b3a + b3b) - c3; /* m>=1 => always in {0,1} */
    for (int k = 4; k <= 10; k++) {
        uint32_t tk = t[k + 1];
        t[k] = tk - brw;
        brw = (tk < brw);
    }
    m_adj = m - brw; /* brw==1 => m>=1, never underflows */
    s = t[12] + m_adj; c11 = (s < m_adj);
    t[11] = s;
    t[12] = t[13] + c11;
    t[13] = 0;
}

/* Fixed-size CIOS Montgomery multiply for NIST P-384 (zero memset, multiply-free reduction) */
static void p384_mont_mul(uint32_t *r, const uint32_t *a, const uint32_t *b)
{
    uint32_t t[14];
    uint32_t carry = 0;
    uint32_t a0 = a[0];
    for (int j = 0; j < 12; j++) {
        nist_mul_c(&t[j], a0, b[j], &carry);
    }
    t[12] = carry;
    t[13] = 0;
    p384_red_step(t);

    for (int i = 1; i < 12; i++) {
        uint32_t ai = a[i];
        carry = 0;
        for (int j = 0; j < 12; j++) {
            nist_mac(&t[j], ai, b[j], &carry);
        }
        uint32_t s1 = t[12] + carry;
        t[13] = (s1 < carry);
        t[12] = s1;
        p384_red_step(t);
    }

    if (t[12] || nist_cmp(t, NIST_P384_P, 12) >= 0) {
        uint32_t brw = 0;
        for (int i = 0; i < 12; i++) {
            uint32_t d = t[i] - brw;
            uint32_t b1 = (t[i] < brw);
            uint32_t d2 = d - NIST_P384_P[i];
            uint32_t b2 = (d < NIST_P384_P[i]);
            r[i] = d2;
            brw = b1 + b2;
        }
    } else {
        nist_copy(r, t, 12);
    }
}
#endif

static void nist_mont_mul(uint32_t *r, const uint32_t *a, const uint32_t *b, const nist_curve_t *cv)
{
#if defined(MBEDTLS_ECP_DP_SECP256R1_ENABLED)
    if (cv->n == 8) { p256_mont_mul(r, a, b); return; }
#endif
#if defined(MBEDTLS_ECP_DP_SECP384R1_ENABLED)
    p384_mont_mul(r, a, b);
#else
    (void)r; (void)a; (void)b; (void)cv;
#endif
}

static inline void nist_mont_sqr(uint32_t *r, const uint32_t *a, const nist_curve_t *cv)
{
    nist_mont_mul(r, a, a, cv);
}

static void nist_sqr_n(uint32_t *r, const uint32_t *a, int count, const nist_curve_t *cv)
{
#if defined(MBEDTLS_ECP_DP_SECP256R1_ENABLED)
    if (cv->n == 8) {
        p256_mont_mul(r, a, a);
        for (int i = 1; i < count; i++) p256_mont_mul(r, r, r);
        return;
    }
#endif
#if defined(MBEDTLS_ECP_DP_SECP384R1_ENABLED)
    p384_mont_mul(r, a, a);
    for (int i = 1; i < count; i++) p384_mont_mul(r, r, r);
#else
    (void)r; (void)a; (void)count; (void)cv;
#endif
}

#if defined(MBEDTLS_ECP_DP_SECP256R1_ENABLED)
static void p256_mont_inv(uint32_t *r, const uint32_t *a)
{
    uint32_t t2[8], t4[8], t8[8], t16[8], t32[8], x[8];
    p256_mont_mul(t2, a, a); p256_mont_mul(t2, t2, a);
    nist_sqr_n(t4, t2, 2, &NIST_P256); p256_mont_mul(t4, t4, t2);
    nist_sqr_n(t8, t4, 4, &NIST_P256); p256_mont_mul(t8, t8, t4);
    nist_sqr_n(t16, t8, 8, &NIST_P256); p256_mont_mul(t16, t16, t8);
    nist_sqr_n(t32, t16, 16, &NIST_P256); p256_mont_mul(t32, t32, t16);

    nist_copy(x, t32, 8);
    nist_sqr_n(x, x, 32, &NIST_P256); p256_mont_mul(x, x, a);
    nist_sqr_n(x, x, 128, &NIST_P256); p256_mont_mul(x, x, t32);
    nist_sqr_n(x, x, 32, &NIST_P256); p256_mont_mul(x, x, t32);
    nist_sqr_n(x, x, 16, &NIST_P256); p256_mont_mul(x, x, t16);
    nist_sqr_n(x, x, 8, &NIST_P256); p256_mont_mul(x, x, t8);
    nist_sqr_n(x, x, 4, &NIST_P256); p256_mont_mul(x, x, t4);
    nist_sqr_n(x, x, 2, &NIST_P256); p256_mont_mul(x, x, t2);
    nist_sqr_n(x, x, 2, &NIST_P256); p256_mont_mul(r, x, a);
}
#endif

#if defined(MBEDTLS_ECP_DP_SECP384R1_ENABLED)
static void p384_mont_inv(uint32_t *r, const uint32_t *a)
{
    uint32_t t2[12], t4[12], t8[12], t16[12], t32[12], t64[12], t128[12], x[12];
    p384_mont_mul(t2, a, a); p384_mont_mul(t2, t2, a);
    nist_sqr_n(t4, t2, 2, &NIST_P384); p384_mont_mul(t4, t4, t2);
    nist_sqr_n(t8, t4, 4, &NIST_P384); p384_mont_mul(t8, t8, t4);
    nist_sqr_n(t16, t8, 8, &NIST_P384); p384_mont_mul(t16, t16, t8);
    nist_sqr_n(t32, t16, 16, &NIST_P384); p384_mont_mul(t32, t32, t16);
    nist_sqr_n(t64, t32, 32, &NIST_P384); p384_mont_mul(t64, t64, t32);
    nist_sqr_n(t128, t64, 64, &NIST_P384); p384_mont_mul(t128, t128, t64);

    nist_copy(x, t128, 12);
    nist_sqr_n(x, x, 64, &NIST_P384); p384_mont_mul(x, x, t64);
    nist_sqr_n(x, x, 32, &NIST_P384); p384_mont_mul(x, x, t32);
    nist_sqr_n(x, x, 16, &NIST_P384); p384_mont_mul(x, x, t16);
    nist_sqr_n(x, x, 8, &NIST_P384); p384_mont_mul(x, x, t8);
    nist_sqr_n(x, x, 4, &NIST_P384); p384_mont_mul(x, x, t4);
    nist_sqr_n(x, x, 2, &NIST_P384); p384_mont_mul(x, x, t2);
    nist_sqr_n(x, x, 1, &NIST_P384); p384_mont_mul(x, x, a);
    nist_sqr_n(x, x, 1, &NIST_P384);
    nist_sqr_n(x, x, 32, &NIST_P384); p384_mont_mul(x, x, t32);
    nist_sqr_n(x, x, 64, &NIST_P384);
    nist_sqr_n(x, x, 16, &NIST_P384); p384_mont_mul(x, x, t16);
    nist_sqr_n(x, x, 8, &NIST_P384); p384_mont_mul(x, x, t8);
    nist_sqr_n(x, x, 4, &NIST_P384); p384_mont_mul(x, x, t4);
    nist_sqr_n(x, x, 2, &NIST_P384); p384_mont_mul(x, x, t2);
    nist_sqr_n(x, x, 2, &NIST_P384); p384_mont_mul(r, x, a);
}
#endif

static void nist_mont_inv(uint32_t *r, const uint32_t *a, const nist_curve_t *cv)
{
#if defined(MBEDTLS_ECP_DP_SECP256R1_ENABLED)
    if (cv->n == 8) { p256_mont_inv(r, a); return; }
#endif
#if defined(MBEDTLS_ECP_DP_SECP384R1_ENABLED)
    p384_mont_inv(r, a);
#else
    (void)r; (void)a; (void)cv;
#endif
}

typedef struct {
    uint32_t X[NIST_MAX_N];
    uint32_t Y[NIST_MAX_N];
    uint32_t Z[NIST_MAX_N];
} nist_jac_t;

static void nist_jac_dbl(nist_jac_t *R, const nist_jac_t *A, const nist_curve_t *cv)
{
    int n = cv->n;
    if (nist_is_zero(A->Z, n) || nist_is_zero(A->Y, n)) {
        nist_zero(R->Z, n);
        return;
    }
    uint32_t delta[NIST_MAX_N], gamma[NIST_MAX_N], beta[NIST_MAX_N], alpha[NIST_MAX_N];
    uint32_t t1[NIST_MAX_N], t2[NIST_MAX_N], X3[NIST_MAX_N], Y3[NIST_MAX_N], Z3[NIST_MAX_N];
    nist_mont_sqr(delta, A->Z, cv);
    nist_mont_sqr(gamma, A->Y, cv);
    nist_mont_mul(beta, A->X, gamma, cv);
    nist_sub(t1, A->X, delta, cv);
    nist_add(t2, A->X, delta, cv);
    nist_mont_mul(t1, t1, t2, cv);
    nist_add(alpha, t1, t1, cv);
    nist_add(alpha, alpha, t1, cv);
    nist_add(t1, beta, beta, cv);
    nist_add(t1, t1, t1, cv);
    nist_add(t2, t1, t1, cv);
    nist_mont_sqr(X3, alpha, cv);
    nist_sub(X3, X3, t2, cv);
    nist_add(Z3, A->Y, A->Z, cv);
    nist_mont_sqr(Z3, Z3, cv);
    nist_sub(Z3, Z3, gamma, cv);
    nist_sub(Z3, Z3, delta, cv);
    nist_sub(t1, t1, X3, cv);
    nist_mont_mul(Y3, alpha, t1, cv);
    nist_mont_sqr(t2, gamma, cv);
    nist_add(t2, t2, t2, cv);
    nist_add(t2, t2, t2, cv);
    nist_add(t2, t2, t2, cv);
    nist_sub(Y3, Y3, t2, cv);
    nist_copy(R->X, X3, n);
    nist_copy(R->Y, Y3, n);
    nist_copy(R->Z, Z3, n);
}

static void nist_jac_add_mixed(nist_jac_t *R, const nist_jac_t *A,
                               const uint32_t *Bx, const uint32_t *By,
                               const nist_curve_t *cv)
{
    int n = cv->n;
    if (nist_is_zero(A->Z, n)) {
        nist_copy(R->X, Bx, n);
        nist_copy(R->Y, By, n);
        nist_copy(R->Z, cv->one, n);
        return;
    }
    uint32_t Z1Z1[NIST_MAX_N], U2[NIST_MAX_N], S2[NIST_MAX_N], H[NIST_MAX_N], rr[NIST_MAX_N];
    uint32_t HH[NIST_MAX_N], I[NIST_MAX_N], J[NIST_MAX_N], V[NIST_MAX_N], t1[NIST_MAX_N];
    uint32_t X3[NIST_MAX_N], Y3[NIST_MAX_N], Z3[NIST_MAX_N];
    nist_mont_sqr(Z1Z1, A->Z, cv);
    nist_mont_mul(U2, Bx, Z1Z1, cv);
    nist_mont_mul(S2, By, A->Z, cv);
    nist_mont_mul(S2, S2, Z1Z1, cv);
    nist_sub(H, U2, A->X, cv);
    nist_sub(rr, S2, A->Y, cv);
    nist_add(rr, rr, rr, cv);
    if (nist_is_zero(H, n)) {
        if (nist_is_zero(rr, n)) nist_jac_dbl(R, A, cv);
        else nist_zero(R->Z, n);
        return;
    }
    nist_add(HH, H, H, cv);
    nist_mont_sqr(I, HH, cv);
    nist_mont_mul(J, H, I, cv);
    nist_mont_mul(V, A->X, I, cv);
    nist_mont_sqr(X3, rr, cv);
    nist_sub(X3, X3, J, cv);
    nist_sub(X3, X3, V, cv);
    nist_sub(X3, X3, V, cv);
    nist_sub(t1, V, X3, cv);
    nist_mont_mul(Y3, rr, t1, cv);
    nist_mont_mul(t1, A->Y, J, cv);
    nist_add(t1, t1, t1, cv);
    nist_sub(Y3, Y3, t1, cv);
    nist_add(Z3, A->Z, H, cv);
    nist_mont_sqr(Z3, Z3, cv);
    nist_sub(Z3, Z3, Z1Z1, cv);
    nist_mont_sqr(HH, H, cv);
    nist_sub(Z3, Z3, HH, cv);
    nist_copy(R->X, X3, n);
    nist_copy(R->Y, Y3, n);
    nist_copy(R->Z, Z3, n);
}

static int nist_jac_to_affine_mont(uint32_t *ax, uint32_t *ay, const nist_jac_t *A, const nist_curve_t *cv)
{
    int n = cv->n;
    if (nist_is_zero(A->Z, n)) return 1;
    uint32_t zi[NIST_MAX_N], z2[NIST_MAX_N], z3[NIST_MAX_N];
    nist_mont_inv(zi, A->Z, cv);
    nist_mont_sqr(z2, zi, cv);
    nist_mont_mul(z3, z2, zi, cv);
    nist_mont_mul(ax, A->X, z2, cv);
    nist_mont_mul(ay, A->Y, z3, cv);
    return 0;
}

static void nist_bytes_to_limbs(uint32_t *out, const uint8_t *in, int n)
{
    for (int i = 0; i < n; i++) {
        out[i] = (uint32_t)in[4 * i] | ((uint32_t)in[4 * i + 1] << 8) |
                 ((uint32_t)in[4 * i + 2] << 16) | ((uint32_t)in[4 * i + 3] << 24);
    }
}

static void nist_limbs_to_bytes(uint8_t *out, const uint32_t *in, int n)
{
    for (int i = 0; i < n; i++) {
        out[4 * i]     = (uint8_t)(in[i] & 0xFFU);
        out[4 * i + 1] = (uint8_t)((in[i] >> 8) & 0xFFU);
        out[4 * i + 2] = (uint8_t)((in[i] >> 16) & 0xFFU);
        out[4 * i + 3] = (uint8_t)((in[i] >> 24) & 0xFFU);
    }
}

static void nist_to_mont(uint32_t *r, const uint32_t *a, const nist_curve_t *cv)
{
    nist_mont_mul(r, a, cv->rr, cv);
}

static void nist_from_mont(uint32_t *r, const uint32_t *a, const nist_curve_t *cv)
{
    uint32_t one_raw[NIST_MAX_N];
    nist_zero(one_raw, cv->n);
    one_raw[0] = 1U;
    nist_mont_mul(r, a, one_raw, cv);
}

static void nist_muladd(uint8_t *Rx, uint8_t *Ry, int *Rz_zero,
                        const uint8_t *m, const uint8_t *Px, const uint8_t *Py,
                        const uint8_t *n_sc, const uint8_t *Qx, const uint8_t *Qy,
                        const nist_curve_t *cv)
{
    int n = cv->n;
    uint32_t tmp[NIST_MAX_N], Pxm[NIST_MAX_N], Pym[NIST_MAX_N], Qxm[NIST_MAX_N], Qym[NIST_MAX_N];
    uint32_t PQxm[NIST_MAX_N], PQym[NIST_MAX_N];
    nist_bytes_to_limbs(tmp, Px, n); nist_to_mont(Pxm, tmp, cv);
    nist_bytes_to_limbs(tmp, Py, n); nist_to_mont(Pym, tmp, cv);
    nist_bytes_to_limbs(tmp, Qx, n); nist_to_mont(Qxm, tmp, cv);
    nist_bytes_to_limbs(tmp, Qy, n); nist_to_mont(Qym, tmp, cv);

    nist_jac_t PQ;
    memset(&PQ, 0, sizeof(PQ));
    nist_copy(PQ.X, Pxm, n);
    nist_copy(PQ.Y, Pym, n);
    nist_copy(PQ.Z, cv->one, n);
    nist_jac_add_mixed(&PQ, &PQ, Qxm, Qym, cv);
    int pq_inf = nist_jac_to_affine_mont(PQxm, PQym, &PQ, cv);

    nist_jac_t acc;
    memset(&acc, 0, sizeof(acc));
    int start = cv->bits - 1;
    while (start >= 0 &&
           !((m[start >> 3] >> (start & 7)) & 1U) &&
           !((n_sc[start >> 3] >> (start & 7)) & 1U)) {
        start--;
    }
    for (int bit = start; bit >= 0; bit--) {
        if (!nist_is_zero(acc.Z, n)) nist_jac_dbl(&acc, &acc, cv);
        int sel = (((m[bit >> 3] >> (bit & 7)) & 1U) << 1) |
                  ((n_sc[bit >> 3] >> (bit & 7)) & 1U);
        if (sel == 1) nist_jac_add_mixed(&acc, &acc, Qxm, Qym, cv);
        else if (sel == 2) nist_jac_add_mixed(&acc, &acc, Pxm, Pym, cv);
        else if (sel == 3 && !pq_inf) nist_jac_add_mixed(&acc, &acc, PQxm, PQym, cv);
    }
    uint32_t axm[NIST_MAX_N], aym[NIST_MAX_N], ax[NIST_MAX_N], ay[NIST_MAX_N];
    if (nist_jac_to_affine_mont(axm, aym, &acc, cv)) {
        *Rz_zero = 1;
        return;
    }
    nist_from_mont(ax, axm, cv);
    nist_from_mont(ay, aym, cv);
    nist_limbs_to_bytes(Rx, ax, n);
    nist_limbs_to_bytes(Ry, ay, n);
    *Rz_zero = 0;
}

static void nist_mul(uint8_t *Rx, uint8_t *Ry, int *Rz_zero,
                     const uint8_t *m, const uint8_t *Px, const uint8_t *Py,
                     const nist_curve_t *cv)
{
    int n = cv->n;
    uint32_t tmp[NIST_MAX_N], Txm[3][NIST_MAX_N], Tym[3][NIST_MAX_N];
    int tinf[3] = {0, 0, 0};
    nist_bytes_to_limbs(tmp, Px, n); nist_to_mont(Txm[0], tmp, cv);
    nist_bytes_to_limbs(tmp, Py, n); nist_to_mont(Tym[0], tmp, cv);
    nist_jac_t Jp;
    memset(&Jp, 0, sizeof(Jp));
    nist_copy(Jp.X, Txm[0], n); nist_copy(Jp.Y, Tym[0], n); nist_copy(Jp.Z, cv->one, n);
    nist_jac_dbl(&Jp, &Jp, cv);
    tinf[1] = nist_jac_to_affine_mont(Txm[1], Tym[1], &Jp, cv);
    if (!tinf[1]) {
        nist_copy(Jp.X, Txm[1], n); nist_copy(Jp.Y, Tym[1], n); nist_copy(Jp.Z, cv->one, n);
        nist_jac_add_mixed(&Jp, &Jp, Txm[0], Tym[0], cv);
        tinf[2] = nist_jac_to_affine_mont(Txm[2], Tym[2], &Jp, cv);
    } else {
        nist_copy(Txm[2], Txm[0], n); nist_copy(Tym[2], Tym[0], n);
    }
    nist_jac_t acc;
    memset(&acc, 0, sizeof(acc));
    int nw = cv->bits / 2;
    for (int w = nw - 1; w >= 0; w--) {
        if (!nist_is_zero(acc.Z, n)) {
            nist_jac_dbl(&acc, &acc, cv);
            nist_jac_dbl(&acc, &acc, cv);
        }
        int b = w * 2;
        int d = (((m[(b + 1) >> 3] >> ((b + 1) & 7)) & 1U) << 1) |
                ((m[b >> 3] >> (b & 7)) & 1U);
        if (d != 0 && !tinf[d - 1]) {
            nist_jac_add_mixed(&acc, &acc, Txm[d - 1], Tym[d - 1], cv);
        }
    }
    uint32_t axm[NIST_MAX_N], aym[NIST_MAX_N], ax[NIST_MAX_N], ay[NIST_MAX_N];
    if (nist_jac_to_affine_mont(axm, aym, &acc, cv)) {
        *Rz_zero = 1;
        return;
    }
    nist_from_mont(ax, axm, cv);
    nist_from_mont(ay, aym, cv);
    nist_limbs_to_bytes(Rx, ax, n);
    nist_limbs_to_bytes(Ry, ay, n);
    *Rz_zero = 0;
}
#endif

"""

ecp = ecp[:ni] + nist_code + ecp[ni:]

# Hook ecp_mul_comb
comb_entry = "    ECP_RS_ENTER(rsm);"
ci2 = ecp.find(comb_entry, ni)
assert ci2 >= 0, "ECP_RS_ENTER(rsm) not found in ecp_mul_comb"
comb_hook = r"""#if defined(MBEDTLS_ECP_DP_SECP256R1_ENABLED) || defined(MBEDTLS_ECP_DP_SECP384R1_ENABLED)
    if (rs_ctx == NULL) {
        const nist_curve_t *ncv = nist_curve_for_id(grp->id);
        size_t nbytes = ncv ? (size_t)(ncv->n * 4) : 0;
        if (ncv != NULL && m->s == 1 && P->X.s == 1 && P->Y.s == 1 &&
            mbedtls_mpi_size(m) <= nbytes &&
            mbedtls_mpi_cmp_int(&P->Z, 1) == 0 &&
            mbedtls_mpi_cmp_mpi(&P->X, &grp->P) < 0 &&
            mbedtls_mpi_cmp_mpi(&P->Y, &grp->P) < 0) {
            uint8_t mb[48], px[48], py[48], rx[48], ry[48];
            int rz = 0;
            if (mbedtls_mpi_write_binary_le(m, mb, nbytes) == 0 &&
                mbedtls_mpi_write_binary_le(&P->X, px, nbytes) == 0 &&
                mbedtls_mpi_write_binary_le(&P->Y, py, nbytes) == 0) {
                nist_mul(rx, ry, &rz, mb, px, py, ncv);
                mbedtls_platform_zeroize(mb, nbytes);
                if (rz) {
                    return mbedtls_ecp_set_zero(R);
                }
                ret = mbedtls_mpi_read_binary_le(&R->X, rx, nbytes);
                if (ret == 0) ret = mbedtls_mpi_read_binary_le(&R->Y, ry, nbytes);
                if (ret == 0) ret = mbedtls_mpi_lset(&R->Z, 1);
                if (ret == 0) return 0;
            }
            mbedtls_platform_zeroize(mb, nbytes);
        }
    }
#endif
""" + comb_entry
ecp = ecp[:ci2] + comb_hook + ecp[ci2 + len(comb_entry):]

# Hook mbedtls_ecp_muladd_restartable
ma_entry = """    if (mbedtls_ecp_get_type(grp) != MBEDTLS_ECP_TYPE_SHORT_WEIERSTRASS) {
        return MBEDTLS_ERR_ECP_FEATURE_UNAVAILABLE;
    }"""
mi = ecp.find(ma_entry, ci2)
assert mi >= 0, "muladd entry not found in ecp.c"
ma_hook = ma_entry + r"""

#if defined(MBEDTLS_ECP_DP_SECP256R1_ENABLED) || defined(MBEDTLS_ECP_DP_SECP384R1_ENABLED)
    if (rs_ctx == NULL) {
        const nist_curve_t *ncv = nist_curve_for_id(grp->id);
        size_t nbytes = ncv ? (size_t)(ncv->n * 4) : 0;
        if (ncv != NULL && m->s == 1 && n->s == 1 &&
            P->X.s == 1 && P->Y.s == 1 && Q->X.s == 1 && Q->Y.s == 1 &&
            mbedtls_mpi_size(m) <= nbytes && mbedtls_mpi_size(n) <= nbytes &&
            mbedtls_mpi_cmp_int(&P->Z, 1) == 0 && mbedtls_mpi_cmp_int(&Q->Z, 1) == 0 &&
            mbedtls_mpi_cmp_mpi(&P->X, &grp->P) < 0 && mbedtls_mpi_cmp_mpi(&P->Y, &grp->P) < 0 &&
            mbedtls_mpi_cmp_mpi(&Q->X, &grp->P) < 0 && mbedtls_mpi_cmp_mpi(&Q->Y, &grp->P) < 0) {
            uint8_t mb[48], nb[48], px[48], py[48], qx[48], qy[48], rx[48], ry[48];
            int rz = 0;
            if (mbedtls_mpi_write_binary_le(m, mb, nbytes) == 0 &&
                mbedtls_mpi_write_binary_le(n, nb, nbytes) == 0 &&
                mbedtls_mpi_write_binary_le(&P->X, px, nbytes) == 0 &&
                mbedtls_mpi_write_binary_le(&P->Y, py, nbytes) == 0 &&
                mbedtls_mpi_write_binary_le(&Q->X, qx, nbytes) == 0 &&
                mbedtls_mpi_write_binary_le(&Q->Y, qy, nbytes) == 0) {
                nist_muladd(rx, ry, &rz, mb, px, py, nb, qx, qy, ncv);
                if (rz) {
                    return mbedtls_ecp_set_zero(R);
                }
                ret = mbedtls_mpi_read_binary_le(&R->X, rx, nbytes);
                if (ret == 0) ret = mbedtls_mpi_read_binary_le(&R->Y, ry, nbytes);
                if (ret == 0) ret = mbedtls_mpi_lset(&R->Z, 1);
                if (ret == 0) return 0;
            }
        }
    }
#endif"""
ecp = ecp[:mi] + ma_hook + ecp[mi + len(ma_entry):]

with open(ecp_path, "w") as f:
    f.write(ecp)
print("[PATCH] mbedTLS 3.6.2 bn_mul.h + ecp.c (Curve25519 + P-256 + P-384) patched for MC68060")
PYEOF
    rm -rf "${BLD_DIR}/mbedtls"
    cmake -S "${SRC_DIR}/mbedtls-3.6.2" -B "${BLD_DIR}/mbedtls" "${CMAKE_COMMON[@]}" \
        -DENABLE_TESTING=OFF \
        -DENABLE_PROGRAMS=OFF \
        -DUSE_STATIC_MBEDTLS_LIBRARY=ON \
        -DUSE_SHARED_MBEDTLS_LIBRARY=OFF \
        -DMBEDTLS_FATAL_WARNINGS=OFF
    cmake --build "${BLD_DIR}/mbedtls" -j"${JOBS}"
    DESTDIR="${SYSROOT}" cmake --install "${BLD_DIR}/mbedtls"
    rm -rf "${BLD_DIR}/mbedtls" "${SRC_DIR}/mbedtls-3.6.2"
    touch "${SYSROOT}/.stamp_web_mbedtls"
fi

# 3. Brotli 1.1.0
if [ ! -f "${SYSROOT}/.stamp_web_brotli" ]; then
    echo "=== [3/14] Brotli 1.1.0 ==="
    download_and_extract "brotli-1.1.0" "https://github.com/google/brotli/archive/refs/tags/v1.1.0.tar.gz"
    rm -rf "${BLD_DIR}/brotli"
    cmake -S "${SRC_DIR}/brotli-1.1.0" -B "${BLD_DIR}/brotli" "${CMAKE_COMMON[@]}" \
        -DBUILD_SHARED_LIBS=OFF \
        -DBROTLI_DISABLE_TESTS=ON \
        -DCMAKE_C_STANDARD_LIBRARIES="-lm"
    cmake --build "${BLD_DIR}/brotli" -j"${JOBS}"
    DESTDIR="${SYSROOT}" cmake --install "${BLD_DIR}/brotli"
    for b in brotlicommon brotlidec brotlienc; do
        if [ ! -f "${SYSROOT}/usr/lib/lib${b}.a" ] && [ -f "${SYSROOT}/usr/lib/lib${b}-static.a" ]; then
            ln -sf "lib${b}-static.a" "${SYSROOT}/usr/lib/lib${b}.a"
        fi
    done
    "${CROSS_STRIP}" --strip-unneeded "${SYSROOT}/usr/bin/brotli"
    rm -rf "${BLD_DIR}/brotli" "${SRC_DIR}/brotli-1.1.0"
    touch "${SYSROOT}/.stamp_web_brotli"
fi

# 4. nghttp2 1.64.0
if [ ! -f "${SYSROOT}/.stamp_web_nghttp2" ]; then
    echo "=== [4/14] nghttp2 1.64.0 ==="
    download_and_extract "nghttp2-1.64.0" "https://github.com/nghttp2/nghttp2/releases/download/v1.64.0/nghttp2-1.64.0.tar.gz"
    rm -rf "${BLD_DIR}/nghttp2"
    cmake -S "${SRC_DIR}/nghttp2-1.64.0" -B "${BLD_DIR}/nghttp2" "${CMAKE_COMMON[@]}" \
        -DENABLE_LIB_ONLY=ON \
        -DBUILD_STATIC_LIBS=ON \
        -DBUILD_SHARED_LIBS=OFF \
        -DENABLE_DOC=OFF \
        -DWITH_JEMALLOC=OFF \
        -DWITH_LIBXML2=OFF \
        -DWITH_SPDYLAY=OFF
    cmake --build "${BLD_DIR}/nghttp2" -j"${JOBS}"
    DESTDIR="${SYSROOT}" cmake --install "${BLD_DIR}/nghttp2"
    rm -rf "${BLD_DIR}/nghttp2" "${SRC_DIR}/nghttp2-1.64.0"
    touch "${SYSROOT}/.stamp_web_nghttp2"
fi

# 5. libcurl 8.11.1 (mbedTLS + nghttp2 + Brotli + zlib + WebSockets + pre-connect CA cache)
if [ ! -f "${SYSROOT}/.stamp_web_curl" ]; then
    echo "=== [5/14] libcurl 8.11.1 ==="
    download_and_extract "curl-8.11.1" "https://github.com/curl/curl/releases/download/curl-8_11_1/curl-8.11.1.tar.gz"
    python3 - "${SRC_DIR}/curl-8.11.1" <<'PYEOF'
import os, sys

root = sys.argv[1]

# (a) lib/vtls/mbedtls.h: export Curl_mbedtls_prewarm_ca
mh_path = os.path.join(root, "lib", "vtls", "mbedtls.h")
with open(mh_path, "r") as f:
    mh = f.read()
mh_old = "extern const struct Curl_ssl Curl_ssl_mbedtls;"
assert mh_old in mh
mh = mh.replace(mh_old, mh_old + "\nvoid Curl_mbedtls_prewarm_ca(const char *cafile);", 1)
with open(mh_path, "w") as f:
    f.write(mh)

# (b) lib/vtls/mbedtls.c: static CA bundle cache keyed by path + mtime
mc_path = os.path.join(root, "lib", "vtls", "mbedtls.c")
with open(mc_path, "r") as f:
    mc = f.read()

inc_old = '#include "curl_setup.h"'
assert inc_old in mc
mc = mc.replace(inc_old, inc_old + "\n#include <sys/stat.h>", 1)

cache_anchor = "static CURLcode\nmbed_connect_step1("
if cache_anchor not in mc:
    cache_anchor = "static CURLcode mbed_connect_step1("
assert cache_anchor in mc
cache_code = r"""static mbedtls_x509_crt g_mbed_ca_cache;
static int g_mbed_ca_valid = 0;
static char g_mbed_ca_path[256];
static time_t g_mbed_ca_mtime = 0;

void Curl_mbedtls_prewarm_ca(const char *cafile)
{
#ifdef MBEDTLS_FS_IO
  struct stat st;
  if(!cafile || !cafile[0])
    return;
  if(stat(cafile, &st) != 0)
    return;
  if(g_mbed_ca_valid &&
     strcmp(g_mbed_ca_path, cafile) == 0 &&
     g_mbed_ca_mtime == st.st_mtime) {
    return;
  }
  if(g_mbed_ca_valid) {
    mbedtls_x509_crt_free(&g_mbed_ca_cache);
    g_mbed_ca_valid = 0;
  }
  mbedtls_x509_crt_init(&g_mbed_ca_cache);
  if(mbedtls_x509_crt_parse_file(&g_mbed_ca_cache, cafile) >= 0) {
    size_t len = strlen(cafile);
    if(len >= sizeof(g_mbed_ca_path)) len = sizeof(g_mbed_ca_path) - 1;
    memcpy(g_mbed_ca_path, cafile, len);
    g_mbed_ca_path[len] = '\0';
    g_mbed_ca_mtime = st.st_mtime;
    g_mbed_ca_valid = 1;
  }
  else {
    mbedtls_x509_crt_free(&g_mbed_ca_cache);
  }
#else
  (void)cafile;
#endif
}

"""
mc = mc.replace(cache_anchor, cache_code + cache_anchor, 1)

# Use cached CA inside mbed_connect_step1 when ssl_cafile && verifypeer && !ssl_capath && !ca_info_blob
cacert_decl = "  const char * const ssl_capath = conn_config->CApath;"
assert cacert_decl in mc
mc = mc.replace(cacert_decl, cacert_decl + "\n  mbedtls_x509_crt *ca_chain_ptr = &backend->cacert;", 1)

cafile_block = """  if(ssl_cafile && verifypeer) {
#ifdef MBEDTLS_FS_IO
    ret = mbedtls_x509_crt_parse_file(&backend->cacert, ssl_cafile);

    if(ret < 0) {
      mbedtls_strerror(ret, errorbuf, sizeof(errorbuf));
      failf(data, "Error reading ca cert file %s - mbedTLS: (-0x%04X) %s",
            ssl_cafile, -ret, errorbuf);
      return CURLE_SSL_CACERT_BADFILE;
    }
#else
    failf(data, "mbedtls: functions that use the filesystem not built in");
    return CURLE_NOT_BUILT_IN;
#endif
  }"""
assert cafile_block in mc
cafile_new = """  if(ssl_cafile && verifypeer) {
#ifdef MBEDTLS_FS_IO
    if(!ssl_capath && !ca_info_blob) {
      Curl_mbedtls_prewarm_ca(ssl_cafile);
      if(g_mbed_ca_valid && strcmp(g_mbed_ca_path, ssl_cafile) == 0) {
        ca_chain_ptr = &g_mbed_ca_cache;
      }
    }
    if(ca_chain_ptr == &backend->cacert) {
      ret = mbedtls_x509_crt_parse_file(&backend->cacert, ssl_cafile);

      if(ret < 0) {
        mbedtls_strerror(ret, errorbuf, sizeof(errorbuf));
        failf(data, "Error reading ca cert file %s - mbedTLS: (-0x%04X) %s",
              ssl_cafile, -ret, errorbuf);
        return CURLE_SSL_CACERT_BADFILE;
      }
    }
#else
    failf(data, "mbedtls: functions that use the filesystem not built in");
    return CURLE_NOT_BUILT_IN;
#endif
  }"""
mc = mc.replace(cafile_block, cafile_new, 1)

conf_ca_old = """  mbedtls_ssl_conf_ca_chain(&backend->config,
                            &backend->cacert,"""
assert conf_ca_old in mc
mc = mc.replace(conf_ca_old, """  mbedtls_ssl_conf_ca_chain(&backend->config,
                            ca_chain_ptr,""", 1)

cleanup_old = "  (void)Curl_mbedtlsthreadlock_thread_cleanup();"
assert cleanup_old in mc
mc = mc.replace(cleanup_old, """  if(g_mbed_ca_valid) {
    mbedtls_x509_crt_free(&g_mbed_ca_cache);
    g_mbed_ca_valid = 0;
  }
  (void)Curl_mbedtlsthreadlock_thread_cleanup();""", 1)

eof_old = """    case MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY:
      *curlcode = CURLE_OK;
      ret = 0;
      break;"""
assert eof_old in mc
mc = mc.replace(eof_old, """    case 0:
    case MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY:
      *curlcode = CURLE_OK;
      ret = 0;
      break;""", 1)

with open(mc_path, "w") as f:
    f.write(mc)

# (c) lib/vtls/vtls.h: declare Curl_ssl_prewarm_ca
vh_path = os.path.join(root, "lib", "vtls", "vtls.h")
with open(vh_path, "r") as f:
    vh = f.read()
vh_old1 = "int Curl_ssl_init(void);"
assert vh_old1 in vh
vh = vh.replace(vh_old1, vh_old1 + "\nvoid Curl_ssl_prewarm_ca(struct Curl_easy *data);", 1)
vh_old2 = "#define Curl_ssl_init() 1"
assert vh_old2 in vh
vh = vh.replace(vh_old2, vh_old2 + "\n#define Curl_ssl_prewarm_ca(a) Curl_nop_stmt", 1)
with open(vh_path, "w") as f:
    f.write(vh)

# (d) lib/vtls/vtls.c: define Curl_ssl_prewarm_ca and call it from cf_ssl_create() fallback
vc_path = os.path.join(root, "lib", "vtls", "vtls.c")
with open(vc_path, "r") as f:
    vc = f.read()
vc_init = "int Curl_ssl_init(void)"
assert vc_init in vc
vc_func = """void Curl_ssl_prewarm_ca(struct Curl_easy *data)
{
#ifdef USE_MBEDTLS
  const char *ca;
  if(!data || !data->set.ssl.primary.verifypeer ||
     data->set.ssl.primary.CApath || data->set.ssl.primary.ca_info_blob)
    return;
  ca = data->set.ssl.primary.CAfile;
  if(!ca || !ca[0])
    ca = data->set.str[STRING_SSL_CAFILE];
  if(ca && ca[0])
    Curl_mbedtls_prewarm_ca(ca);
#else
  (void)data;
#endif
}

"""
vc = vc.replace(vc_init, vc_func + vc_init, 1)
vc_old = """  result = Curl_cf_create(&cf, &Curl_cft_ssl, ctx);"""
assert vc_old in vc
vc_new = """  Curl_ssl_prewarm_ca(data);
  result = Curl_cf_create(&cf, &Curl_cft_ssl, ctx);"""
vc = vc.replace(vc_old, vc_new, 1)
with open(vc_path, "w") as f:
    f.write(vc)

# (e) lib/connect.c: prewarm CA bundle at start of Curl_conn_setup() BEFORE TCP SYN!
cc_path = os.path.join(root, "lib", "connect.c")
with open(cc_path, "r") as f:
    cc = f.read()
cc_old = "  DEBUGASSERT(data);\n  DEBUGASSERT(conn->handler);"
assert cc_old in cc
cc_new = cc_old + "\n\n  if(ssl_mode != CURL_CF_SSL_DISABLE)\n    Curl_ssl_prewarm_ca(data);"
cc = cc.replace(cc_old, cc_new, 1)
with open(cc_path, "w") as f:
    f.write(cc)
print("[PATCH] curl 8.11.1 pre-TCP Curl_conn_setup mbedTLS CA cache applied")
PYEOF
    rm -rf "${BLD_DIR}/curl"
    cmake -S "${SRC_DIR}/curl-8.11.1" -B "${BLD_DIR}/curl" "${CMAKE_COMMON[@]}" \
        -DBUILD_SHARED_LIBS=OFF \
        -DBUILD_STATIC_LIBS=ON \
        -DBUILD_CURL_EXE=ON \
        -DBUILD_TESTING=OFF \
        -DBUILD_LIBCURL_DOCS=OFF \
        -DBUILD_MISC_DOCS=OFF \
        -DCURL_USE_MBEDTLS=ON \
        -DMBEDTLS_INCLUDE_DIR="${SYSROOT}/usr/include" \
        -DMBEDTLS_LIBRARY="${SYSROOT}/usr/lib/libmbedtls.a" \
        -DMBEDX509_LIBRARY="${SYSROOT}/usr/lib/libmbedx509.a" \
        -DMBEDCRYPTO_LIBRARY="${SYSROOT}/usr/lib/libmbedcrypto.a" \
        -DUSE_NGHTTP2=ON \
        -DNGHTTP2_INCLUDE_DIR="${SYSROOT}/usr/include" \
        -DNGHTTP2_LIBRARY="${SYSROOT}/usr/lib/libnghttp2.a" \
        -DCURL_BROTLI=ON \
        -DBROTLI_INCLUDE_DIR="${SYSROOT}/usr/include" \
        -DBROTLIDEC_LIBRARY="${SYSROOT}/usr/lib/libbrotlidec.a" \
        -DBROTLICOMMON_LIBRARY="${SYSROOT}/usr/lib/libbrotlicommon.a" \
        -DCURL_ZLIB=ON \
        -DZLIB_INCLUDE_DIR="${SYSROOT}/usr/include" \
        -DZLIB_LIBRARY="${SYSROOT}/usr/lib/libz.a" \
        -DCURL_ZSTD=OFF \
        -DENABLE_WEBSOCKETS=ON \
        -DENABLE_IPV6=OFF \
        -DCURL_USE_LIBPSL=OFF \
        -DCURL_USE_LIBIDN2=OFF \
        -DUSE_LIBIDN2=OFF \
        -DCURL_USE_LIBSSH2=OFF \
        -DUSE_LIBRTMP=OFF \
        -DCURL_DISABLE_LDAP=ON \
        -DCURL_DISABLE_LDAPS=ON \
        -DENABLE_THREADED_RESOLVER=OFF \
        -DCURL_CA_BUNDLE=/etc/ssl/certs/ca-certificates.crt \
        -DCURL_CA_PATH=none \
        -DCURL_CA_FALLBACK=OFF \
        -DCMAKE_C_STANDARD_LIBRARIES="-lm -lpthread -ldl -latomic"
    cmake --build "${BLD_DIR}/curl" -j"${JOBS}"
    DESTDIR="${SYSROOT}" cmake --install "${BLD_DIR}/curl"
    python3 - "${SYSROOT}" <<'PYEOF'
import os, sys
sysroot = sys.argv[1]
extra_sys = "-lm -lpthread -ldl -latomic"
pc_path = os.path.join(sysroot, "usr", "lib", "pkgconfig", "libcurl.pc")
if os.path.isfile(pc_path):
    with open(pc_path, "r") as f:
        s = f.read()
    s = s.replace(f"-L{sysroot}/usr/lib", "-L${libdir}").replace(f"-L{sysroot}/lib", "").replace(sysroot, "")
    out = []
    for ln in s.splitlines():
        if ln.startswith("Requires:"):
            continue
        if (ln.startswith("Libs:") or ln.startswith("Libs.private:")) and "-latomic" not in ln:
            ln = ln.rstrip() + " " + extra_sys
        out.append(ln)
    with open(pc_path, "w") as f:
        f.write("\n".join(out) + "\n")
cc_path = os.path.join(sysroot, "usr", "bin", "curl-config")
if os.path.isfile(cc_path):
    with open(cc_path, "r") as f:
        s = f.read()
    s = s.replace(f"-L{sysroot}/usr/lib", "-L${exec_prefix}/lib").replace(f"-L{sysroot}/lib", "").replace(sysroot, "")
    if '-lnghttp2"' in s and "-latomic" not in s:
        s = s.replace('-lnghttp2"', f'-lnghttp2 {extra_sys}"')
    with open(cc_path, "w") as f:
        f.write(s)
    os.chmod(cc_path, 0o755)
PYEOF
    "${CROSS_STRIP}" --strip-unneeded "${SYSROOT}/usr/bin/curl"
    rm -rf "${BLD_DIR}/curl" "${SRC_DIR}/curl-8.11.1"
    touch "${SYSROOT}/.stamp_web_curl"
fi

# 6. Lexbor 2.4.0 (HTML5 + CSS3 engine)
if [ ! -f "${SYSROOT}/.stamp_web_lexbor" ]; then
    echo "=== [6/14] Lexbor 2.4.0 ==="
    download_and_extract "lexbor-2.4.0" "https://github.com/lexbor/lexbor/archive/refs/tags/v2.4.0.tar.gz"
    rm -rf "${BLD_DIR}/lexbor"
    cmake -S "${SRC_DIR}/lexbor-2.4.0" -B "${BLD_DIR}/lexbor" "${CMAKE_COMMON[@]}" \
        -DLEXBOR_BUILD_SHARED=OFF \
        -DLEXBOR_BUILD_STATIC=ON \
        -DLEXBOR_BUILD_TESTS=OFF \
        -DLEXBOR_BUILD_EXAMPLES=OFF
    cmake --build "${BLD_DIR}/lexbor" -j"${JOBS}"
    DESTDIR="${SYSROOT}" cmake --install "${BLD_DIR}/lexbor"
    if [ ! -f "${SYSROOT}/usr/lib/liblexbor_static.a" ] && [ -f "${SYSROOT}/usr/lib/liblexbor.a" ]; then
        ln -sf liblexbor.a "${SYSROOT}/usr/lib/liblexbor_static.a"
    fi
    rm -rf "${BLD_DIR}/lexbor" "${SRC_DIR}/lexbor-2.4.0"
    touch "${SYSROOT}/.stamp_web_lexbor"
fi

# 7. libpng 1.6.44
if [ ! -f "${SYSROOT}/.stamp_web_libpng" ]; then
    echo "=== [7/14] libpng 1.6.44 ==="
    download_and_extract "libpng-1.6.44" "https://github.com/pnggroup/libpng/archive/refs/tags/v1.6.44.tar.gz"
    rm -rf "${BLD_DIR}/libpng"
    cmake -S "${SRC_DIR}/libpng-1.6.44" -B "${BLD_DIR}/libpng" "${CMAKE_COMMON[@]}" \
        -DPNG_SHARED=OFF \
        -DPNG_STATIC=ON \
        -DPNG_TESTS=OFF \
        -DPNG_TOOLS=OFF \
        -DPNG_HARDWARE_OPTIMIZATIONS=OFF \
        -DZLIB_INCLUDE_DIR="${SYSROOT}/usr/include" \
        -DZLIB_LIBRARY="${SYSROOT}/usr/lib/libz.a"
    cmake --build "${BLD_DIR}/libpng" -j"${JOBS}"
    DESTDIR="${SYSROOT}" cmake --install "${BLD_DIR}/libpng"
    rm -rf "${BLD_DIR}/libpng" "${SRC_DIR}/libpng-1.6.44"
    touch "${SYSROOT}/.stamp_web_libpng"
fi

# 8. libjpeg-turbo 3.0.4 (portable C, SIMD off)
if [ ! -f "${SYSROOT}/.stamp_web_libjpeg" ]; then
    echo "=== [8/14] libjpeg-turbo 3.0.4 ==="
    download_and_extract "libjpeg-turbo-3.0.4" "https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.0.4/libjpeg-turbo-3.0.4.tar.gz"
    rm -rf "${BLD_DIR}/libjpeg"
    cmake -S "${SRC_DIR}/libjpeg-turbo-3.0.4" -B "${BLD_DIR}/libjpeg" "${CMAKE_COMMON[@]}" \
        -DENABLE_SHARED=OFF \
        -DENABLE_STATIC=ON \
        -DWITH_SIMD=OFF \
        -DWITH_TURBOJPEG=OFF
    cmake --build "${BLD_DIR}/libjpeg" -j"${JOBS}"
    DESTDIR="${SYSROOT}" cmake --install "${BLD_DIR}/libjpeg"
    rm -rf "${BLD_DIR}/libjpeg" "${SRC_DIR}/libjpeg-turbo-3.0.4"
    touch "${SYSROOT}/.stamp_web_libjpeg"
fi

# 9. libwebp 1.4.0
if [ ! -f "${SYSROOT}/.stamp_web_libwebp" ]; then
    echo "=== [9/14] libwebp 1.4.0 ==="
    download_and_extract "libwebp-1.4.0" "https://github.com/webmproject/libwebp/archive/refs/tags/v1.4.0.tar.gz"
    rm -rf "${BLD_DIR}/libwebp"
    cmake -S "${SRC_DIR}/libwebp-1.4.0" -B "${BLD_DIR}/libwebp" "${CMAKE_COMMON[@]}" \
        -DBUILD_SHARED_LIBS=OFF \
        -DWEBP_BUILD_ANIM_UTILS=OFF \
        -DWEBP_BUILD_CWEBP=OFF \
        -DWEBP_BUILD_DWEBP=OFF \
        -DWEBP_BUILD_GIF2WEBP=OFF \
        -DWEBP_BUILD_IMG2WEBP=OFF \
        -DWEBP_BUILD_VWEBP=OFF \
        -DWEBP_BUILD_WEBPINFO=OFF \
        -DWEBP_BUILD_WEBPMUX=OFF \
        -DWEBP_BUILD_EXTRAS=OFF \
        -DWEBP_USE_THREAD=ON
    cmake --build "${BLD_DIR}/libwebp" -j"${JOBS}"
    DESTDIR="${SYSROOT}" cmake --install "${BLD_DIR}/libwebp"
    rm -rf "${BLD_DIR}/libwebp" "${SRC_DIR}/libwebp-1.4.0"
    touch "${SYSROOT}/.stamp_web_libwebp"
fi

# 10. FreeType 2.13.3 (zlib + libpng + Brotli for WOFF2)
if [ ! -f "${SYSROOT}/.stamp_web_freetype" ]; then
    echo "=== [10/14] FreeType 2.13.3 ==="
    download_and_extract "freetype-2.13.3" "https://download.savannah.gnu.org/releases/freetype/freetype-2.13.3.tar.gz"
    rm -rf "${BLD_DIR}/freetype"
    cmake -S "${SRC_DIR}/freetype-2.13.3" -B "${BLD_DIR}/freetype" "${CMAKE_COMMON[@]}" \
        -DBUILD_SHARED_LIBS=OFF \
        -DFT_REQUIRE_ZLIB=ON \
        -DZLIB_INCLUDE_DIR="${SYSROOT}/usr/include" \
        -DZLIB_LIBRARY="${SYSROOT}/usr/lib/libz.a" \
        -DFT_REQUIRE_PNG=ON \
        -DPNG_PNG_INCLUDE_DIR="${SYSROOT}/usr/include" \
        -DPNG_LIBRARY="${SYSROOT}/usr/lib/libpng16.a" \
        -DFT_REQUIRE_BROTLI=ON \
        -DBROTLIDEC_INCLUDE_DIRS="${SYSROOT}/usr/include" \
        -DBROTLIDEC_LIBRARIES="${SYSROOT}/usr/lib/libbrotlidec.a;${SYSROOT}/usr/lib/libbrotlicommon.a" \
        -DFT_DISABLE_BZIP2=ON \
        -DFT_DISABLE_HARFBUZZ=ON
    cmake --build "${BLD_DIR}/freetype" -j"${JOBS}"
    DESTDIR="${SYSROOT}" cmake --install "${BLD_DIR}/freetype"
    rm -rf "${BLD_DIR}/freetype" "${SRC_DIR}/freetype-2.13.3"
    touch "${SYSROOT}/.stamp_web_freetype"
fi

# 11. QuickJS-NG v0.8.0 (ES2023/ES2024 JavaScript engine)
if [ ! -f "${SYSROOT}/.stamp_web_quickjs" ]; then
    echo "=== [11/14] QuickJS-NG v0.8.0 ==="
    download_and_extract "quickjs-ng-0.8.0" "https://github.com/quickjs-ng/quickjs/archive/refs/tags/v0.8.0.tar.gz"
    rm -rf "${BLD_DIR}/quickjs"
    cmake -S "${SRC_DIR}/quickjs-ng-0.8.0" -B "${BLD_DIR}/quickjs" "${CMAKE_COMMON[@]}" \
        -DQJS_BUILD_EXAMPLES=OFF \
        -DBUILD_SHARED_LIBS=OFF \
        -DQJS_ENABLE_ASAN=OFF \
        -DQJS_ENABLE_UBSAN=OFF \
        -DCMAKE_C_STANDARD_LIBRARIES="-latomic -lm -lpthread -ldl"
    cmake --build "${BLD_DIR}/quickjs" -j"${JOBS}"
    # Install libqjs.a, quickjs.h, and stripped /usr/bin/qjs cleanly
    if [ -f "${BLD_DIR}/quickjs/libqjs.a" ]; then
        cp -f "${BLD_DIR}/quickjs/libqjs.a" "${SYSROOT}/usr/lib/libqjs.a"
    else
        DESTDIR="${SYSROOT}" cmake --install "${BLD_DIR}/quickjs"
    fi
    cp -f "${SRC_DIR}/quickjs-ng-0.8.0/quickjs.h" "${SYSROOT}/usr/include/quickjs.h"
    if [ -f "${SRC_DIR}/quickjs-ng-0.8.0/quickjs-libc.h" ]; then
        cp -f "${SRC_DIR}/quickjs-ng-0.8.0/quickjs-libc.h" "${SYSROOT}/usr/include/quickjs-libc.h"
    fi
    if [ -f "${BLD_DIR}/quickjs/qjs" ]; then
        cp -f "${BLD_DIR}/quickjs/qjs" "${SYSROOT}/usr/bin/qjs"
        "${CROSS_STRIP}" --strip-unneeded "${SYSROOT}/usr/bin/qjs"
    fi
    rm -rf "${BLD_DIR}/quickjs" "${SRC_DIR}/quickjs-ng-0.8.0"
    touch "${SYSROOT}/.stamp_web_quickjs"
fi

# 12. Wasm3 v0.5.0 (WebAssembly interpreter, explicit big-endian check)
if [ ! -f "${SYSROOT}/.stamp_web_wasm3" ]; then
    echo "=== [12/14] Wasm3 v0.5.0 ==="
    download_and_extract "wasm3-0.5.0" "https://github.com/wasm3/wasm3/archive/refs/tags/v0.5.0.tar.gz"
    rm -rf "${BLD_DIR}/wasm3"
    mkdir -p "${BLD_DIR}/wasm3" "${SYSROOT}/usr/include/wasm3"
    W3_DEFS="-Dd_m3HasWASI=0 -Dd_m3HasUVWASI=0 -Dd_m3HasMetaWASI=0 -Dd_m3LogOutput=0"
    echo "[INFO] Checking m3_config_platforms.h endianness lines:"
    grep -n -C 2 -i "BIG_ENDIAN\|BYTE_ORDER" "${SRC_DIR}/wasm3-0.5.0/source/m3_config_platforms.h" | head -n 20 || true
    for cf in "${SRC_DIR}/wasm3-0.5.0/source/"*.c; do
        bn="$(basename "${cf}" .c)"
        case "${bn}" in
            m3_api_wasi|m3_api_uvwasi|m3_api_meta_wasi) continue ;;
        esac
        ${SYS_CC} ${W3_DEFS} -I"${SRC_DIR}/wasm3-0.5.0/source" -c "${cf}" -o "${BLD_DIR}/wasm3/${bn}.o"
    done
    "${CROSS_AR}" rcs "${SYSROOT}/usr/lib/libm3.a" "${BLD_DIR}/wasm3/"*.o
    cp -f "${SRC_DIR}/wasm3-0.5.0/source/"*.h "${SYSROOT}/usr/include/wasm3/"
    cat > "${BLD_DIR}/wasm3/wasi_stub.c" <<'WEOF'
#include "m3_api_wasi.h"
static m3_wasi_context_t g_wasi_stub_ctx;
M3Result m3_LinkWASI(IM3Module io_module) { (void)io_module; return m3Err_none; }
m3_wasi_context_t *m3_GetWasiContext(void) { return &g_wasi_stub_ctx; }
WEOF
    ${SYS_CC} ${W3_DEFS} -I"${SRC_DIR}/wasm3-0.5.0/source" \
        "${SRC_DIR}/wasm3-0.5.0/platforms/app/main.c" \
        "${BLD_DIR}/wasm3/wasi_stub.c" \
        "${SYSROOT}/usr/lib/libm3.a" -lm -o "${SYSROOT}/usr/bin/wasm3"
    "${CROSS_STRIP}" --strip-unneeded "${SYSROOT}/usr/bin/wasm3"
    rm -rf "${BLD_DIR}/wasm3" "${SRC_DIR}/wasm3-0.5.0"
    touch "${SYSROOT}/.stamp_web_wasm3"
fi

# 13. Lua 5.4.7
if [ ! -f "${SYSROOT}/.stamp_web_lua" ]; then
    echo "=== [13/14] Lua 5.4.7 ==="
    download_and_extract "lua-5.4.7" "https://www.lua.org/ftp/lua-5.4.7.tar.gz"
    (
        cd "${SRC_DIR}/lua-5.4.7/src"
        make -j"${JOBS}" liblua.a \
            CC="${SYS_CC}" \
            AR="${CROSS_AR} rcu" \
            RANLIB="${CROSS_RANLIB}" \
            MYCFLAGS="-DLUA_USE_POSIX"
        ${SYS_CC} -DLUA_USE_POSIX lua.c liblua.a -lm -ldl -o lua
        ${SYS_CC} -DLUA_USE_POSIX luac.c liblua.a -lm -ldl -o luac
        cp -f liblua.a "${SYSROOT}/usr/lib/liblua.a"
        cp -f lua.h luaconf.h lualib.h lauxlib.h "${SYSROOT}/usr/include/"
        cp -f lua luac "${SYSROOT}/usr/bin/"
        "${CROSS_STRIP}" --strip-unneeded "${SYSROOT}/usr/bin/lua" "${SYSROOT}/usr/bin/luac"
    )
    rm -rf "${SRC_DIR}/lua-5.4.7"
    touch "${SYSROOT}/.stamp_web_lua"
fi

# 14. NanoSVG headers
if [ ! -f "${SYSROOT}/.stamp_web_nanosvg" ]; then
    echo "=== [14/14] NanoSVG ==="
    mkdir -p "${SYSROOT}/usr/include/nanosvg"
    curl -fL --retry 3 -o "${SYSROOT}/usr/include/nanosvg/nanosvg.h" \
        "https://raw.githubusercontent.com/memononen/nanosvg/master/src/nanosvg.h"
    curl -fL --retry 3 -o "${SYSROOT}/usr/include/nanosvg/nanosvgrast.h" \
        "https://raw.githubusercontent.com/memononen/nanosvg/master/src/nanosvgrast.h"
    touch "${SYSROOT}/.stamp_web_nanosvg"
fi

rm -rf "${BLD_DIR}" "${SRC_DIR}"
echo "=== [OK] Wave C Web & Scripting Sysroot Complete ==="
ls -lh "${SYSROOT}/usr/lib/"lib{mbedtls,mbedx509,mbedcrypto,brotlicommon,brotlidec,brotlienc,nghttp2,curl,lexbor_static,png16,jpeg,webp,sharpyuv,freetype,qjs,m3,lua}.a
file "${SYSROOT}/usr/bin/"{brotli,curl,qjs,wasm3,lua,luac}
df -h /
