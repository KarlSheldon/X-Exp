#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <time.h>
#endif
#include "m68060.h"

#define RAM_SZ (4U * 1024U * 1024U)
static uint8_t g_ram_i[RAM_SZ];
static uint8_t g_ram_j[RAM_SZ];
static m68060_cpu_t g_ci, g_cj;
static int g_tests = 0, g_fails = 0;

#define CHECK(cond, msg) do { \
    g_tests++; \
    if (!(cond)) { fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); g_fails++; } \
} while (0)

static double mono_sec(void) {
#if defined(_WIN32)
    static LARGE_INTEGER freq;
    LARGE_INTEGER cnt;
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&cnt);
    return (double)cnt.QuadPart / (double)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
#endif
}

static uint8_t *p2h_i(void *ctx, uint32_t pa, uint32_t sz, bool *ro) {
    (void)ctx;
    if (pa < RAM_SZ && (uint64_t)pa + sz <= RAM_SZ) { if (ro) *ro = false; return g_ram_i + pa; }
    return NULL;
}
static uint8_t *p2h_j(void *ctx, uint32_t pa, uint32_t sz, bool *ro) {
    (void)ctx;
    if (pa < RAM_SZ && (uint64_t)pa + sz <= RAM_SZ) { if (ro) *ro = false; return g_ram_j + pa; }
    return NULL;
}

static void w16(uint8_t *m, uint32_t a, uint16_t v) { m[a] = (uint8_t)(v >> 8); m[a + 1] = (uint8_t)v; }
static void w32(uint8_t *m, uint32_t a, uint32_t v) {
    m[a] = (uint8_t)(v >> 24); m[a + 1] = (uint8_t)(v >> 16);
    m[a + 2] = (uint8_t)(v >> 8); m[a + 3] = (uint8_t)v;
}
static uint32_t r32(const uint8_t *m, uint32_t a) {
    return ((uint32_t)m[a] << 24) | ((uint32_t)m[a + 1] << 16) | ((uint32_t)m[a + 2] << 8) | m[a + 3];
}

typedef struct {
    uint8_t *mem;
    uint32_t p;
} asm_t;

static void ew16(asm_t *a, uint16_t v) { w16(a->mem, a->p, v); a->p += 2; }
static void ew32(asm_t *a, uint32_t v) { w32(a->mem, a->p, v); a->p += 4; }

static void setup_pair(uint32_t pc, uint32_t ssp) {
    m68060_jit_destroy(&g_cj);
    memset(g_ram_i, 0, sizeof(g_ram_i));
    memset(g_ram_j, 0, sizeof(g_ram_j));
    w32(g_ram_i, 0, ssp); w32(g_ram_i, 4, pc);
    w32(g_ram_j, 0, ssp); w32(g_ram_j, 4, pc);
    m68k_host_ops_t oi = { p2h_i, NULL, NULL, NULL, NULL, NULL, NULL };
    m68k_host_ops_t oj = { p2h_j, NULL, NULL, NULL, NULL, NULL, NULL };
    m68060_init(&g_ci, &oi);
    m68060_init(&g_cj, &oj);
    bool j_ok = m68060_jit_init(&g_cj);
#if defined(__x86_64__) || defined(_M_X64)
    CHECK(j_ok, "m68060_jit_init succeeds on x86_64");
#else
    (void)j_ok;
#endif
}

static void sync_ram(void) {
    memcpy(g_ram_j, g_ram_i, sizeof(g_ram_i));
}

static void assert_equiv(const char *name) {
    bool ok = true;
    for (int i = 0; i < 8; i++) {
        if (g_ci.d[i] != g_cj.d[i]) {
            fprintf(stderr, "MISMATCH [%s] D%d: interp=0x%08x jit=0x%08x\n", name, i, g_ci.d[i], g_cj.d[i]);
            ok = false;
        }
        if (g_ci.a[i] != g_cj.a[i]) {
            fprintf(stderr, "MISMATCH [%s] A%d: interp=0x%08x jit=0x%08x\n", name, i, g_ci.a[i], g_cj.a[i]);
            ok = false;
        }
    }
    if (g_ci.pc != g_cj.pc) {
        fprintf(stderr, "MISMATCH [%s] PC: interp=0x%08x jit=0x%08x\n", name, g_ci.pc, g_cj.pc);
        ok = false;
    }
    if (g_ci.sr != g_cj.sr) {
        fprintf(stderr, "MISMATCH [%s] SR: interp=0x%04x jit=0x%04x\n", name, g_ci.sr, g_cj.sr);
        ok = false;
    }
    if (g_ci.insns != g_cj.insns) {
        fprintf(stderr, "MISMATCH [%s] insns: interp=%llu jit=%llu\n",
                name, (unsigned long long)g_ci.insns, (unsigned long long)g_cj.insns);
        ok = false;
    }
    if (memcmp(g_ram_i, g_ram_j, 0x10000) != 0) {
        for (uint32_t a = 0; a < 0x10000; a++) {
            if (g_ram_i[a] != g_ram_j[a]) {
                fprintf(stderr, "MISMATCH [%s] RAM[0x%04x]: interp=0x%02x jit=0x%02x\n",
                        name, a, g_ram_i[a], g_ram_j[a]);
                break;
            }
        }
        ok = false;
    }
    CHECK(ok, name);
}

static void run_pair(uint64_t max_insns) {
    m68060_run(&g_ci, max_insns);
    m68060_run(&g_cj, max_insns);
}

/* 1. ALU + CCR bit-exact flags across .B/.W/.L including overflow, borrow, and X preservation */
static void test_alu_ccr(void) {
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x203C); ew32(&a, 0x7FFFFFFFU); /* MOVE.L #0x7FFFFFFF, D0 */
    ew16(&a, 0x5280);                         /* ADDQ.L #1, D0 -> V=1,N=1,C=0,X=0 */
    ew16(&a, 0x223C); ew32(&a, 0x80000000U); /* MOVE.L #0x80000000, D1 */
    ew16(&a, 0x5381);                         /* SUBQ.L #1, D1 -> V=1,N=0,C=0,X=0 */
    ew16(&a, 0x7400);                         /* MOVEQ #0, D2 */
    ew16(&a, 0x5302);                         /* SUBQ.B #1, D2 -> C=1,X=1,N=1,D2=0xFF */
    ew16(&a, 0xB43C); ew16(&a, 0x00FF);      /* CMPI.B #0xFF, D2 -> Z=1,C=0, X stays 1! */
    ew16(&a, 0x0242); ew16(&a, 0x00F0);      /* ANDI.W #0x00F0, D2 -> X stays 1! */
    ew16(&a, 0x0002); ew16(&a, 0x000F);      /* ORI.B #0x0F, D2 */
    ew16(&a, 0x0A82); ew32(&a, 0x123456FFU); /* EORI.L #0x123456FF, D2 */
    ew16(&a, 0x4402);                         /* NEG.B D2 */
    ew16(&a, 0x4642);                         /* NOT.W D2 */
    ew16(&a, 0x4A82);                         /* TST.L D2 */
    ew16(&a, 0x4242);                         /* CLR.W D2 -> Z=1,N=V=C=0, X stays */
    ew16(&a, 0x0683); ew32(&a, 0x00001234U); /* ADDI.L #0x1234, D3 */
    ew16(&a, 0x0443); ew16(&a, 0x2000);      /* SUBI.W #0x2000, D3 -> borrow C=1,X=1 */
    ew16(&a, 0x41F8); ew16(&a, 0x2000);      /* LEA ($2000).W, A0 */
    ew16(&a, 0x2080);                         /* MOVE.L D0, (A0) */
    ew16(&a, 0x4450);                         /* NEG.W (A0) -> check CF preserved across rol cx,8 */
    ew16(&a, 0x5250);                         /* ADDQ.W #1, (A0) */
    ew16(&a, 0x0650); ew16(&a, 0xFFFF);      /* ADDI.W #0xFFFF, (A0) -> carry C=1,X=1 */
    ew16(&a, 0xD050);                         /* ADD.W (A0), D0 */
    ew16(&a, 0x9150);                         /* SUB.W D0, (A0) */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);      /* STOP */
    sync_ram();
    run_pair(200);
    assert_equiv("test_alu_ccr");
    CHECK((g_cj.sr & M68K_SR_X) != 0 || (g_ci.sr & M68K_SR_X) == 0, "X flag matches");
    /* Dedicated CMP X-preservation check */
    setup_pair(0x1000, 0x00010000);
    a.p = 0x1000;
    ew16(&a, 0x7000); /* MOVEQ #0, D0 */
    ew16(&a, 0x5380); /* SUBQ.L #1, D0 -> C=1,X=1 */
    ew16(&a, 0x7205); /* MOVEQ #5, D1 */
    ew16(&a, 0xB201); /* CMP.B D1, D1 -> C=0, Z=1, X MUST STAY 1! */
    sync_ram();
    run_pair(4);
    assert_equiv("test_cmp_preserves_x");
    CHECK((g_cj.sr & M68K_SR_X) != 0 && (g_cj.sr & M68K_SR_C) == 0 && (g_cj.sr & M68K_SR_Z) != 0,
          "CMP preserves X=1 while setting Z=1 C=0");
}

/* 2. Data movement & addressing modes (MOVEA, LEA, SWAP, EXT*, EXG, byte A7, indexed, mem->mem) */
static void test_moves_eas(void) {
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x70FB);                         /* MOVEQ #-5, D0 */
    ew16(&a, 0x203C); ew32(&a, 0x123456FBU); /* MOVE.L #0x123456FB, D0 */
    ew16(&a, 0x287C); ew32(&a, 0xDEADBEEFU); /* MOVEA.L #0xDEADBEEF, A4 (sentinel) */
    ew16(&a, 0x49C0);                         /* EXTB.L D0 -> 0xFFFFFFFB */
    ew16(&a, 0x4880);                         /* EXT.W D0 */
    ew16(&a, 0x48C0);                         /* EXT.L D0 */
    ew16(&a, 0x4840);                         /* SWAP D0 */
    ew16(&a, 0x307C); ew16(&a, 0x8000);      /* MOVEA.W #0x8000, A0 -> 0xFFFF8000, CCR untouched */
    ew16(&a, 0xC148);                         /* EXG A0, A0 (actually D0/A0? 0xC188=D0/A0, 0xC148=A0/A0) */
    ew16(&a, 0xC189);                         /* EXG D0, A1 */
    ew16(&a, 0x41F9); ew32(&a, 0x00002000U); /* LEA $2000, A0 */
    ew16(&a, 0x43F9); ew32(&a, 0x00002100U); /* LEA $2100, A1 */
    ew16(&a, 0x20FC); ew32(&a, 0xCAFEBABEU); /* MOVE.L #0xCAFEBABE, (A0)+ */
    ew16(&a, 0x20FC); ew32(&a, 0x11223344U); /* MOVE.L #0x11223344, (A0)+ */
    ew16(&a, 0x41F9); ew32(&a, 0x00002000U); /* LEA $2000, A0 */
    ew16(&a, 0x22D8);                         /* MOVE.L (A0)+, (A1)+ */
    ew16(&a, 0x7401);                         /* MOVEQ #1, D2 */
    ew16(&a, 0x2630); ew16(&a, 0x2C00);      /* MOVE.L 0(A0, D2.L*4), D3? idx=0x2A00 */
    /* Byte push/pop on A7 MUST step by 2! */
    ew16(&a, 0x1F3C); ew16(&a, 0x00AB);      /* MOVE.B #0xAB, -(A7) */
    ew16(&a, 0x1A1F);                         /* MOVE.B (A7)+, D5 */
    /* (d16, PC) read */
    ew16(&a, 0x2C3A); ew16(&a, 0x0004);      /* MOVE.L (pc+4), D6 */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);      /* STOP */
    ew32(&a, 0x55667788U);
    sync_ram();
    run_pair(200);
    assert_equiv("test_moves_eas");
    CHECK(g_cj.a[4] == 0xDEADBEEFU, "EXTB.L does not clobber A4");
    CHECK(r32(g_ram_j, 0x2100) == 0xCAFEBABEU, "mem->mem MOVE.L (A0)+, (A1)+");
    CHECK(g_cj.a[7] == 0x00010000U, "A7 byte push/pop keeps even alignment");
}

/* 3. Shifts (LSL/LSR/ASR/ASL#1 + ASL#3 interpreter fallback) and MULU.W/MULS.W */
static void test_shifts_mul(void) {
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x203C); ew32(&a, 0x80001235U);
    ew16(&a, 0xE288); /* LSR.L #1, D0 -> C=1,X=1 */
    ew16(&a, 0xE388); /* LSL.L #1, D0 */
    ew16(&a, 0xE880); /* ASR.L #4, D0 */
    ew16(&a, 0xE180); /* ASL.L #8, D0 (fallback to interp) */
    ew16(&a, 0xE380); /* ASL.L #1, D0 */
    ew16(&a, 0x223C); ew32(&a, 0x40000000U);
    ew16(&a, 0xE381); /* ASL.L #1, D1 -> V=1! */
    ew16(&a, 0x343C); ew16(&a, 0xFFFE); /* -2 */
    ew16(&a, 0xC5FC); ew16(&a, 0x0007); /* MULS.W #7, D2 -> -14 */
    ew16(&a, 0x363C); ew16(&a, 0xFFFF); /* 65535 */
    ew16(&a, 0xC6FC); ew16(&a, 0xFFFF); /* MULU.W #65535, D3 -> 0xFFFE0001 */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);
    sync_ram();
    run_pair(200);
    assert_equiv("test_shifts_mul");
    CHECK(g_cj.d[2] == (uint32_t)-14, "MULS.W -2 * 7 == -14");
    CHECK(g_cj.d[3] == 0xFFFE0001U, "MULU.W 65535 * 65535 == 0xFFFE0001");
}

