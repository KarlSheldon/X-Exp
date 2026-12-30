#include "aixasm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t dbg_rd32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}
static void dbg_wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFU); p[1] = (uint8_t)((v >> 16) & 0xFFU);
    p[2] = (uint8_t)((v >> 8)  & 0xFFU); p[3] = (uint8_t)(v & 0xFFU);
}
static uint16_t dbg_rd16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static void dbg_wr16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)((v >> 8) & 0xFFU); p[1] = (uint8_t)(v & 0xFFU);
}

static uint8_t *dbg_phys_to_host(void *ctx, uint32_t paddr, uint32_t size, bool *out_ro) {
    aixasm_dbg_t *d = (aixasm_dbg_t *)ctx;
    if (out_ro) *out_ro = false;
    if (paddr >= AIXASM_DBG_LVO_BASE && paddr < AIXASM_DBG_LVO_END) return NULL; /* trap to LVO stub */
    if (paddr + size <= d->ram_size && size > 0 && paddr + size >= paddr) {
        return d->ram + paddr;
    }
    return NULL;
}

static void dbg_con_append(aixasm_dbg_t *d, const char *s, size_t n) {
    if (!d || !s) return;
    if (d->console_len + n + 1 >= sizeof(d->console_buf)) {
        if (sizeof(d->console_buf) > d->console_len + 1)
            n = sizeof(d->console_buf) - d->console_len - 1;
        else return;
    }
    memcpy(d->console_buf + d->console_len, s, n);
    d->console_len += n;
    d->console_buf[d->console_len] = 0;
}

static void dbg_handle_lvo(aixasm_dbg_t *d, uint32_t target_addr) {
    uint32_t base = (target_addr & 0xFFFFF000U) + 0x400U;
    int32_t lvo = (int32_t)(target_addr - base);
    m68060_cpu_t *c = &d->cpu;

    if (base == AIXASM_DBG_EXECBASE) {
        if (lvo == -552 || lvo == -408) { /* OpenLibrary(a1=name, d0=ver) */
            uint32_t name_p = c->a[1];
            const char *nm = (name_p < d->ram_size) ? (const char *)(d->ram + name_p) : "";
            if (strcmp(nm, "dos.library") == 0) c->d[0] = AIXASM_DBG_DOSBASE;
            else if (strcmp(nm, "intuition.library") == 0) c->d[0] = AIXASM_DBG_INTBASE;
            else if (strcmp(nm, "graphics.library") == 0) c->d[0] = AIXASM_DBG_GFXBASE;
            else c->d[0] = 0;
        } else if (lvo == -414) { /* CloseLibrary */
            c->d[0] = 0;
        } else if (lvo == -198 || lvo == -684) { /* AllocMem / AllocVec */
            uint32_t sz = (c->d[0] + 15U) & ~15U;
            if (d->alloc_cur + sz + 16U < AIXASM_DBG_STACK_TOP - 0x10000U) {
                uint32_t ptr = d->alloc_cur;
                if (c->d[1] & 0x10000U) memset(d->ram + ptr, 0, sz);
                d->alloc_cur += sz + 16U;
                c->d[0] = ptr;
            } else c->d[0] = 0;
        } else if (lvo == -216) { /* AvailMem */
            c->d[0] = (AIXASM_DBG_STACK_TOP - 0x10000U) - d->alloc_cur;
        } else if (lvo == -294) { /* FindTask */
            c->d[0] = 0x000F0800U;
        } else {
            c->d[0] = 0;
        }
    } else if (base == AIXASM_DBG_DOSBASE) {
        if (lvo == -60) { /* Output */
            c->d[0] = 1;
        } else if (lvo == -948) { /* PutStr(d1=str) */
            uint32_t sp = c->d[1];
            if (sp < d->ram_size) {
                const char *s = (const char *)(d->ram + sp);
                size_t l = strnlen(s, d->ram_size - sp);
                dbg_con_append(d, s, l);
                c->d[0] = 0;
            } else c->d[0] = 0xFFFFFFFFU;
        } else if (lvo == -48 || lvo == -942) { /* Write(d1,d2,d3) / WriteChars(d1,d2) */
            uint32_t bp = (lvo == -48) ? c->d[2] : c->d[1];
            uint32_t bl = (lvo == -48) ? c->d[3] : c->d[2];
            if (bp + bl <= d->ram_size) {
                dbg_con_append(d, (const char *)(d->ram + bp), bl);
                c->d[0] = bl;
            } else c->d[0] = 0;
        } else {
            c->d[0] = 0;
        }
    } else {
        c->d[0] = 0;
    }

    /* Simulate RTS */
    if (c->a[7] + 4 <= d->ram_size) {
        c->pc = dbg_rd32(d->ram + c->a[7]);
        c->a[7] += 4;
    } else {
        c->pc = AIXASM_DBG_EXIT_PC;
    }
}

