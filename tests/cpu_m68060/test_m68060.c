#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <assert.h>
#include "m68060.h"
#include "pv_hmem.h"
#include "../../host_ukernel/include/mem_map.h"
#include "../../host_ukernel/include/gpu_hw.h"

#define RAM_SZ (4U * 1024U * 1024U)
static uint8_t g_ram[RAM_SZ];
static int g_tests = 0, g_fails = 0;

#define CHECK(cond, msg) do { \
    g_tests++; \
    if (!(cond)) { fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); g_fails++; } \
} while (0)

static uint8_t *host_p2h(void *ctx, uint32_t pa, uint32_t sz, bool *ro) {
    (void)ctx;
    if (pa < RAM_SZ && (uint64_t)pa + sz <= RAM_SZ) {
        if (ro) *ro = false;
        return g_ram + pa;
    }
    return NULL;
}

static void w16(uint32_t a, uint16_t v) { g_ram[a] = (uint8_t)(v >> 8); g_ram[a+1] = (uint8_t)v; }
static void w32(uint32_t a, uint32_t v) {
    g_ram[a] = (uint8_t)(v >> 24); g_ram[a+1] = (uint8_t)(v >> 16);
    g_ram[a+2] = (uint8_t)(v >> 8); g_ram[a+3] = (uint8_t)v;
}

static m68060_cpu_t g_cpu;
static void setup(uint32_t pc) {
    memset(g_ram, 0, sizeof(g_ram));
    w32(0x0000, 0x00010000); /* SSP */
    w32(0x0004, pc);         /* PC */
    m68k_host_ops_t ops = {0};
    ops.phys_to_host = host_p2h;
    m68060_init(&g_cpu, &ops);
}

static void test_integer_isa(void) {
    /* Verify PCR=MC68060, MOVEQ, ADD.L, MULU.L 64-bit, DIVU.L, BSR/RTS, EXTB.L, BFEXTU, CAS, DBcc, TRAP #0 */
    setup(0x1000);
    uint32_t p = 0x1000;
    w16(p, 0x4E7A); p += 2; w16(p, 0x0808); p += 2; /* MOVEC PCR, D0 */
    w16(p, 0x722A); p += 2;                         /* MOVEQ #42, D1 */
    w16(p, 0x74FB); p += 2;                         /* MOVEQ #-5, D2 */
    w16(p, 0xD282); p += 2;                         /* ADD.L D2, D1 -> 37 */
    /* MULU.L #0x10000000, D4:D3 (with D3=0x20 -> D4=2, D3=0) */
    w16(p, 0x7620); p += 2;                         /* MOVEQ #0x20, D3 */
    w16(p, 0x4C3C); p += 2; w16(p, 0x3404); p += 2; w32(p, 0x10000000); p += 4;
    /* BFEXTU D0{4:8}, D5 -> PCR bits 27..20 = 0x43 */
    w16(p, 0xE9C0); p += 2; w16(p, 0x5108); p += 2;
    /* Loop sum 1..10 via DBRA into D6 */
    w16(p, 0x7C00); p += 2;                         /* MOVEQ #0, D6 */
    w16(p, 0x7E09); p += 2;                         /* MOVEQ #9, D7 (10 iters) */
    uint32_t loop = p;
    w16(p, 0xDC87); p += 2;                         /* ADD.L D7, D6 */
    w16(p, 0x51CF); p += 2; w16(p, (uint16_t)(int16_t)(loop - p)); p += 2; /* DBRA D7, loop */
    /* EXTB.L D2 with upper bytes set & sentinel A4 to guard against LEA hijack */
    w16(p, 0x243C); p += 2; w32(p, 0x123456FBU); p += 4; /* MOVE.L #0x123456FB, D2 */
    w16(p, 0x287C); p += 2; w32(p, 0xDEADBEEFU); p += 4; /* MOVEA.L #0xDEADBEEF, A4 */
    w16(p, 0x49C2); p += 2;                              /* EXTB.L D2 */
    /* CAS.L D1, D5, ($2000) -> opcode 0x0EF9 (0x0CF9 is CAS.W!) */
    w32(0x2000, 37);
    w16(p, 0x0EF9); p += 2; w16(p, 0x0141); p += 2; w32(p, 0x2000); p += 4;
    /* BSET #3, D7 (0x08C7 0x0003) -> guards against CAS hijacking BSET #imm */
    w16(p, 0x7E00); p += 2;                              /* MOVEQ #0, D7 */
    w16(p, 0x08C7); p += 2; w16(p, 0x0003); p += 2;      /* BSET #3, D7 */
    /* STOP */
    w16(p, 0x4E72); p += 2; w16(p, 0x2700); p += 2;

    m68060_run(&g_cpu, 500);
    CHECK(g_cpu.d[0] == M68060_PCR_DEFAULT, "MOVEC PCR returns MC68060 ID");
    CHECK(g_cpu.d[1] == 37, "ADD.L 42 + (-5) == 37");
    CHECK(g_cpu.d[2] == 0xFFFFFFFBU, "EXTB.L preserves -5 and clears upper garbage");
    CHECK(g_cpu.a[4] == 0xDEADBEEFU, "EXTB.L does not clobber A4");
    CHECK(g_cpu.d[3] == 0 && g_cpu.d[4] == 2, "64-bit MULU.L produces D4:D3 = 2:0");
    CHECK(g_cpu.d[5] == 0x43, "BFEXTU extracts PCR byte 0x43");
    CHECK(g_cpu.d[6] == 45, "DBRA sum 9..0 == 45");
    CHECK(g_cpu.d[7] == 8, "BSET #3, D7 sets bit 3 (not hijacked by CAS)");
    uint32_t m = ((uint32_t)g_ram[0x2000]<<24)|((uint32_t)g_ram[0x2001]<<16)|((uint32_t)g_ram[0x2002]<<8)|g_ram[0x2003];
    CHECK(m == 0x43, "CAS.L swapped memory atomically to 0x43");
}

static void test_fpu_soft80(void) {
    fp80_t a = fp80_from_int32(3);
    fp80_t b = fp80_from_int32(4);
    fp80_t h = fp80_sqrt(fp80_add(fp80_mul(a, a), fp80_mul(b, b)));
    CHECK(fp80_to_int32(h, 0) == 5, "FPU soft80 sqrt(3^2 + 4^2) == 5");

    fp80_t pi = fp80_const(0x00);
    fp80_t s = fp80_sin(fp80_div(pi, fp80_from_int32(2)));
    fp80_t c = fp80_cos(fp80_from_int32(0));
    uint64_t s64 = fp80_to_f64(s), c64 = fp80_to_f64(c);
    double sd, cd;
    memcpy(&sd, &s64, 8); memcpy(&cd, &c64, 8);
    if (fabs(sd - 1.0) >= 1e-10) fprintf(stderr, "  DEBUG sin(pi/2)=%.15f\n", sd);
    CHECK(fabs(sd - 1.0) < 1e-10, "060FPSP FSIN(pi/2) ~= 1.0");
    CHECK(fabs(cd - 1.0) < 1e-10, "060FPSP FCOS(0) ~= 1.0");

    fp80_t e2 = fp80_exp(fp80_from_int32(2));
    uint64_t e2_64 = fp80_to_f64(e2); double e2d; memcpy(&e2d, &e2_64, 8);
    fp80_t l = fp80_log(e2);
    uint64_t l64 = fp80_to_f64(l);
    double ld; memcpy(&ld, &l64, 8);
    if (fabs(ld - 2.0) >= 1e-9) fprintf(stderr, "  DEBUG exp(2)=%.15f log(exp(2))=%.15f\n", e2d, ld);
    CHECK(fabs(ld - 2.0) < 1e-9, "060FPSP FLOGN(FETOX(2)) ~= 2.0");

    fp80_t at = fp80_atan(fp80_from_int32(1));
    uint64_t at64 = fp80_to_f64(at);
    double atd; memcpy(&atd, &at64, 8);
    if (fabs(atd - (3.14159265358979323846 / 4.0)) >= 1e-6) fprintf(stderr, "  DEBUG atan(1)=%.15f\n", atd);
    CHECK(fabs(atd - (3.14159265358979323846 / 4.0)) < 1e-6, "060FPSP FATAN(1) ~= pi/4");
}