/* 4. All 16 Bcc condition codes and self-looping DBcc (preserving upper 16 bits) */
static void test_bcc_dbcc(void) {
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x203C); ew32(&a, 0xABCD0005U); /* upper 16 bits 0xABCD must survive DBRA! */
    ew16(&a, 0x7200);                         /* MOVEQ #0, D1 */
    uint32_t loop = a.p;
    ew16(&a, 0x5281);                         /* ADDQ.L #1, D1 */
    ew16(&a, 0x51C8); ew16(&a, (uint16_t)(int16_t)(loop - a.p)); /* DBRA D0, loop */
    /* Test signed comparisons LT/LE/GT/GE/HI/LS/CS/CC/EQ/NE/MI/PL/VS/VC */
    ew16(&a, 0x7400); /* D2 bitmask of taken branches */
    for (int cc = 2; cc <= 15; cc++) {
        ew16(&a, 0x76FE); /* MOVEQ #-2, D3 */
        ew16(&a, 0xB63C); ew16(&a, 0x0003); /* CMP.B #3, D3 (-2 < 3 signed, 0xFE > 3 unsigned) */
        ew16(&a, (uint16_t)(0x6000U | (cc << 8) | 0x02)); /* Bcc.S +2 (skip next) */
        ew16(&a, 0x5282); /* ADDQ.L #1, D2 (not taken) */
        ew16(&a, 0xE38A); /* LSL.L #1, D2 */
    }
    ew16(&a, 0x4E72); ew16(&a, 0x2700);
    sync_ram();
    run_pair(1000);
    assert_equiv("test_bcc_dbcc");
    CHECK(g_cj.d[1] == 6, "DBRA D0=5 ran 6 iterations");
    CHECK((g_cj.d[0] & 0xFFFF0000U) == 0xABCD0000U, "DBRA preserves upper 16 bits of D0");
}

/* 5. Recursive BSR/LINK.W/UNLK/RTS computing fib(15) == 610 */
static void test_fib_calls(void) {
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x700F); /* MOVEQ #15, D0 */
    ew16(&a, 0x6100); ew16(&a, 0x0006); /* BSR.W fib (0x1008) */
    ew16(&a, 0x4E72); ew16(&a, 0x2700); /* STOP (0x1006) */
    /* fib(n in D0 -> D0) at 0x1008? actually 0x1002+2=0x1004+6=0x100A */
    uint32_t fib = a.p;
    w16(g_ram_i, 0x1004, (uint16_t)(int16_t)(fib - 0x1004));
    ew16(&a, 0x4E56); ew16(&a, 0xFFFC); /* LINK.W A6, #-4 */
    ew16(&a, 0x0C80); ew32(&a, 2);      /* CMPI.L #2, D0 */
    uint32_t br_base = a.p;
    ew16(&a, 0x6D00); ew16(&a, 0x0000); /* BLT.W ret */
    ew16(&a, 0x2D40); ew16(&a, 0xFFFC); /* MOVE.L D0, -4(A6) */
    ew16(&a, 0x5380);                   /* SUBQ.L #1, D0 */
    ew16(&a, 0x6100); ew16(&a, (uint16_t)(int16_t)(fib - a.p)); /* BSR fib(n-1) */
    ew16(&a, 0x2F00);                   /* MOVE.L D0, -(A7) */
    ew16(&a, 0x202E); ew16(&a, 0xFFFC); /* MOVE.L -4(A6), D0 */
    ew16(&a, 0x5580);                   /* SUBQ.L #2, D0 */
    ew16(&a, 0x6100); ew16(&a, (uint16_t)(int16_t)(fib - a.p)); /* BSR fib(n-2) */
    ew16(&a, 0xD09F);                   /* ADD.L (A7)+, D0 */
    uint32_t ret = a.p;
    w16(g_ram_i, br_base + 2, (uint16_t)(int16_t)(ret - (br_base + 2)));
    ew16(&a, 0x4E5E);                   /* UNLK A6 */
    ew16(&a, 0x4E75);                   /* RTS */
    sync_ram();
    run_pair(50000);
    assert_equiv("test_fib_calls");
    CHECK(g_cj.d[0] == 610, "Recursive fib(15) == 610");
}

/* 6. Exact max_insns budget stepping on self-looping block */
static void test_exact_budget(void) {
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x7E63); /* MOVEQ #99, D7 */
    uint32_t loop = a.p;
    ew16(&a, 0x5280); /* ADDQ.L #1, D0 */
    ew16(&a, 0x5281); /* ADDQ.L #1, D1 */
    ew16(&a, 0x51CF); ew16(&a, (uint16_t)(int16_t)(loop - a.p)); /* DBRA D7, loop */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);
    sync_ram();
    uint64_t steps[] = { 1, 3, 7, 13, 100, 500 };
    for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); i++) {
        run_pair(steps[i]);
        assert_equiv("test_exact_budget_step");
    }
}

/* 7. Self-modifying code invalidation (both cold atc_w and warm atc_w) */
static void test_smc_invalidation(void) {
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    /* Warm atc_w on code page $1000 first by writing dummy word at $1800 */
    ew16(&a, 0x31FC); ew16(&a, 0x1234); ew16(&a, 0x1800); /* MOVE.W #0x1234, ($1800).W */
    uint32_t func = a.p;
    ew16(&a, 0x5280); /* ADDQ.L #1, D0 (will be patched to ADDQ.L #5, D0 = 0x5A80) */
    ew16(&a, 0x4E75); /* RTS */
    /* Main calls func, patches opcode at func, calls func again! */
    uint32_t entry = a.p;
    w32(g_ram_i, 4, entry);
    ew16(&a, 0x7000);                         /* MOVEQ #0, D0 */
    ew16(&a, 0x31FC); ew16(&a, 0x1234); ew16(&a, 0x1800); /* warm atc_w on page $1000 */
    ew16(&a, 0x6100); ew16(&a, (uint16_t)(int16_t)(func - a.p)); /* call 1 -> D0=1 */
    ew16(&a, 0x31FC); ew16(&a, 0x5A80); ew16(&a, (uint16_t)func); /* patch ADDQ #5, D0! */
    ew16(&a, 0x6100); ew16(&a, (uint16_t)(int16_t)(func - a.p)); /* call 2 -> D0=6 */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);
    sync_ram();
    g_ci.pc = g_cj.pc = entry;
    run_pair(500);
    assert_equiv("test_smc_invalidation");
    CHECK(g_cj.d[0] == 6, "SMC patch ADDQ #1 -> #5 yields D0 == 6");
    m68k_jit_stats_t js;
    m68060_jit_get_stats(&g_cj, &js);
    if (js.flushes < 1) {
        fprintf(stderr, "SMC stats: blocks=%llu hits=%llu jit_insns=%llu interp=%llu flushes=%llu\n",
                (unsigned long long)js.blocks_compiled, (unsigned long long)js.jit_hits,
                (unsigned long long)js.jit_insns, (unsigned long long)js.interp_insns,
                (unsigned long long)js.flushes);
    }
    CHECK(js.flushes >= 1, "SMC invalidation recorded flush");
}

/* 8. Cross-page 32-bit read/write bailout ($2FFE straddling $2000/$3000) */
static void test_cross_page(void) {
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x41F8); ew16(&a, 0x2FFE);
    ew16(&a, 0x203C); ew32(&a, 0x11223344U);
    ew16(&a, 0x2080); /* MOVE.L D0, ($2FFE) -> straddles page boundary */
    ew16(&a, 0x2210); /* MOVE.L ($2FFE), D1 */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);
    sync_ram();
    run_pair(100);
    assert_equiv("test_cross_page");
    CHECK(g_cj.d[1] == 0x11223344U, "Cross-page MOVE.L == 0x11223344");
}

/* 9. MMU enabled + User WP=1 COW Format $4 Access Fault bailout (pre-commit A0!) */
static void test_mmu_cow_fault(void) {
    setup_pair(0x1000, 0x00010000);
    /* Page tables: Root @ 0x20000, Ptr @ 0x21000, Page @ 0x22000 */
    w32(g_ram_i, 0x20000 + 0 * 4, 0x21000 | 3); /* ri=0 -> 0x21000 (resident) */
    w32(g_ram_i, 0x21000 + 0 * 4, 0x22000 | 3); /* pi=0 -> 0x22000 (resident) */
    /* Map VA 0x00000000..0x0001FFFF identity RW (user accessible) */
    for (uint32_t p = 0; p < 32; p++) {
        w32(g_ram_i, 0x22000 + p * 4, (p << 12) | 1);
    }
    /* Map VA 0x00005000 WP=1 (bit 2 = COW!) */
    w32(g_ram_i, 0x22000 + 5 * 4, 0x00005000U | 0x05U);
    /* Access fault handler (vector 2 = 0x0008) -> stops cleanly */
    w32(g_ram_i, 0x0008, 0x00003000U);
    asm_t fh = { g_ram_i, 0x3000 };
    ew16(&fh, 0x4E72); ew16(&fh, 0x2700);

    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x203C); ew32(&a, 0x00020000U);
    ew16(&a, 0x4E7B); ew16(&a, 0x0806); /* MOVEC D0, URP */
    ew16(&a, 0x4E7B); ew16(&a, 0x0807); /* MOVEC D0, SRP */
    ew16(&a, 0x203C); ew32(&a, 0x00008000U);
    ew16(&a, 0x4E7B); ew16(&a, 0x0003); /* MOVEC D0, TC (enable MMU!) */
    ew16(&a, 0x41F8); ew16(&a, 0x5000); /* LEA $5000, A0 */
    ew16(&a, 0x223C); ew32(&a, 0xDEADBEEFU);
    /* Drop to user mode via RTE? Or test directly via WP in supervisor (68060 checks W bit in sup too!) */
    ew16(&a, 0x20C1); /* MOVE.L D1, (A0)+ -> MUST fault with Format $4, FSLW_WP, A0 STILL 0x5000! */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);
    sync_ram();
    run_pair(200);
    CHECK(g_cj.a[0] == 0x5000U && g_ci.a[0] == 0x5000U, "COW fault did not prematurely increment A0");
    CHECK(g_cj.bus_error_addr == 0x5000U, "COW fault FA == 0x5000");
    CHECK((g_cj.bus_error_fslw & (FSLW_WP | FSLW_WRITE)) == (FSLW_WP | FSLW_WRITE),
          "COW fault FSLW has WP|WRITE");
    CHECK(g_cj.a[7] == 0x00010000U - 16U, "Format $4 frame is 16 bytes on SSP");
    CHECK((r32(g_ram_j, g_cj.a[7] + 6) >> 16) == 0x4008U, "Format $4 frame header is 0x4008");
}

/* 10. Trace (SR.T1) and Pending Interrupt yield */
static void test_trace_and_irq_yield(void) {
    setup_pair(0x1000, 0x00010000);
    w32(g_ram_i, VEC_AUTO_IRQ_BASE * 4 + 6 * 4, 0x00003100U);
    asm_t ih = { g_ram_i, 0x3100 };
    ew16(&ih, 0x5285); /* ADDQ.L #1, D5 */
    ew16(&ih, 0x4E73); /* RTE */
    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x46FC); ew16(&a, 0x2000); /* MOVE #0x2000, SR (IPL=0) */
    uint32_t loop = a.p;
    ew16(&a, 0x5280); /* ADDQ.L #1, D0 */
    ew16(&a, 0x51C9); ew16(&a, (uint16_t)(int16_t)(loop - a.p));
    ew16(&a, 0x4E72); ew16(&a, 0x2700);
    sync_ram();
    g_ci.d[1] = g_cj.d[1] = 1000;
    run_pair(20);
    m68060_set_irq(&g_ci, 6);
    m68060_set_irq(&g_cj, 6);
    run_pair(20);
    assert_equiv("test_irq_yield");
    CHECK(g_cj.d[5] == 1, "IRQ level 6 delivered promptly from JIT loop");

    /* Trace SR.T1 yields cleanly to interpreter (zero JIT instructions run while T1=1) */
    m68k_jit_stats_t js_before, js_after;
    m68060_jit_get_stats(&g_cj, &js_before);
    g_ci.sr |= M68K_SR_T1;
    g_cj.sr |= M68K_SR_T1;
    run_pair(10);
    m68060_jit_get_stats(&g_cj, &js_after);
    assert_equiv("test_trace_yield");
    CHECK(js_after.jit_insns == js_before.jit_insns &&
          js_after.interp_insns == js_before.interp_insns + 10ULL,
          "SR.T1 yields all 10 instructions to interpreter");
}

