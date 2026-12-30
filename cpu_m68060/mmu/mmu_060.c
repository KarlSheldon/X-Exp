#include "m68060.h"

/* Clean-room MC68060 3-level paged MMU (URP/SRP/TC/ITT0-1/DTT0-1 + 4K ATC/TLB) */

void m68060_atc_flush_all(m68060_cpu_t *cpu) {
    for (int s = 0; s < 2; s++) {
        for (uint32_t i = 0; i < M68K_ATC_SIZE; i++) {
            cpu->atc_r[s][i].flags = 0;
            cpu->atc_w[s][i].flags = 0;
        }
    }
}

void m68060_atc_flush_user(m68060_cpu_t *cpu) {
    for (uint32_t i = 0; i < M68K_ATC_SIZE; i++) {
        cpu->atc_r[0][i].flags = 0;
        cpu->atc_w[0][i].flags = 0;
    }
}

void m68060_atc_flush_page(m68060_cpu_t *cpu, uint32_t va) {
    uint32_t idx = (va >> 12) & (M68K_ATC_SIZE - 1);
    for (int s = 0; s < 2; s++) {
        cpu->atc_r[s][idx].flags = 0;
        cpu->atc_w[s][idx].flags = 0;
    }
    if (cpu->tc & 0x4000U) { /* 8 KiB page mode: flush partner 4 KiB slot too */
        uint32_t idx2 = idx ^ 1U;
        for (int s = 0; s < 2; s++) {
            cpu->atc_r[s][idx2].flags = 0;
            cpu->atc_w[s][idx2].flags = 0;
        }
    }
}

static bool ttr_match(uint32_t ttr, uint32_t va, bool is_super, bool *out_wp) {
    if (!(ttr & 0x00008000U)) return false; /* E bit */
    uint32_t s_field = (ttr >> 13) & 3U;
    if (s_field == 0 && is_super) return false;   /* user only */
    if (s_field == 1 && !is_super) return false;  /* supervisor only */
    uint32_t base = (ttr >> 24) & 0xFFU;
    uint32_t mask = (ttr >> 16) & 0xFFU;
    uint32_t addr_hi = (va >> 24) & 0xFFU;
    if (((addr_hi ^ base) & (~mask)) != 0) return false;
    *out_wp = (ttr & 0x00000004U) != 0; /* W bit */
    return true;
}

static inline uint32_t make_fslw(bool is_write, bool is_code, bool is_super, uint32_t cause) {
    uint32_t tm = is_super ? (is_code ? FSLW_TM_SCODE : FSLW_TM_SDATA)
                           : (is_code ? FSLW_TM_UCODE : FSLW_TM_UDATA);
    return (is_write ? FSLW_WRITE : FSLW_READ) | tm | cause;
}

uint32_t m68k_phys_read32(m68060_cpu_t *cpu, uint32_t pa) {
    bool ro = false;
    uint8_t *h = cpu->host.phys_to_host ? cpu->host.phys_to_host(cpu->host.ctx, pa, 4, &ro) : NULL;
    if (h) {
        return ((uint32_t)h[0] << 24) | ((uint32_t)h[1] << 16) | ((uint32_t)h[2] << 8) | h[3];
    }
    return cpu->host.mmio_read ? cpu->host.mmio_read(cpu->host.ctx, pa, 4) : 0;
}

void m68k_phys_write32(m68060_cpu_t *cpu, uint32_t pa, uint32_t val) {
    bool ro = false;
    uint8_t *h = cpu->host.phys_to_host ? cpu->host.phys_to_host(cpu->host.ctx, pa, 4, &ro) : NULL;
    if (h && !ro) {
        h[0] = (uint8_t)(val >> 24);
        h[1] = (uint8_t)(val >> 16);
        h[2] = (uint8_t)(val >> 8);
        h[3] = (uint8_t)val;
        if (cpu->jit) m68060_jit_on_write(cpu, pa, 4);
        return;
    }
    if (cpu->host.mmio_write) cpu->host.mmio_write(cpu->host.ctx, pa, 4, val);
}