static void test_mmu_and_cow_fault(void) {
    setup(0x1000);
    /* Vector 2 (Access Fault) -> handler at $1800 */
    w32(0x0008, 0x1800);
    /* Build minimal 3-level 68060 4KB page tables at $20000 (Root), $21000 (Ptr), $22000 (Page) */
    uint32_t rt = 0x20000, pt = 0x21000, pg = 0x22000;
    /* Map VA $00000000..$0000FFFF (ri=0, pi=0, pgi=0..15) */
    w32(rt + 0, pt | 0x02U);
    w32(pt + 0, pg | 0x02U);
    for (uint32_t i = 0; i < 16; i++) {
        uint32_t pte = (i * 0x1000U) | 0x01U; /* Resident, U/S RW */
        if (i == 5) pte |= (1U << 2);         /* VA $5000: Write-Protected (COW!) */
        if (i == 6) pte |= (1U << 7);         /* VA $6000: Supervisor-only */
        w32(pg + i * 4, pte);
    }
    /* Map SSP stack at $10000 (pgi=16) */
    w32(pg + 16 * 4, 0x10000 | 0x01U);

    g_cpu.srp = rt;
    g_cpu.urp = rt;
    g_cpu.tc  = 0x8000U; /* Enable 4KB paged MMU */
    m68060_atc_flush_all(&g_cpu);

    /* Read from $5000 succeeds */
    w32(0x5000, 0xCAFEBABEU);
    CHECK(m68k_read32(&g_cpu, 0x5000) == 0xCAFEBABEU, "MMU read from COW page succeeds");

    /* Write to $5000 raises Format $4 Access Fault with FSLW_WP! */
    g_cpu.faulted = false;
    g_cpu.fault_pc = 0x1000;
    m68k_write32(&g_cpu, 0x5000, 0x12345678U);
    CHECK(g_cpu.faulted, "MMU write to WP page triggers Format $4 access fault");
    CHECK(g_cpu.bus_error_addr == 0x5000, "Access fault records exact FA=$5000");
    CHECK((g_cpu.bus_error_fslw & FSLW_WP) != 0, "Access fault sets FSLW_WP for COW");
    CHECK(g_cpu.pc == 0x1800, "Access fault vectors to VBR+8 handler");
    /* Verify stack frame format word = 0x4008 (next instruction inside handler) */
    g_cpu.faulted = false;
    uint16_t fvo = m68k_read16(&g_cpu, g_cpu.a[7] + 6);
    CHECK(fvo == 0x4008U, "MC68060 exception stack frame is Format $4 (0x4008)");

    /* Regression: Format $4 Access Fault immediately followed by Level-6 IRQ
     * must NOT leave stale faulted=true that drops IRQ frame pushes and jumps to 0x0. */
    w32(0x0008, 0x1800U); /* Vector 2 (Access Fault) -> NOP */
    w16(0x1800, 0x4E71U);
    w32(0x0078, 0x1900U); /* Vector 30 (Level-6 Autovector IRQ) -> NOP; RTE */
    w16(0x1900, 0x4E71U);
    w16(0x1902, 0x4E73U);
    w16(0x1000, 0x2080U); /* MOVE.L D0, (A0) */
    g_cpu.isp = 0x00010000U;
    g_cpu.a[7] = 0x00010000U;
    g_cpu.usp = 0x0000F000U;
    m68060_set_sr(&g_cpu, 0x0000U); /* user mode, IPL=0 */
    g_cpu.pc = 0x1000U;
    g_cpu.a[0] = 0x5000U; /* write-protected COW page */
    g_cpu.d[0] = 0x11223344U;
    g_cpu.faulted = false;
    g_cpu.pending_irq = 0;

    m68060_step(&g_cpu);
    CHECK(g_cpu.pc == 0x1800U && g_cpu.sr == M68K_SR_S && g_cpu.a[7] == 0xFFF0U && !g_cpu.faulted,
          "COW access fault vectors cleanly to 0x1800 with faulted cleared");

    m68060_set_irq(&g_cpu, 6);
    m68060_step(&g_cpu);
    CHECK(g_cpu.pc == 0x1902U && g_cpu.a[7] == 0xFFE8U,
          "Level-6 IRQ right after access fault dispatches to 0x1900 (not 0x00000000)");
    CHECK(m68k_read16(&g_cpu, 0xFFE8U) == M68K_SR_S &&
          m68k_read32(&g_cpu, 0xFFEAU) == 0x1800U &&
          m68k_read16(&g_cpu, 0xFFEEU) == 0x0078U,
          "Level-6 IRQ frame pushed intact onto ISP after access fault");

    m68060_step(&g_cpu); /* RTE */
    CHECK(g_cpu.pc == 0x1800U && g_cpu.a[7] == 0xFFF0U && g_cpu.sr == M68K_SR_S,
          "RTE from Level-6 IRQ resumes fault handler at 0x1800");
}

static void test_trap_posix_abi(void) {
    setup(0x1000);
    w32(0x0080, 0x2000); /* TRAP #0 vector (32*4 = 0x80) */
    uint32_t p = 0x1000;
    w16(p, 0x7027); p += 2; /* MOVEQ #39 (getpid), D0 */
    w16(p, 0x4E40); p += 2; /* TRAP #0 */
    w16(p, 0x4E72); p += 2; w16(p, 0x2700); p += 2; /* STOP */

    uint32_t h = 0x2000;
    w16(h, 0x707B); h += 2; /* MOVEQ #123, D0 */
    w16(h, 0x4E73); h += 2; /* RTE */

    m68060_run(&g_cpu, 50);
    CHECK(g_cpu.d[0] == 123, "TRAP #0 dispatches and returns via RTE");
}