/* 11. Performance Benchmark: 2M-iteration compute + memory transform loop */
static void test_benchmark(void) {
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    /* Process 256-word buffer repeatedly for 2,000,000 inner iterations */
    ew16(&a, 0x2E3C); ew32(&a, 2000000U);      /* outer/inner count = 2,000,000 via BNE */
    ew16(&a, 0x41F9); ew32(&a, 0x00020000U);   /* A0 = src */
    ew16(&a, 0x43F9); ew32(&a, 0x00021000U);   /* A1 = dst */
    ew16(&a, 0x7000);                           /* D0 = checksum */
    ew16(&a, 0x763F);                           /* D3 = 63 mask */
    uint32_t loop = a.p;
    ew16(&a, 0x2210);                           /* MOVE.L (A0), D1 */
    ew16(&a, 0xD287);                           /* ADD.L D7, D1 */
    ew16(&a, 0xE289);                           /* LSR.L #1, D1 */
    ew16(&a, 0xD081);                           /* ADD.L D1, D0 */
    ew16(&a, 0x2281);                           /* MOVE.L D1, (A1) */
    ew16(&a, 0x5387);                           /* SUBQ.L #1, D7 */
    ew16(&a, 0x6600); ew16(&a, (uint16_t)(int16_t)(loop - a.p)); /* BNE.W loop */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);
    w32(g_ram_i, 0x20000, 0x12345678U);
    sync_ram();

    double t0 = mono_sec();
    m68060_run(&g_ci, 20000000ULL);
    double ti = mono_sec() - t0;

    double t1 = mono_sec();
    m68060_run(&g_cj, 20000000ULL);
    double tj = mono_sec() - t1;

    assert_equiv("test_benchmark");
    m68k_jit_stats_t js;
    m68060_jit_get_stats(&g_cj, &js);
    double speedup = (tj > 1e-6) ? (ti / tj) : 999.0;
    double total = (double)(js.jit_insns + js.interp_insns);
    double ratio = (total > 0.0) ? ((double)js.jit_insns / total) : 0.0;
    printf("[68060-JIT Bench] 2M iters (%llu insns): interp=%.4fs jit=%.4fs speedup=%.2fx jit_ratio=%.2f%% blocks=%llu hits=%llu\n",
           (unsigned long long)g_cj.insns, ti, tj, speedup, ratio * 100.0,
           (unsigned long long)js.blocks_compiled, (unsigned long long)js.jit_hits);
#if defined(__x86_64__) || defined(_M_X64)
    CHECK(speedup >= 3.0, "JIT speedup >= 3.0x on x86_64");
    CHECK(ratio >= 0.95, "JIT instruction ratio >= 95%");
#endif
}

/* 12. GCC rotated loop superblock: body; BRA.S cond; cond: CMP.L D0,D1; BGT.S body */
static void test_rotated_superblock(void) {
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x41F9); ew32(&a, 0x00004000U); /* LEA $4000, A0 */
    ew16(&a, 0x7000);                         /* MOVEQ #0, D0 */
    ew16(&a, 0x7264);                         /* MOVEQ #100, D1 */
    ew16(&a, 0x243C); ew32(&a, 0xAABBCCDDU);  /* MOVE.L #0xAABBCCDD, D2 */
    uint32_t cond = a.p;
    ew16(&a, 0xB280);                         /* CMP.L D0, D1 (D1 - D0) */
    uint32_t bgt_pos = a.p;
    ew16(&a, 0x6E00);                         /* BGT.S body (patched below) */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);       /* STOP */
    uint32_t body = a.p;
    w16(g_ram_i, bgt_pos, (uint16_t)(0x6E00U | (uint8_t)(int8_t)(body - (bgt_pos + 2))));
    ew16(&a, 0x20C2);                         /* MOVE.L D2, (A0)+ */
    ew16(&a, 0x5280);                         /* ADDQ.L #1, D0 */
    uint32_t bra_pos = a.p;
    ew16(&a, (uint16_t)(0x6000U | (uint8_t)(int8_t)(cond - (bra_pos + 2)))); /* BRA.S cond */
    sync_ram();

    uint64_t steps[] = { 1, 3, 7, 50, 500, 1000 };
    for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); i++) {
        run_pair(steps[i]);
        assert_equiv("test_rotated_superblock_step");
    }
    CHECK(g_cj.d[0] == 100 && g_cj.a[0] == 0x4000U + 400U,
          "Rotated loop filled 100 longs cleanly");

    /* Verify SMC write on the cond side (lower address than body!) invalidates the superblock */
    m68k_jit_stats_t j0, j1;
    m68060_jit_get_stats(&g_cj, &j0);
    /* Reset both CPUs to run body once, then patch cond from CMP.L D0,D1 (0xB280) to SUB.L D0,D1?
     * Even cleaner: patch cond (0xB280) -> CMPI/BGT -> BLE (0x6Fxx) so loop exits immediately! */
    g_ci.pc = g_cj.pc = body;
    g_ci.stopped = g_cj.stopped = false;
    g_ci.d[0] = g_cj.d[0] = 0;
    g_ci.d[1] = g_cj.d[1] = 10;
    run_pair(12); /* warms body->BRA->cond superblock */
    m68060_jit_get_stats(&g_cj, &j0);
    /* Overwrite cond's BGT.S with BRA.S +0? No, write BGT->BLT (0x6D) via m68k_write16 on cond side! */
    uint16_t new_op = (uint16_t)(0x6D00U | (uint8_t)(int8_t)(body - (bgt_pos + 2)));
    m68k_write16(&g_ci, bgt_pos, new_op);
    m68k_write16(&g_cj, bgt_pos, new_op);
    m68060_jit_get_stats(&g_cj, &j1);
    CHECK(j1.flushes > j0.flushes, "SMC write on cond side of followed BRA invalidates superblock");
    g_ci.pc = g_cj.pc = body;
    g_ci.d[0] = g_cj.d[0] = 0;
    g_ci.d[1] = g_cj.d[1] = 10;
    run_pair(10);
    assert_equiv("test_rotated_superblock_smc");
    CHECK(g_cj.d[0] == 1, "Patched BLT exited rotated loop after 1 iteration");
}

/* 13. MMU VA->PA remapping + PFLUSHA works bit-exact with zero full-arena JIT flushes */
static void test_mmu_va_remap_without_flush(void) {
    setup_pair(0x1000, 0x00010000);
    w32(g_ram_i, 0x20000 + 0 * 4, 0x21000 | 3);
    w32(g_ram_i, 0x21000 + 0 * 4, 0x22000 | 3);
    for (uint32_t p = 0; p < 32; p++) {
        w32(g_ram_i, 0x22000 + p * 4, (p << 12) | 1);
    }
    /* Map VA 0x5000 -> PA 0x6000 initially */
    w32(g_ram_i, 0x22000 + 5 * 4, 0x00006000U | 1U);
    /* PA 0x6000: ADDQ.L #1, D0; RTS */
    w16(g_ram_i, 0x6000, 0x5280);
    w16(g_ram_i, 0x6002, 0x4E75);
    /* PA 0x7000: ADDQ.L #7, D0; RTS */
    w16(g_ram_i, 0x7000, 0x5E80);
    w16(g_ram_i, 0x7002, 0x4E75);

    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x203C); ew32(&a, 0x00020000U);
    ew16(&a, 0x4E7B); ew16(&a, 0x0806); /* MOVEC D0, URP */
    ew16(&a, 0x4E7B); ew16(&a, 0x0807); /* MOVEC D0, SRP */
    ew16(&a, 0x203C); ew32(&a, 0x00008000U);
    ew16(&a, 0x4E7B); ew16(&a, 0x0003); /* MOVEC D0, TC (enable MMU) */
    ew16(&a, 0x7000);                   /* MOVEQ #0, D0 */
    ew16(&a, 0x4EB8); ew16(&a, 0x5000); /* JSR ($5000).W -> PA 0x6000 -> D0 = 1 */
    ew16(&a, 0x4E72); ew16(&a, 0x2700); /* STOP (phase 1) */
    uint32_t phase2 = a.p;
    ew16(&a, 0xF518);                   /* PFLUSHA */
    ew16(&a, 0x4EB8); ew16(&a, 0x5000); /* JSR ($5000).W -> PA 0x7000 -> D0 = 8 */
    ew16(&a, 0x4E72); ew16(&a, 0x2700); /* STOP (phase 2) */
    sync_ram();

    run_pair(100);
    assert_equiv("test_mmu_va_remap_phase1");
    CHECK(g_cj.d[0] == 1, "Initial VA 0x5000 -> PA 0x6000 gave D0 == 1");

    m68k_jit_stats_t j0, j1;
    m68060_jit_get_stats(&g_cj, &j0);

    /* Remap VA 0x5000 -> PA 0x7000 directly in PTE */
    w32(g_ram_i, 0x22000 + 5 * 4, 0x00007000U | 1U);
    w32(g_ram_j, 0x22000 + 5 * 4, 0x00007000U | 1U);
    g_ci.pc = g_cj.pc = phase2;
    g_ci.stopped = g_cj.stopped = false;
    run_pair(100);
    assert_equiv("test_mmu_va_remap_phase2");
    m68060_jit_get_stats(&g_cj, &j1);
    CHECK(g_cj.d[0] == 8, "Remapped VA 0x5000 -> PA 0x7000 gave D0 == 8");
    CHECK(j1.flushes == j0.flushes, "PFLUSHA did not trigger a full-arena JIT flush");
}

/* Helper: convert fp80_t to IEEE-754 double bit pattern (no -lm needed) */
static uint64_t fp80_to_d_bits(fp80_t v) {
    return fp80_to_f64(v);
}

static double fp80_as_d(fp80_t v) {
    uint64_t b = fp80_to_f64(v);
    double d = 0.0;
    memcpy(&d, &b, sizeof(d));
    return d;
}

static double mk_d_bits(uint64_t bits) {
    double d = 0.0;
    memcpy(&d, &bits, sizeof(d));
    return d;
}

static bool fp80_approx_eq(fp80_t a, fp80_t b, uint64_t max_ulp, bool exact) {
    bool an = fp80_is_nan(a), bn = fp80_is_nan(b);
    if (an || bn) return an && bn;
    bool az = fp80_is_zero(a), bz = fp80_is_zero(b);
    if (az || bz) return az && bz && (fp80_is_neg(a) == fp80_is_neg(b));
    bool ai = fp80_is_inf(a), bi = fp80_is_inf(b);
    if (ai || bi) return ai && bi && (fp80_is_neg(a) == fp80_is_neg(b));
    if (exact) {
        return a.exp_sign == b.exp_sign && a.mant == b.mant;
    }
    uint64_t ba = fp80_to_d_bits(a), bb = fp80_to_d_bits(b);
    if ((ba >> 63) != (bb >> 63)) return false;
    uint64_t ma = ba & 0x7FFFFFFFFFFFFFFFULL;
    uint64_t mb = bb & 0x7FFFFFFFFFFFFFFFULL;
    uint64_t diff = (ma > mb) ? (ma - mb) : (mb - ma);
    return diff <= max_ulp;
}

static void assert_equiv_fp(const char *name, bool exact_fp) {
    assert_equiv(name);
    bool ok = true;
    uint32_t cci = g_ci.fpsr & 0x0F000000U;
    uint32_t ccj = g_cj.fpsr & 0x0F000000U;
    if (cci != ccj) {
        fprintf(stderr, "MISMATCH [%s] FPSR CC: interp=0x%08x jit=0x%08x\n", name, cci, ccj);
        ok = false;
    }
    if (g_ci.fpiar != g_cj.fpiar) {
        fprintf(stderr, "MISMATCH [%s] FPIAR: interp=0x%08x jit=0x%08x\n", name, g_ci.fpiar, g_cj.fpiar);
        ok = false;
    }
    for (int i = 0; i < 8; i++) {
        if (!fp80_approx_eq(g_ci.fp[i], g_cj.fp[i], 2ULL, exact_fp)) {
            fprintf(stderr, "MISMATCH [%s] FP%d: interp=(%04x:%016llx, %.17g) jit=(%04x:%016llx, %.17g)\n",
                    name, i,
                    g_ci.fp[i].exp_sign, (unsigned long long)g_ci.fp[i].mant, fp80_as_d(g_ci.fp[i]),
                    g_cj.fp[i].exp_sign, (unsigned long long)g_cj.fp[i].mant, fp80_as_d(g_cj.fp[i]));
            ok = false;
        }
    }
    CHECK(ok, name);
}

/* 14. Direct block-to-block chaining (BRA/Bcc/BSR/RTS), SMC unpatch, and user-mode URP xpage unpatch */
static void test_direct_chaining_and_smc(void) {
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    uint32_t b_even = 0x1200, b_odd = 0x1240, b_join = 0x1280, b_sub = 0x12C0;
    ew16(&a, 0x7000);                         /* D0 = sum */
    ew16(&a, 0x7200);                         /* D1 = i */
    ew16(&a, 0x7414);                         /* D2 = 20 */
    uint32_t loop = a.p;
    ew16(&a, 0x0801); ew16(&a, 0);            /* BTST #0, D1 */
    ew16(&a, 0x6700); ew16(&a, (uint16_t)(int16_t)(b_even - a.p)); /* BEQ.W b_even */
    ew16(&a, 0x6000); ew16(&a, (uint16_t)(int16_t)(b_odd - a.p));  /* BRA.W b_odd */

    a.p = b_even;
    ew16(&a, 0x5680);                         /* ADDQ.L #3, D0 */
    ew16(&a, 0x6100); ew16(&a, (uint16_t)(int16_t)(b_sub - a.p));  /* BSR.W b_sub */
    ew16(&a, 0x6000); ew16(&a, (uint16_t)(int16_t)(b_join - a.p)); /* BRA.W b_join */

    a.p = b_odd;
    ew16(&a, 0x5A80);                         /* ADDQ.L #5, D0 */
    ew16(&a, 0x6000); ew16(&a, (uint16_t)(int16_t)(b_join - a.p)); /* BRA.W b_join */

    a.p = b_join;
    ew16(&a, 0x5281);                         /* ADDQ.L #1, D1 */
    ew16(&a, 0xB481);                         /* CMP.L D1, D2 */
    ew16(&a, 0x6E00); ew16(&a, (uint16_t)(int16_t)(loop - a.p));   /* BGT.W loop */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);       /* STOP */

    a.p = b_sub;
    ew16(&a, 0x5480);                         /* ADDQ.L #2, D0 */
    ew16(&a, 0x4E75);                         /* RTS */
    sync_ram();

    run_pair(2000);
    assert_equiv("test_direct_chaining_run");
    m68k_jit_stats_t j0, j1;
    m68060_jit_get_stats(&g_cj, &j0);
    CHECK(g_cj.d[0] == 100U && g_cj.d[1] == 20U, "Chained even/odd/sub loop produced D0=100, D1=20");