bool m68060_translate(m68060_cpu_t *cpu, uint32_t va, bool is_write, bool is_code,
                      bool is_super, uint32_t *out_pa, uint8_t **out_host, bool *out_mmio) {
    if (cpu->faulted && !cpu->in_exc_frame) return false;
    bool skip_atc = false;
    /* Enforcer zero-page guard: allow reads of $0004..$0007 (AbsExecBase) silently;
     * log all other user-mode page-0 data accesses and sink writes safely. */
    if (!is_super && !is_code && (cpu->mmu_ctl_flags & CPUCTL_MMU_ENFORCER) && va < 0x1000U) {
        skip_atc = true;
        bool is_execbase_read = (!is_write && va >= 4U && va < 8U);
        if (!is_execbase_read) {
            cpu->enforcer_hits++;
            cpu->enforcer_last_pc = cpu->fault_pc;
            cpu->enforcer_last_va = va;
            if (is_write) {
                static uint8_t enf_sink[8];
                *out_pa = va;
                *out_host = enf_sink;
                *out_mmio = false;
                return true;
            }
        }
    }
    uint32_t page_va = va & 0xFFFFF000U;
    uint32_t off = va & 0xFFFU;
    uint32_t idx = (va >> 12) & (M68K_ATC_SIZE - 1);
    int sup = is_super ? 1 : 0;

    /* Fast path: split User/Supervisor ATC lookup */
    m68k_atc_entry_t *ent = is_write ? &cpu->atc_w[sup][idx] : &cpu->atc_r[sup][idx];
    if (!skip_atc && (ent->flags & ATC_VALID) && ent->va_tag == page_va) {
        if ((ent->flags & ATC_SUPERV) && !is_super) goto slow_walk;
        if (is_write && (ent->flags & ATC_WP)) goto slow_walk;
        *out_pa = ent->pa_base | off;
        *out_host = ent->host_ptr ? (ent->host_ptr + off) : NULL;
        *out_mmio = (ent->flags & ATC_MMIO) != 0;
        return true;
    }

slow_walk:
    /* If MMU disabled (TC.E == 0), identity map VA -> PA */
    if (!(cpu->tc & 0x8000U)) {
        if (!is_super && (cpu->compat_flags & CPUCTL_COMPAT_ADDR24) && va >= 0x01000000U) {
            uint32_t va24 = va & 0x00FFFFFFU;
            uint32_t pv24 = va24 & 0xFFFFF000U;
            bool ro24 = false;
            uint8_t *hp24 = cpu->host.phys_to_host ? cpu->host.phys_to_host(cpu->host.ctx, pv24, 4096, &ro24) : NULL;
            if (hp24) {
                *out_pa = va24;
                *out_host = hp24 + (va24 & 0xFFFU);
                *out_mmio = false;
                return true;
            }
        }
        bool ro = false;
        uint8_t *hp = cpu->host.phys_to_host ? cpu->host.phys_to_host(cpu->host.ctx, page_va, 4096, &ro) : NULL;
        *out_pa = va;
        *out_host = hp ? (hp + off) : NULL;
        *out_mmio = (hp == NULL);
        if (!skip_atc) {
            uint8_t fl = (uint8_t)(ATC_VALID | (hp ? 0 : ATC_MMIO) | (ro ? ATC_WP : 0));
            m68k_atc_entry_t e = { page_va, page_va, hp, fl, {0,0,0} };
            cpu->atc_r[sup][idx] = e;
            if (!ro) {
                if (m68060_jit_page_has_code(cpu, page_va)) e.flags |= ATC_JIT_CODE;
                cpu->atc_w[sup][idx] = e;
            }
        }
        return true;
    }

    /* Check Transparent Translation Registers (ITT0/1, DTT0/1) */
    bool wp = false;
    uint32_t t0 = is_code ? cpu->itt0 : cpu->dtt0;
    uint32_t t1 = is_code ? cpu->itt1 : cpu->dtt1;
    if (ttr_match(t0, va, is_super, &wp) || ttr_match(t1, va, is_super, &wp)) {
        if (is_write && wp) {
            m68060_raise_access_fault(cpu, va, make_fslw(true, is_code, is_super, FSLW_WP | FSLW_TTR));
            return false;
        }
        bool ro = false;
        uint8_t *hp = cpu->host.phys_to_host ? cpu->host.phys_to_host(cpu->host.ctx, page_va, 4096, &ro) : NULL;
        *out_pa = va;
        *out_host = hp ? (hp + off) : NULL;
        *out_mmio = (hp == NULL);
        return true;
    }

    /* MC68060 3-level page table walk (7-bit root, 7-bit pointer, 6-bit page for 4KB pages) */
    uint32_t walk_va = va;
    bool tried_addr24 = false;
    uint32_t page_8k = (cpu->tc & 0x4000U) != 0;
    uint32_t root_base = (is_super ? cpu->srp : cpu->urp) & 0xFFFFFE00U;
    uint32_t pte_addr = 0, pte = 0;
    bool desc_wp = false;
retry_walk:
    {
        uint32_t ri = (walk_va >> 25) & 0x7FU;
        uint32_t pi = (walk_va >> 18) & 0x7FU;
        uint32_t pgi = page_8k ? ((walk_va >> 13) & 0x1FU) : ((walk_va >> 12) & 0x3FU);

        uint32_t rd_addr = root_base + ri * 4U;
        uint32_t rd = m68k_phys_read32(cpu, rd_addr);
        if ((rd & 3U) < 2U) {
            if (!tried_addr24 && (cpu->compat_flags & CPUCTL_COMPAT_ADDR24) && va >= 0x01000000U) {
                tried_addr24 = true; walk_va = va & 0x00FFFFFFU; goto retry_walk;
            }
            m68060_raise_access_fault(cpu, va, make_fslw(is_write, is_code, is_super, FSLW_PF));
            return false;
        }
        desc_wp = (rd & 0x04U) != 0;
        uint32_t pt_base = rd & 0xFFFFFE00U;

        uint32_t pd_addr = pt_base + pi * 4U;
        uint32_t pd = m68k_phys_read32(cpu, pd_addr);
        if ((pd & 3U) < 2U) {
            if (!tried_addr24 && (cpu->compat_flags & CPUCTL_COMPAT_ADDR24) && va >= 0x01000000U) {
                tried_addr24 = true; walk_va = va & 0x00FFFFFFU; goto retry_walk;
            }
            m68060_raise_access_fault(cpu, va, make_fslw(is_write, is_code, is_super, FSLW_PF));
            return false;
        }
        if (pd & 0x04U) desc_wp = true;
        uint32_t pg_base = pd & (page_8k ? 0xFFFFFF80U : 0xFFFFFF00U);

        pte_addr = pg_base + pgi * 4U;
        pte = m68k_phys_read32(cpu, pte_addr);
        uint32_t udt = pte & 3U;
        if (udt == 0 || udt == 2) {
            if (!tried_addr24 && (cpu->compat_flags & CPUCTL_COMPAT_ADDR24) && va >= 0x01000000U) {
                tried_addr24 = true; walk_va = va & 0x00FFFFFFU; goto retry_walk;
            }
            m68060_raise_access_fault(cpu, va, make_fslw(is_write, is_code, is_super, FSLW_PF));
            return false;
        }
    }
    bool pg_super = (pte & (1U << 7)) != 0; /* S bit */
    bool pg_wp    = desc_wp || ((pte & (1U << 2)) != 0); /* W bit */
    if (pg_super && !is_super) {
        m68060_raise_access_fault(cpu, va, make_fslw(is_write, is_code, is_super, FSLW_SP));
        return false;
    }
    if (is_write && pg_wp) {
        m68060_raise_access_fault(cpu, va, make_fslw(true, is_code, is_super, FSLW_WP));
        return false;
    }

    /* Update U (bit 3) and M (bit 4) bits */
    uint32_t new_pte = pte | (1U << 3) | (is_write ? (1U << 4) : 0);
    if (new_pte != pte) m68k_phys_write32(cpu, pte_addr, new_pte);

    uint32_t pa_page = pte & 0xFFFFF000U;
    bool host_ro = false;
    uint8_t *hp = cpu->host.phys_to_host ? cpu->host.phys_to_host(cpu->host.ctx, pa_page, 4096, &host_ro) : NULL;
    if (!skip_atc && !tried_addr24) {
        uint8_t fl = ATC_VALID | (pg_super ? ATC_SUPERV : 0) | ((pg_wp || host_ro) ? ATC_WP : 0) | (hp ? 0 : ATC_MMIO);
        m68k_atc_entry_t e = { page_va, pa_page, hp, fl, {0,0,0} };
        cpu->atc_r[sup][idx] = e;
        if (!(fl & ATC_WP) && is_write) {
            if (m68060_jit_page_has_code(cpu, pa_page)) e.flags |= ATC_JIT_CODE;
            cpu->atc_w[sup][idx] = e;
        }
    }

    *out_pa = pa_page | off;
    *out_host = hp ? (hp + off) : NULL;
    *out_mmio = (hp == NULL);
    return true;
}