static void test_fmovem_and_split_atc(void) {
    /* 1. FMOVEM.X FP2-FP3, -24(A6) (mode=5, reg=6) and restore */
    setup(0x1000);
    g_cpu.a[6] = 0x3000;
    g_cpu.fp[2] = fp80_from_int32(12345);
    g_cpu.fp[3] = fp80_from_int32(-6789);
    uint32_t p = 0x1000;
    w16(p, 0xF22E); p += 2; w16(p, 0xF030); p += 2; w16(p, (uint16_t)(int16_t)-24); p += 2;
    m68060_run(&g_cpu, 1);
    g_cpu.fp[2] = fp80_from_int32(0);
    g_cpu.fp[3] = fp80_from_int32(0);
    w16(p, 0xF22E); p += 2; w16(p, 0xD030); p += 2; w16(p, (uint16_t)(int16_t)-24); p += 2;
    w16(p, 0x4E72); p += 2; w16(p, 0x2700); p += 2;
    m68060_run(&g_cpu, 20);
    CHECK(fp80_to_int32(g_cpu.fp[2], 0) == 12345 && fp80_to_int32(g_cpu.fp[3], 0) == -6789,
          "FMOVEM.X with d16(An) saves and restores FP2/FP3");

    /* 1b. FMOVEM.X FP2-FP3, -(SP) / (SP)+ matching GCC ABI (0xF227 0xE00C / 0xF21F 0xD030) */
    setup(0x1000);
    g_cpu.a[7] = 0x4000;
    g_cpu.fp[2] = fp80_from_int32(11111);
    g_cpu.fp[3] = fp80_from_int32(-22222);
    p = 0x1000;
    w16(p, 0xF227); p += 2; w16(p, 0xE00C); p += 2;
    m68060_run(&g_cpu, 1);
    g_cpu.fp[2] = fp80_from_int32(0);
    g_cpu.fp[3] = fp80_from_int32(0);
    w16(p, 0xF21F); p += 2; w16(p, 0xD030); p += 2;
    w16(p, 0x4E72); p += 2; w16(p, 0x2700); p += 2;
    m68060_run(&g_cpu, 20);
    CHECK(g_cpu.a[7] == 0x4000 && fp80_to_int32(g_cpu.fp[2], 0) == 11111 && fp80_to_int32(g_cpu.fp[3], 0) == -22222,
          "FMOVEM.X -(SP)/(SP)+ preserves FP2/FP3 order");

    /* 2. Split User/Supervisor ATC isolation at identical VA ($04000000) */
    setup(0x1000);
    uint32_t srt = 0x20000, spt = 0x21000, spg = 0x22000;
    uint32_t urt = 0x24000, upt = 0x25000, upg = 0x26000;
    /* VA $04000000 -> ri=2, pi=0, pgi=0 */
    w32(srt + 2 * 4, spt | 0x02U);
    w32(spt + 0, spg | 0x02U);
    w32(spg + 0, 0x30000 | 0x01U); /* supervisor maps VA $04000000 -> PA $30000 */
    w32(urt + 2 * 4, upt | 0x02U);
    w32(upt + 0, upg | 0x02U);
    w32(upg + 0, 0x34000 | 0x01U); /* user maps VA $04000000 -> PA $34000 */
    w32(0x30000, 0x51515151U);
    w32(0x34000, 0xA2A2A2A2U);
    g_cpu.srp = srt;
    g_cpu.urp = urt;
    g_cpu.tc = 0x8000U;
    m68060_atc_flush_all(&g_cpu);

    uint32_t pa_s = 0, pa_u = 0; uint8_t *hp = NULL; bool mm = false;
    bool ok_s = m68060_translate(&g_cpu, 0x04000000U, false, false, true, &pa_s, &hp, &mm);
    bool ok_u = m68060_translate(&g_cpu, 0x04000000U, false, false, false, &pa_u, &hp, &mm);
    /* Re-translate from ATC to verify neither bank overwrote the other */
    bool ok_s2 = m68060_translate(&g_cpu, 0x04000000U, false, false, true, &pa_s, &hp, &mm);
    bool ok_u2 = m68060_translate(&g_cpu, 0x04000000U, false, false, false, &pa_u, &hp, &mm);
    CHECK(ok_s && ok_u && ok_s2 && ok_u2 && pa_s == 0x30000U && pa_u == 0x34000U,
          "Split User/Supervisor ATC isolates identical VA across URP/SRP");

    /* 3. FSGLMUL, FSCALE, and multi-reg FMOVEM.L %fpcr/%fpsr, -(SP)/(SP)+ */
    setup(0x1000);
    g_cpu.a[7] = 0x4000;
    g_cpu.fp[0] = fp80_from_int32(7);
    g_cpu.fp[1] = fp80_from_int32(6);
    g_cpu.d[0] = 3;
    g_cpu.fpcr = 0x12340000U;
    g_cpu.fpsr = 0x05000000U;
    p = 0x1000;
    w16(p, 0xF200); p += 2; w16(p, 0x0427); p += 2; /* FSGLMUL.X FP1, FP0 -> 42 */
    w16(p, 0xF200); p += 2; w16(p, 0x4026); p += 2; /* FSCALE.L D0, FP0 -> 42*8 = 336 */
    w16(p, 0xF227); p += 2; w16(p, 0xB800); p += 2; /* FMOVEM.L FPCR/FPSR, -(SP) */
    m68060_run(&g_cpu, 3);
    uint32_t saved_fpcr = g_cpu.fpcr, saved_fpsr = g_cpu.fpsr;
    g_cpu.fpcr = 0; g_cpu.fpsr = 0;
    w16(p, 0xF21F); p += 2; w16(p, 0x9800); p += 2; /* FMOVEM.L (SP)+, FPCR/FPSR */
    w16(p, 0x4E72); p += 2; w16(p, 0x2700); p += 2;
    m68060_run(&g_cpu, 10);
    CHECK(fp80_to_int32(g_cpu.fp[0], 0) == 336, "FSGLMUL + FSCALE yield 7*6*2^3 = 336");
    CHECK(g_cpu.a[7] == 0x4000 && g_cpu.fpcr == saved_fpcr && g_cpu.fpsr == saved_fpsr,
          "Multi-reg FMOVEM.L FPCR/FPSR -(SP)/(SP)+ round-trips cleanly");
}

/* ---------------- PV_HMEM (extended memory) + mm.c memory-map accounting ---------------- */
typedef struct { uint64_t total; uint64_t used; } fake_pool_t;
static fake_pool_t g_fpool;
static void *fp_chunk_alloc(void *ctx) {
    fake_pool_t *fp = (fake_pool_t *)ctx;
    if ((fp->used + 1U) * (uint64_t)PV_HMEM_CHUNK > fp->total) return NULL;
    void *c = malloc(PV_HMEM_CHUNK);
    if (c) { memset(c, 0xA5, PV_HMEM_CHUNK); fp->used++; } /* garbage: device must lazily zero */
    return c;
}
static void fp_chunk_free(void *ctx, void *c) { fake_pool_t *fp = (fake_pool_t *)ctx; free(c); fp->used--; }
static uint64_t fp_total(void *ctx) { return ((fake_pool_t *)ctx)->total; }
static uint64_t fp_free(void *ctx) { fake_pool_t *fp = (fake_pool_t *)ctx; return fp->total - fp->used * (uint64_t)PV_HMEM_CHUNK; }
static void *fp_meta_alloc(void *ctx, size_t n) { (void)ctx; return calloc(1, n); }
static void  fp_meta_free(void *ctx, void *p) { (void)ctx; free(p); }