#if defined(__x86_64__) || defined(_M_X64)
    CHECK(j0.chains_patched > 0, "Direct block-to-block chains were patched");
#endif

    /* SMC write on chained target b_even (change ADDQ.L #3, D0 -> ADDQ.L #7, D0) */
    m68k_write16(&g_ci, b_even, 0x5E80);
    m68k_write16(&g_cj, b_even, 0x5E80);
    m68060_jit_get_stats(&g_cj, &j1);
    CHECK(j1.flushes > j0.flushes, "SMC write on chained target unpatched and invalidated slot");
    g_ci.pc = g_cj.pc = 0x1000;
    g_ci.stopped = g_cj.stopped = false;
    run_pair(2000);
    assert_equiv("test_direct_chaining_smc");
    CHECK(g_cj.d[0] == 140U, "Post-SMC chained loop computed D0=140");

    /* User-mode cross-page chaining invalidated automatically on URP switch */
    setup_pair(0x1000, 0x00010000);
    /* Page table A @ 0x20000 maps VA 0x5000 -> PA 0x6000; Table B @ 0x30000 maps VA 0x5000 -> PA 0x7000 */
    w32(g_ram_i, 0x20000, 0x21000 | 3); w32(g_ram_i, 0x21000, 0x22000 | 3);
    w32(g_ram_i, 0x30000, 0x31000 | 3); w32(g_ram_i, 0x31000, 0x32000 | 3);
    for (uint32_t p = 0; p < 32; p++) {
        w32(g_ram_i, 0x22000 + p * 4, (p << 12) | 1);
        w32(g_ram_i, 0x32000 + p * 4, (p << 12) | 1);
    }
    w32(g_ram_i, 0x22000 + 5 * 4, 0x00006000U | 1U);
    w32(g_ram_i, 0x32000 + 5 * 4, 0x00007000U | 1U);

    /* User caller at 0x4FF8 (page 4) cross-page BRA.W -> 0x5000 (page 5) */
    w16(g_ram_i, 0x4FF8, 0x6000); w16(g_ram_i, 0x4FFA, 0x0006);
    /* PA 0x6000: ADDQ.L #1, D0; BRA.W 0x4FF8 */
    w16(g_ram_i, 0x6000, 0x5280);
    w16(g_ram_i, 0x6002, 0x6000); w16(g_ram_i, 0x6004, (uint16_t)(int16_t)(0x4FF8 - 0x5004));
    /* PA 0x7000: ADDQ.L #5, D0; BRA.W 0x4FF8 */
    w16(g_ram_i, 0x7000, 0x5A80);
    w16(g_ram_i, 0x7002, 0x6000); w16(g_ram_i, 0x7004, (uint16_t)(int16_t)(0x4FF8 - 0x5004));

    /* Supervisor trampoline to install URP/SRP/TC and enter user mode via RTE */
    a.p = 0x1000;
    ew16(&a, 0x203C); ew32(&a, 0x00020000U);
    ew16(&a, 0x4E7B); ew16(&a, 0x0806); /* MOVEC D0, URP */
    ew16(&a, 0x4E7B); ew16(&a, 0x0807); /* MOVEC D0, SRP */
    ew16(&a, 0x203C); ew32(&a, 0x00008000U);
    ew16(&a, 0x4E7B); ew16(&a, 0x0003); /* MOVEC D0, TC */
    ew16(&a, 0xF518);                   /* PFLUSHA */
    ew16(&a, 0x7000);                   /* D0 = 0 */
    ew16(&a, 0x4267);                   /* CLR.W -(SP) (format/vec) */
    ew16(&a, 0x2F3C); ew32(&a, 0x00004FF8U); /* MOVE.L #$4FF8, -(SP) */
    ew16(&a, 0x3F3C); ew16(&a, 0x0000U);     /* MOVE.W #0 (user SR), -(SP) */
    ew16(&a, 0x4E73);                        /* RTE */

    uint32_t switch_va = 0x1100;
    a.p = switch_va;
    ew16(&a, 0x203C); ew32(&a, 0x00030000U);
    ew16(&a, 0x4E7B); ew16(&a, 0x0806); /* MOVEC D0, URP (table B) */
    ew16(&a, 0xF518);                   /* PFLUSHA */
    ew16(&a, 0x7000);                   /* D0 = 0 */
    ew16(&a, 0x4267);
    ew16(&a, 0x2F3C); ew32(&a, 0x00004FF8U);
    ew16(&a, 0x3F3C); ew16(&a, 0x0000U);
    ew16(&a, 0x4E73);
    sync_ram();

    g_ci.usp = g_cj.usp = 0x00018000U;
    run_pair(24);
    assert_equiv("test_urp_xpage_phaseA");
    CHECK(g_cj.d[0] > 0 && g_cj.d[0] <= 10, "URP table A ran PA 0x6000 (+1)");

    /* Switch back to supervisor at switch_va to change URP -> table B */
    g_ci.sr = g_cj.sr = 0x2700;
    g_ci.pc = g_cj.pc = switch_va;
    g_ci.stopped = g_cj.stopped = false;
    run_pair(24);
    assert_equiv("test_urp_xpage_phaseB");
    CHECK((g_cj.d[0] % 5U) == 0 && g_cj.d[0] >= 5U, "URP table B unpatched xpage chain and ran PA 0x7000 (+5)");
}

/* 14b. Same-URP cross-page PTE remap + PFLUSHA invalidates direct user xpage chain */
static void test_pflusha_same_urp_xpage_remap(void) {
    setup_pair(0x1000, 0x00010000);
    w32(g_ram_i, 0x20000, 0x21000 | 3); w32(g_ram_i, 0x21000, 0x22000 | 3);
    for (uint32_t p = 0; p < 32; p++) {
        w32(g_ram_i, 0x22000 + p * 4, (p << 12) | 1);
    }
    w32(g_ram_i, 0x22000 + 5 * 4, 0x00006000U | 1U);

    /* User caller at 0x4FF8 (page 4) cross-page BRA.W -> 0x5000 (page 5) */
    w16(g_ram_i, 0x4FF8, 0x6000); w16(g_ram_i, 0x4FFA, 0x0006);
    /* PA 0x6000: ADDQ.L #1, D0; BRA.W 0x4FF8 */
    w16(g_ram_i, 0x6000, 0x5280);
    w16(g_ram_i, 0x6002, 0x6000); w16(g_ram_i, 0x6004, (uint16_t)(int16_t)(0x4FF8 - 0x5004));
    /* PA 0x7000: ADDQ.L #7, D0; BRA.W 0x4FF8 */
    w16(g_ram_i, 0x7000, 0x5E80);
    w16(g_ram_i, 0x7002, 0x6000); w16(g_ram_i, 0x7004, (uint16_t)(int16_t)(0x4FF8 - 0x5004));

    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x203C); ew32(&a, 0x00020000U);
    ew16(&a, 0x4E7B); ew16(&a, 0x0806); /* MOVEC D0, URP */
    ew16(&a, 0x4E7B); ew16(&a, 0x0807); /* MOVEC D0, SRP */
    ew16(&a, 0x203C); ew32(&a, 0x00008000U);
    ew16(&a, 0x4E7B); ew16(&a, 0x0003); /* MOVEC D0, TC */
    ew16(&a, 0xF518);                   /* PFLUSHA */
    ew16(&a, 0x7000);                   /* D0 = 0 */
    ew16(&a, 0x4267);
    ew16(&a, 0x2F3C); ew32(&a, 0x00004FF8U);
    ew16(&a, 0x3F3C); ew16(&a, 0x0000U);
    ew16(&a, 0x4E73);

    uint32_t remap_va = 0x1100;
    a.p = remap_va;
    /* Keep exact same URP (0x20000), only execute PFLUSHA and drop back to user mode */
    ew16(&a, 0xF518);                   /* PFLUSHA */
    ew16(&a, 0x7000);                   /* D0 = 0 */
    ew16(&a, 0x4267);
    ew16(&a, 0x2F3C); ew32(&a, 0x00004FF8U);
    ew16(&a, 0x3F3C); ew16(&a, 0x0000U);
    ew16(&a, 0x4E73);
    sync_ram();

    g_ci.usp = g_cj.usp = 0x00018000U;
    run_pair(24);
    assert_equiv("test_pflusha_same_urp_phase1");
    CHECK(g_cj.d[0] > 0 && g_cj.d[0] <= 10, "Same-URP phase 1 ran PA 0x6000 (+1)");

    /* Remap VA 0x5000 -> PA 0x7000 inside the exact same URP page table */
    w32(g_ram_i, 0x22000 + 5 * 4, 0x00007000U | 1U);
    w32(g_ram_j, 0x22000 + 5 * 4, 0x00007000U | 1U);
    g_ci.sr = g_cj.sr = 0x2700;
    g_ci.pc = g_cj.pc = remap_va;
    g_ci.stopped = g_cj.stopped = false;
    run_pair(24);
    assert_equiv("test_pflusha_same_urp_phase2");
    CHECK((g_cj.d[0] % 7U) == 0 && g_cj.d[0] >= 7U, "Same-URP PFLUSHA unpatched xpage chain and ran PA 0x7000 (+7)");
}

/* Helper encoders for F-line instructions */
static void ef_imm_f(asm_t *a, int fdst, int fop, float v) {
    uint32_t b; memcpy(&b, &v, 4);
    ew16(a, 0xF23C); ew16(a, (uint16_t)(0x4400U | ((fdst & 7) << 7) | (fop & 0x7F)));
    ew32(a, b);
}
static void ef_imm_d(asm_t *a, int fdst, int fop, double v) {
    uint64_t b; memcpy(&b, &v, 8);
    ew16(a, 0xF23C); ew16(a, (uint16_t)(0x5400U | ((fdst & 7) << 7) | (fop & 0x7F)));
    ew32(a, (uint32_t)(b >> 32)); ew32(a, (uint32_t)b);
}
static void ef_rr(asm_t *a, int fsrc, int fdst, int fop) {
    ew16(a, 0xF200); ew16(a, (uint16_t)(((fsrc & 7) << 10) | ((fdst & 7) << 7) | (fop & 0x7F)));
}
static void ef_imm_l(asm_t *a, int fdst, int fop, int32_t v) {
    ew16(a, 0xF23C); ew16(a, (uint16_t)(0x4000U | ((fdst & 7) << 7) | (fop & 0x7F)));
    ew32(a, (uint32_t)v);
}