uint8_t m68k_read8(m68060_cpu_t *cpu, uint32_t va) {
    uint32_t pa = 0; uint8_t *hp = NULL; bool mmio = false;
    bool sup = (cpu->sr & M68K_SR_S) != 0;
    if (!m68060_translate(cpu, va, false, false, sup, &pa, &hp, &mmio)) return 0;
    if (hp) return *hp;
    return (uint8_t)(cpu->host.mmio_read ? cpu->host.mmio_read(cpu->host.ctx, pa, 1) : 0);
}

uint16_t m68k_read16(m68060_cpu_t *cpu, uint32_t va) {
    if ((va & 0xFFFU) <= 0xFFEU) {
        uint32_t pa = 0; uint8_t *hp = NULL; bool mmio = false;
        bool sup = (cpu->sr & M68K_SR_S) != 0;
        if (!m68060_translate(cpu, va, false, false, sup, &pa, &hp, &mmio)) return 0;
        if (hp) return (uint16_t)(((uint16_t)hp[0] << 8) | hp[1]);
        return (uint16_t)(cpu->host.mmio_read ? cpu->host.mmio_read(cpu->host.ctx, pa, 2) : 0);
    }
    return (uint16_t)(((uint16_t)m68k_read8(cpu, va) << 8) | m68k_read8(cpu, va + 1));
}