static uint32_t dbg_mmio_read(void *ctx, uint32_t paddr, int size) {
    (void)ctx; (void)paddr; (void)size;
    return 0x4E754E75U; /* RTS/RTS */
}
static void dbg_mmio_write(void *ctx, uint32_t paddr, int size, uint32_t val) {
    (void)ctx; (void)paddr; (void)size; (void)val;
}
static void dbg_on_halt(void *ctx, uint32_t reason) {
    aixasm_dbg_t *d = (aixasm_dbg_t *)ctx;
    d->exited = 1;
    snprintf(d->stop_reason, sizeof(d->stop_reason), "HALT (reason=%u)", reason);
}

static void dbg_setup_vectors_and_libs(aixasm_dbg_t *d) {
    dbg_wr32(d->ram + 0x0000U, AIXASM_DBG_STACK_TOP);
    dbg_wr32(d->ram + 0x0004U, AIXASM_DBG_EXECBASE);
    dbg_wr16(d->ram + AIXASM_DBG_EXIT_PC, 0x4E71U); /* NOP sentinel */
    d->alloc_cur = 0x00120000U;
    d->cpu.a[7] = AIXASM_DBG_STACK_TOP - 4U;
    dbg_wr32(d->ram + d->cpu.a[7], AIXASM_DBG_EXIT_PC);
}

int aixasm_dbg_init(aixasm_dbg_t *dbg) {
    if (!dbg) return -1;
    memset(dbg, 0, sizeof(*dbg));
    dbg->ram = (uint8_t *)calloc(1, AIXASM_DBG_RAM_SIZE);
    if (!dbg->ram) return -1;
    dbg->ram_size = AIXASM_DBG_RAM_SIZE;
    dbg->load_base = AIXASM_DBG_LOAD_BASE;
    dbg->prof_enabled = 1;

    m68k_host_ops_t ops;
    memset(&ops, 0, sizeof(ops));
    ops.phys_to_host = dbg_phys_to_host;
    ops.mmio_read    = dbg_mmio_read;
    ops.mmio_write   = dbg_mmio_write;
    ops.on_halt      = dbg_on_halt;
    ops.ctx          = dbg;

    m68060_init(&dbg->cpu, &ops);
    dbg->cpu.jit = NULL;
    dbg->cpu.tc = 0;
    dbg->cpu.sr = M68K_SR_S | 0x0000U;
    dbg_setup_vectors_and_libs(dbg);
    strcpy(dbg->stop_reason, "Ready");
    return 0;
}

void aixasm_dbg_free(aixasm_dbg_t *dbg) {
    if (!dbg) return;
    free(dbg->ram);
    dbg->ram = NULL;
}

void aixasm_dbg_reset(aixasm_dbg_t *dbg) {
    if (!dbg || !dbg->ram) return;
    memset(dbg->cpu.d, 0, sizeof(dbg->cpu.d));
    memset(dbg->cpu.a, 0, sizeof(dbg->cpu.a));
    dbg->cpu.sr = M68K_SR_S;
    dbg->cpu.pc = dbg->entry_pc ? dbg->entry_pc : dbg->load_base;
    dbg->cpu.cycles = 0;
    dbg->cpu.insns = 0;
    dbg->cpu.halted = false;
    dbg->cpu.stopped = false;
    dbg->exited = 0;
    dbg->hit_bp = 0;
    dbg->hit_fault = 0;
    dbg->exit_code = 0;
    dbg->console_len = 0;
    dbg->console_buf[0] = 0;
    dbg->prof_insns = 0;
    dbg->prof_cycles = 0;
    dbg->prof_paired = 0;
    dbg->prof_int = 0;
    dbg->prof_fpu = 0;
    dbg->prof_branch = 0;
    dbg->prof_mem = 0;
    dbg->prof_count = 0;
    dbg->prev_can_pair = 0;
    dbg_setup_vectors_and_libs(dbg);
    strcpy(dbg->stop_reason, "Reset to entry PC");
}