/* 15. Native x87 80-bit FPU differential equivalence suite */
static void test_x87_fpu_equiv(void) {
    /* Part A: exact FMOVE L/W/B/S/D/X in & out, FABS, FNEG, basic arithmetic */
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    ew16(&a, 0x41F9); ew32(&a, 0x00005000U); /* LEA $5000, A0 */
    ew16(&a, 0x70FB);                         /* MOVEQ #-5, D0 */
    /* FMOVE.B D0, FP0 */
    ew16(&a, 0xF200); ew16(&a, 0x5800);
    /* FMOVE.W #1234, FP1 */
    ew16(&a, 0xF23C); ew16(&a, 0x5080); ew16(&a, 1234);
    /* FMOVE.L #-42, FP2 */
    ef_imm_l(&a, 2, 0x00, -42);
    /* FMOVE.S #3.5f, FP3 */
    ef_imm_f(&a, 3, 0x00, 3.5f);
    /* FMOVE.D #-12.25, FP4 */
    ef_imm_d(&a, 4, 0x00, -12.25);
    /* FMOVE.X #1.5 (exp=0x3FFF, mant=0xC000000000000000), FP5 */
    ew16(&a, 0xF23C); ew16(&a, 0x4A80);
    ew32(&a, 0x3FFF0000U); ew32(&a, 0xC0000000U); ew32(&a, 0x00000000U);
    /* Arithmetic: exact powers of 2 / small integers */
    ef_rr(&a, 3, 5, 0x22); /* FADD FP3, FP5 -> 5.0 */
    ef_rr(&a, 0, 5, 0x28); /* FSUB FP0, FP5 -> 10.0 */
    ef_rr(&a, 4, 5, 0x23); /* FMUL FP4, FP5 -> -122.5 */
    ef_rr(&a, 5, 6, 0x18); /* FABS FP5, FP6 -> 122.5 */
    ef_rr(&a, 6, 7, 0x1A); /* FNEG FP6, FP7 -> -122.5 */
    ef_imm_d(&a, 0, 0x00, 16.0);
    ef_rr(&a, 0, 0, 0x04); /* FSQRT FP0 -> 4.0 */
    ef_imm_d(&a, 1, 0x00, 2.0);
    ef_rr(&a, 1, 0, 0x20); /* FDIV FP1, FP0 -> 2.0 */
    /* Store FP5..FP7 out to mem and Dn */
    ew16(&a, 0xF210); ew16(&a, 0x6280); /* FMOVE.L FP5, (A0) -> -122 (round to even) */
    ew16(&a, 0xF210); ew16(&a, 0x6700); /* FMOVE.S FP6, (A0) */
    ew16(&a, 0xF201); ew16(&a, 0x6300); /* FMOVE.L FP6, D1 */
    ew16(&a, 0x43F9); ew32(&a, 0x00005010U);
    ew16(&a, 0xF211); ew16(&a, 0x7780); /* FMOVE.D FP7, (A1) */
    ew16(&a, 0x43F9); ew32(&a, 0x00005020U);
    ew16(&a, 0xF211); ew16(&a, 0x6B80); /* FMOVE.X FP7, (A1) */
    /* Read back from (A1) into FP2 via FMOVE.X and (5010) into FP3 via FMOVE.D */
    ew16(&a, 0xF211); ew16(&a, 0x4900); /* FMOVE.X (A1), FP2 */
    ew16(&a, 0x43F9); ew32(&a, 0x00005010U);
    ew16(&a, 0xF211); ew16(&a, 0x5580); /* FMOVE.D (A1), FP3 */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);
    sync_ram();

    run_pair(200);
    assert_equiv_fp("test_x87_fpu_exact_moves_arith", true);

    /* Part B: Inexact FDIV/FSQRT (<= 2 ULP in double, exact FPSR CC) */
    setup_pair(0x1000, 0x00010000);
    a.p = 0x1000;
    ef_imm_d(&a, 0, 0x00, 2.0);
    ef_rr(&a, 0, 0, 0x04);       /* FP0 = sqrt(2) */
    ef_imm_d(&a, 1, 0x00, 1.0);
    ef_imm_d(&a, 2, 0x00, 7.0);
    ef_rr(&a, 2, 1, 0x20);       /* FP1 = 1/7 */
    ef_rr(&a, 1, 0, 0x23);       /* FP0 = sqrt(2)/7 */
    ef_imm_d(&a, 3, 0x00, 3.141592653589793);
    ef_rr(&a, 3, 0, 0x22);       /* FP0 += pi */
    ef_rr(&a, 1, 3, 0x28);       /* FP3 -= 1/7 */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);
    sync_ram();

    run_pair(100);
    assert_equiv_fp("test_x87_fpu_inexact_arith", false);

    /* Part C: Specials (+0.0, -0.0, +Inf, -Inf, NaN) + FTST + FCMP */
    double specials[] = {
        0.0,
        mk_d_bits(0x8000000000000000ULL), /* -0.0 */
        mk_d_bits(0x7FF0000000000000ULL), /* +Inf */
        mk_d_bits(0xFFF0000000000000ULL), /* -Inf */
        mk_d_bits(0x7FF8000000000000ULL), /* qNaN */
        -3.5, 2.25
    };
    const size_t nspec = sizeof(specials) / sizeof(specials[0]);
    for (size_t i = 0; i < nspec; i++) {
        setup_pair(0x1000, 0x00010000);
        a.p = 0x1000;
        ef_imm_d(&a, 0, 0x00, specials[i]);
        ef_rr(&a, 0, 0, 0x3A); /* FTST FP0 */
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
        sync_ram();
        run_pair(20);
        assert_equiv_fp("test_x87_fpu_ftst_special", true);
    }
    /* sqrt(-1) -> NaN, 1/0 -> +Inf, -1/0 -> -Inf, 0/0 -> NaN */
    setup_pair(0x1000, 0x00010000);
    a.p = 0x1000;
    ef_imm_d(&a, 0, 0x00, -1.0);
    ef_rr(&a, 0, 1, 0x04); /* FP1 = sqrt(-1) = NaN */
    ef_imm_d(&a, 2, 0x00, 1.0);
    ef_imm_d(&a, 3, 0x00, 0.0);
    ef_rr(&a, 3, 2, 0x20); /* FP2 = 1/0 = +Inf */
    ef_imm_d(&a, 4, 0x00, -1.0);
    ef_rr(&a, 3, 4, 0x20); /* FP4 = -1/0 = -Inf */
    ef_imm_d(&a, 5, 0x00, 0.0);
    ef_rr(&a, 3, 5, 0x20); /* FP5 = 0/0 = NaN */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);
    sync_ram();
    run_pair(40);
    assert_equiv_fp("test_x87_fpu_special_results", true);

    /* Part D: FBcc.W and FBcc.L across all 16 conditions for LT, EQ, GT, UN(NaN) */
    double lhs[4] = { 1.0, 2.0, 3.0, mk_d_bits(0x7FF8000000000000ULL) };
    double rhs[4] = { 2.0, 2.0, 2.0, 1.0 };
    for (int t = 0; t < 4; t++) {
        for (int cond = 0; cond < 16; cond++) {
            setup_pair(0x1000, 0x00010000);
            a.p = 0x1000;
            ef_imm_d(&a, 0, 0x00, lhs[t]);
            ef_imm_d(&a, 1, 0x00, rhs[t]);
            ef_rr(&a, 1, 0, 0x38); /* FCMP FP1, FP0 */
            ew16(&a, 0x7000);      /* D0 = 0 */
            ew16(&a, (uint16_t)(0xF280U | cond)); ew16(&a, 6); /* FBcc.W +6 (skip MOVEQ+STOP) */
            ew16(&a, 0x4E72); ew16(&a, 0x2700);
            ew16(&a, 0x7001);      /* D0 = 1 (taken W) */
            /* Also test FBcc.L */
            ew16(&a, (uint16_t)(0xF2C0U | cond)); ew32(&a, 8); /* FBcc.L +8 (skip STOP) */
            ew16(&a, 0x4E72); ew16(&a, 0x2700);
            ew16(&a, 0x7002);      /* D0 = 2 (taken L) */
            ew16(&a, 0x4E72); ew16(&a, 0x2700);
            sync_ram();
            run_pair(50);
            assert_equiv_fp("test_x87_fpu_fcmp_fbcc", true);
        }
    }
}

/* 16. Chained multi-block FPU benchmark (200k iterations) */
static void test_chained_fpu_benchmark(void) {
    setup_pair(0x1000, 0x00010000);
    asm_t a = { g_ram_i, 0x1000 };
    uint32_t b_hi = 0x1200, b_next = 0x1240;
    ew16(&a, 0x2E3C); ew32(&a, 200000U); /* D7 = 200,000 iters */
    ef_imm_d(&a, 0, 0x00, 1.0);          /* FP0 = acc */
    ef_imm_d(&a, 1, 0x00, 1.0001);       /* FP1 = mul */
    ef_imm_d(&a, 2, 0x00, 0.25);         /* FP2 = add */
    ef_imm_d(&a, 3, 0x00, 100.0);        /* FP3 = limit */
    ef_imm_d(&a, 4, 0x00, 2.0);          /* FP4 = div */
    uint32_t loop = a.p;
    ef_rr(&a, 1, 0, 0x23);               /* FMUL FP1, FP0 */
    ef_rr(&a, 2, 0, 0x22);               /* FADD FP2, FP0 */
    ef_rr(&a, 3, 0, 0x38);               /* FCMP FP3, FP0 */
    ew16(&a, 0xF282); ew16(&a, (uint16_t)(int16_t)(b_hi - a.p));   /* FBOGT.W b_hi */
    ew16(&a, 0x6000); ew16(&a, (uint16_t)(int16_t)(b_next - a.p)); /* BRA.W b_next */

    a.p = b_hi;
    ef_rr(&a, 4, 0, 0x20);               /* FDIV FP4, FP0 */
    ef_rr(&a, 0, 0, 0x04);               /* FSQRT FP0 */
    ew16(&a, 0x6000); ew16(&a, (uint16_t)(int16_t)(b_next - a.p)); /* BRA.W b_next */

    a.p = b_next;
    ef_rr(&a, 2, 0, 0x28);               /* FSUB FP2, FP0 (keep bounded) */
    ef_rr(&a, 2, 0, 0x22);               /* FADD FP2, FP0 */
    ew16(&a, 0x5387);                    /* SUBQ.L #1, D7 */
    ew16(&a, 0x6600); ew16(&a, (uint16_t)(int16_t)(loop - a.p));   /* BNE.W loop */
    ew16(&a, 0x4E72); ew16(&a, 0x2700);
    sync_ram();

    double t0 = mono_sec();
    m68060_run(&g_ci, 5000000ULL);
    double ti = mono_sec() - t0;

    double t1 = mono_sec();
    m68060_run(&g_cj, 5000000ULL);
    double tj = mono_sec() - t1;

    assert_equiv_fp("test_chained_fpu_benchmark", false);
    m68k_jit_stats_t js;
    m68060_jit_get_stats(&g_cj, &js);
    double speedup = (tj > 1e-6) ? (ti / tj) : 999.0;
    printf("[68060-JIT FPU Bench] 200k iters (%llu insns): interp=%.4fs jit=%.4fs speedup=%.2fx chains=%llu fpu_insns=%llu\n",
           (unsigned long long)g_cj.insns, ti, tj, speedup,
           (unsigned long long)js.chains_patched, (unsigned long long)js.fpu_insns);
#if defined(__x86_64__) || defined(_M_X64)
    CHECK(js.chains_patched > 0, "Chained FPU benchmark patched block chains");
    CHECK(js.fpu_insns > 0, "Chained FPU benchmark executed native x87 FPU ops");
    CHECK(speedup >= 3.0, "Chained FPU JIT speedup >= 3.0x on x86_64");
#endif
}