static pv_hmem_t g_hm;
static uint8_t *hm_p2h(void *ctx, uint32_t pa, uint32_t sz, bool *ro) {
    (void)ctx;
    if (pv_hmem_in_window(pa)) { if (ro) *ro = false; return pv_hmem_translate(&g_hm, pa, sz); }
    return host_p2h(NULL, pa, sz, ro);
}
static uint32_t hm_mmio_read(void *ctx, uint32_t pa, int sz) {
    (void)ctx; (void)sz;
    return ((pa & 0xFFFFF000U) == PV_HMEM_BASE) ? pv_hmem_mmio_read(&g_hm, pa & 0xFFFU) : 0U;
}
static void hm_mmio_write(void *ctx, uint32_t pa, int sz, uint32_t v) {
    (void)ctx; (void)sz;
    if ((pa & 0xFFFFF000U) == PV_HMEM_BASE) pv_hmem_mmio_write(&g_hm, pa & 0xFFFU, v);
}
static uint32_t hreg(uint32_t off) { return pv_hmem_mmio_read(&g_hm, off); }
static void hset(uint32_t off, uint32_t v) { pv_hmem_mmio_write(&g_hm, off, v); }
static uint32_t hcmd(uint32_t cmd) { hset(PV_HMEM_CMD, cmd); return hreg(PV_HMEM_STATUS); }