void aixasm_dbg_import_syms(aixasm_dbg_t *dbg, const aixasm_asm_result_t *res) {
    if (!dbg || !res) return;
    dbg->sym_count = 0;
    for (int i = 0; i < res->sym_count && dbg->sym_count < 256; i++) {
        if (!res->syms[i].defined || res->syms[i].is_equ) continue;
        aixasm_sym_t *ds = &dbg->syms[dbg->sym_count++];
        *ds = res->syms[i];
        if (ds->sec_idx >= 0 && ds->sec_idx < AIXASM_MAX_SECS) {
            ds->value += dbg->sec_bases[ds->sec_idx];
        }
    }
}

const char *aixasm_dbg_sym_lookup(void *ctx, uint32_t addr) {
    const aixasm_dbg_t *d = (const aixasm_dbg_t *)ctx;
    if (!d) return NULL;
    for (int i = 0; i < d->sym_count; i++) {
        if (d->syms[i].value == addr && !d->syms[i].is_local) return d->syms[i].name;
    }
    return NULL;
}

int aixasm_dbg_load_hunk(aixasm_dbg_t *dbg, const uint8_t *buf, size_t sz,
                         char *log_buf, size_t log_cap) {
    if (!dbg || !buf || sz < 16) return -1;
    if (dbg_rd32(buf) != AIX_HUNK_HEADER) {
        if (log_buf && log_cap) snprintf(log_buf, log_cap, "DBG: not a HUNK_HEADER executable\n");
        return -1;
    }
    memset(dbg->ram, 0, dbg->ram_size);
    size_t pos = 4;
    while (pos + 4 <= sz) { uint32_t nl = dbg_rd32(buf + pos); pos += 4; if (!nl) break; pos += (size_t)nl * 4U; }
    if (pos + 12 > sz) return -1;
    pos += 4; /* table size */
    uint32_t first = dbg_rd32(buf + pos); pos += 4;
    uint32_t last  = dbg_rd32(buf + pos); pos += 4;
    int nhunks = (last >= first) ? (int)(last - first + 1U) : 0;
    if (nhunks <= 0 || nhunks > AIXASM_MAX_SECS) return -1;

    uint32_t cur_base = AIXASM_DBG_LOAD_BASE;
    for (int i = 0; i < nhunks && pos + 4 <= sz; i++) {
        uint32_t raw = dbg_rd32(buf + pos); pos += 4;
        uint32_t bsz = (raw & 0x3FFFFFFFU) * 4U;
        dbg->sec_bases[i] = cur_base;
        cur_base += (bsz + 255U) & ~255U;
    }
    dbg->code_end = cur_base;

    int cur = -1;
    dbg->sym_count = 0;
    while (pos + 4 <= sz) {
        uint32_t ht = dbg_rd32(buf + pos) & 0x3FFFFFFFU; pos += 4;
        if (ht == AIX_HUNK_CODE || ht == AIX_HUNK_DATA || ht == AIX_HUNK_BSS) {
            if (pos + 4 > sz) break;
            uint32_t dl = dbg_rd32(buf + pos); pos += 4;
            uint32_t db = dl * 4U;
            cur++;
            if (ht != AIX_HUNK_BSS && cur < nhunks && dbg->sec_bases[cur] + db <= dbg->ram_size) {
                memcpy(dbg->ram + dbg->sec_bases[cur], buf + pos, db);
            }
            if (ht != AIX_HUNK_BSS) pos += db;
        } else if (ht == AIX_HUNK_RELOC32) {
            while (pos + 4 <= sz) {
                uint32_t cnt = dbg_rd32(buf + pos); pos += 4;
                if (!cnt) break;
                uint32_t tgt = dbg_rd32(buf + pos); pos += 4;
                uint32_t tbase = (tgt < (uint32_t)nhunks) ? dbg->sec_bases[tgt] : 0;
                for (uint32_t r = 0; r < cnt && pos + 4 <= sz; r++) {
                    uint32_t roff = dbg_rd32(buf + pos); pos += 4;
                    if (cur >= 0 && cur < nhunks && dbg->sec_bases[cur] + roff + 4 <= dbg->ram_size) {
                        uint32_t oldv = dbg_rd32(dbg->ram + dbg->sec_bases[cur] + roff);
                        dbg_wr32(dbg->ram + dbg->sec_bases[cur] + roff, oldv + tbase);
                    }
                }
            }
        } else if (ht == AIX_HUNK_SYMBOL) {
            while (pos + 4 <= sz) {
                uint32_t nl = dbg_rd32(buf + pos); pos += 4;
                if (!nl) break;
                size_t nb = (size_t)(nl & 0x00FFFFFFU) * 4U;
                if (pos + nb + 4 > sz) { pos = sz; break; }
                if (dbg->sym_count < 256 && cur >= 0 && cur < nhunks) {
                    aixasm_sym_t *s = &dbg->syms[dbg->sym_count++];
                    memset(s, 0, sizeof(*s));
                    size_t cp = nb < 47U ? nb : 47U;
                    memcpy(s->name, buf + pos, cp);
                    s->value = dbg->sec_bases[cur] + dbg_rd32(buf + pos + nb);
                    s->sec_idx = cur;
                    s->defined = 1;
                }
                pos += nb + 4;
            }
        } else if (ht == AIX_HUNK_DEBUG) {
            if (pos + 4 > sz) break;
            uint32_t dl = dbg_rd32(buf + pos); pos += 4 + (size_t)dl * 4U;
        } else if (ht == AIX_HUNK_END) {
            continue;
        } else {
            break;
        }
    }

    dbg->load_base = dbg->sec_bases[0];
    dbg->entry_pc  = dbg->sec_bases[0];
    dbg->loaded    = 1;
    aixasm_dbg_reset(dbg);
    if (log_buf && log_cap) {
        snprintf(log_buf, log_cap, "DBG: Loaded %d hunk(s) at $%08X (%d syms)\n",
                 nhunks, dbg->entry_pc, dbg->sym_count);
    }
    return 0;
}