/* 17. Wave 3 JIT opcodes: MULU.L/MULS.L, MOVEM.W/L, Scc, BTST/BCHG/BCLR/BSET, ROL.L/ROR.L, static JSR */
static void test_wave3_jit_opcodes(void) {
    /* A. MULU.L / MULS.L (32-bit, 64-bit, overflow, 0x100000000, dh==dq, negative, X preserved) */
    uint32_t mul_cases[][2] = {
        { 0x00000000U, 0x12345678U },
        { 0x00010000U, 0x00010000U }, /* 0x1_0000_0000: low=0, high=1 -> Z=0, V=1 (32-bit) */
        { 0xFFFFFFFFU, 0x00000002U },
        { 0x80000000U, 0x00000002U },
        { 0x80000000U, 0x80000000U },
        { 0xFFFFFFFEU, 0x00000003U }, /* -2 * 3 = -6 */
        { 0xFFFFFFFFU, 0xFFFFFFFFU },
        { 0x7FFFFFFFU, 0x00000001U },
        { 0x00000005U, 0xFFFFFFFBU }  /* 5 * -5 = -25 */
    };
    const size_t nmul = sizeof(mul_cases) / sizeof(mul_cases[0]);
    for (size_t i = 0; i < nmul; i++) {
        for (int variant = 0; variant < 6; variant++) {
            setup_pair(0x1000, 0x00010000);
            g_ci.sr = g_cj.sr = (uint16_t)(M68K_SR_S | M68K_SR_X | (i & 1 ? M68K_SR_C : 0));
            g_ci.d[0] = g_cj.d[0] = mul_cases[i][0];
            g_ci.d[1] = g_cj.d[1] = mul_cases[i][1];
            g_ci.d[2] = g_cj.d[2] = 0xDEADBEEFU;
            asm_t a = { g_ram_i, 0x1000 };
            /* variant: 0=mulu.l 32, 1=mulu.l 64 d2:d0, 2=mulu.l 64 d0:d0,
             *          3=muls.l 32, 4=muls.l 64 d2:d0, 5=muls.l 64 d0:d0 */
            uint16_t ext = 0;
            if (variant == 0) ext = 0x0000U;
            else if (variant == 1) ext = 0x0402U;
            else if (variant == 2) ext = 0x0400U;
            else if (variant == 3) ext = 0x0800U;
            else if (variant == 4) ext = 0x0C02U;
            else ext = 0x0C00U;
            ew16(&a, 0x4C01U); ew16(&a, ext); /* MUL{U,S}.L D1, [Dh:]D0 */
            ew16(&a, 0x4E72U); ew16(&a, 0x2700U);
            sync_ram();
            run_pair(20);
            assert_equiv("test_wave3_mul_l");
        }
    }

    /* B. MOVEM.L and MOVEM.W: -(SP), (SP)+, (d16,A6), sign-extend .W, SP in mask, page-crossing */
    setup_pair(0x1000, 0x00010000);
    for (int r = 0; r < 8; r++) {
        g_ci.d[r] = g_cj.d[r] = 0x11000000U + (uint32_t)r * 0x00110001U;
        if (r < 7) g_ci.a[r] = g_cj.a[r] = 0x22000000U + (uint32_t)r * 0x00001001U;
    }
    g_ci.a[6] = g_cj.a[6] = 0x00012000U;
    asm_t am = { g_ram_i, 0x1000 };
    ew16(&am, 0x48E7U); ew16(&am, 0x3F3EU); /* MOVEM.L D2-D7/A2-A6, -(SP) */
    ew16(&am, 0x48E7U); ew16(&am, 0x0001U); /* MOVEM.L A7, -(SP) (initial SP in mask!) */
    ew16(&am, 0x4CDFU); ew16(&am, 0x0004U); /* MOVEM.L (SP)+, A2 (just pop one word) */
    ew16(&am, 0x4CDFU); ew16(&am, 0x7CFCU); /* MOVEM.L (SP)+, D2-D7/A2-A6 */
    ew16(&am, 0x263CU); ew32(&am, 0x0000F001U); /* MOVE.L #$0000F001, D3 */
    ew16(&am, 0x4DF9U); ew32(&am, 0x00012000U); /* LEA 0x12000, A6 (was restored by MOVEM pop) */
    ew16(&am, 0x48AEU); ew16(&am, 0x000CU); ew16(&am, 0x0010U); /* MOVEM.W D2-D3, 16(A6) */
    ew16(&am, 0x4CAEU); ew16(&am, 0x0030U); ew16(&am, 0x0010U); /* MOVEM.W 16(A6), D4-D5 (sign-ext!) */
    ew16(&am, 0x48E7U); ew16(&am, 0x0000U); /* MOVEM.L #0, -(SP) (no-op) */
    /* Page-crossing MOVEM.L at 0x2FF8 -> must bail out cleanly with identical regs/mem */
    ew16(&am, 0x41F9U); ew32(&am, 0x00002FF8U); /* LEA 0x2FF8, A0 */
    ew16(&am, 0x48D0U); ew16(&am, 0x000FU); /* MOVEM.L D0-D3, (A0) crosses 0x3000 */
    ew16(&am, 0x4CD0U); ew16(&am, 0x00C0U); /* MOVEM.L (A0), D6-D7 crosses 0x3000 */
    ew16(&am, 0x4E72U); ew16(&am, 0x2700U);
    sync_ram();
    run_pair(80);
    assert_equiv("test_wave3_movem");
    CHECK(g_cj.d[5] == 0xFFFFF001U, "MOVEM.W sign-extends 0xF001 to 0xFFFFF001");

    /* B2. MOVEM.L (An)+ with An inside mask -> An gets old_An + tot */
    setup_pair(0x1000, 0x00010000);
    g_ci.a[2] = g_cj.a[2] = 0x00013000U;
    asm_t am2 = { g_ram_i, 0x1000 };
    ew16(&am2, 0x48D2U); ew16(&am2, 0x0403U); /* MOVEM.L D0-D1/A2, (A2) */
    ew16(&am2, 0x4CDAU); ew16(&am2, 0x0403U); /* MOVEM.L (A2)+, D0-D1/A2 */
    ew16(&am2, 0x4E72U); ew16(&am2, 0x2700U);
    sync_ram();
    run_pair(20);
    assert_equiv("test_wave3_movem_postinc_self");
    CHECK(g_cj.a[2] == 0x0001300CU, "MOVEM.L (A2)+ overwrites A2 with old A2 + 12");

    /* C. Scc across all 16 condition codes & all 16 CCR combinations on Dn and (A0) */
    for (int cc = 0; cc < 16; cc++) {
        for (int flags = 0; flags < 16; flags++) {
            setup_pair(0x1000, 0x00010000);
            g_ci.sr = g_cj.sr = (uint16_t)(M68K_SR_S | M68K_SR_X | flags);
            g_ci.d[0] = g_cj.d[0] = 0xAABBCC55U;
            g_ci.a[0] = g_cj.a[0] = 0x00014000U;
            g_ram_i[0x14000] = 0x33U;
            asm_t as = { g_ram_i, 0x1000 };
            ew16(&as, (uint16_t)(0x50C0U | ((uint16_t)cc << 8))); /* Scc D0 */
            ew16(&as, (uint16_t)(0x50D0U | ((uint16_t)cc << 8))); /* Scc (A0) */
            ew16(&as, 0x4E72U); ew16(&as, 0x2700U);
            sync_ram();
            run_pair(20);
            assert_equiv("test_wave3_scc");
        }
    }

    /* D. BTST/BCHG/BCLR/BSET (dynamic & static, Dn & (A0), verifying only Z changes) */
    setup_pair(0x1000, 0x00010000);
    g_ci.sr = g_cj.sr = (uint16_t)(M68K_SR_S | M68K_SR_X | M68K_SR_N | M68K_SR_V | M68K_SR_C);
    g_ci.d[0] = g_cj.d[0] = 0x000000A5U;
    g_ci.d[1] = g_cj.d[1] = 39U; /* wraps to 7 for mem, 7 for reg */
    g_ci.d[2] = g_cj.d[2] = 0x00000000U;
    g_ci.a[0] = g_cj.a[0] = 0x00014010U;
    g_ram_i[0x14010] = 0x42U;
    asm_t ab = { g_ram_i, 0x1000 };
    ew16(&ab, 0x0300U); /* BTST D1, D0 */
    ew16(&ab, 0x0340U); /* BCHG D1, D0 */
    ew16(&ab, 0x0380U); /* BCLR D1, D0 */
    ew16(&ab, 0x03C0U); /* BSET D1, D0 */
    ew16(&ab, 0x0800U); ew16(&ab, 0x0005U); /* BTST #5, D0 */
    ew16(&ab, 0x08C0U); ew16(&ab, 0x001FU); /* BSET #31, D0 */
    ew16(&ab, 0x0880U); ew16(&ab, 0x0002U); /* BCLR #2, D0 */
    ew16(&ab, 0x0310U); /* BTST D1, (A0) (wraps mod 8 -> bit 7 = 0) */
    ew16(&ab, 0x03D0U); /* BSET D1, (A0) */
    ew16(&ab, 0x0850U); ew16(&ab, 0x0009U); /* BCHG #9, (A0) (mod 8 -> bit 1) */
    ew16(&ab, 0x0890U); ew16(&ab, 0x0006U); /* BCLR #6, (A0) */
    ew16(&ab, 0x083CU); ew16(&ab, 0x0002U); ew16(&ab, 0x0004U); /* BTST #2, #4 */
    ew16(&ab, 0x40C6U); /* MOVE.W SR, D6 (capture SR before STOP overwrites it) */
    ew16(&ab, 0x4E72U); ew16(&ab, 0x2700U);
    sync_ram();
    run_pair(40);
    assert_equiv("test_wave3_bitops");
    CHECK((g_cj.d[6] & (M68K_SR_X | M68K_SR_N | M68K_SR_V | M68K_SR_C)) ==
          (M68K_SR_X | M68K_SR_N | M68K_SR_V | M68K_SR_C), "bitops preserve X/N/V/C");

    /* E. Immediate ROL.L / ROR.L + static JSR abs.L chaining */
    setup_pair(0x1000, 0x00010000);
    g_ci.sr = g_cj.sr = (uint16_t)(M68K_SR_S | M68K_SR_X | M68K_SR_V);
    g_ci.d[0] = g_cj.d[0] = 0x80000001U;
    g_ci.d[1] = g_cj.d[1] = 0x00000010U;
    asm_t ar = { g_ram_i, 0x1000 };
    ew16(&ar, 0xE398U); /* ROL.L #1, D0 */
    ew16(&ar, 0xE198U); /* ROL.L #8, D0 */
    ew16(&ar, 0xE298U); /* ROR.L #1, D0 */
    ew16(&ar, 0xE998U); /* ROL.L #4, D0 */
    ew16(&ar, 0x40C6U); /* MOVE.W SR, D6 (capture SR right after ROL/ROR before JSR's ADDQ clears X) */
    ew16(&ar, 0x4EB9U); ew32(&ar, 0x00001100U); /* JSR 0x1100 (abs.L chained) */
    ew16(&ar, 0x4EB9U); ew32(&ar, 0x00001100U); /* JSR 0x1100 (2nd call exercises patched chain) */
    ew16(&ar, 0x4E72U); ew16(&ar, 0x2700U);
    ar.p = 0x1100;
    ew16(&ar, 0x5281U); /* ADDQ.L #1, D1 */
    ew16(&ar, 0xE199U); /* ROL.L #8, D1 */
    ew16(&ar, 0x4E75U); /* RTS */
    sync_ram();
    run_pair(60);
    assert_equiv("test_wave3_rol_ror_jsr");
    CHECK((g_cj.d[6] & M68K_SR_X) != 0 && (g_cj.d[6] & M68K_SR_V) == 0, "ROL.L/ROR.L preserve X and clear V");
}

static uint32_t test_jit_hash(uint32_t va_pc, uint32_t pa_pc, uint8_t is_super) {
    uint32_t h = ((va_pc >> 1) * 2654435761U) ^
                 ((pa_pc >> 1) * 2246822519U) ^
                 (is_super ? 0x9E3779B9U : 0U);
    return (h ^ (h >> 13)) & 8191U;
}