static void test_pv_hmem_and_mm(void) {
    /* Guest + CPU wired through the PV_HMEM window like paravirt_bridge.c */
    memset(g_ram, 0, sizeof(g_ram));
    w32(0x0000, 0x00010000); w32(0x0004, 0x1000);
    m68k_host_ops_t ops = {0};
    ops.phys_to_host = hm_p2h;
    ops.mmio_read = hm_mmio_read;
    ops.mmio_write = hm_mmio_write;
    m68060_init(&g_cpu, &ops);

    g_fpool.total = 6ULL << 30; /* simulated 6 GiB extended pool, only touched chunks are malloc'd */
    g_fpool.used = 0;
    pv_hmem_backend_t be = { fp_chunk_alloc, fp_chunk_free, fp_total, fp_free, fp_meta_alloc, fp_meta_free, &g_fpool };
    pv_hmem_init(&g_hm, &be, &g_cpu, g_ram, RAM_SZ);

    /* 1. Info registers */
    CHECK(hreg(PV_HMEM_TOTAL_LO) == 0x80000000U && hreg(PV_HMEM_TOTAL_HI) == 1U, "HMEM TOTAL = 6 GiB (64-bit split)");
    CHECK(hreg(PV_HMEM_FREE_LO) == 0x80000000U && hreg(PV_HMEM_FREE_HI) == 1U, "HMEM FREE = 6 GiB initially");
    CHECK(hreg(PV_HMEM_WIN_BASE) == 0x80000000U && hreg(PV_HMEM_WIN_SIZE) == 0x7F000000U, "HMEM window $80000000 / 2032 MiB");
    CHECK(hreg(PV_HMEM_BANK_COUNT) == 4U && hreg(PV_HMEM_BANK_SEL) == 0U, "HMEM 6 GiB -> 4 banks, bank 0 selected");

    /* 2. Alloc / query / info */
    hset(PV_HMEM_LEN, 64U);
    CHECK(hcmd(PV_HMEM_CMD_ALLOC) == PV_HMEM_ST_OK && hreg(PV_HMEM_RESULT) == 1U, "HMEM ALLOC 64 MiB -> handle 1");
    uint64_t fr = ((uint64_t)hreg(PV_HMEM_FREE_HI) << 32) | hreg(PV_HMEM_FREE_LO);
    CHECK(fr == (6ULL << 30) - (64ULL << 20), "HMEM ALLOC commits 64 MiB against FREE");
    CHECK(g_fpool.used == 0, "HMEM ALLOC is lazy (no host chunk touched)");
    hset(PV_HMEM_HANDLE, 1U);
    CHECK(hcmd(PV_HMEM_CMD_QUERY_SIZE) == PV_HMEM_ST_OK && hreg(PV_HMEM_RESULT) == 64U, "HMEM QUERY_SIZE = 64 MiB");
    CHECK(hcmd(PV_HMEM_CMD_INFO) == PV_HMEM_ST_OK && hreg(PV_HMEM_RESULT) == 1U, "HMEM INFO reports 1 live handle");

    /* 3. Write / read round-trip through guest RAM, crossing a 2 MiB chunk boundary */
    for (uint32_t i = 0; i < 8192U; i++) g_ram[0x30000 + i] = (uint8_t)(i * 7U + 3U);
    hset(PV_HMEM_HANDLE, 1U);
    hset(PV_HMEM_OFF_LO, PV_HMEM_CHUNK - 4096U); hset(PV_HMEM_OFF_HI, 0);
    hset(PV_HMEM_LEN, 8192U); hset(PV_HMEM_BUF_PA, 0x30000U);
    CHECK(hcmd(PV_HMEM_CMD_WRITE) == PV_HMEM_ST_OK && g_fpool.used == 2U, "HMEM WRITE backs exactly the 2 touched chunks");
    memset(g_ram + 0x38000, 0xEE, 16384U);
    hset(PV_HMEM_OFF_LO, PV_HMEM_CHUNK - 8192U); hset(PV_HMEM_LEN, 16384U); hset(PV_HMEM_BUF_PA, 0x38000U);
    CHECK(hcmd(PV_HMEM_CMD_READ) == PV_HMEM_ST_OK, "HMEM READ ok");
    bool rt_ok = true;
    for (uint32_t i = 0; i < 4096U; i++) if (g_ram[0x38000 + i] != 0) rt_ok = false;           /* lazily zeroed */
    for (uint32_t i = 0; i < 8192U; i++) if (g_ram[0x39000 + i] != (uint8_t)(i * 7U + 3U)) rt_ok = false;
    for (uint32_t i = 0; i < 4096U; i++) if (g_ram[0x3B000 + i] != 0) rt_ok = false;
    CHECK(rt_ok, "HMEM WRITE/READ round-trip intact across chunk boundary, unwritten bytes read 0");
    hset(PV_HMEM_OFF_LO, 32U << 20); hset(PV_HMEM_LEN, 4096U); hset(PV_HMEM_BUF_PA, 0x38000U);
    memset(g_ram + 0x38000, 0xEE, 4096U);
    CHECK(hcmd(PV_HMEM_CMD_READ) == PV_HMEM_ST_OK && g_ram[0x38000] == 0 && g_ram[0x38FFF] == 0 && g_fpool.used == 2U,
          "HMEM READ of never-written chunk returns zeros without backing it");

    /* 4. ZERO: partial range memset, whole chunk released back to pool (commit kept) */
    hset(PV_HMEM_OFF_LO, 0); hset(PV_HMEM_LEN, PV_HMEM_CHUNK);
    CHECK(hcmd(PV_HMEM_CMD_ZERO) == PV_HMEM_ST_OK && g_fpool.used == 1U, "HMEM ZERO of whole chunk releases host memory");
    hset(PV_HMEM_OFF_LO, PV_HMEM_CHUNK); hset(PV_HMEM_LEN, 100U);
    CHECK(hcmd(PV_HMEM_CMD_ZERO) == PV_HMEM_ST_OK, "HMEM ZERO partial ok");
    hset(PV_HMEM_OFF_LO, PV_HMEM_CHUNK - 4096U); hset(PV_HMEM_LEN, 8192U); hset(PV_HMEM_BUF_PA, 0x38000U);
    hcmd(PV_HMEM_CMD_READ);
    bool z_ok = true;
    for (uint32_t i = 0; i < 4096U + 100U; i++) if (g_ram[0x38000 + i] != 0) z_ok = false;
    for (uint32_t i = 4196U; i < 8192U; i++) if (g_ram[0x38000 + i] != (uint8_t)(i * 7U + 3U)) z_ok = false;
    CHECK(z_ok, "HMEM ZERO clears exactly the requested range");
    fr = ((uint64_t)hreg(PV_HMEM_FREE_HI) << 32) | hreg(PV_HMEM_FREE_LO);
    CHECK(fr == (6ULL << 30) - (64ULL << 20), "HMEM FREE unchanged by backing/zeroing (commit accounting)");

    /* 5. Bounds / error rejection */
    hset(PV_HMEM_OFF_LO, 0); hset(PV_HMEM_LEN, 8192U); hset(PV_HMEM_BUF_PA, RAM_SZ - 4096U);
    CHECK(hcmd(PV_HMEM_CMD_READ) == PV_HMEM_ST_EBOUNDS, "HMEM READ rejects BUF_PA+LEN beyond guest RAM");
    CHECK(hcmd(PV_HMEM_CMD_WRITE) == PV_HMEM_ST_EBOUNDS, "HMEM WRITE rejects BUF_PA+LEN beyond guest RAM");
    hset(PV_HMEM_BUF_PA, 0xFFFFF000U);
    CHECK(hcmd(PV_HMEM_CMD_READ) == PV_HMEM_ST_EBOUNDS, "HMEM READ rejects 32-bit wrapping BUF_PA");
    hset(PV_HMEM_BUF_PA, 0x30000U); hset(PV_HMEM_OFF_LO, (64U << 20) - 4096U);
    CHECK(hcmd(PV_HMEM_CMD_READ) == PV_HMEM_ST_EBOUNDS, "HMEM READ rejects OFF+LEN beyond extent");
    hset(PV_HMEM_OFF_LO, 0); hset(PV_HMEM_OFF_HI, 1U);
    CHECK(hcmd(PV_HMEM_CMD_WRITE) == PV_HMEM_ST_EBOUNDS, "HMEM WRITE rejects 64-bit offset beyond extent");
    hset(PV_HMEM_OFF_HI, 0); hset(PV_HMEM_HANDLE, 7U);
    CHECK(hcmd(PV_HMEM_CMD_READ) == PV_HMEM_ST_EBADH, "HMEM READ rejects unknown handle");
    hset(PV_HMEM_LEN, 7U * 1024U);
    CHECK(hcmd(PV_HMEM_CMD_ALLOC) == PV_HMEM_ST_ENOMEM, "HMEM ALLOC 7 GiB rejected on 6 GiB pool");
    CHECK(hcmd(99U) == PV_HMEM_ST_EINVAL, "HMEM unknown command -> EINVAL");
    hset(PV_HMEM_BANK_SEL, 4U);
    CHECK(hreg(PV_HMEM_STATUS) == PV_HMEM_ST_EINVAL && hreg(PV_HMEM_BANK_SEL) == 0U, "HMEM BANK_SEL beyond BANK_COUNT rejected");

    /* 6. Bank switch: same window address holds distinct data in bank 0 and bank 1.
     *    Runs real 68060 code so the software ATC caching of window pages is exercised. */
    uint32_t p = 0x1000;
    w16(p, 0x23FC); p += 2; w32(p, 0xAAAA5555U); p += 4; w32(p, 0x80001000U); p += 4; /* MOVE.L #$AAAA5555,$80001000 */
    w16(p, 0x23FC); p += 2; w32(p, 1U); p += 4; w32(p, PV_HMEM_BASE + PV_HMEM_BANK_SEL); p += 4; /* bank 1 */
    w16(p, 0x2039); p += 2; w32(p, 0x80001000U); p += 4;                               /* MOVE.L $80001000,D0 (fresh bank) */
    w16(p, 0x23FC); p += 2; w32(p, 0x12345678U); p += 4; w32(p, 0x80001000U); p += 4; /* MOVE.L #$12345678,$80001000 */
    w16(p, 0x23FC); p += 2; w32(p, 0U); p += 4; w32(p, PV_HMEM_BASE + PV_HMEM_BANK_SEL); p += 4; /* bank 0 */
    w16(p, 0x2239); p += 2; w32(p, 0x80001000U); p += 4;                               /* MOVE.L $80001000,D1 */
    w16(p, 0x23FC); p += 2; w32(p, 1U); p += 4; w32(p, PV_HMEM_BASE + PV_HMEM_BANK_SEL); p += 4; /* bank 1 */
    w16(p, 0x2439); p += 2; w32(p, 0x80001000U); p += 4;                               /* MOVE.L $80001000,D2 */
    w16(p, 0x2639); p += 2; w32(p, 0xFEFFFFFCU); p += 4;                               /* MOVE.L $FEFFFFFC,D3 (last window long) */
    w16(p, 0x4E72); p += 2; w16(p, 0x2700); p += 2;                                    /* STOP */
    g_cpu.d[0] = g_cpu.d[1] = g_cpu.d[2] = g_cpu.d[3] = 0xDEADBEEFU;
    m68060_run(&g_cpu, 9);
    CHECK(g_cpu.d[0] == 0U, "HMEM new bank page reads zero (lazily zeroed backing)");
    CHECK(g_cpu.d[1] == 0xAAAA5555U, "HMEM bank 0 keeps its pattern after switching away and back");
    CHECK(g_cpu.d[2] == 0x12345678U, "HMEM bank 1 holds distinct pattern at same window address");
    CHECK(g_cpu.d[3] == 0U && hreg(PV_HMEM_BANK_SEL) == 1U, "HMEM top of window accessible, BANK_SEL readback");
    uint8_t *b1 = pv_hmem_translate(&g_hm, 0x80001000U, 4);
    hset(PV_HMEM_BANK_SEL, 0U);
    uint8_t *b0 = pv_hmem_translate(&g_hm, 0x80001000U, 4);
    CHECK(b0 && b1 && b0 != b1 && b0[0] == 0xAA && b1[0] == 0x12, "HMEM translate maps distinct host memory per bank (big-endian bytes)");
    CHECK(pv_hmem_translate(&g_hm, 0x801FFFFEU, 4) == NULL && !pv_hmem_in_window(0xFF000000U) &&
          !pv_hmem_in_window(0x7FFFFFFFU), "HMEM window edges / chunk-crossing access rejected");
    uint64_t before = g_fpool.used;
    hset(PV_HMEM_OFF_LO, 1U);
    CHECK(hcmd(PV_HMEM_CMD_BANK_RELEASE) == PV_HMEM_ST_OK && g_fpool.used < before, "HMEM BANK_RELEASE returns bank chunks");

    /* Pinned prefix (Exec Fast RAM): window [0, PIN) always shows bank 0 */
    hset(PV_HMEM_BANK_SEL, 0U);
    hset(PV_HMEM_PIN_BYTES, PV_HMEM_CHUNK + 1U);
    CHECK(hreg(PV_HMEM_PIN_BYTES) == 2U * PV_HMEM_CHUNK, "HMEM PIN_BYTES rounds up to 2 MiB granules");
    uint8_t *pin0 = pv_hmem_translate(&g_hm, 0x80000100U, 4);
    uint8_t *sw0  = pv_hmem_translate(&g_hm, 0x80400100U, 4);
    if (pin0) pin0[0] = 0x5A;
    if (sw0) sw0[0] = 0x0B;
    hset(PV_HMEM_BANK_SEL, 2U);
    uint8_t *pin2 = pv_hmem_translate(&g_hm, 0x80000100U, 4);
    uint8_t *sw2  = pv_hmem_translate(&g_hm, 0x80400100U, 4);
    CHECK(pin0 && pin2 == pin0 && pin2[0] == 0x5A, "HMEM pinned prefix unchanged by bank switch");
    CHECK(sw0 && sw2 && sw2 != sw0 && sw2[0] == 0, "HMEM unpinned window still follows BANK_SEL");
    hset(PV_HMEM_OFF_LO, 0U);
    CHECK(hcmd(PV_HMEM_CMD_BANK_RELEASE) == PV_HMEM_ST_EINVAL, "HMEM bank 0 release refused while pinned");
    hset(PV_HMEM_PIN_BYTES, 0U);
    hset(PV_HMEM_BANK_SEL, 0U);
    hset(PV_HMEM_OFF_LO, 2U);
    hcmd(PV_HMEM_CMD_BANK_RELEASE);
    hset(PV_HMEM_OFF_LO, 0U);
    CHECK(hcmd(PV_HMEM_CMD_BANK_RELEASE) == PV_HMEM_ST_OK, "HMEM bank 0 release allowed once unpinned");
    (void)pv_hmem_translate(&g_hm, 0x80001000U, 4); /* bank 0 holds exactly one chunk again */

    /* Banks never eat into extent commits */
    hset(PV_HMEM_HANDLE, 1U);
    CHECK(hcmd(PV_HMEM_CMD_FREE) == PV_HMEM_ST_OK, "HMEM FREE handle 1");
    hset(PV_HMEM_LEN, 6U * 1024U - 4U);  /* commit all but 2 chunks (one is held by bank 0) */
    CHECK(hcmd(PV_HMEM_CMD_ALLOC) == PV_HMEM_ST_OK, "HMEM ALLOC near-total commit");
    CHECK(pv_hmem_translate(&g_hm, 0x80400000U, 4) != NULL, "HMEM bank may use the last uncommitted chunk");
    CHECK(pv_hmem_translate(&g_hm, 0x80600000U, 4) == NULL, "HMEM bank refused once only committed memory remains");
    hset(PV_HMEM_HANDLE, hreg(PV_HMEM_RESULT));
    CHECK(hcmd(PV_HMEM_CMD_FREE) == PV_HMEM_ST_OK && hcmd(PV_HMEM_CMD_INFO) == PV_HMEM_ST_OK &&
          hreg(PV_HMEM_RESULT) == 0U, "HMEM FREE leaves no live handles");
    pv_hmem_shutdown(&g_hm);
    CHECK(g_fpool.used == 0, "HMEM shutdown returns every chunk to the backend");

    /* No backend -> ENODEV, window unbacked */
    pv_hmem_init(&g_hm, NULL, NULL, g_ram, RAM_SZ);
    CHECK(hcmd(PV_HMEM_CMD_ALLOC) == PV_HMEM_ST_ENODEV && hreg(PV_HMEM_BANK_COUNT) == 0U &&
          pv_hmem_translate(&g_hm, 0x80000000U, 4) == NULL, "HMEM without backend reports ENODEV");

    /* 7. mm.c memory-map accounting (4 GiB straddle fix) */
    BootMemEntry map[6];
    memset(map, 0, sizeof(map));
    map[0].type = BI_MEM_CONVENTIONAL; map[0].phys_start = 0x100000ULL;      map[0].num_pages = (0x7FF00000ULL) / 4096ULL;
    map[1].type = BI_MEM_ACPI_NVS;     map[1].phys_start = 0x80000000ULL;    map[1].num_pages = 16;
    map[2].type = BI_MEM_CONVENTIONAL; map[2].phys_start = 0xC0000000ULL;    map[2].num_pages = (2ULL << 30) / 4096ULL; /* straddles 4 GiB */
    map[3].type = BI_MEM_BS_DATA;      map[3].phys_start = 0x140000000ULL;   map[3].num_pages = (3ULL << 30) / 4096ULL;
    map[4].type = BI_MEM_MMIO;         map[4].phys_start = 0x8000000000ULL;  map[4].num_pages = 4096;
    map[5].type = BI_MEM_CONVENTIONAL; map[5].phys_start = 0x200100000ULL;   map[5].num_pages = (5ULL << 20) / 4096ULL; /* unaligned */
    mm_ram_summary_t sum;
    mm_summarize_ram(map, 6, &sum);
    CHECK(sum.low_bytes == 0x7FF00000ULL + (1ULL << 30), "MM straddling region contributes only its <4 GiB part to low total");
    CHECK(sum.high_bytes == (1ULL << 30) + (3ULL << 30) + (5ULL << 20), "MM high total counts every byte >= 4 GiB");
    CHECK(sum.high_chunks == 512ULL + 1536ULL + 2ULL, "MM high pool counts only whole 2 MiB chunks");
    CHECK(sum.usable_end == 0x200100000ULL + (5ULL << 20) && sum.ram_end == sum.usable_end, "MM usable/RAM end ignore MMIO");
    uint64_t lo = 0, hi = 0, first = 0;
    mm_split_at_4g(0xFFFFF000ULL, 0x2000ULL, &lo, &hi);
    CHECK(lo == 0x1000ULL && hi == 0x1000ULL, "MM split_at_4g splits a page-straddling range");
    CHECK(mm_high_chunk_range(0x100100000ULL, 5ULL << 20, &first) == 2ULL && first == 1ULL, "MM high chunk range rounds inward");
    CHECK(mm_high_chunk_range(0x1000ULL, 0x1000ULL, &first) == 0ULL, "MM high chunk range empty below 4 GiB");
}