int aixasm_dbg_load_raw(aixasm_dbg_t *dbg, const uint8_t *buf, size_t sz, uint32_t org) {
    if (!dbg || !buf || org + sz > dbg->ram_size) return -1;
    memset(dbg->ram, 0, dbg->ram_size);
    memcpy(dbg->ram + org, buf, sz);
    dbg->load_base = org;
    dbg->entry_pc  = org;
    dbg->code_end  = org + (uint32_t)sz;
    dbg->loaded    = 1;
    aixasm_dbg_reset(dbg);
    return 0;
}

static void prof_record(aixasm_dbg_t *d, uint32_t pc, uint16_t op, uint64_t cyc) {
    if (!d->prof_enabled) return;
    d->prof_insns++;
    d->prof_cycles += cyc ? cyc : 1ULL;

    int grp = (op >> 12) & 0xFU;
    int is_fpu = (grp == 0xF && ((op & 0xFF00U) == 0xF200U));
    int is_br  = (grp == 6) || ((op & 0xFFC0U) == 0x4E80U) || ((op & 0xFFC0U) == 0x4EC0U) || (op == 0x4E75U);
    int is_mem = (grp >= 1 && grp <= 3 && ((((op >> 3) & 7) >= 2 && ((op >> 3) & 7) <= 6) || (((op >> 6) & 7) >= 2 && ((op >> 6) & 7) <= 6)));
    if (is_fpu) d->prof_fpu++;
    else if (is_br) d->prof_branch++;
    else d->prof_int++;
    if (is_mem) d->prof_mem++;

    /* Lightweight MC68060 pOEP/sOEP superscalar pairing estimator */
    uint32_t rd_m = 0, wr_m = 0;
    uint8_t can_pair = (grp == 7 || (grp >= 1 && grp <= 3) || grp == 5 || grp == 9 || grp == 0xDU || grp == 0xCU || grp == 8) && !is_fpu;
    if (grp == 7) wr_m |= (1U << ((op >> 9) & 7));
    else { rd_m |= (1U << (op & 7)); wr_m |= (1U << ((op >> 9) & 7)); }
    int paired = 0;
    if (d->prev_can_pair && can_pair && ((d->prev_wr_mask & rd_m) == 0) && ((d->prev_wr_mask & wr_m) == 0)) {
        d->prof_paired++;
        paired = 1;
        d->prev_can_pair = 0;
    } else {
        d->prev_can_pair = can_pair;
        d->prev_rd_mask = rd_m;
        d->prev_wr_mask = wr_m;
    }

    for (int i = 0; i < d->prof_count; i++) {
        if (d->prof[i].pc == pc) {
            d->prof[i].hits++;
            d->prof[i].cycles += cyc ? cyc : 1ULL;
            if (paired) d->prof[i].paired++;
            return;
        }
    }
    if (d->prof_count < AIXASM_MAX_PROF) {
        aixasm_prof_entry_t *pe = &d->prof[d->prof_count++];
        pe->pc = pc;
        const char *sn = aixasm_dbg_sym_lookup(d, pc);
        if (sn) strncpy(pe->sym, sn, sizeof(pe->sym) - 1);
        else pe->sym[0] = 0;
        pe->hits = 1;
        pe->cycles = cyc ? cyc : 1ULL;
        pe->paired = paired ? 1ULL : 0ULL;
    }
}