uint32_t m68k_read32(m68060_cpu_t *cpu, uint32_t va) {
    if ((va & 0xFFFU) <= 0xFFCU) {
        uint32_t pa = 0; uint8_t *hp = NULL; bool mmio = false;
        bool sup = (cpu->sr & M68K_SR_S) != 0;
        if (!m68060_translate(cpu, va, false, false, sup, &pa, &hp, &mmio)) return 0;
        if (hp) return ((uint32_t)hp[0] << 24) | ((uint32_t)hp[1] << 16) | ((uint32_t)hp[2] << 8) | hp[3];
        return cpu->host.mmio_read ? cpu->host.mmio_read(cpu->host.ctx, pa, 4) : 0;
    }
    uint32_t hi = m68k_read16(cpu, va);
    uint32_t lo = m68k_read16(cpu, va + 2);
    return (hi << 16) | lo;
}

uint16_t m68k_fetch16(m68060_cpu_t *cpu) {
    uint32_t pa = 0; uint8_t *hp = NULL; bool mmio = false;
    bool sup = (cpu->sr & M68K_SR_S) != 0;
    if (!m68060_translate(cpu, cpu->pc, false, true, sup, &pa, &hp, &mmio)) return 0x4E71;
    cpu->pc += 2;
    if (hp) return (uint16_t)(((uint16_t)hp[0] << 8) | hp[1]);
    return (uint16_t)(cpu->host.mmio_read ? cpu->host.mmio_read(cpu->host.ctx, pa, 2) : 0);
}

uint32_t m68k_fetch32(m68060_cpu_t *cpu) {
    uint32_t hi = m68k_fetch16(cpu);
    uint32_t lo = m68k_fetch16(cpu);
    return (hi << 16) | lo;
}

void m68k_write8(m68060_cpu_t *cpu, uint32_t va, uint8_t val) {
    uint32_t pa = 0; uint8_t *hp = NULL; bool mmio = false;
    bool sup = (cpu->sr & M68K_SR_S) != 0;
    if (!m68060_translate(cpu, va, true, false, sup, &pa, &hp, &mmio)) return;
    if (hp) { *hp = val; if (cpu->jit) m68060_jit_on_write(cpu, pa, 1); return; }
    if (cpu->host.mmio_write) cpu->host.mmio_write(cpu->host.ctx, pa, 1, val);
}

void m68k_write16(m68060_cpu_t *cpu, uint32_t va, uint16_t val) {
    if ((va & 0xFFFU) <= 0xFFEU) {
        uint32_t pa = 0; uint8_t *hp = NULL; bool mmio = false;
        bool sup = (cpu->sr & M68K_SR_S) != 0;
        if (!m68060_translate(cpu, va, true, false, sup, &pa, &hp, &mmio)) return;
        if (hp) {
            hp[0] = (uint8_t)(val >> 8);
            hp[1] = (uint8_t)val;
            if (cpu->jit) m68060_jit_on_write(cpu, pa, 2);
            return;
        }
        if (cpu->host.mmio_write) cpu->host.mmio_write(cpu->host.ctx, pa, 2, val);
        return;
    }
    m68k_write8(cpu, va, (uint8_t)(val >> 8));
    m68k_write8(cpu, va + 1, (uint8_t)val);
}

void m68k_write32(m68060_cpu_t *cpu, uint32_t va, uint32_t val) {
    if ((va & 0xFFFU) <= 0xFFCU) {
        uint32_t pa = 0; uint8_t *hp = NULL; bool mmio = false;
        bool sup = (cpu->sr & M68K_SR_S) != 0;
        if (!m68060_translate(cpu, va, true, false, sup, &pa, &hp, &mmio)) return;
        if (hp) {
            hp[0] = (uint8_t)(val >> 24);
            hp[1] = (uint8_t)(val >> 16);
            hp[2] = (uint8_t)(val >> 8);
            hp[3] = (uint8_t)val;
            if (cpu->jit) m68060_jit_on_write(cpu, pa, 4);
            return;
        }
        if (cpu->host.mmio_write) cpu->host.mmio_write(cpu->host.ctx, pa, 4, val);
        return;
    }
    m68k_write16(cpu, va, (uint16_t)(val >> 16));
    m68k_write16(cpu, va + 2, (uint16_t)val);
}