static void test_cpu_fpu_wave1_fixes(void) {
    setup(0x1000);
    g_cpu.sr = M68K_SR_S;
    g_cpu.a[7] = 0x00010000U;
    /* Vector 7 (TRAPV/FTRAPcc) -> handler at 0x00002000 (just RTE 0x4E73) */
    w32(7 * 4, 0x00002000U);
    w16(0x2000, 0x4E73U); /* RTE */

    /* 1. PACK D0, D1, #0 (0x8340): 0x0305 -> 0x35 */
    g_cpu.pc = 0x00001000U;
    g_cpu.d[0] = 0x00000305U;
    g_cpu.d[1] = 0x00000000U;
    w16(0x1000, 0x8340U); /* PACK D0, D1, #imm */
    w16(0x1002, 0x0000U);
    m68060_step(&g_cpu);
    CHECK((g_cpu.d[1] & 0xFFU) == 0x35U, "PACK D0,D1,#0 packs 0x0305 -> 0x35");

    /* 2. UNPK D1, D2, #0 (0x8581): 0x35 -> 0x0305 */
    g_cpu.pc = 0x00001010U;
    g_cpu.d[2] = 0x00000000U;
    w16(0x1010, 0x8581U); /* UNPK D1, D2, #imm */
    w16(0x1012, 0x0000U);
    m68060_step(&g_cpu);
    CHECK((g_cpu.d[2] & 0xFFFFU) == 0x0305U, "UNPK D1,D2,#0 unpacks 0x35 -> 0x0305");

    /* 3. DIVS.W #-1, D0 with D0 = INT32_MIN (0x80000000): V=1, no SIGFPE */
    g_cpu.pc = 0x00001020U;
    g_cpu.d[0] = 0x80000000U;
    g_cpu.d[1] = 0xFFFFFFFFU;
    w16(0x1020, 0x81C1U); /* DIVS.W D1, D0 */
    m68060_step(&g_cpu);
    CHECK((g_cpu.sr & M68K_SR_V) != 0 && g_cpu.d[0] == 0x80000000U, "DIVS.W INT32_MIN/-1 sets V without host SIGFPE");

    /* 4. FTRAPcc (FTRAPT, mode=7 reg=4): must trap to vec 7 and NOT write addr 0 */
    w32(0, 0xDEADBEEFU);
    g_cpu.pc = 0x00001030U;
    w16(0x1030, 0xF27CU); /* sub=1, mode=7, reg=4 */
    w16(0x1032, 0x000FU); /* cond = T */
    m68060_step(&g_cpu);
    uint32_t m0 = ((uint32_t)g_ram[0] << 24) | ((uint32_t)g_ram[1] << 16) | ((uint32_t)g_ram[2] << 8) | g_ram[3];
    CHECK(g_cpu.pc == 0x00002000U && m0 == 0xDEADBEEFU, "FTRAPT traps to vec 7 without writing address 0");

    /* 5. FMOVECR #0x0E (log10(e)), #0x33 (10), #0x36 (1e8) */
    fp80_t c0e = fp80_const(0x0E);
    fp80_t c33 = fp80_const(0x33);
    fp80_t c36 = fp80_const(0x36);
    CHECK(c0e.exp_sign == 0x3FFD && fp80_to_int32(c33, 1) == 10 && fp80_to_int32(c36, 1) == 100000000,
          "FMOVECR 0x0E, 0x33 (10), 0x36 (1e8)");

    /* 6. FINT / FINTRZ on large integer 1e12 does not overflow int32 */
    g_cpu.pc = 0x00001040U;
    g_cpu.fp[0] = fp80_mul(fp80_const(0x36), fp80_const(0x35)); /* 1e8 * 1e4 = 1e12 */
    w16(0x1040, 0xF200U); /* ctype=0, FP0 -> FP1 */
    w16(0x1042, 0x0083U); /* FINTRZ FP0, FP1 */
    m68060_step(&g_cpu);
    CHECK(g_cpu.fp[1].exp_sign == g_cpu.fp[0].exp_sign && g_cpu.fp[1].mant == g_cpu.fp[0].mant,
          "FINTRZ preserves 1e12 without int32 overflow");

    /* 7. CMP2 unsigned wrap-around: lo=0xFE, hi=0x02, val=0xFF is IN bounds */
    g_cpu.pc = 0x00001050U;
    g_ram[0x3000] = 0xFEU;
    g_ram[0x3001] = 0x02U;
    g_cpu.a[0] = 0x00003000U;
    g_cpu.d[0] = 0x000000FFU;
    w16(0x1050, 0x00D0U); /* CMP2.B (A0), D0 */
    w16(0x1052, 0x0000U); /* D0, no trap */
    m68060_step(&g_cpu);
    CHECK((g_cpu.sr & M68K_SR_C) == 0, "CMP2.B handles wrap-around bounds lo=0xFE hi=0x02 val=0xFF");
}