int aixasm_dbg_step_into(aixasm_dbg_t *dbg) {
    if (!dbg || !dbg->loaded || dbg->exited) return 0;
    uint32_t pc = dbg->cpu.pc;
    if (pc == AIXASM_DBG_EXIT_PC) {
        dbg->exited = 1;
        dbg->exit_code = dbg->cpu.d[0];
        snprintf(dbg->stop_reason, sizeof(dbg->stop_reason), "EXITED (D0=%u / $%X)", dbg->exit_code, dbg->exit_code);
        return 0;
    }
    if (pc >= AIXASM_DBG_LVO_BASE && pc < AIXASM_DBG_LVO_END) {
        dbg_handle_lvo(dbg, pc);
        if (dbg->cpu.pc == AIXASM_DBG_EXIT_PC) {
            dbg->exited = 1; dbg->exit_code = dbg->cpu.d[0];
            snprintf(dbg->stop_reason, sizeof(dbg->stop_reason), "EXITED (D0=%u / $%X)", dbg->exit_code, dbg->exit_code);
        }
        return 1;
    }
    if (pc + 2 > dbg->ram_size) {
        dbg->exited = 1; dbg->hit_fault = 1;
        snprintf(dbg->stop_reason, sizeof(dbg->stop_reason), "FAULT: PC $%08X out of bounds", pc);
        return -1;
    }
    dbg->last_pc = pc;
    dbg->last_opcode = dbg_rd16(dbg->ram + pc);
    uint64_t c0 = dbg->cpu.cycles;
    (void)m68060_step(&dbg->cpu);
    uint64_t dc = dbg->cpu.cycles - c0;
    prof_record(dbg, pc, dbg->last_opcode, dc);

    if (dbg->cpu.pc == AIXASM_DBG_EXIT_PC) {
        dbg->exited = 1;
        dbg->exit_code = dbg->cpu.d[0];
        snprintf(dbg->stop_reason, sizeof(dbg->stop_reason), "EXITED (D0=%u / $%X)", dbg->exit_code, dbg->exit_code);
    } else if (dbg->cpu.halted) {
        dbg->exited = 1;
        dbg->hit_fault = 1;
        snprintf(dbg->stop_reason, sizeof(dbg->stop_reason), "HALTED at $%08X", dbg->cpu.pc);
    } else {
        snprintf(dbg->stop_reason, sizeof(dbg->stop_reason), "Stepped $%08X -> $%08X", pc, dbg->cpu.pc);
    }
    return 1;
}