/* 16. Full-ext EA (0170/0171), dynamic shifts, DIVU.L/DIVS.L, ADDX/SUBX Z rule, BFEXTU/BFEXTS, negative cache */
static void test_python_jit_enhancements(void) {
    /* A. Full-extension EA words (0170 disp32 & 0171 PLT memory-indirect) */
    setup_pair(0x1000, 0x00010000);
    g_ci.a[0] = g_cj.a[0] = 0x00002000U;
    g_ci.d[2] = g_cj.d[2] = 2U;
    w32(g_ram_i, 0x00003000U, 0x11223344U);
    w32(g_ram_i, 0x00003008U, 0x55667788U);
    w32(g_ram_i, 0x00003100U, 0x00003200U); /* indirect pointer for ([d32,A0],d32) */
    w32(g_ram_i, 0x00003210U, 0xCAFEBABEU);
    w32(g_ram_i, 0x00004000U, 0xDEAD0001U); /* (d32,PC) data */
    w32(g_ram_i, 0x00004010U, 0x00005000U); /* PLT indirect target for jmp ([d32,PC]) */
    {
        asm_t a = { g_ram_i, 0x1000 };
        /* MOVE.L (0x1000,A0), D0 -> 0170 */
        ew16(&a, 0x2030); ew16(&a, 0x0170); ew32(&a, 0x00001000U);
        /* MOVE.L (0x1000,A0,D2.L*4), D1 -> 0170 scaled index */
        ew16(&a, 0x2230); ew16(&a, 0x2D30); ew32(&a, 0x00001000U);
        /* MOVE.L (d32,PC), D3 -> pc0 is address of ext word */
        ew16(&a, 0x263B);
        uint32_t pc0 = a.p;
        ew16(&a, 0x0170); ew32(&a, 0x00004000U - pc0);
        /* JSR (d32,PC) to 0x1200 */
        ew16(&a, 0x4EBB);
        pc0 = a.p;
        ew16(&a, 0x0170); ew32(&a, 0x00001200U - pc0);
        /* MOVE.L ([0x1100,A0],0x10), D4 -> memory indirect */
        ew16(&a, 0x2830); ew16(&a, 0x0173); ew32(&a, 0x00001100U); ew32(&a, 0x00000010U);
        /* JMP ([d32,PC]) -> 0171 PLT memory indirect to 0x5000 */
        ew16(&a, 0x4EFB);
        pc0 = a.p;
        ew16(&a, 0x0171); ew32(&a, 0x00004010U - pc0);

        /* Subroutine at 0x1200 */
        a.p = 0x1200;
        ew16(&a, 0x5285); /* ADDQ.L #1, D5 */
        ew16(&a, 0x4E75); /* RTS */

        /* PLT target at 0x5000 */
        a.p = 0x5000;
        ew16(&a, 0x7E2A); /* MOVEQ #42, D7 */
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
    }
    sync_ram();
    run_pair(60);
    assert_equiv("test_py_fullext_ea");
    CHECK(g_cj.d[0] == 0x11223344U && g_cj.d[1] == 0x55667788U && g_cj.d[3] == 0xDEAD0001U &&
          g_cj.d[4] == 0xCAFEBABEU && g_cj.d[5] == 1U && g_cj.d[7] == 42U,
          "full-ext EA (0170/0171 PLT) values match");

    /* B. Dynamic register shifts LSL/LSR/ASR Dn,Dm (count=0, normal, >=bits bailout) */
    setup_pair(0x1000, 0x00010000);
    g_ci.sr = g_cj.sr = (uint16_t)(M68K_SR_S | M68K_SR_X | M68K_SR_C | M68K_SR_V);
    g_ci.d[0] = g_cj.d[0] = 0x80000055U;
    g_ci.d[1] = g_cj.d[1] = 0U;
    g_ci.d[2] = g_cj.d[2] = 3U;
    g_ci.d[3] = g_cj.d[3] = 35U;
    {
        asm_t a = { g_ram_i, 0x1000 };
        ew16(&a, 0xE3A8); /* LSL.L D1, D0 (count=0: X preserved=1, C=0, N=1) */
        ew16(&a, 0x40C4); /* MOVE.W SR, D4 */
        ew16(&a, 0xE5A8); /* LSL.L D2, D0 (count=3) */
        ew16(&a, 0xE4A8); /* LSR.L D2, D0 (count=3) */
        ew16(&a, 0xE4A0); /* ASR.L D2, D0 (count=3) */
        ew16(&a, 0xE7A8); /* LSL.L D3, D0 (count=35 >= 32 -> bailout) */
        ew16(&a, 0xE668); /* LSR.W D3, D0 (count=35 >= 16 -> bailout) */
        ew16(&a, 0xE460); /* ASR.W D2, D0 (count=3) */
        ew16(&a, 0xE728); /* LSL.B D3, D0 (count=35 >= 8 -> bailout) */
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
    }
    sync_ram();
    run_pair(60);
    assert_equiv("test_py_dyn_shifts");
    CHECK((g_cj.d[4] & (M68K_SR_X | M68K_SR_C | M68K_SR_N | M68K_SR_V)) == (M68K_SR_X | M68K_SR_N),
          "dyn shift count=0 preserves X, clears C/V, sets N");

    /* C. DIVU.L / DIVS.L (dr==dq, dr!=dq, INT32_MIN/-1 bailout, div-by-zero bailout) */
    setup_pair(0x1000, 0x00010000);
    g_ci.d[0] = g_cj.d[0] = 100U;
    g_ci.d[1] = g_cj.d[1] = 7U;
    g_ci.d[2] = g_cj.d[2] = 100U;
    g_ci.d[4] = g_cj.d[4] = (uint32_t)-100;
    g_ci.d[5] = g_cj.d[5] = 0x80000000U;
    g_ci.d[6] = g_cj.d[6] = 0xFFFFFFFFU;
    w32(g_ram_i, 5 * 4, 0x00001800U); /* vector 5: zero divide */
    {
        asm_t a = { g_ram_i, 0x1000 };
        ew16(&a, 0x4C41); ew16(&a, 0x0000); /* DIVU.L D1, D0 (dr==dq) */
        ew16(&a, 0x4C41); ew16(&a, 0x2003); /* DIVU.L D1, D3:D2 (q=14, r=2) */
        ew16(&a, 0x4C41); ew16(&a, 0x4807); /* DIVS.L D1, D7:D4 (q=-14, r=-2) */
        ew16(&a, 0x4C46); ew16(&a, 0x5805); /* DIVS.L D6, D5 (INT32_MIN / -1 -> bailout) */
        ew16(&a, 0x7200);                   /* MOVEQ #0, D1 */
        ew16(&a, 0x4C41); ew16(&a, 0x0000); /* DIVU.L D1, D0 (div by zero -> vector 5) */
        a.p = 0x1800;
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
    }
    sync_ram();
    run_pair(60);
    assert_equiv("test_py_divl");
    CHECK(g_cj.d[0] == 14U && g_cj.d[2] == 14U && g_cj.d[3] == 2U &&
          g_cj.d[4] == (uint32_t)-14 && g_cj.d[7] == (uint32_t)-2,
          "DIVU.L/DIVS.L quotients and remainders match");

    /* D. ADDX / SUBX Dn,Dn Z-flag preservation rule across .B/.W/.L */
    setup_pair(0x1000, 0x00010000);
    g_ci.sr = g_cj.sr = (uint16_t)(M68K_SR_S | M68K_SR_X); /* X=1, Z=0 */
    g_ci.d[0] = g_cj.d[0] = 0xFFFFFFFFU;
    g_ci.d[1] = g_cj.d[1] = 0x00000000U;
    {
        asm_t a = { g_ram_i, 0x1000 };
        /* old_Z=0, res=0 -> Z MUST stay 0! */
        ew16(&a, 0xD181); /* ADDX.L D1, D0 (0xFFFFFFFF + 0 + 1 = 0, C=X=1) */
        ew16(&a, 0x40C2); /* MOVE.W SR, D2 */
        /* Set Z=1, X=1, then res=0 -> Z MUST stay 1! */
        ew16(&a, 0x4283); /* CLR.L D3 -> Z=1, X stays 1 */
        ew16(&a, 0x9781); /* SUBX.L D1, D3? wait D3 - 0 - 1 = -1; use D3=1, X=1 -> 0 */
        ew16(&a, 0x7601); /* MOVEQ #1, D3 -> Z=0; instead use SUBX.B with D3=0, D1=0, X=0 */
        ew16(&a, 0x44FC); ew16(&a, 0x0014); /* MOVE #0x14, CCR (X=1, Z=1) */
        ew16(&a, 0x78FF); /* MOVEQ #-1, D4 (sets N=1, Z=0) */
        ew16(&a, 0x44FC); ew16(&a, 0x0014); /* MOVE #0x14, CCR (X=1, Z=1) */
        ew16(&a, 0xD901); /* ADDX.B D1, D4 (0xFF + 0 + 1 = 0x00, old_Z=1 -> Z=1!) */
        ew16(&a, 0x40C5); /* MOVE.W SR, D5 */
        ew16(&a, 0x44FC); ew16(&a, 0x0004); /* MOVE #0x04, CCR (X=0, Z=1) */
        ew16(&a, 0x7C00); /* MOVEQ #0, D6 */
        ew16(&a, 0x9D41); /* SUBX.W D1, D6 (0 - 0 - 0 = 0, old_Z=1 -> Z=1!) */
        ew16(&a, 0x40C7); /* MOVE.W SR, D7 */
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
    }
    sync_ram();
    run_pair(60);
    assert_equiv("test_py_addx_subx");
    CHECK((g_cj.d[2] & M68K_SR_Z) == 0 && (g_cj.d[2] & (M68K_SR_X | M68K_SR_C)) == (M68K_SR_X | M68K_SR_C),
          "ADDX.L old_Z=0 res=0 keeps Z=0 and sets X=C=1");
    CHECK((g_cj.d[5] & M68K_SR_Z) != 0 && (g_cj.d[5] & (M68K_SR_X | M68K_SR_C)) == (M68K_SR_X | M68K_SR_C),
          "ADDX.B old_Z=1 res=0 keeps Z=1 and sets X=C=1");
    CHECK((g_cj.d[7] & M68K_SR_Z) != 0 && (g_cj.d[7] & M68K_SR_C) == 0,
          "SUBX.W old_Z=1 res=0 keeps Z=1 and clears C");

    /* E. BFEXTU / BFEXTS on Dn (trailing low bits must not corrupt Z, left-aligned N, dst==reg) */
    setup_pair(0x1000, 0x00010000);
    g_ci.sr = g_cj.sr = (uint16_t)(M68K_SR_S | M68K_SR_X);
    g_ci.d[0] = g_cj.d[0] = 0x0000FFFFU; /* bits [4..11] == 0x00, trailing bits non-zero! */
    g_ci.d[3] = g_cj.d[3] = 0x08000001U; /* bits [4..11] == 0x80 (MSB=1) */
    {
        asm_t a = { g_ram_i, 0x1000 };
        ew16(&a, 0xE9C0); ew16(&a, (1 << 12) | (4 << 6) | 8); /* BFEXTU D0{4:8}, D1 -> 0, Z=1, N=0 */
        ew16(&a, 0x40C2); /* MOVE.W SR, D2 */
        ew16(&a, 0xE9C3); ew16(&a, (4 << 12) | (4 << 6) | 8); /* BFEXTU D3{4:8}, D4 -> 0x80, N=1, Z=0 */
        ew16(&a, 0x40C5); /* MOVE.W SR, D5 */
        ew16(&a, 0xEBC3); ew16(&a, (3 << 12) | (4 << 6) | 8); /* BFEXTS D3{4:8}, D3 -> 0xFFFFFF80, N=1, Z=0 */
        ew16(&a, 0x40C6); /* MOVE.W SR, D6 */
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
    }
    sync_ram();
    run_pair(60);
    assert_equiv("test_py_bfext");
    CHECK(g_cj.d[1] == 0U && (g_cj.d[2] & (M68K_SR_Z | M68K_SR_N | M68K_SR_X)) == (M68K_SR_Z | M68K_SR_X),
          "BFEXTU zero field with non-zero trailing bits sets Z=1 N=0 and preserves X");
    CHECK(g_cj.d[4] == 0x80U && (g_cj.d[5] & (M68K_SR_N | M68K_SR_Z)) == M68K_SR_N,
          "BFEXTU sets N=1 from MSB of extracted field");
    CHECK(g_cj.d[3] == 0xFFFFFF80U && (g_cj.d[6] & (M68K_SR_N | M68K_SR_Z)) == M68K_SR_N,
          "BFEXTS dst==reg sign-extends and sets N=1 Z=0");

    /* F. Negative cache: uncompilable PC in same set does NOT evict live sibling slot */
    setup_pair(0x1000, 0x00010000);
    {
        uint32_t target_set = test_jit_hash(0x1000, 0x1000, 1);
        uint32_t pcs[5] = { 0x1000, 0, 0, 0, 0 };
        int found = 1;
        for (uint32_t cand = 0x1020; cand < 0x80000 && found < 5; cand += 4) {
            if (test_jit_hash(cand, cand, 1) == target_set) {
                pcs[found++] = cand;
            }
        }
        CHECK(found == 5, "found 5 colliding PCs in same JIT set");
        for (int i = 0; i < 4; i++) {
            asm_t a = { g_ram_i, pcs[i] };
            ew16(&a, 0x5280); /* ADDQ.L #1, D0 */
            ew16(&a, 0x4E75); /* RTS */
        }
        /* Uncompilable opcode at pcs[4]: CHK.W D0, D1 (0x4380) falls back to interp */
        {
            asm_t a = { g_ram_i, pcs[4] };
            ew16(&a, 0x4380);
            ew16(&a, 0x4E75);
        }
        sync_ram();
        m68060_jit_set_enabled(&g_cj, true);
        /* Fill all 4 ways of target_set */
        for (int i = 0; i < 4; i++) {
            for (int r = 0; r < 24; r++) {
                g_cj.pc = pcs[i];
                g_cj.a[7] = 0x0000FFE0U;
                w32(g_ram_j, 0x0000FFE0U, 0x00000800U);
                m68060_run(&g_cj, 2);
            }
        }
        m68k_jit_stats_t s0, s1;
        m68060_jit_get_stats(&g_cj, &s0);
        /* Hit the uncompilable PC repeatedly (1 insn so trailing RTS isn't compiled) */
        g_cj.d[0] = 1; g_cj.d[1] = 10;
        for (int r = 0; r < 24; r++) {
            g_cj.pc = pcs[4];
            g_cj.a[7] = 0x0000FFE0U;
            w32(g_ram_j, 0x0000FFE0U, 0x00000800U);
            m68060_run(&g_cj, 1);
        }
        /* Re-run the 4 valid blocks — none should have been evicted or recompiled! */
        for (int i = 0; i < 4; i++) {
            g_cj.pc = pcs[i];
            g_cj.a[7] = 0x0000FFE0U;
            w32(g_ram_j, 0x0000FFE0U, 0x00000800U);
            m68060_run(&g_cj, 2);
        }
        m68060_jit_get_stats(&g_cj, &s1);
        if (s1.blocks_compiled != s0.blocks_compiled || s1.jit_hits < s0.jit_hits + 4) {
            fprintf(stderr, "NEG-CACHE DEBUG: compiled %llu->%llu hits %llu->%llu\n",
                    (unsigned long long)s0.blocks_compiled, (unsigned long long)s1.blocks_compiled,
                    (unsigned long long)s0.jit_hits, (unsigned long long)s1.jit_hits);
        }
        CHECK(s1.blocks_compiled == s0.blocks_compiled && s1.jit_hits >= s0.jit_hits + 4,
              "negative cache prevents uncompilable PC from evicting live sibling slots");
    }
}