static void test_cpuctl_compat(void) {
    /* 1. User-mode MOVE SR, D0: 68000 profile allows full SR */
    setup(0x1000);
    w32(8 * 4, 0x00002000U); /* Vector 8: Privilege Violation */
    w16(0x2000, 0x4E73U);
    w16(0x1000, 0x40C0U); /* MOVE SR, D0 */
    g_cpu.isp = 0x00010000U;
    g_cpu.usp = 0x0000F000U;
    g_cpu.a[7] = 0x0000F000U;
    m68060_set_compat_profile(&g_cpu, 0U);
    g_cpu.compat_flags = 0U;
    m68060_set_sr(&g_cpu, 0x0015U); /* User mode, CCR=0x15 */
    g_cpu.pc = 0x1000U;
    g_cpu.d[0] = 0xFFFFFFFFU;
    m68060_step(&g_cpu);
    CHECK(g_cpu.pc == 0x1002U && (g_cpu.d[0] & 0xFFFFU) == 0x0015U,
          "CPUCTL 68000 profile allows user MOVE SR, D0");

    /* 2. User-mode MOVE SR, D0: 68060 + MOVESR returns CCR only */
    m68060_set_compat_profile(&g_cpu, 6U);
    g_cpu.compat_flags = CPUCTL_COMPAT_MOVESR;
    m68060_set_sr(&g_cpu, 0x0513U); /* User mode, IPL=5, CCR=0x13 */
    g_cpu.pc = 0x1000U;
    g_cpu.d[0] = 0x00000000U;
    m68060_step(&g_cpu);
    CHECK(g_cpu.pc == 0x1002U && (g_cpu.d[0] & 0xFFFFU) == 0x0013U,
          "CPUCTL 68060+MOVESR returns CCR only for user MOVE SR, D0");

    /* 3. User-mode MOVE SR, D0: 68060 without MOVESR raises Privilege Violation */
    m68060_set_compat_profile(&g_cpu, 6U);
    g_cpu.compat_flags = 0U;
    m68060_set_sr(&g_cpu, 0x0000U);
    g_cpu.pc = 0x1000U;
    m68060_step(&g_cpu);
    CHECK(g_cpu.pc == 0x2000U,
          "CPUCTL 68060 strict raises VEC_PRIV_VIOL on user MOVE SR, D0");

    /* 4. fpu_mode == 0 raises VEC_LINE_F (vector 11) */
    setup(0x1000);
    w32(11 * 4, 0x00002100U); /* Vector 11: Line-F */
    w16(0x2100, 0x4E73U);
    w16(0x1000, 0xF200U); /* FMOVE FP0, FP0 */
    w16(0x1002, 0x0000U);
    g_cpu.fpu_mode = 0U;
    m68060_step(&g_cpu);
    CHECK(g_cpu.pc == 0x2100U,
          "CPUCTL fpu_mode=0 raises VEC_LINE_F on FPU instruction");

    /* 5. CPUCTL_COMPAT_ADDR24 masks tagged 32-bit pointer to 24-bit PA */
    setup(0x1000);
    w32(0x00002000U, 0x13579BDFU);
    g_cpu.compat_flags = CPUCTL_COMPAT_ADDR24;
    g_cpu.tc = 0U;
    uint32_t pa = 0; uint8_t *hp = NULL; bool mm = false;
    bool ok24 = m68060_translate(&g_cpu, 0xAA002000U, false, false, false, &pa, &hp, &mm);
    CHECK(ok24 && pa == 0x00002000U && hp == g_ram + 0x2000U,
          "CPUCTL ADDR24 maps 0xAA002000 -> 0x00002000 (TC.E=0)");

    /* 5b. ADDR24 retry fallback when TC.E=1 and upper byte unmapped */
    uint32_t rt = 0x20000U, pt = 0x21000U, pg = 0x22000U;
    w32(rt + 0U, pt | 0x02U);
    w32(pt + 0U, pg | 0x02U);
    w32(pg + 2U * 4U, 0x00002000U | 0x01U); /* VA $2000 -> PA $2000 */
    g_cpu.srp = rt; g_cpu.urp = rt; g_cpu.tc = 0x8000U;
    m68060_atc_flush_all(&g_cpu);
    pa = 0; hp = NULL; mm = false;
    bool ok24_mmu = m68060_translate(&g_cpu, 0xAA002000U, false, false, false, &pa, &hp, &mm);
    CHECK(ok24_mmu && pa == 0x00002000U,
          "CPUCTL ADDR24 retries masked 24-bit VA when TC.E=1");

    /* 6. CPUCTL_MMU_ENFORCER: $0004 read silent, $0000 read hits, $0000 write sunk */
    setup(0x1000);
    w32(0x00000000U, 0xCAFEBABEU);
    w32(0x00000004U, 0x00008000U);
    g_cpu.mmu_ctl_flags = CPUCTL_MMU_ENFORCER;
    g_cpu.enforcer_hits = 0U;
    g_cpu.sr = 0x0000U; /* User mode */
    g_cpu.pc = 0x1000U;
    uint32_t sb = m68k_read32(&g_cpu, 0x00000004U);
    CHECK(sb == 0x00008000U && g_cpu.enforcer_hits == 0U,
          "CPUCTL Enforcer allows user read of AbsExecBase ($0004) silently");
    (void)m68k_read32(&g_cpu, 0x00000000U);
    CHECK(g_cpu.enforcer_hits == 1U && g_cpu.enforcer_last_va == 0x00000000U,
          "CPUCTL Enforcer logs hit on user read of $0000");
    m68k_write32(&g_cpu, 0x00000000U, 0xDEAD0000U);
    uint32_t after = ((uint32_t)g_ram[0] << 24) | ((uint32_t)g_ram[1] << 16) |
                     ((uint32_t)g_ram[2] << 8) | g_ram[3];
    CHECK(g_cpu.enforcer_hits == 2U && after == 0xCAFEBABEU,
          "CPUCTL Enforcer logs and sinks user write to $0000 without corrupting RAM");
}