int aixasm_dbg_step_over(aixasm_dbg_t *dbg, uint32_t max_steps) {
    if (!dbg || !dbg->loaded || dbg->exited) return 0;
    uint32_t pc = dbg->cpu.pc;
    if (pc + 2 <= dbg->ram_size) {
        uint16_t op = dbg_rd16(dbg->ram + pc);
        char tmp[64];
        if ((op & 0xFFC0U) == 0x4E80U || (op & 0xFF00U) == 0x6100U) {
            int ilen = aixasm_disasm_one(dbg->ram + pc, dbg->ram_size - pc, pc, NULL, NULL, tmp, sizeof(tmp));
            uint32_t ret_pc = pc + (uint32_t)(ilen > 0 ? ilen : 2);
            aixasm_dbg_bp_add(dbg, ret_pc, 1);
            int r = aixasm_dbg_continue(dbg, max_steps ? max_steps : 50000U);
            aixasm_dbg_bp_del(dbg, ret_pc);
            return r;
        }
    }
    return aixasm_dbg_step_into(dbg);
}

int aixasm_dbg_continue(aixasm_dbg_t *dbg, uint32_t max_steps) {
    if (!dbg || !dbg->loaded || dbg->exited) return 0;
    dbg->hit_bp = 0;
    uint32_t steps = 0;
    while (steps < max_steps && !dbg->exited) {
        if (steps > 0) {
            for (int i = 0; i < dbg->bp_count; i++) {
                if (dbg->bps[i].enabled && dbg->bps[i].addr == dbg->cpu.pc) {
                    dbg->bps[i].hits++;
                    dbg->hit_bp = 1;
                    snprintf(dbg->stop_reason, sizeof(dbg->stop_reason), "BREAKPOINT at $%08X", dbg->cpu.pc);
                    return (int)steps;
                }
            }
        }
        int r = aixasm_dbg_step_into(dbg);
        if (r <= 0) break;
        steps++;
    }
    return (int)steps;
}

int aixasm_dbg_bp_add(aixasm_dbg_t *dbg, uint32_t addr, int is_temp) {
    if (!dbg) return -1;
    for (int i = 0; i < dbg->bp_count; i++) {
        if (dbg->bps[i].addr == addr) { dbg->bps[i].enabled = 1; return i; }
    }
    if (dbg->bp_count >= AIXASM_MAX_BPS) return -1;
    int idx = dbg->bp_count++;
    dbg->bps[idx].addr = addr;
    dbg->bps[idx].enabled = 1;
    dbg->bps[idx].temp = (uint8_t)(is_temp ? 1 : 0);
    dbg->bps[idx].hits = 0;
    return idx;
}

int aixasm_dbg_bp_del(aixasm_dbg_t *dbg, uint32_t addr) {
    if (!dbg) return -1;
    for (int i = 0; i < dbg->bp_count; i++) {
        if (dbg->bps[i].addr == addr) {
            dbg->bps[i] = dbg->bps[--dbg->bp_count];
            return 0;
        }
    }
    return -1;
}

void aixasm_dbg_bp_clear(aixasm_dbg_t *dbg) { if (dbg) dbg->bp_count = 0; }
int aixasm_dbg_bp_has(const aixasm_dbg_t *dbg, uint32_t addr) {
    if (!dbg) return 0;
    for (int i = 0; i < dbg->bp_count; i++) {
        if (dbg->bps[i].enabled && dbg->bps[i].addr == addr) return 1;
    }
    return 0;
}

int aixasm_dbg_wp_add(aixasm_dbg_t *dbg, uint32_t addr, uint32_t len) {
    if (!dbg || dbg->wp_count >= AIXASM_MAX_WPS) return -1;
    int idx = dbg->wp_count++;
    dbg->wps[idx].addr = addr;
    dbg->wps[idx].len = len ? len : 1;
    dbg->wps[idx].enabled = 1;
    dbg->wps[idx].last_val = (addr < dbg->ram_size) ? dbg->ram[addr] : 0;
    return idx;
}