/* 18. Stage 4C opcodes: DIVU.W/DIVS.W, CMPM, mem shifts, bitfields, FMOVECR, FScc, dead-CCR bailout, IBTC bench */
static void test_stage4c_opcodes_and_ibtc(void) {
    /* A. DIVU.W / DIVS.W (normal, negative, overflow preserving Dn & X, div-by-zero bailout, (A0)+) */
    setup_pair(0x1000, 0x00010000);
    g_ci.sr = g_cj.sr = (uint16_t)(M68K_SR_S | M68K_SR_X);
    g_ci.d[0] = g_cj.d[0] = 100U;
    g_ci.d[1] = g_cj.d[1] = (uint32_t)-100;
    g_ci.d[2] = g_cj.d[2] = 0x00200000U; /* DIVU.W by 2 overflows! */
    g_ci.d[3] = g_cj.d[3] = 0x80000000U; /* DIVS.W by -1 overflows! */
    g_ci.d[4] = g_cj.d[4] = 0x00010000U; /* DIVS.W by 1 overflows (>32767)! */
    g_ci.d[5] = g_cj.d[5] = 42U;
    g_ci.a[0] = g_cj.a[0] = 0x00014000U;
    w16(g_ram_i, 0x14000, 7U);
    w16(g_ram_i, 0x14002, 0U); /* div by zero */
    w32(g_ram_i, 5 * 4, 0x00001800U);
    {
        asm_t a = { g_ram_i, 0x1000 };
        ew16(&a, 0x80D8);                   /* DIVU.W (A0)+, D0 -> q=14, r=2, A0+=2 */
        ew16(&a, 0x83FC); ew16(&a, 7U);     /* DIVS.W #7, D1 -> q=-14, r=-2 */
        ew16(&a, 0x84FC); ew16(&a, 2U);     /* DIVU.W #2, D2 -> V=1, D2 unchanged! */
        ew16(&a, 0x40C6);                   /* MOVE.W SR, D6 */
        ew16(&a, 0x87FC); ew16(&a, 0xFFFF); /* DIVS.W #-1, D3 -> V=1, D3 unchanged! */
        ew16(&a, 0x89FC); ew16(&a, 1U);     /* DIVS.W #1, D4 -> V=1, D4 unchanged! */
        ew16(&a, 0x40C7);                   /* MOVE.W SR, D7 */
        ew16(&a, 0x8AD8);                   /* DIVU.W (A0)+, D5 -> div by zero vector 5, A0 unchanged! */
        a.p = 0x1800;
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
    }
    sync_ram();
    run_pair(60);
    assert_equiv("test_4c_divw");
    CHECK(g_cj.d[0] == ((2U << 16) | 14U) && g_cj.d[1] == ((((uint32_t)(uint16_t)-2) << 16) | (uint16_t)-14),
          "DIVU.W/DIVS.W pack rem:quot accurately");
    CHECK(g_cj.d[2] == 0x00200000U && (g_cj.d[6] & (M68K_SR_V | M68K_SR_X | M68K_SR_N | M68K_SR_Z | M68K_SR_C)) == (M68K_SR_V | M68K_SR_X),
          "DIVU.W overflow preserves Dn/X and sets V=1");
    CHECK(g_cj.d[3] == 0x80000000U && g_cj.d[4] == 0x00010000U && (g_cj.d[7] & (M68K_SR_V | M68K_SR_X)) == (M68K_SR_V | M68K_SR_X),
          "DIVS.W overflow preserves Dn/X and sets V=1");

    /* B. CMPM (.B/.W/.L, reg==rhi, A7 byte step=2) */
    setup_pair(0x1000, 0x00010000);
    g_ci.a[0] = g_cj.a[0] = 0x00014100U;
    g_ci.a[1] = g_cj.a[1] = 0x00014110U;
    g_ci.a[2] = g_cj.a[2] = 0x00014120U;
    w32(g_ram_i, 0x14100, 0x12345678U);
    w32(g_ram_i, 0x14110, 0x12345679U);
    w32(g_ram_i, 0x14120, 0x00000011U);
    w32(g_ram_i, 0x14124, 0x00000011U);
    w32(g_ram_i, 0x10000, 0xAA00BB00U);
    {
        asm_t a = { g_ram_i, 0x1000 };
        ew16(&a, 0xB308); /* CMPM.B (A0)+, (A1)+ */
        ew16(&a, 0x40C0); /* MOVE.W SR, D0 */
        ew16(&a, 0xB348); /* CMPM.W (A0)+, (A1)+ */
        ew16(&a, 0x40C1); /* MOVE.W SR, D1 */
        ew16(&a, 0xB58A); /* CMPM.L (A2)+, (A2)+ (reg==rhi!) */
        ew16(&a, 0x40C2); /* MOVE.W SR, D2 */
        ew16(&a, 0xBF0F); /* CMPM.B (A7)+, (A7)+ (A7 byte step=2!) */
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
    }
    sync_ram();
    run_pair(40);
    assert_equiv("test_4c_cmpm");
    CHECK(g_cj.a[7] == 0x00010004U && (g_cj.d[2] & M68K_SR_Z) != 0, "CMPM reg==rhi and A7 byte step=2 match");

    /* C. Memory word shifts/rotates (ASL/ASR/LSL/LSR/ROL/ROR (A0)) */
    setup_pair(0x1000, 0x00010000);
    g_ci.sr = g_cj.sr = (uint16_t)(M68K_SR_S | M68K_SR_X);
    g_ci.a[0] = g_cj.a[0] = 0x00014200U;
    w16(g_ram_i, 0x14200, 0xC001U);
    {
        asm_t a = { g_ram_i, 0x1000 };
        ew16(&a, 0xE1D0); /* ASL.W (A0) -> 0x8002, C=X=1, V=0 */
        ew16(&a, 0x40C0);
        ew16(&a, 0xE1D0); /* ASL.W (A0) -> 0x0004, C=X=1, V=1! */
        ew16(&a, 0x40C1);
        ew16(&a, 0xE2D0); /* LSR.W (A0) */
        ew16(&a, 0xE3D0); /* LSL.W (A0) */
        ew16(&a, 0xE0D0); /* ASR.W (A0) */
        ew16(&a, 0xE7D0); /* ROL.W (A0) */
        ew16(&a, 0x40C2);
        ew16(&a, 0xE6D0); /* ROR.W (A0) */
        ew16(&a, 0x40C3);
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
    }
    sync_ram();
    run_pair(60);
    assert_equiv("test_4c_mem_shifts");
    CHECK((g_cj.d[1] & M68K_SR_V) != 0 && (g_cj.d[1] & M68K_SR_X) != 0, "ASL.W mem sets V=1 and X=1");

    /* D. Bitfields on Dn: BFTST/BFCHG/BFCLR/BFSET/BFINS */
    setup_pair(0x1000, 0x00010000);
    g_ci.sr = g_cj.sr = (uint16_t)(M68K_SR_S | M68K_SR_X);
    g_ci.d[0] = g_cj.d[0] = 0x12345678U;
    g_ci.d[1] = g_cj.d[1] = 0x000000ABU;
    {
        asm_t a = { g_ram_i, 0x1000 };
        ew16(&a, 0xE8C0); ew16(&a, (8 << 6) | 8);            /* BFTST D0{8:8} (0x34) */
        ew16(&a, 0x40C2);
        ew16(&a, 0xEAC0); ew16(&a, (4 << 6) | 8);            /* BFCHG D0{4:8} */
        ew16(&a, 0x40C3);
        ew16(&a, 0xECC0); ew16(&a, (16 << 6) | 8);           /* BFCLR D0{16:8} */
        ew16(&a, 0xEEC0); ew16(&a, (24 << 6) | 4);           /* BFSET D0{24:4} */
        ew16(&a, 0xEFC0); ew16(&a, (1 << 12) | (0 << 6) | 8);/* BFINS D1, D0{0:8} (0xAB -> N=1) */
        ew16(&a, 0x40C4);
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
    }
    sync_ram();
    run_pair(60);
    assert_equiv("test_4c_bitfields");
    CHECK((g_cj.d[0] >> 24) == 0xABU && (g_cj.d[4] & (M68K_SR_N | M68K_SR_X)) == (M68K_SR_N | M68K_SR_X),
          "BFINS inserts field and sets N=1 preserving X");

    /* E. FMOVECR & FScc (Dn and mem) */
    setup_pair(0x1000, 0x00010000);
    g_ci.a[0] = g_cj.a[0] = 0x00014300U;
    g_ci.d[0] = g_cj.d[0] = 0xAABBCC00U;
    g_ci.d[1] = g_cj.d[1] = 0x11223344U;
    {
        asm_t a = { g_ram_i, 0x1000 };
        ew16(&a, 0xF200); ew16(&a, 0x5C00); /* FMOVECR #0x00 (PI), FP0 */
        ew16(&a, 0xF240); ew16(&a, 0x0002); /* FSOGT D0 -> 0xFF */
        ew16(&a, 0xF200); ew16(&a, 0x5C8F); /* FMOVECR #0x0F (0.0), FP1 */
        ew16(&a, 0xF250); ew16(&a, 0x0001); /* FSEQ (A0) -> 0xFF */
        ew16(&a, 0xF200); ew16(&a, 0x5D32); /* FMOVECR #0x32 (1.0), FP2 */
        ew16(&a, 0xF241); ew16(&a, 0x0008); /* FSUN D1 -> 0x00 */
        ew16(&a, 0xF200); ew16(&a, 0x5DB4); /* FMOVECR #0x34 (100.0), FP3 */
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
    }
    sync_ram();
    run_pair(60);
    assert_equiv_fp("test_4c_fmovecr_fscc", true);
    CHECK((g_cj.d[0] & 0xFFU) == 0xFFU && g_ram_j[0x14300] == 0xFFU && (g_cj.d[1] & 0xFFU) == 0x00U,
          "FScc sets Dn and memory bytes matching FPSR CC");

    /* F. Dead-CCR-before-bailout exactness: ADD.L D1,D0 before faulting MOVE.L (A0),D2 MUST preserve SR! */
    setup_pair(0x1000, 0x00010000);
    w32(g_ram_i, 0x20000, 0x21000 | 3);
    w32(g_ram_i, 0x21000, 0x22000 | 3);
    for (uint32_t p = 0; p < 32; p++) w32(g_ram_i, 0x22000 + p * 4, (p << 12) | 1);
    /* Explicitly unmap page $5000 -> access fault! */
    w32(g_ram_i, 0x22000 + 5 * 4, 0U);
    w32(g_ram_i, 0x0008, 0x00003000U);
    {
        asm_t fh = { g_ram_i, 0x3000 };
        ew16(&fh, 0x40C5);                   /* MOVE.W SR, D5 */
        ew16(&fh, 0x4E72); ew16(&fh, 0x2700);
        asm_t a = { g_ram_i, 0x1000 };
        ew16(&a, 0x203C); ew32(&a, 0x00020000U);
        ew16(&a, 0x4E7B); ew16(&a, 0x0806);
        ew16(&a, 0x4E7B); ew16(&a, 0x0807);
        ew16(&a, 0x203C); ew32(&a, 0x00008000U);
        ew16(&a, 0x4E7B); ew16(&a, 0x0003);
        ew16(&a, 0x7000);                    /* MOVEQ #0, D0 */
        ew16(&a, 0x223C); ew32(&a, 0xFFFFFFFFU);
        ew16(&a, 0x41F8); ew16(&a, 0x5000);  /* LEA $5000, A0 */
        ew16(&a, 0xD081);                    /* ADD.L D1, D0 -> N=1 (MUST survive bailout!) */
        ew16(&a, 0x2410);                    /* MOVE.L (A0), D2 -> FAULT! (would overwrite CCR if it succeeded) */
        ew16(&a, 0x7001);                    /* MOVEQ #1, D0 */
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
    }
    sync_ram();
    run_pair(100);
    assert_equiv("test_4c_dead_ccr_bailout");
    CHECK((g_cj.d[5] & M68K_SR_N) != 0 && g_cj.d[0] == 0xFFFFFFFFU,
          "Dead-CCR barrier preserves pre-fault N=1 and D0 across bailout");

    /* G. IBTC indirect call/return benchmark: 200k calls via JSR (A0) + RTS */
    setup_pair(0x1000, 0x00010000);
    {
        asm_t a = { g_ram_i, 0x1000 };
        uint32_t callee = 0x1200;
        ew16(&a, 0x41F9); ew32(&a, callee);  /* LEA callee, A0 */
        ew16(&a, 0x2E3C); ew32(&a, 200000U); /* D7 = 200,000 */
        ew16(&a, 0x7000);                    /* D0 = 0 */
        uint32_t loop = a.p;
        ew16(&a, 0x4E90);                    /* JSR (A0) */
        ew16(&a, 0x5387);                    /* SUBQ.L #1, D7 */
        ew16(&a, 0x6600); ew16(&a, (uint16_t)(int16_t)(loop - a.p)); /* BNE.W loop */
        ew16(&a, 0x4E72); ew16(&a, 0x2700);
        a.p = callee;
        ew16(&a, 0x5280);                    /* ADDQ.L #1, D0 */
        ew16(&a, 0x4E75);                    /* RTS */
    }
    sync_ram();
    double t0 = mono_sec();
    m68060_run(&g_ci, 5000000ULL);
    double ti = mono_sec() - t0;
    double t1 = mono_sec();
    m68060_run(&g_cj, 5000000ULL);
    double tj = mono_sec() - t1;
    assert_equiv("test_4c_ibtc_call_bench");
    m68k_jit_stats_t js;
    m68060_jit_get_stats(&g_cj, &js);
    double sp = (tj > 1e-6) ? (ti / tj) : 999.0;
    printf("[68060-JIT IBTC Bench] 200k calls (%llu insns): interp=%.4fs jit=%.4fs speedup=%.2fx hits=%llu\n",
           (unsigned long long)g_cj.insns, ti, tj, sp, (unsigned long long)js.jit_hits);
    CHECK(g_cj.d[0] == 200000U, "IBTC call/return loop computed D0 == 200000");
}

static void test_cmpa_an_am(void) {
    static const struct { uint32_t a0, a1; } cases[] = {
        { 0xDEADBEEFU, 0xCAFEBABEU },
        { 0xCAFEBABEU, 0xCAFEBABEU },
        { 0x00008000U, 0xFFFF8000U },
        { 0x7FFFFFFFU, 0x80000000U },
        { 0x00000000U, 0x0000FFFFU },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        setup_pair(0x1000, 0x00010000);
        g_ci.a[0] = g_cj.a[0] = cases[i].a0;
        g_ci.a[1] = g_cj.a[1] = cases[i].a1;
        {
            asm_t a = { g_ram_i, 0x1000 };
            ew16(&a, 0xB3C8); /* CMPA.L A0, A1 (opm=7, mode=1) */
            ew16(&a, 0x40C0); /* MOVE.W SR, D0 */
            ew16(&a, 0xB2C8); /* CMPA.W A0, A1 (opm=3, mode=1) */
            ew16(&a, 0x40C1); /* MOVE.W SR, D1 */
            ew16(&a, 0x4E72); ew16(&a, 0x2700);
        }
        sync_ram();
        m68k_jit_stats_t b, af;
        m68060_jit_get_stats(&g_cj, &b);
        run_pair(40);
        m68060_jit_get_stats(&g_cj, &af);
        assert_equiv("test_cmpa_an_am");
        CHECK(g_cj.a[0] == cases[i].a0 && g_cj.a[1] == cases[i].a1,
              "CMPA.L/W An,Am preserves both address registers without dereferencing");
        CHECK(af.jit_hits > b.jit_hits,
              "CMPA.L/W An,Am executed through JIT");
    }
}

int main(void) {
    test_alu_ccr();
    test_moves_eas();
    test_shifts_mul();
    test_bcc_dbcc();
    test_fib_calls();
    test_exact_budget();
    test_smc_invalidation();
    test_cross_page();
    test_mmu_cow_fault();
    test_trace_and_irq_yield();
    test_rotated_superblock();
    test_mmu_va_remap_without_flush();
    test_direct_chaining_and_smc();
    test_pflusha_same_urp_xpage_remap();
    test_x87_fpu_equiv();
    test_wave3_jit_opcodes();
    test_python_jit_enhancements();
    test_stage4c_opcodes_and_ibtc();
    test_cmpa_an_am();
    test_benchmark();
    test_chained_fpu_benchmark();
    m68060_jit_destroy(&g_cj);
    printf("[68060-JIT Test] %d checks, %d failed\n", g_tests, g_fails);
    return g_fails ? 1 : 0;
}