static void test_gpu_hw_common(void) {
    char name[64];
    uint32_t gen = 0;

    gpu_classify_intel(0x56A0U, name, sizeof(name), &gen);
    CHECK(gen >= 12U && strstr(name, "Arc") != NULL, "GPU Intel Arc DG2 classifier");
    gpu_classify_intel(0xE20BU, name, sizeof(name), &gen);
    CHECK(gen >= 14U && strstr(name, "Battlemage") != NULL, "GPU Intel Battlemage Xe2 classifier");

    gpu_classify_amd(0x744CU, name, sizeof(name), &gen);
    CHECK(gen == 23U && strstr(name, "RDNA 3") != NULL, "GPU AMD RDNA3 classifier");
    gpu_classify_amd(0x73BFU, name, sizeof(name), &gen);
    CHECK(gen == 21U && strstr(name, "RDNA 2") != NULL, "GPU AMD RDNA2 classifier");

    uint32_t nv_arch = gpu_nvidia_decode_pmc_boot0(0x192000A1U);
    CHECK(nv_arch == 0x192U, "GPU NVIDIA PMC_BOOT_0 decode Ada");
    gpu_classify_nvidia(0x2684U, 0x192000A1U, name, sizeof(name), &gen);
    CHECK(strstr(name, "Ada") != NULL, "GPU NVIDIA Ada classifier");
    gpu_classify_nvidia(0x2B85U, 0x1B2000A1U, name, sizeof(name), &gen);
    CHECK(strstr(name, "Blackwell") != NULL, "GPU NVIDIA Blackwell classifier");

    uint32_t ring[16];
    memset(ring, 0, sizeof(ring));
    CHECK(gpu_intel_emit_xy_color_blt(ring, 0x10000U, 256U, 0, 0, 16, 16, 0xFF112233U) >= 6U,
          "GPU Intel XY_COLOR_BLT emits >= 6 DWORDs");
    CHECK(gpu_intel_emit_xy_src_copy_blt(ring, 0x10000U, 256U, 0, 0, 0x20000U, 256U, 4, 4, 16, 16) >= 8U,
          "GPU Intel XY_SRC_COPY_BLT emits >= 8 DWORDs");
    CHECK(gpu_amd_emit_sdma_const_fill(ring, 0x100000ULL, 4096U, 0xDEADBEEFU) >= 5U,
          "GPU AMD SDMA const fill emits >= 5 DWORDs");
    CHECK(gpu_amd_emit_sdma_copy(ring, 0x100000ULL, 0x200000ULL, 4096U) >= 7U,
          "GPU AMD SDMA copy emits >= 7 DWORDs");
    CHECK(gpu_nvidia_emit_nv2d_fill(ring, 0x100000ULL, 256U, 2, 3, 16, 16, 0xFF445566U) >= 6U,
          "GPU NVIDIA NV2D fill emits >= 6 DWORDs");
    CHECK(gpu_nvidia_emit_nv2d_copy(ring, 0x100000ULL, 256U, 0, 0, 0x200000ULL, 256U, 4, 4, 16, 16) >= 8U,
          "GPU NVIDIA NV2D copy emits >= 8 DWORDs");

    uint32_t fb[32 * 16];
    memset(fb, 0, sizeof(fb));
    gpu_fast_fill_argb(fb, 32, 16, 32, 0, 2, 2, 10, 4, 0xFF112233U);
    CHECK(fb[2 * 32 + 2] == 0x00112233U && fb[5 * 32 + 11] == 0x00112233U && fb[1 * 32 + 2] == 0U,
          "GPU fast 64-bit fill writes exact BGRX rect");

    uint8_t src_be[8 * 4];
    for (int i = 0; i < 8; i++) {
        uint32_t v = 0xFF000000U | ((uint32_t)(0x10 + i) << 16) | 0x55AAU;
        src_be[i * 4 + 0] = (uint8_t)(v >> 24);
        src_be[i * 4 + 1] = (uint8_t)(v >> 16);
        src_be[i * 4 + 2] = (uint8_t)(v >> 8);
        src_be[i * 4 + 3] = (uint8_t)(v & 0xFFU);
    }
    gpu_fast_blit_argb_be(fb, 32, 16, 32, 0, 4, 8, 8, 1, src_be, 8);
    CHECK(fb[8 * 32 + 4] == 0x001055AAU && fb[8 * 32 + 11] == 0x001755AAU,
          "GPU fast BE blit swaps endianness accurately");

    gpu_fast_copy_rect(fb, 32, 16, 32, 4, 8, 6, 8, 8, 1);
    CHECK(fb[8 * 32 + 6] == 0x001055AAU && fb[8 * 32 + 13] == 0x001755AAU,
          "GPU fast copy_rect handles right-overlapping copy safely");
}

int main(void) {
    test_integer_isa();
    test_fpu_soft80();
    test_mmu_and_cow_fault();
    test_trap_posix_abi();
    test_fmovem_and_split_atc();
    test_pv_hmem_and_mm();
    test_cpu_fpu_wave1_fixes();
    test_cpuctl_compat();
    test_gpu_hw_common();
    printf("MC68060 test suite: %d/%d passed (%d failed)\n", g_tests - g_fails, g_tests, g_fails);
    return g_fails ? 1 : 0;
}