void aixasm_dbg_format_regs(const aixasm_dbg_t *dbg, char *out, size_t cap) {
    if (!dbg || !out || cap == 0) return;
    const m68060_cpu_t *c = &dbg->cpu;
    snprintf(out, cap,
        "D0=%08X D1=%08X D2=%08X D3=%08X\n"
        "D4=%08X D5=%08X D6=%08X D7=%08X\n"
        "A0=%08X A1=%08X A2=%08X A3=%08X\n"
        "A4=%08X A5=%08X A6=%08X SP=%08X\n"
        "PC=%08X SR=%04X [%c%c%c%c%c] VBR=%08X PCR=%08X\n",
        c->d[0], c->d[1], c->d[2], c->d[3],
        c->d[4], c->d[5], c->d[6], c->d[7],
        c->a[0], c->a[1], c->a[2], c->a[3],
        c->a[4], c->a[5], c->a[6], c->a[7],
        c->pc, c->sr,
        (c->sr & M68K_SR_X) ? 'X' : '-',
        (c->sr & M68K_SR_N) ? 'N' : '-',
        (c->sr & M68K_SR_Z) ? 'Z' : '-',
        (c->sr & M68K_SR_V) ? 'V' : '-',
        (c->sr & M68K_SR_C) ? 'C' : '-',
        c->vbr, c->pcr);
}

int aixasm_dbg_prof_report(const aixasm_dbg_t *dbg, char *out, size_t cap, int max_rows) {
    if (!dbg || !out || cap == 0) return 0;
    uint64_t tot_i = dbg->prof_insns;
    uint64_t tot_c = dbg->prof_cycles ? dbg->prof_cycles : 1ULL;
    double pair_pct = tot_i ? (100.0 * (double)dbg->prof_paired / (double)tot_i) : 0.0;
    size_t p = (size_t)snprintf(out, cap,
        "MC68060 Profile: insns=%lu cycles=%lu paired=%lu (%.1f%%)\n"
        "Mix: INT=%lu  FPU=%lu  BR=%lu  MEM=%lu\n"
        "---------------------------------------------------------------\n"
        "PC        Hits    Cycles   %%Cyc   Pair   Symbol\n",
        (unsigned long)tot_i, (unsigned long)dbg->prof_cycles, (unsigned long)dbg->prof_paired, pair_pct,
        (unsigned long)dbg->prof_int, (unsigned long)dbg->prof_fpu,
        (unsigned long)dbg->prof_branch, (unsigned long)dbg->prof_mem);

    /* Sort indices by cycles descending */
    int order[AIXASM_MAX_PROF];
    int n = dbg->prof_count;
    for (int i = 0; i < n; i++) order[i] = i;
    for (int i = 0; i < n; i++) {
        for (int j = i + 1; j < n; j++) {
            if (dbg->prof[order[j]].cycles > dbg->prof[order[i]].cycles) {
                int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
            }
        }
    }
    int rows = (n < max_rows) ? n : max_rows;
    for (int r = 0; r < rows && p + 80 < cap; r++) {
        const aixasm_prof_entry_t *pe = &dbg->prof[order[r]];
        double pct = 100.0 * (double)pe->cycles / (double)tot_c;
        p += (size_t)snprintf(out + p, cap - p,
            "%08X  %-6lu  %-7lu  %4.1f%%  %-5lu  %s\n",
            pe->pc, (unsigned long)pe->hits, (unsigned long)pe->cycles,
            pct, (unsigned long)pe->paired, pe->sym[0] ? pe->sym : "-");
    }
    return (int)p;
}

/* AmI x64 Asm debugger always runs the pure-C11 MC68060 interpreter for exact stepping & profiling. */
void     m68060_jit_flush(m68060_cpu_t *cpu) { (void)cpu; }
bool     m68060_jit_page_has_code(const m68060_cpu_t *cpu, uint32_t pa_page) { (void)cpu; (void)pa_page; return false; }
void     m68060_jit_on_write(m68060_cpu_t *cpu, uint32_t pa, uint32_t size) { (void)cpu; (void)pa; (void)size; }
void     m68060_jit_on_pflush(m68060_cpu_t *cpu) { (void)cpu; }
void     m68060_jit_note_interp(m68060_cpu_t *cpu) { (void)cpu; }
uint64_t m68060_jit_exec_block(m68060_cpu_t *cpu, uint64_t max_insns) { (void)cpu; (void)max_insns; return 0; }

