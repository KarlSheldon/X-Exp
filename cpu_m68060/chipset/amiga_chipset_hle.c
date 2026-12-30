#include "amiga_chipset_hle.h"

/* ============================================================================
 * Host-Side HLE Amiga OCS/ECS/AGA Chipset Engine
 * Pure freestanding C11 (zero libc, zero float, zero VLAs, zero GNU attrs).
 * ============================================================================ */

static void cs_memset(void *dst, uint8_t v, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = v;
}

static inline uint32_t cs_dma_pa(const amiga_chipset_hle_t *cs, uint32_t addr) {
    if (addr < cs->ram_size) return addr;
    if (addr >= 0xD0000000U && addr < 0xF1000000U) {
        uint32_t pa = addr - 0xCF000000U;
        if (pa < cs->ram_size) return pa;
    }
    if (cs->ops.on_dma_translate) {
        return cs->ops.on_dma_translate(cs->ops.ctx, addr);
    }
    return addr;
}

static inline bool cs_dma_valid(const amiga_chipset_hle_t *cs, uint32_t addr, uint32_t bytes) {
    if (!cs || !cs->ram || addr == 0U) return false;
    uint32_t pa = cs_dma_pa(cs, addr);
    return (pa < cs->ram_size) && ((cs->ram_size - pa) >= bytes);
}

static inline uint16_t cs_ram_r16(const amiga_chipset_hle_t *cs, uint32_t pa) {
    pa = cs_dma_pa(cs, pa);
    if (!cs->ram || pa >= cs->ram_size || (cs->ram_size - pa) < 2U) return 0U;
    return (uint16_t)(((uint16_t)cs->ram[pa] << 8) | (uint16_t)cs->ram[pa + 1U]);
}

static inline void cs_ram_w16(amiga_chipset_hle_t *cs, uint32_t pa, uint16_t v) {
    pa = cs_dma_pa(cs, pa);
    if (!cs->ram || pa >= cs->ram_size || (cs->ram_size - pa) < 2U) return;
    cs->ram[pa]      = (uint8_t)(v >> 8);
    cs->ram[pa + 1U] = (uint8_t)(v & 0xFFU);
}

static inline uint8_t cs_ram_r8(const amiga_chipset_hle_t *cs, uint32_t pa) {
    pa = cs_dma_pa(cs, pa);
    if (!cs->ram || pa >= cs->ram_size) return 0U;
    return cs->ram[pa];
}

static inline uint32_t cs_get_ptr_full(const amiga_chipset_hle_t *cs, uint32_t reg_hi_off) {
    uint32_t idx = (reg_hi_off >> 1) & 0xFFU;
    uint32_t hi = (uint32_t)cs->custom[idx];
    uint32_t lo = (uint32_t)(cs->custom[(idx + 1U) & 0xFFU] & 0xFFFEU);
    return (hi << 16) | lo;
}

static inline void cs_set_ptr(amiga_chipset_hle_t *cs, uint32_t reg_hi_off, uint32_t val) {
    uint32_t idx = (reg_hi_off >> 1) & 0xFFU;
    cs->custom[idx]               = (uint16_t)((val >> 16) & 0xFFFFU);
    cs->custom[(idx + 1U) & 0xFFU] = (uint16_t)(val & 0xFFFEU);
}

static inline uint16_t cs_apply_setclr(uint16_t cur, uint16_t w) {
    if (w & 0x8000U) return (uint16_t)(cur | (w & 0x7FFFU));
    return (uint16_t)(cur & (uint16_t)~(w & 0x7FFFU));
}

int amiga_chipset_hle_pending_ipl(const amiga_chipset_hle_t *cs) {
    if (!cs) return 0;
    if (!(cs->intena & CS_INT_INTEN)) return 0;
    uint16_t act = (uint16_t)(cs->intreq & cs->intena & 0x3FFFU);
    if (act == 0U) return 0;
    if (act & CS_INT_EXTER) return 6;
    if (act & (CS_INT_DSKSYN | CS_INT_RBF)) return 5;
    if (act & (CS_INT_AUD0 | CS_INT_AUD1 | CS_INT_AUD2 | CS_INT_AUD3)) return 4;
    if (act & (CS_INT_COPER | CS_INT_VERTB | CS_INT_BLIT)) return 3;
    if (act & CS_INT_PORTS) return 2;
    if (act & (CS_INT_TBE | CS_INT_DSKBLK | CS_INT_SOFT)) return 1;
    return 0;
}

static void cs_raise_intreq(amiga_chipset_hle_t *cs, uint16_t bits) {
    cs->intreq |= (uint16_t)(bits & 0x3FFFU);
    if ((cs->pv_ctl & CS_CTL_IRQ_DELIVERY) && cs->ops.on_irq_level) {
        int ipl = amiga_chipset_hle_pending_ipl(cs);
        if (ipl > 0) cs->ops.on_irq_level(cs->ops.ctx, ipl);
    }
}

static void cs_cia_raise_icr(amiga_chipset_hle_t *cs, int is_b, uint8_t bit) {
    cs_cia_t *c = &cs->cia[is_b ? 1 : 0];
    c->icr_data |= (uint8_t)(bit & 0x1FU);
    if (c->icr_data & c->icr_mask) {
        c->icr_data |= 0x80U;
        cs_raise_intreq(cs, (uint16_t)(is_b ? CS_INT_EXTER : CS_INT_PORTS));
    }
}

/* ==================== Lifecycle ==================== */

void amiga_chipset_hle_reset(amiga_chipset_hle_t *cs) {
    if (!cs) return;
    cs_memset(cs->custom, 0, sizeof(cs->custom));
    cs_memset(cs->palette_aga, 0, sizeof(cs->palette_aga));
    cs_memset(cs->aud, 0, sizeof(cs->aud));
    cs_memset(cs->cia, 0, sizeof(cs->cia));

    cs->dmacon       = CS_DMA_DMAEN;
    cs->intena       = CS_INT_INTEN;
    cs->intreq       = 0U;
    cs->adkcon       = 0U;
    cs->clxdat       = 0U;
    cs->dsklen_prev  = 0U;
    cs->dsklen_armed = 0U;
    cs->blt_zero     = 0U;
    cs->lof          = 1U;
    cs->master_vol   = 64U;

    /* Default OCS/AGA sensible geometry */
    cs->custom[0x08EU >> 1] = 0x2C81U; /* DIWSTRT */
    cs->custom[0x090U >> 1] = 0x2CC1U; /* DIWSTOP */
    cs->custom[0x092U >> 1] = 0x0038U; /* DDFSTRT */
    cs->custom[0x094U >> 1] = 0x00D0U; /* DDFSTOP */
    cs->custom[0x034U >> 1] = 0x0000U; /* POTGO: all input mode by default */
    cs->custom[0x07CU >> 1] = 0x00F8U; /* LISAID */
    cs->custom[0x106U >> 1] = 0x0C00U; /* BPLCON3 default (BRDNTRAN etc) */
    cs->custom[0x1DCU >> 1] = 0x0020U; /* BEAMCON0 PAL */

    /* Default classic Workbench 1.3-ish palette for colors 0..3 */
    cs->palette_aga[0] = 0x000055AAU;
    cs->palette_aga[1] = 0x00FFFFFFU;
    cs->palette_aga[2] = 0x00000022U;
    cs->palette_aga[3] = 0x00FF8800U;

    /* Default CIA-A/B power-on port state */
    cs->cia[0].pra  = 0xFCU; /* LMB & Joy1 fire inactive high, floppy idle */
    cs->cia[0].ddra = 0x03U; /* bit 0 OVL, bit 1 LED output */
    cs->cia[0].ta_cnt = cs->cia[0].ta_latch = 0xFFFFU;
    cs->cia[0].tb_cnt = cs->cia[0].tb_latch = 0xFFFFU;
    cs->cia[1].pra  = 0xFFU;
    cs->cia[1].prb  = 0xFFU;
    cs->cia[1].ta_cnt = cs->cia[1].ta_latch = 0xFFFFU;
    cs->cia[1].tb_cnt = cs->cia[1].tb_latch = 0xFFFFU;

    cs->vpos           = 0U;
    cs->hpos           = 0U;
    cs->vblank_count   = 0U;
    cs->cia_e_rem      = 0U;
    cs->aud_rem_ms     = 0U;
    cs->vblank_rem_ms  = 0U;
    cs->user_cop_count = 0U;
    cs->last_rawkey    = 0xFFFFU;
    cs->rtg_active     = 0U;
    cs->bpl_written    = 0U;
    cs->pv_ctl         = CS_CTL_PAULA_EN | CS_CTL_AUTO_PRESENT;
    cs->pv_res         = 0U;
}

void amiga_chipset_hle_init(amiga_chipset_hle_t *cs,
                            uint8_t *ram, uint32_t ram_size,
                            uint32_t *rtg_buf, uint32_t rtg_max_w, uint32_t rtg_max_h,
                            const amiga_chipset_host_ops_t *ops) {
    if (!cs) return;
    cs_memset(cs, 0, sizeof(*cs));
    cs->ram       = ram;
    cs->ram_size  = ram_size;
    cs->rtg_buf   = rtg_buf;
    cs->rtg_max_w = rtg_max_w;
    cs->rtg_max_h = rtg_max_h;
    if (ops) cs->ops = *ops;
    amiga_chipset_hle_reset(cs);
}

/* ==================== Hardware Blitter Engine ==================== */

static inline uint16_t cs_blt_minterm(uint16_t a, uint16_t b, uint16_t c, uint32_t lf) {
    switch (lf) {
        case 0xCAU: return (uint16_t)((a & b) | ((uint16_t)(~a) & c));
        case 0xFCU: return (uint16_t)(a | b);
        case 0xF0U: return a;
        case 0xCCU: return b;
        case 0xAAU: return c;
        case 0x00U: return 0U;
        case 0xFFU: return 0xFFFFU;
        default: {
            uint16_t na = (uint16_t)(~a);
            uint16_t nb = (uint16_t)(~b);
            uint16_t nc = (uint16_t)(~c);
            uint16_t r = 0U;
            if (lf & 0x80U) r |= (uint16_t)(a & b & c);
            if (lf & 0x40U) r |= (uint16_t)(a & b & nc);
            if (lf & 0x20U) r |= (uint16_t)(a & nb & c);
            if (lf & 0x10U) r |= (uint16_t)(a & nb & nc);
            if (lf & 0x08U) r |= (uint16_t)(na & b & c);
            if (lf & 0x04U) r |= (uint16_t)(na & b & nc);
            if (lf & 0x02U) r |= (uint16_t)(na & nb & c);
            if (lf & 0x01U) r |= (uint16_t)(na & nb & nc);
            return r;
        }
    }
}

static void cs_blt_line(amiga_chipset_hle_t *cs, uint16_t con0, uint16_t con1, uint16_t height_lines) {
    uint32_t ash  = (uint32_t)((con0 >> 12) & 0x0FU);
    uint32_t bsh  = (uint32_t)((con1 >> 12) & 0x0FU);
    uint32_t lf   = (uint32_t)(con0 & 0xFFU);
    uint32_t sing = (uint32_t)((con1 >> 1) & 1U);
    uint32_t oct  = (uint32_t)((con1 >> 2) & 7U);
    int32_t  sign = (con1 & 0x0040U) ? 1 : 0;

    int32_t  amod = (int32_t)(int16_t)cs->custom[0x064U >> 1];
    int32_t  bmod = (int32_t)(int16_t)cs->custom[0x062U >> 1];
    int32_t  cmod = (int32_t)(int16_t)cs->custom[0x060U >> 1];
    uint16_t adat = cs->custom[0x074U >> 1];
    uint16_t bdat = cs->custom[0x072U >> 1];

    uint32_t apt = cs_get_ptr_full(cs, 0x050U);
    uint32_t cpt = cs_get_ptr_full(cs, 0x048U);
    uint32_t dpt = cs_get_ptr_full(cs, 0x054U);
    int32_t  err = (int32_t)(int16_t)(apt & 0xFFFFU);

    uint32_t min_d = 0U, max_d = 0U;
    uint8_t  wrote_d = 0U;
    uint32_t all_zero = 1U;
    uint32_t single_drawn = 0U;
    int32_t  dx_dir, dy_dir;

    /* Standard Amiga Blitter octant table (SUL=4, AUL=3, SUD=2 -> packed oct=(con1>>2)&7) */
    uint32_t aul = (oct >> 1) & 1U;
    uint32_t sul = (oct >> 2) & 1U;
    uint32_t sud = oct & 1U;

    if (sud) { /* major axis X */
        dx_dir = aul ? -1 : 1;
        dy_dir = sul ? -1 : 1;
    } else {   /* major axis Y */
        dy_dir = aul ? -1 : 1;
        dx_dir = sul ? -1 : 1;
    }

    int32_t row_bytes = (cmod != 0) ? cmod : 40;
    if (row_bytes < 0) row_bytes = -row_bytes;

    for (uint32_t i = 0; i < height_lines; i++) {
        uint16_t a_word = (uint16_t)(adat >> ash);
        uint16_t b_word = ((bdat >> bsh) & 1U) ? 0xFFFFU : 0x0000U;
        uint16_t c_word = cs_ram_r16(cs, cpt);

        uint16_t out = c_word;
        if (!sing || !single_drawn) {
            out = cs_blt_minterm(a_word, b_word, c_word, lf);
            if (!sud) single_drawn = 1U;
        }
        if (out != 0U) all_zero = 0U;
        if (cs_dma_valid(cs, dpt, 2U)) {
            uint32_t dpa = cs_dma_pa(cs, dpt);
            cs_ram_w16(cs, dpa, out);
            if (!wrote_d) { min_d = max_d = dpa; wrote_d = 1U; }
            else {
                if (dpa < min_d) min_d = dpa;
                if (dpa > max_d) max_d = dpa;
            }
        }

        /* Rotate texture bit counter */
        bsh = (bsh - 1U) & 15U;

        /* Step minor/major axes matching Amiga line hardware */
        bool step_y = false;
        bool step_x = false;
        if (sud) {
            step_x = true;
            if (!sign) step_y = true;
        } else {
            step_y = true;
            if (!sign) step_x = true;
        }

        if (step_x) {
            if (dx_dir > 0) {
                ash++;
                if (ash >= 16U) { ash = 0U; cpt += 2U; dpt += 2U; }
            } else {
                if (ash == 0U) { ash = 15U; cpt -= 2U; dpt -= 2U; }
                else { ash--; }
            }
        }
        if (step_y) {
            int32_t yd = (dy_dir > 0) ? row_bytes : -row_bytes;
            cpt = (uint32_t)((int32_t)cpt + yd);
            dpt = (uint32_t)((int32_t)dpt + yd);
            single_drawn = 0U;
        }

        if (sign) {
            err += bmod;
        } else {
            err += amod;
        }
        sign = (err < 0) ? 1 : 0;
    }

    cs_set_ptr(cs, 0x050U, (apt & 0xFFFF0000U) | (uint32_t)(uint16_t)err);
    cs_set_ptr(cs, 0x048U, cpt);
    cs_set_ptr(cs, 0x054U, dpt);
    cs->custom[0x040U >> 1] = (uint16_t)((con0 & 0x0FFFU) | (uint16_t)(ash << 12));
    cs->custom[0x042U >> 1] = (uint16_t)((con1 & 0x0FBFU) | (uint16_t)(bsh << 12) | (sign ? 0x0040U : 0U));
    cs->blt_zero = (uint8_t)(all_zero != 0U);
    if (wrote_d && cs->ops.on_jit_invalidate) {
        cs->ops.on_jit_invalidate(cs->ops.ctx, min_d, (max_d - min_d) + 2U);
    }
    cs->blit_count++;
    cs_raise_intreq(cs, CS_INT_BLIT);
}

void amiga_chipset_hle_exec_blitter(amiga_chipset_hle_t *cs, uint16_t width_words, uint16_t height_lines) {
    if (!cs || !cs->ram) return;
    if (width_words == 0U) width_words = 64U;
    if (height_lines == 0U) height_lines = 1024U;

    uint16_t con0 = cs->custom[0x040U >> 1];
    uint16_t con1 = cs->custom[0x042U >> 1];
    if (con1 & 0x0001U) {
        cs_blt_line(cs, con0, con1, height_lines);
        return;
    }

    uint32_t ash  = (uint32_t)((con0 >> 12) & 0x0FU);
    uint32_t usea = (uint32_t)((con0 >> 11) & 1U);
    uint32_t useb = (uint32_t)((con0 >> 10) & 1U);
    uint32_t usec = (uint32_t)((con0 >> 9) & 1U);
    uint32_t used = (uint32_t)((con0 >> 8) & 1U);
    uint32_t lf   = (uint32_t)(con0 & 0xFFU);

    uint32_t bsh  = (uint32_t)((con1 >> 12) & 0x0FU);
    uint32_t desc = (uint32_t)((con1 >> 1) & 1U);
    uint32_t fci  = (uint32_t)((con1 >> 2) & 1U);
    uint32_t ife  = (uint32_t)((con1 >> 3) & 1U);
    uint32_t efe  = (uint32_t)((con1 >> 4) & 1U);
    uint32_t do_fill = desc && (ife || efe);

    uint16_t afwm = cs->custom[0x044U >> 1];
    uint16_t alwm = cs->custom[0x046U >> 1];
    uint32_t cpt  = cs_get_ptr_full(cs, 0x048U);
    uint32_t bpt  = cs_get_ptr_full(cs, 0x04CU);
    uint32_t apt  = cs_get_ptr_full(cs, 0x050U);
    uint32_t dpt  = cs_get_ptr_full(cs, 0x054U);

    int32_t cmod = (int32_t)(int16_t)cs->custom[0x060U >> 1];
    int32_t bmod = (int32_t)(int16_t)cs->custom[0x062U >> 1];
    int32_t amod = (int32_t)(int16_t)cs->custom[0x064U >> 1];
    int32_t dmod = (int32_t)(int16_t)cs->custom[0x066U >> 1];

    uint16_t cdat = cs->custom[0x070U >> 1];
    uint16_t bdat = cs->custom[0x072U >> 1];
    uint16_t adat = cs->custom[0x074U >> 1];

    int32_t step = desc ? -2 : 2;
    int32_t a_lmod = desc ? -amod : amod;
    int32_t b_lmod = desc ? -bmod : bmod;
    int32_t c_lmod = desc ? -cmod : cmod;
    int32_t d_lmod = desc ? -dmod : dmod;

    uint16_t a_prev = 0U, b_prev = 0U;
    uint32_t all_zero = 1U;
    uint32_t min_d = dpt, max_d = dpt;
    uint8_t  wrote_d = 0U;

    for (uint32_t y = 0; y < height_lines; y++) {
        uint32_t fill_carry = fci;
        for (uint32_t x = 0; x < width_words; x++) {
            uint16_t a_raw = usea ? cs_ram_r16(cs, apt) : adat;
            if (usea) apt = (uint32_t)((int32_t)apt + step);
            if (x == 0U) a_raw &= afwm;
            if (x == (uint32_t)(width_words - 1U)) a_raw &= alwm;

            uint16_t a_sh;
            if (ash == 0U) {
                a_sh = a_raw;
            } else if (!desc) {
                a_sh = (uint16_t)(((uint32_t)a_prev << (16U - ash)) | ((uint32_t)a_raw >> ash));
            } else {
                a_sh = (uint16_t)(((uint32_t)a_raw << ash) | ((uint32_t)a_prev >> (16U - ash)));
            }
            a_prev = a_raw;

            uint16_t b_raw = useb ? cs_ram_r16(cs, bpt) : bdat;
            if (useb) bpt = (uint32_t)((int32_t)bpt + step);
            uint16_t b_sh;
            if (bsh == 0U) {
                b_sh = b_raw;
            } else if (!desc) {
                b_sh = (uint16_t)(((uint32_t)b_prev << (16U - bsh)) | ((uint32_t)b_raw >> bsh));
            } else {
                b_sh = (uint16_t)(((uint32_t)b_raw << bsh) | ((uint32_t)b_prev >> (16U - bsh)));
            }
            b_prev = b_raw;

            uint16_t c_raw = usec ? cs_ram_r16(cs, cpt) : cdat;
            if (usec) cpt = (uint32_t)((int32_t)cpt + step);

            uint16_t res = cs_blt_minterm(a_sh, b_sh, c_raw, lf);
            if (do_fill) {
                uint16_t fout = 0U;
                for (uint32_t bi = 0; bi < 16U; bi++) {
                    uint32_t bit = (uint32_t)((res >> bi) & 1U);
                    uint32_t out_b = ife ? (fill_carry | bit) : (fill_carry ^ bit);
                    if (bit) fill_carry ^= 1U;
                    if (out_b) fout |= (uint16_t)(1U << bi);
                }
                res = fout;
            }
            if (res != 0U) all_zero = 0U;
            if (used) {
                if (cs_dma_valid(cs, dpt, 2U)) {
                    uint32_t dpa = cs_dma_pa(cs, dpt);
                    cs_ram_w16(cs, dpa, res);
                    if (!wrote_d) { min_d = max_d = dpa; wrote_d = 1U; }
                    else {
                        if (dpa < min_d) min_d = dpa;
                        if (dpa > max_d) max_d = dpa;
                    }
                }
                dpt = (uint32_t)((int32_t)dpt + step);
            }
        }
        if (usea) apt = (uint32_t)((int32_t)apt + a_lmod);
        if (useb) bpt = (uint32_t)((int32_t)bpt + b_lmod);
        if (usec) cpt = (uint32_t)((int32_t)cpt + c_lmod);
        if (used) dpt = (uint32_t)((int32_t)dpt + d_lmod);
    }

    if (usea) cs_set_ptr(cs, 0x050U, apt);
    if (useb) cs_set_ptr(cs, 0x04CU, bpt);
    if (usec) cs_set_ptr(cs, 0x048U, cpt);
    if (used) cs_set_ptr(cs, 0x054U, dpt);
    cs->blt_zero = (uint8_t)(all_zero != 0U);
    if (wrote_d && cs->ops.on_jit_invalidate) {
        cs->ops.on_jit_invalidate(cs->ops.ctx, min_d, (max_d - min_d) + 2U);
    }
    cs->blit_count++;
    cs_raise_intreq(cs, CS_INT_BLIT);
}

/* ==================== AGA 24-bit Palette Helper ==================== */

static void cs_write_color(amiga_chipset_hle_t *cs, uint32_t color_reg_idx, uint16_t val) {
    uint16_t bplcon3 = cs->custom[0x106U >> 1];
    uint32_t bank = (uint32_t)((bplcon3 >> 13) & 7U);
    uint32_t loct = (uint32_t)((bplcon3 >> 9) & 1U);
    uint32_t idx  = (bank * 32U + (color_reg_idx & 31U)) & 0xFFU;
    uint32_t cur  = cs->palette_aga[idx];

    uint32_t r4 = (uint32_t)((val >> 8) & 0x0FU);
    uint32_t g4 = (uint32_t)((val >> 4) & 0x0FU);
    uint32_t b4 = (uint32_t)(val & 0x0FU);

    if (loct == 0U) {
        uint32_t r = (r4 << 4) | r4;
        uint32_t g = (g4 << 4) | g4;
        uint32_t b = (b4 << 4) | b4;
        cs->palette_aga[idx] = (r << 16) | (g << 8) | b;
    } else {
        uint32_t r = ((cur >> 16) & 0xF0U) | r4;
        uint32_t g = ((cur >> 8)  & 0xF0U) | g4;
        uint32_t b = (cur         & 0xF0U) | b4;
        cs->palette_aga[idx] = (r << 16) | (g << 8) | b;
    }
}

/* ==================== Paula Audio Helper ==================== */

static void cs_paula_reload_ch(amiga_chipset_hle_t *cs, int ch) {
    cs_paula_ch_t *a = &cs->aud[ch];
    uint32_t bytes = (a->len_words == 0U) ? (65536U * 2U) : ((uint32_t)a->len_words * 2U);
    a->cur_ptr     = a->lc;
    a->rem_bytes   = bytes;
    a->phase_16_16 = 0U;
}

static void cs_handle_dmacon_write(amiga_chipset_hle_t *cs, uint16_t w) {
    uint16_t old = cs->dmacon;
    cs->dmacon = cs_apply_setclr(cs->dmacon, w);
    bool old_master = (old & CS_DMA_DMAEN) != 0U;
    bool new_master = (cs->dmacon & CS_DMA_DMAEN) != 0U;
    for (int ch = 0; ch < 4; ch++) {
        uint16_t bit = (uint16_t)(1U << ch);
        bool old_on = old_master && ((old & bit) != 0U);
        bool new_on = new_master && ((cs->dmacon & bit) != 0U);
        if (new_on && !old_on) {
            cs->aud[ch].one_shot = 0U;
            cs_paula_reload_ch(cs, ch);
            cs->aud[ch].active = 1U;
        } else if (!new_on && old_on && !cs->aud[ch].one_shot) {
            cs->aud[ch].active = 0U;
        }
    }
}

/* ==================== Custom Chip $DFF000 Read/Write ==================== */

static uint16_t cs_custom_read16(amiga_chipset_hle_t *cs, uint32_t off) {
    off &= 0x1FEU;
    switch (off) {
        case 0x002U: /* DMACONR */
            return (uint16_t)((cs->dmacon & 0x07FFU) | (cs->blt_zero ? CS_DMA_BZERO : 0U));
        case 0x004U: /* VPOSR (AGA Alice PAL 0x23) */
            return (uint16_t)(0x2300U | (cs->lof ? 0x8000U : 0U) | ((cs->vpos >> 8) & 1U));
        case 0x006U: { /* VHPOSR */
            uint16_t v = (uint16_t)(((cs->vpos & 0xFFU) << 8) | (cs->hpos & 0xFFU));
            cs->hpos = (cs->hpos + 4U) & 0xFFU;
            if (cs->hpos < 4U) {
                cs->vpos = (cs->vpos + 1U) % 312U;
                if (cs->vpos == 0U) cs->lof ^= 1U;
            }
            return v;
        }
        case 0x00AU: /* JOY0DAT (mouse quadrature) */
            return (uint16_t)((((uint32_t)cs->mouse_y & 0xFFU) << 8) | ((uint32_t)cs->mouse_x & 0xFFU));
        case 0x00CU: { /* JOY1DAT (joystick quadrature encoding) */
            uint16_t u = (cs->joy1_dirs & CS_JPF_JOY_UP)    ? 1U : 0U;
            uint16_t d = (cs->joy1_dirs & CS_JPF_JOY_DOWN)  ? 1U : 0U;
            uint16_t l = (cs->joy1_dirs & CS_JPF_JOY_LEFT)  ? 1U : 0U;
            uint16_t r = (cs->joy1_dirs & CS_JPF_JOY_RIGHT) ? 1U : 0U;
            uint16_t b0 = (uint16_t)(r ^ d);
            uint16_t b1 = r;
            uint16_t b8 = (uint16_t)(l ^ u);
            uint16_t b9 = l;
            return (uint16_t)((b9 << 9) | (b8 << 8) | (b1 << 1) | b0);
        }
        case 0x00EU: { /* CLXDAT (read clears) */
            uint16_t v = cs->clxdat;
            cs->clxdat = 0U;
            return v;
        }
        case 0x010U: /* ADKCONR */
            return (uint16_t)(cs->adkcon & 0x7FFFU);
        case 0x012U: /* POT0DAT */
            return cs->custom[0x012U >> 1];
        case 0x014U: /* POT1DAT */
            return cs->custom[0x014U >> 1];
        case 0x016U: { /* POTGOR */
            uint16_t potgo = cs->custom[0x034U >> 1];
            uint16_t val = 0xFF00U;
            /* Bit 10 = RMB/Joy0 button 2 (active low when input) */
            if (!(potgo & (1U << 11))) {
                if (cs->mouse_buttons & 2U) val &= (uint16_t)~(1U << 10);
            } else {
                val = (uint16_t)((val & ~(1U << 10)) | (potgo & (1U << 10)));
            }
            /* Bit 8 = MMB/Joy0 button 3 (active low when input) */
            if (!(potgo & (1U << 9))) {
                if (cs->mouse_buttons & 4U) val &= (uint16_t)~(1U << 8);
            } else {
                val = (uint16_t)((val & ~(1U << 8)) | (potgo & (1U << 8)));
            }
            /* Bit 14 = Joy1 button 2 (blue) */
            if (!(potgo & (1U << 15))) {
                if (cs->joy1_buttons & 2U) val &= (uint16_t)~(1U << 14);
            } else {
                val = (uint16_t)((val & ~(1U << 14)) | (potgo & (1U << 14)));
            }
            /* Bit 12 = Joy1 button 3 (yellow) */
            if (!(potgo & (1U << 13))) {
                if (cs->joy1_buttons & 4U) val &= (uint16_t)~(1U << 12);
            } else {
                val = (uint16_t)((val & ~(1U << 12)) | (potgo & (1U << 12)));
            }
            return val;
        }
        case 0x018U: { /* SERDATR */
            uint16_t v = 0x3000U; /* TBE | TSRE */
            if (cs->ops.on_serial_rx) {
                int ch = cs->ops.on_serial_rx(cs->ops.ctx);
                if (ch >= 0) {
                    v |= (uint16_t)(0x4000U | 0x0100U | ((uint16_t)ch & 0x00FFU));
                    cs_raise_intreq(cs, CS_INT_RBF);
                }
            }
            return v;
        }
        case 0x01AU: /* DSKBYTR */
            return cs->custom[0x01AU >> 1];
        case 0x01CU: /* INTENAR */
            return (uint16_t)(cs->intena & 0x7FFFU);
        case 0x01EU: /* INTREQR */
            return (uint16_t)(cs->intreq & 0x3FFFU);
        case 0x07CU: /* LISAID / DENISEID */
            return 0x00F8U;
        default:
            return cs->custom[off >> 1];
    }
}

static void cs_custom_write16(amiga_chipset_hle_t *cs, uint32_t off, uint16_t val) {
    off &= 0x1FEU;
    cs->custom[off >> 1] = val;

    switch (off) {
        case 0x024U: /* DSKLEN */
            if (val & 0x8000U) {
                uint16_t words = (uint16_t)(val & 0x3FFFU);
                if (cs->dsklen_armed && cs->dsklen_prev == val && words > 0U) {
                    cs->dsklen_armed = 0U;
                    cs_raise_intreq(cs, (uint16_t)(CS_INT_DSKBLK | CS_INT_DSKSYN));
                } else {
                    cs->dsklen_armed = 1U;
                    cs->dsklen_prev  = val;
                }
            } else {
                cs->dsklen_armed = 0U;
            }
            break;
        case 0x02AU: /* VPOSW */
            cs->vpos = (cs->vpos & 0xFFU) | (((uint32_t)val & 1U) << 8);
            cs->lof  = (uint8_t)((val >> 15) & 1U);
            break;
        case 0x02CU: /* VHPOSW */
            cs->vpos = (cs->vpos & 0x100U) | ((uint32_t)(val >> 8) & 0xFFU);
            cs->hpos = (uint32_t)(val & 0xFFU);
            break;
        case 0x030U: /* SERDAT */
            if (cs->ops.on_serial_tx) {
                cs->ops.on_serial_tx(cs->ops.ctx, (uint8_t)(val & 0xFFU));
            }
            cs_raise_intreq(cs, CS_INT_TBE);
            break;
        case 0x036U: { /* JOYTEST */
            int32_t mx = (int32_t)(val & 0xFCU);
            int32_t my = (int32_t)((val >> 8) & 0xFCU);
            cs->mouse_x = (cs->mouse_x & 3) | mx;
            cs->mouse_y = (cs->mouse_y & 3) | my;
            break;
        }
        case 0x058U: { /* BLTSIZE (OCS trigger) */
            uint16_t w = (uint16_t)(val & 0x003FU);
            uint16_t h = (uint16_t)((val >> 6) & 0x03FFU);
            amiga_chipset_hle_exec_blitter(cs, w, h);
            break;
        }
        case 0x05EU: { /* BLTSIZH (ECS trigger) */
            uint16_t w = (uint16_t)(val & 0x07FFU);
            uint16_t h = (uint16_t)(cs->custom[0x05CU >> 1] & 0x7FFFU);
            amiga_chipset_hle_exec_blitter(cs, w, h);
            break;
        }
        case 0x088U: { /* COPJMP1 */
            if ((cs->dmacon & (CS_DMA_DMAEN | CS_DMA_COPEN)) == (CS_DMA_DMAEN | CS_DMA_COPEN)) {
                uint32_t lc = cs_get_ptr_full(cs, 0x080U);
                if (lc != 0U) (void)amiga_chipset_hle_run_copper(cs, lc, 312U, 4096U);
            }
            break;
        }
        case 0x08AU: { /* COPJMP2 */
            if ((cs->dmacon & (CS_DMA_DMAEN | CS_DMA_COPEN)) == (CS_DMA_DMAEN | CS_DMA_COPEN)) {
                uint32_t lc = cs_get_ptr_full(cs, 0x084U);
                if (lc != 0U) (void)amiga_chipset_hle_run_copper(cs, lc, 312U, 4096U);
            }
            break;
        }
        case 0x096U: /* DMACON */
            cs_handle_dmacon_write(cs, val);
            break;
        case 0x09AU: /* INTENA */
            cs->intena = cs_apply_setclr(cs->intena, val);
            break;
        case 0x09CU: /* INTREQ */
            cs->intreq = (uint16_t)(cs_apply_setclr(cs->intreq, val) & 0x3FFFU);
            break;
        case 0x09EU: /* ADKCON */
            cs->adkcon = cs_apply_setclr(cs->adkcon, val);
            break;
        case 0x0A0U: case 0x0A2U: case 0x0B0U: case 0x0B2U:
        case 0x0C0U: case 0x0C2U: case 0x0D0U: case 0x0D2U: {
            int ch = (int)((off - 0x0A0U) >> 4);
            cs->aud[ch].lc = cs_get_ptr_full(cs, 0x0A0U + (uint32_t)(ch << 4));
            break;
        }
        case 0x0A4U: case 0x0B4U: case 0x0C4U: case 0x0D4U: {
            int ch = (int)((off - 0x0A4U) >> 4);
            cs->aud[ch].len_words = val;
            break;
        }
        case 0x0A6U: case 0x0B6U: case 0x0C6U: case 0x0D6U: {
            int ch = (int)((off - 0x0A6U) >> 4);
            cs->aud[ch].per = val;
            break;
        }
        case 0x0A8U: case 0x0B8U: case 0x0C8U: case 0x0D8U: {
            int ch = (int)((off - 0x0A8U) >> 4);
            cs->aud[ch].vol = (val > 64U) ? 64U : val;
            break;
        }
        case 0x0AAU: case 0x0BAU: case 0x0CAU: case 0x0DAU: {
            int ch = (int)((off - 0x0AAU) >> 4);
            cs->aud[ch].dat = val;
            break;
        }
        case 0x0E0U: case 0x0E2U: /* BPL1PTH/L */
            if (cs_get_ptr_full(cs, 0x0E0U) != 0U) cs->bpl_written = 1U;
            break;
        default:
            if (off >= 0x180U && off <= 0x1BEU) {
                cs_write_color(cs, (off - 0x180U) >> 1, val);
            }
            break;
    }
}

uint32_t amiga_chipset_hle_custom_read(amiga_chipset_hle_t *cs, uint32_t off, int size) {
    if (!cs) return 0U;
    if (size == 4) {
        uint16_t hi = cs_custom_read16(cs, off & ~1U);
        uint16_t lo = cs_custom_read16(cs, (off & ~1U) + 2U);
        return ((uint32_t)hi << 16) | (uint32_t)lo;
    }
    uint16_t w = cs_custom_read16(cs, off & ~1U);
    if (size == 1) {
        return (off & 1U) ? (uint32_t)(w & 0xFFU) : (uint32_t)(w >> 8);
    }
    return (uint32_t)w;
}

void amiga_chipset_hle_custom_write(amiga_chipset_hle_t *cs, uint32_t off, int size, uint32_t val) {
    if (!cs) return;
    if (size == 4) {
        cs_custom_write16(cs, off & ~1U, (uint16_t)((val >> 16) & 0xFFFFU));
        cs_custom_write16(cs, (off & ~1U) + 2U, (uint16_t)(val & 0xFFFFU));
        return;
    }
    if (size == 1) {
        uint32_t r = off & ~1U;
        uint16_t cur = cs->custom[(r & 0x1FEU) >> 1];
        if (off & 1U) cur = (uint16_t)((cur & 0xFF00U) | (val & 0xFFU));
        else          cur = (uint16_t)((cur & 0x00FFU) | ((val & 0xFFU) << 8));
        cs_custom_write16(cs, r, cur);
        return;
    }
    cs_custom_write16(cs, off & ~1U, (uint16_t)(val & 0xFFFFU));
}

/* ==================== Copper Interpreter ==================== */

uint32_t amiga_chipset_hle_run_copper(amiga_chipset_hle_t *cs, uint32_t list_addr,
                                      uint32_t stop_vpos, uint32_t max_insns) {
    if (!cs_dma_valid(cs, list_addr, 4U)) return 0U;
    if (max_insns == 0U) max_insns = 4096U;
    bool cdang = (cs->custom[0x02EU >> 1] & 0x0002U) != 0U;
    uint32_t pc = list_addr & 0xFFFFFFFEU;
    uint32_t exec_cnt = 0U;
    bool skip_next = false;

    while (exec_cnt < max_insns && cs_dma_valid(cs, pc, 4U)) {
        uint16_t ir1 = cs_ram_r16(cs, pc);
        uint16_t ir2 = cs_ram_r16(cs, pc + 2U);
        pc += 4U;
        exec_cnt++;

        if ((ir1 & 0x0001U) == 0U) {
            /* MOVE */
            uint32_t reg = (uint32_t)(ir1 & 0x01FEU);
            if (reg < 0x040U) {
                break; /* Illegal register halts Copper */
            }
            if (reg < 0x080U && !cdang) {
                break; /* CDANG=0 protects Blitter/system registers */
            }
            if (skip_next) {
                skip_next = false;
                continue;
            }
            /* Prevent recursive COPJMP loops inside a single Copper run */
            if (reg == 0x088U || reg == 0x08AU) {
                pc = cs_get_ptr_full(cs, (reg == 0x088U) ? 0x080U : 0x084U);
                if (!cs_dma_valid(cs, pc, 4U)) break;
                continue;
            }
            cs_custom_write16(cs, reg, ir2);
        } else {
            /* WAIT or SKIP */
            if (ir1 == 0xFFFFU && ir2 == 0xFFFEU) {
                break; /* End of Copper list */
            }
            uint32_t vp = (uint32_t)((ir1 >> 8) & 0xFFU);
            uint32_t hp = (uint32_t)(ir1 & 0xFEU);
            uint32_t ve = (uint32_t)(((ir2 >> 8) & 0x7FU) | 0x80U);
            uint32_t he = (uint32_t)(ir2 & 0xFEU);
            bool is_skip = (ir2 & 0x0001U) != 0U;

            if (!is_skip) {
                if (vp > stop_vpos) break;
                skip_next = false;
                /* Record beam position at wait target */
                cs->vpos = vp;
                cs->hpos = hp;
            } else {
                uint32_t cv = cs->vpos & ve;
                uint32_t tv = vp & ve;
                uint32_t ch = cs->hpos & he;
                uint32_t th = hp & he;
                skip_next = (cv > tv) || (cv == tv && ch >= th);
            }
        }
    }
    cs->cop_count++;
    return exec_cnt;
}

/* ==================== Denise / Lisa / AGA -> RTG Frame Renderer ==================== */

static inline uint32_t cs_read_bpl_bit(const amiga_chipset_hle_t *cs, uint32_t base_addr, uint32_t bit_idx) {
    uint32_t baddr = cs_dma_pa(cs, base_addr + (bit_idx >> 3));
    if (!cs->ram || baddr >= cs->ram_size) return 0U;
    return (uint32_t)((cs->ram[baddr] >> (7U - (bit_idx & 7U))) & 1U);
}

static void cs_render_sprites_scanline(amiga_chipset_hle_t *cs,
                                       uint32_t *row_rgb, uint8_t *pf_nz,
                                       uint32_t line_y, uint32_t out_w, uint32_t diw_vstrt,
                                       uint32_t diw_hstrt, bool hires) {
    if (!(cs->dmacon & CS_DMA_SPREN)) return;
    uint16_t clxcon  = cs->custom[0x098U >> 1];
    uint16_t clxcon2 = cs->custom[0x10CU >> 1];
    uint8_t  spr_hits[640];
    if (out_w > 640U) out_w = 640U;
    cs_memset(spr_hits, 0, out_w);

    /* Track even/odd sprite pairs (attached 16-color sprites use oddctl bit 7) */
    for (int sp = 7; sp >= 0; sp--) {
        uint32_t pt = cs_get_ptr_full(cs, 0x120U + (uint32_t)(sp * 4));
        if (!cs_dma_valid(cs, pt, 4U)) continue;

        /* Walk sprite DMA control blocks */
        uint32_t guard = 0U;
        while (cs_dma_valid(cs, pt, 4U) && guard++ < 8U) {
            uint16_t pos = cs_ram_r16(cs, pt);
            uint16_t ctl = cs_ram_r16(cs, pt + 2U);
            if (pos == 0U && ctl == 0U) break;

            uint32_t vstart = ((uint32_t)(pos >> 8) & 0xFFU) | (((uint32_t)ctl & 0x04U) << 6);
            uint32_t vstop  = ((uint32_t)(ctl >> 8) & 0xFFU) | (((uint32_t)ctl & 0x02U) << 7);
            if (vstop <= vstart) vstop += 256U;
            uint32_t vbeam  = diw_vstrt + line_y;

            if (vbeam >= vstart && vbeam < vstop) {
                uint32_t hstart = (((uint32_t)pos & 0xFFU) << 1) | ((uint32_t)ctl & 1U);
                int32_t  sx_base = (int32_t)hstart - (int32_t)diw_hstrt;
                if (hires) sx_base *= 2;
                uint32_t row_off = pt + 4U + (vbeam - vstart) * 4U;
                uint16_t d0 = cs_ram_r16(cs, row_off);
                uint16_t d1 = cs_ram_r16(cs, row_off + 2U);

                bool attached = (sp & 1) == 0 && (sp + 1 < 8) && (ctl & 0x80U) != 0U;
                uint16_t odd_d0 = 0U, odd_d1 = 0U;
                if (attached) {
                    uint32_t opt = cs_get_ptr_full(cs, 0x120U + (uint32_t)((sp + 1) * 4));
                    if (cs_dma_valid(cs, opt, 4U)) {
                        uint32_t orow = opt + 4U + (vbeam - vstart) * 4U;
                        odd_d0 = cs_ram_r16(cs, orow);
                        odd_d1 = cs_ram_r16(cs, orow + 2U);
                    }
                }

                uint32_t pal_base = (uint32_t)(16 + (sp / 2) * 4);
                for (uint32_t px = 0; px < 16U; px++) {
                    uint32_t bit = 15U - px;
                    uint32_t ci = ((d0 >> bit) & 1U) | (((d1 >> bit) & 1U) << 1);
                    if (attached) {
                        ci |= (((odd_d0 >> bit) & 1U) << 2) | (((odd_d1 >> bit) & 1U) << 3);
                    }
                    if (ci == 0U) continue;
                    int32_t dx = sx_base + (int32_t)(hires ? (px * 2U) : px);
                    int32_t span = hires ? 2 : 1;
                    for (int k = 0; k < span; k++) {
                        int32_t fx = dx + k;
                        if (fx < 0 || (uint32_t)fx >= out_w) continue;
                        uint32_t grp = (uint32_t)(sp >> 1);
                        if (spr_hits[fx]) {
                            /* Record sprite-to-sprite collision bits in CLXDAT (bits 9..14) */
                            for (uint32_t og = 0; og < 4U; og++) {
                                if (og != grp && (spr_hits[fx] & (1U << og))) {
                                    if ((grp == 0 && og == 1) || (grp == 1 && og == 0)) cs->clxdat |= (1U << 9);
                                    if ((grp == 0 && og == 2) || (grp == 2 && og == 0)) cs->clxdat |= (1U << 10);
                                    if ((grp == 0 && og == 3) || (grp == 3 && og == 0)) cs->clxdat |= (1U << 11);
                                    if ((grp == 1 && og == 2) || (grp == 2 && og == 1)) cs->clxdat |= (1U << 12);
                                    if ((grp == 1 && og == 3) || (grp == 3 && og == 1)) cs->clxdat |= (1U << 13);
                                    if ((grp == 2 && og == 3) || (grp == 3 && og == 2)) cs->clxdat |= (1U << 14);
                                }
                            }
                        }
                        spr_hits[fx] |= (uint8_t)(1U << grp);
                        if (pf_nz[fx]) {
                            cs->clxdat |= (uint16_t)(1U << (1U + grp));
                            if (clxcon || clxcon2) cs->clxdat |= 1U;
                        }
                        uint32_t col = attached ? cs->palette_aga[16U + ci] : cs->palette_aga[pal_base + ci];
                        row_rgb[fx] = 0xFF000000U | (col & 0x00FFFFFFU);
                    }
                }
                break;
            }
            pt += 4U + (vstop - vstart) * 4U;
        }
    }
}

bool amiga_chipset_hle_render_frame(amiga_chipset_hle_t *cs, bool force_present) {
    if (!cs || !cs->rtg_buf || !cs->ram) return false;
    bool bpl_on = ((cs->dmacon & (CS_DMA_DMAEN | CS_DMA_BPLEN)) == (CS_DMA_DMAEN | CS_DMA_BPLEN));
    bool cop_on = ((cs->dmacon & (CS_DMA_DMAEN | CS_DMA_COPEN)) == (CS_DMA_DMAEN | CS_DMA_COPEN));
    bool takeover = (cs->pv_ctl & CS_CTL_RTG_TAKEOVER) != 0U;

    if (!force_present) {
        if (!takeover && !(bpl_on && cs->bpl_written)) {
            cs->rtg_active = 0U;
            return false;
        }
    }

    uint16_t bplcon0 = cs->custom[0x100U >> 1];
    uint16_t bplcon2 = cs->custom[0x104U >> 1];
    uint16_t bplcon3 = cs->custom[0x106U >> 1];
    uint32_t bpu = (uint32_t)(((bplcon0 >> 12) & 7U) | (((bplcon0 >> 4) & 1U) << 3));
    if (bpu > 8U) bpu = 8U;
    bool hires  = (bplcon0 & 0x8000U) != 0U;
    bool ham    = (bplcon0 & 0x0800U) != 0U;
    bool dblpf  = (bplcon0 & 0x0400U) != 0U;
    bool lace   = (bplcon0 & 0x0004U) != 0U;
    bool killehb = (bplcon2 & 0x0200U) != 0U;
    bool pf2pri = (bplcon2 & 0x0040U) != 0U;

    uint32_t out_w = hires ? 640U : 320U;
    uint32_t out_h = lace  ? 512U : 256U;
    if (out_w > cs->rtg_max_w) out_w = cs->rtg_max_w;
    if (out_h > cs->rtg_max_h) out_h = cs->rtg_max_h;

    uint16_t diwstrt = cs->custom[0x08EU >> 1];
    uint32_t diw_vstrt = (uint32_t)((diwstrt >> 8) & 0xFFU);
    uint32_t diw_hstrt = (uint32_t)(diwstrt & 0xFFU);
    int32_t  bpl1mod = (int32_t)(int16_t)cs->custom[0x108U >> 1];
    int32_t  bpl2mod = (int32_t)(int16_t)cs->custom[0x10AU >> 1];

    /* Snapshot live bitplane pointers before per-scanline stepping */
    uint32_t bpl_pt[8];
    for (uint32_t p = 0; p < 8U; p++) {
        bpl_pt[p] = cs_get_ptr_full(cs, 0x0E0U + p * 4U);
    }

    /* Optional Copper scanline split pointer (COP1LC) */
    uint32_t cop_pc = 0U;
    bool cop_done = true;
    uint32_t cop_wait_v = 0U;
    if (cop_on) {
        cop_pc = cs_get_ptr_full(cs, 0x080U);
        if (cs_dma_valid(cs, cop_pc, 4U)) cop_done = false;
    }

    /* Apply optional user Copper pairs submitted via PV_CS_CMD = 5 */
    uint32_t ucop_idx = 0U;
    uint32_t ucop_wait_v = 0U;
    bool ucop_active = (cs->user_cop_count > 0U);

    uint32_t row_bytes = out_w >> 3;
    uint8_t pf_nz[640];
    bool ehb = (!ham && !dblpf && !killehb && bpu == 6U);
    (void)bplcon3;

    for (uint32_t y = 0; y < out_h; y++) {
        uint32_t vbeam = diw_vstrt + (lace ? (y >> 1) : y);

        /* Run Copper instructions due at or before this scanline */
        uint32_t cop_guard = 0U;
        while (!cop_done && vbeam >= cop_wait_v && cop_guard++ < 128U && cs_dma_valid(cs, cop_pc, 4U)) {
            uint16_t ir1 = cs_ram_r16(cs, cop_pc);
            uint16_t ir2 = cs_ram_r16(cs, cop_pc + 2U);
            if ((ir1 & 1U) == 0U) {
                uint32_t reg = (uint32_t)(ir1 & 0x1FEU);
                if (reg < 0x040U) { cop_done = true; break; }
                if (reg >= 0x080U) cs_custom_write16(cs, reg, ir2);
                if (reg >= 0x0E0U && reg < 0x100U) {
                    uint32_t pn = (reg - 0x0E0U) >> 2;
                    bpl_pt[pn] = cs_get_ptr_full(cs, 0x0E0U + pn * 4U);
                }
                cop_pc += 4U;
            } else {
                if (ir1 == 0xFFFFU && ir2 == 0xFFFEU) { cop_done = true; break; }
                if ((ir2 & 1U) == 0U) {
                    cop_wait_v = (uint32_t)((ir1 >> 8) & 0xFFU);
                    if (cop_wait_v > vbeam) break;
                }
                cop_pc += 4U;
            }
        }

        /* Apply user Copper instructions due on this scanline */
        while (ucop_active && ucop_idx < cs->user_cop_count && vbeam >= ucop_wait_v) {
            uint16_t reg = cs->user_cop[ucop_idx].reg;
            uint16_t val = cs->user_cop[ucop_idx].val;
            if (reg & 1U) {
                ucop_wait_v = (uint32_t)((reg >> 8) & 0xFFU);
                ucop_idx++;
                if (ucop_wait_v > vbeam) break;
            } else {
                if (reg >= 0x080U && reg <= 0x1FEU) cs_custom_write16(cs, reg, val);
                ucop_idx++;
            }
        }

        uint32_t *dst = cs->rtg_buf + y * out_w;
        uint32_t bg = 0xFF000000U | (cs->palette_aga[0] & 0x00FFFFFFU);
        if (!bpl_on || bpu == 0U || bpl_pt[0] == 0U) {
            for (uint32_t x = 0; x < out_w; x++) dst[x] = bg;
            continue;
        }

        uint32_t hr = (bg >> 16) & 0xFFU;
        uint32_t hg = (bg >> 8)  & 0xFFU;
        uint32_t hb = bg & 0xFFU;

        for (uint32_t x = 0; x < out_w; x++) {
            uint32_t pen = 0U;
            for (uint32_t p = 0; p < bpu; p++) {
                if (bpl_pt[p] != 0U) {
                    pen |= (cs_read_bpl_bit(cs, bpl_pt[p], x) << p);
                }
            }
            pf_nz[x] = (uint8_t)(pen != 0U);

            if (ham && bpu == 6U) {
                uint32_t cmd = (pen >> 4) & 3U;
                uint32_t dat = pen & 0x0FU;
                if (cmd == 0U) {
                    uint32_t c = cs->palette_aga[dat];
                    hr = (c >> 16) & 0xFFU; hg = (c >> 8) & 0xFFU; hb = c & 0xFFU;
                } else if (cmd == 1U) {
                    hb = (dat << 4) | dat;
                } else if (cmd == 2U) {
                    hr = (dat << 4) | dat;
                } else {
                    hg = (dat << 4) | dat;
                }
                dst[x] = 0xFF000000U | (hr << 16) | (hg << 8) | hb;
            } else if (ham && bpu == 8U) {
                uint32_t cmd = (pen >> 6) & 3U;
                uint32_t dat = pen & 0x3FU;
                if (cmd == 0U) {
                    uint32_t c = cs->palette_aga[dat];
                    hr = (c >> 16) & 0xFFU; hg = (c >> 8) & 0xFFU; hb = c & 0xFFU;
                } else if (cmd == 1U) {
                    hb = (dat << 2) | (dat >> 4);
                } else if (cmd == 2U) {
                    hr = (dat << 2) | (dat >> 4);
                } else {
                    hg = (dat << 2) | (dat >> 4);
                }
                dst[x] = 0xFF000000U | (hr << 16) | (hg << 8) | hb;
            } else if (dblpf) {
                uint32_t pf1 = (pen & 1U) | ((pen & 4U) >> 1) | ((pen & 16U) >> 2);
                uint32_t pf2 = ((pen & 2U) >> 1) | ((pen & 8U) >> 2) | ((pen & 32U) >> 3);
                uint32_t cidx = 0U;
                if (pf2pri) cidx = pf2 ? (8U + pf2) : pf1;
                else        cidx = pf1 ? pf1 : (pf2 ? (8U + pf2) : 0U);
                dst[x] = 0xFF000000U | (cs->palette_aga[cidx] & 0x00FFFFFFU);
            } else if (ehb && pen >= 32U && pen < 64U) {
                uint32_t c = cs->palette_aga[pen - 32U] & 0x00FFFFFFU;
                dst[x] = 0xFF000000U | ((c >> 1) & 0x007F7F7FU);
            } else {
                dst[x] = 0xFF000000U | (cs->palette_aga[pen & 0xFFU] & 0x00FFFFFFU);
            }
        }

        cs_render_sprites_scanline(cs, dst, pf_nz, y, out_w, diw_vstrt, diw_hstrt, hires);

        for (uint32_t p = 0; p < bpu; p++) {
            if (bpl_pt[p] != 0U) {
                int32_t mod = (p & 1U) ? bpl2mod : bpl1mod;
                bpl_pt[p] = (uint32_t)((int32_t)bpl_pt[p] + (int32_t)row_bytes + mod);
            }
        }
    }

    cs->rtg_last_w = out_w;
    cs->rtg_last_h = out_h;
    cs->rtg_active = 1U;
    cs->rtg_frames++;
    if (cs->ops.on_rtg_present) {
        cs->ops.on_rtg_present(cs->ops.ctx, cs->rtg_buf, out_w, out_h);
    }
    return true;
}

/* ==================== Paula 4-Channel Audio Mixer ==================== */

static inline int16_t cs_clamp16(int32_t v) {
    if (v < -32768) return -32768;
    if (v > 32767)  return 32767;
    return (int16_t)v;
}

uint32_t amiga_chipset_hle_mix_audio(amiga_chipset_hle_t *cs, int16_t *out_stereo, uint32_t max_frames) {
    if (!cs || !out_stereo || max_frames == 0U || !(cs->pv_ctl & CS_CTL_PAULA_EN)) return 0U;
    bool any = false;
    for (int ch = 0; ch < 4; ch++) {
        if (cs->aud[ch].active && cs->aud[ch].rem_bytes > 0U && cs->aud[ch].cur_ptr != 0U) {
            any = true;
            break;
        }
    }
    if (!any) return 0U;

    int32_t mvol = (int32_t)(cs->master_vol > 64U ? 64U : cs->master_vol);
    uint32_t steps[4];
    for (int ch = 0; ch < 4; ch++) {
        uint32_t per = cs->aud[ch].per;
        if (per < 64U) per = 64U;
        uint64_t denom = (uint64_t)per * (uint64_t)CS_MIX_RATE_HZ;
        steps[ch] = (uint32_t)(((uint64_t)CS_PAL_CLOCK_HZ << 16) / denom);
        if (steps[ch] == 0U) steps[ch] = 1U;
    }

    for (uint32_t i = 0; i < max_frames; i++) {
        int32_t acc_l = 0, acc_r = 0;
        for (int ch = 0; ch < 4; ch++) {
            cs_paula_ch_t *a = &cs->aud[ch];
            if (!a->active || a->rem_bytes == 0U) continue;
            uint32_t idx = a->phase_16_16 >> 16;
            while (idx >= a->rem_bytes && a->active) {
                idx -= a->rem_bytes;
                cs_raise_intreq(cs, (uint16_t)(CS_INT_AUD0 << ch));
                if (a->one_shot) {
                    a->active = 0U;
                    a->rem_bytes = 0U;
                    break;
                }
                cs_paula_reload_ch(cs, ch);
                if (a->rem_bytes == 0U) { a->active = 0U; break; }
            }
            if (!a->active) continue;
            int8_t s8 = (int8_t)cs_ram_r8(cs, a->cur_ptr + idx);
            a->last_sample = (int32_t)s8;
            int32_t vol = (int32_t)(a->vol > 64U ? 64U : a->vol);
            /* Support ADKCON volume modulation: bit ch (USE0V1..USE2V3) skips direct audio */
            if (cs->adkcon & (1U << ch)) {
                if (ch < 3) {
                    uint16_t mv = (uint16_t)(s8 & 0x7FU);
                    cs->aud[ch + 1].vol = (mv > 64U) ? 64U : mv;
                }
                a->phase_16_16 = (idx << 16) + (a->phase_16_16 & 0xFFFFU) + steps[ch];
                continue;
            }
            /* Scale signed 8-bit (-128..127) * vol (0..64) * 2 -> ~16384 peak per ch */
            int32_t smp = (int32_t)s8 * vol * 2;
            /* Authentic Amiga Paula stereo panning: ch 0 & 3 Left, ch 1 & 2 Right */
            if (ch == 0 || ch == 3) acc_l += smp;
            else                    acc_r += smp;

            a->phase_16_16 = (idx << 16) + (a->phase_16_16 & 0xFFFFU) + steps[ch];
        }
        acc_l = (acc_l * mvol) / 64;
        acc_r = (acc_r * mvol) / 64;
        out_stereo[i * 2U + 0] = cs_clamp16(acc_l);
        out_stereo[i * 2U + 1] = cs_clamp16(acc_r);
    }

    cs->aud_frames += max_frames;
    if (cs->ops.on_audio_pcm) {
        cs->ops.on_audio_pcm(cs->ops.ctx, out_stereo, max_frames, CS_MIX_RATE_HZ);
    }
    return max_frames;
}

/* ==================== Dual CIA-8520 ($BFE001 / $BFD000) ==================== */

uint32_t amiga_chipset_hle_cia_read(amiga_chipset_hle_t *cs, int is_b, uint32_t off, int size) {
    (void)size;
    if (!cs) return 0U;
    cs_cia_t *c = &cs->cia[is_b ? 1 : 0];
    uint32_t reg = (off >> 8) & 0x0FU;
    uint8_t out = 0U;

    switch (reg) {
        case 0x0U: /* PRA */
            if (!is_b) {
                uint8_t in_bits = 0x3CU; /* RDY/TK0/WPRO/CHNG idle high */
                if (!(cs->mouse_buttons & 1U)) in_bits |= 0x40U; /* LMB active low */
                if (!(cs->joy1_buttons & 1U))  in_bits |= 0x80U; /* Joy1 fire active low */
                out = (uint8_t)((c->pra & c->ddra) | (in_bits & (uint8_t)~c->ddra));
            } else {
                out = c->pra;
            }
            break;
        case 0x1U: out = c->prb; break;
        case 0x2U: out = c->ddra; break;
        case 0x3U: out = c->ddrb; break;
        case 0x4U: out = (uint8_t)(c->ta_cnt & 0xFFU); break;
        case 0x5U: out = (uint8_t)((c->ta_cnt >> 8) & 0xFFU); break;
        case 0x6U: out = (uint8_t)(c->tb_cnt & 0xFFU); break;
        case 0x7U: out = (uint8_t)((c->tb_cnt >> 8) & 0xFFU); break;
        case 0x8U: { /* TODLOW (unlatches) */
            uint32_t tv = c->tod_latched ? c->tod_latch : c->tod_cnt;
            c->tod_latched = 0U;
            out = (uint8_t)(tv & 0xFFU);
            break;
        }
        case 0x9U: { /* TODMID */
            uint32_t tv = c->tod_latched ? c->tod_latch : c->tod_cnt;
            out = (uint8_t)((tv >> 8) & 0xFFU);
            break;
        }
        case 0xAU: /* TODHI (latches) */
            c->tod_latch   = c->tod_cnt;
            c->tod_latched = 1U;
            out = (uint8_t)((c->tod_latch >> 16) & 0xFFU);
            break;
        case 0xCU: out = c->sdr; break;
        case 0xDU: /* ICR (read clears pending flags) */
            out = c->icr_data;
            c->icr_data = 0U;
            break;
        case 0xEU: out = c->cra; break;
        case 0xFU: out = c->crb; break;
        default:   out = 0U; break;
    }
    return (uint32_t)out;
}

void amiga_chipset_hle_cia_write(amiga_chipset_hle_t *cs, int is_b, uint32_t off, int size, uint32_t val) {
    (void)size;
    if (!cs) return;
    cs_cia_t *c = &cs->cia[is_b ? 1 : 0];
    uint32_t reg = (off >> 8) & 0x0FU;
    uint8_t b = (uint8_t)(val & 0xFFU);

    switch (reg) {
        case 0x0U: c->pra  = b; break;
        case 0x1U: c->prb  = b; break;
        case 0x2U: c->ddra = b; break;
        case 0x3U: c->ddrb = b; break;
        case 0x4U: c->ta_latch = (uint16_t)((c->ta_latch & 0xFF00U) | b); break;
        case 0x5U:
            c->ta_latch = (uint16_t)((c->ta_latch & 0x00FFU) | ((uint16_t)b << 8));
            if (!(c->cra & 1U)) c->ta_cnt = c->ta_latch;
            break;
        case 0x6U: c->tb_latch = (uint16_t)((c->tb_latch & 0xFF00U) | b); break;
        case 0x7U:
            c->tb_latch = (uint16_t)((c->tb_latch & 0x00FFU) | ((uint16_t)b << 8));
            if (!(c->crb & 1U)) c->tb_cnt = c->tb_latch;
            break;
        case 0x8U:
            if (c->crb & 0x80U) c->tod_alarm = (c->tod_alarm & 0xFFFF00U) | b;
            else { c->tod_cnt = (c->tod_cnt & 0xFFFF00U) | b; c->tod_stopped = 0U; }
            break;
        case 0x9U:
            if (c->crb & 0x80U) c->tod_alarm = (c->tod_alarm & 0xFF00FFU) | ((uint32_t)b << 8);
            else                c->tod_cnt   = (c->tod_cnt & 0xFF00FFU) | ((uint32_t)b << 8);
            break;
        case 0xAU:
            if (c->crb & 0x80U) c->tod_alarm = (c->tod_alarm & 0x00FFFFU) | ((uint32_t)b << 16);
            else { c->tod_cnt = (c->tod_cnt & 0x00FFFFU) | ((uint32_t)b << 16); c->tod_stopped = 1U; }
            break;
        case 0xCU: c->sdr = b; break;
        case 0xDU:
            if (b & 0x80U) c->icr_mask |= (uint8_t)(b & 0x1FU);
            else           c->icr_mask &= (uint8_t)~(b & 0x1FU);
            break;
        case 0xEU:
            c->cra = (uint8_t)(b & ~0x10U); /* LOAD bit self-clears */
            if (b & 0x10U) c->ta_cnt = c->ta_latch;
            break;
        case 0xFU:
            c->crb = (uint8_t)(b & ~0x10U);
            if (b & 0x10U) c->tb_cnt = c->tb_latch;
            break;
        default: break;
    }
}

/* ==================== BattClock RTC ($DC0000) ==================== */

uint32_t amiga_chipset_hle_rtc_read(amiga_chipset_hle_t *cs, uint32_t off, int size) {
    (void)size;
    if (!cs) return 0U;
    uint16_t yr = 2026;
    uint8_t mo = 1, dy = 1, hr = 0, mi = 0, sc = 0, wd = 0;
    if (cs->ops.on_rtc_read) {
        cs->ops.on_rtc_read(cs->ops.ctx, &yr, &mo, &dy, &hr, &mi, &sc, &wd);
    }
    uint32_t y2 = (uint32_t)(yr % 100U);
    uint32_t reg = (off >> 2) & 0x0FU;
    switch (reg) {
        case 0:  return (uint32_t)(sc % 10U);
        case 1:  return (uint32_t)(sc / 10U);
        case 2:  return (uint32_t)(mi % 10U);
        case 3:  return (uint32_t)(mi / 10U);
        case 4:  return (uint32_t)(hr % 10U);
        case 5:  return (uint32_t)(hr / 10U);
        case 6:  return (uint32_t)(dy % 10U);
        case 7:  return (uint32_t)(dy / 10U);
        case 8:  return (uint32_t)(mo % 10U);
        case 9:  return (uint32_t)(mo / 10U);
        case 10: return (uint32_t)(y2 % 10U);
        case 11: return (uint32_t)(y2 / 10U);
        case 12: return (uint32_t)(wd % 7U);
        case 13: return 0x00U; /* CD */
        case 14: return 0x00U; /* CE */
        case 15: return 0x04U; /* CF: 24-hour mode */
        default: return 0U;
    }
}

void amiga_chipset_hle_rtc_write(amiga_chipset_hle_t *cs, uint32_t off, int size, uint32_t val) {
    (void)cs; (void)off; (void)size; (void)val;
}

/* ==================== HID Input Feeds ==================== */

void amiga_chipset_hle_feed_hid_mouse(amiga_chipset_hle_t *cs, int32_t dx, int32_t dy, uint8_t buttons) {
    if (!cs) return;
    cs->mouse_x = (cs->mouse_x + dx) & 0xFF;
    cs->mouse_y = (cs->mouse_y + dy) & 0xFF;
    cs->mouse_buttons = buttons;
}

void amiga_chipset_hle_feed_hid_key(amiga_chipset_hle_t *cs, uint8_t rawkey, uint16_t qualifiers) {
    if (!cs) return;
    bool is_up = (rawkey & 0x80U) != 0U;
    uint8_t code = (uint8_t)(rawkey & 0x7FU);
    cs->key_qualifiers = qualifiers;
    cs->last_rawkey = (uint16_t)rawkey;
    if (is_up) cs->key_bitmap[code >> 5] &= ~(1U << (code & 31U));
    else       cs->key_bitmap[code >> 5] |=  (1U << (code & 31U));

    /* CIA-A SDR format: rotated left 1 with up/down in bit 0, active-low inverted */
    cs->cia[0].sdr = (uint8_t)~(((uint32_t)code << 1) | (is_up ? 1U : 0U));
    cs_cia_raise_icr(cs, 0, 0x08U); /* CIA-A ICR SP */
}

void amiga_chipset_hle_feed_joy1(amiga_chipset_hle_t *cs, uint8_t dirs, uint16_t buttons) {
    if (!cs) return;
    cs->joy1_dirs    = dirs;
    cs->joy1_buttons = buttons;
}

uint32_t amiga_chipset_hle_joyport_state(const amiga_chipset_hle_t *cs, uint32_t port) {
    if (!cs) return CS_JP_TYPE_NOTAVAIL;
    if (port == 0U) {
        uint32_t st = CS_JP_TYPE_MOUSE;
        if (cs->mouse_buttons & 1U) st |= CS_JPF_BUTTON_RED;
        if (cs->mouse_buttons & 2U) st |= CS_JPF_BUTTON_BLUE;
        if (cs->mouse_buttons & 4U) st |= CS_JPF_BUTTON_PLAY;
        st |= ((uint32_t)(cs->mouse_y & 0xFF) << 8) | (uint32_t)(cs->mouse_x & 0xFF);
        return st;
    }
    if (port == 1U) {
        uint32_t st = CS_JP_TYPE_GAMECTLR | (uint32_t)(cs->joy1_dirs & 0x0FU);
        if (cs->joy1_buttons & (1U << 0)) st |= CS_JPF_BUTTON_RED;
        if (cs->joy1_buttons & (1U << 1)) st |= CS_JPF_BUTTON_BLUE;
        if (cs->joy1_buttons & (1U << 2)) st |= CS_JPF_BUTTON_YELLOW;
        if (cs->joy1_buttons & (1U << 3)) st |= CS_JPF_BUTTON_GREEN;
        if (cs->joy1_buttons & (1U << 4)) st |= CS_JPF_BUTTON_FORWARD;
        if (cs->joy1_buttons & (1U << 5)) st |= CS_JPF_BUTTON_REVERSE;
        if (cs->joy1_buttons & (1U << 6)) st |= CS_JPF_BUTTON_PLAY;
        return st;
    }
    return CS_JP_TYPE_NOTAVAIL;
}

/* ==================== Periodic Tick (CIA timers, VBlank, RTG, Paula) ==================== */

static void cs_tick_cia_timers(amiga_chipset_hle_t *cs, int is_b, uint32_t eticks) {
    cs_cia_t *c = &cs->cia[is_b ? 1 : 0];
    if (eticks == 0U) return;

    if (c->cra & 1U) {
        if (eticks >= (uint32_t)c->ta_cnt + 1U) {
            c->ta_cnt = c->ta_latch;
            if (c->cra & 8U) c->cra &= (uint8_t)~1U; /* one-shot */
            cs_cia_raise_icr(cs, is_b, 0x01U);
        } else {
            c->ta_cnt = (uint16_t)(c->ta_cnt - eticks);
        }
    }
    if (c->crb & 1U) {
        if (eticks >= (uint32_t)c->tb_cnt + 1U) {
            c->tb_cnt = c->tb_latch;
            if (c->crb & 8U) c->crb &= (uint8_t)~1U;
            cs_cia_raise_icr(cs, is_b, 0x02U);
        } else {
            c->tb_cnt = (uint16_t)(c->tb_cnt - eticks);
        }
    }
}

void amiga_chipset_hle_tick(amiga_chipset_hle_t *cs, uint64_t now_ms) {
    if (!cs) return;
    if (cs->last_tick_ms == 0ULL) {
        cs->last_tick_ms = now_ms;
        return;
    }
    if (now_ms <= cs->last_tick_ms) return;
    uint64_t dt_u64 = now_ms - cs->last_tick_ms;
    cs->last_tick_ms = now_ms;
    if (dt_u64 > 100ULL) dt_u64 = 100ULL;
    uint32_t dt_ms = (uint32_t)dt_u64;

    /* Advance CIA-A/B timers at PAL E-clock (709,379 Hz) */
    uint64_t total_e = (uint64_t)dt_ms * (uint64_t)CS_CIA_E_CLOCK_HZ + (uint64_t)cs->cia_e_rem;
    uint32_t eticks = (uint32_t)(total_e / 1000ULL);
    cs->cia_e_rem   = (uint32_t)(total_e % 1000ULL);
    cs_tick_cia_timers(cs, 0, eticks);
    cs_tick_cia_timers(cs, 1, eticks);

    /* Advance CIA-B HSync TOD (~15.625 kHz) */
    if (!cs->cia[1].tod_stopped) {
        uint32_t hticks = (dt_ms * 15625U) / 1000U;
        if (hticks == 0U) hticks = 1U;
        uint32_t prev = cs->cia[1].tod_cnt;
        cs->cia[1].tod_cnt = (prev + hticks) & 0x00FFFFFFU;
        if (cs->cia[1].tod_alarm != 0U && prev < cs->cia[1].tod_alarm && cs->cia[1].tod_cnt >= cs->cia[1].tod_alarm) {
            cs_cia_raise_icr(cs, 1, 0x04U);
        }
    }

    /* Advance PAL beam (~312 lines / 20 ms) */
    cs->vpos = (uint32_t)((now_ms * 15625ULL / 1000ULL) % 312ULL);
    cs->hpos = (uint32_t)((now_ms * 227ULL) & 0xFFULL);

    /* 50 Hz PAL VBlank (20 ms) */
    cs->vblank_rem_ms += dt_ms;
    if (cs->vblank_rem_ms >= 20U) {
        cs->vblank_rem_ms %= 20U;
        cs->vblank_count++;
        cs->lof ^= 1U;
        if (!cs->cia[0].tod_stopped) {
            cs->cia[0].tod_cnt = (cs->cia[0].tod_cnt + 1U) & 0x00FFFFFFU;
            if (cs->cia[0].tod_alarm != 0U && cs->cia[0].tod_cnt == cs->cia[0].tod_alarm) {
                cs_cia_raise_icr(cs, 0, 0x04U);
            }
        }
        cs_raise_intreq(cs, CS_INT_VERTB);
        if (cs->pv_ctl & CS_CTL_AUTO_PRESENT) {
            (void)amiga_chipset_hle_render_frame(cs, false);
        }
    }

    /* Mix Paula 4-channel audio in ~20 ms chunks (882 stereo frames @ 44.1 kHz) */
    cs->aud_rem_ms += dt_ms;
    if (cs->aud_rem_ms >= 20U) {
        uint32_t ms = cs->aud_rem_ms;
        cs->aud_rem_ms = 0U;
        uint32_t frames = (ms * CS_MIX_RATE_HZ) / 1000U;
        if (frames > 2048U) frames = 2048U;
        if (frames > 0U) {
            int16_t pcm[2048 * 2];
            (void)amiga_chipset_hle_mix_audio(cs, pcm, frames);
        }
    }
}

/* ==================== PV_CHIPSET ($FF00F000) Control Page ==================== */

uint32_t amiga_chipset_hle_pv_read(amiga_chipset_hle_t *cs, uint32_t off) {
    if (!cs) return 0U;
    switch (off) {
        case PV_CS_CTL: return cs->pv_ctl;
        case PV_CS_STATUS: {
            uint32_t st = 0U;
            for (int ch = 0; ch < 4; ch++) if (cs->aud[ch].active) st |= (1U << ch);
            if (cs->rtg_active) st |= CS_STAT_RTG_ACTIVE;
            uint16_t bplcon0 = cs->custom[0x100U >> 1];
            uint32_t bpu = (uint32_t)(((bplcon0 >> 12) & 7U) | (((bplcon0 >> 4) & 1U) << 3));
            st |= ((bpu & 0x0FU) << CS_STAT_BPL_SHIFT);
            if (cs->cia[0].pra & 0x02U) st |= CS_STAT_LED;
            return st;
        }
        case PV_CS_VBEAM:      return ((cs->vpos & 0xFFFFU) << 16) | (cs->hpos & 0xFFFFU);
        case PV_CS_JOY0:       return amiga_chipset_hle_joyport_state(cs, 0U);
        case PV_CS_JOY1:       return amiga_chipset_hle_joyport_state(cs, 1U);
        case PV_CS_LAST_KEY:   return ((uint32_t)cs->key_qualifiers << 16) | (uint32_t)cs->last_rawkey;
        case PV_CS_KEYMAP0:    return cs->key_bitmap[0];
        case PV_CS_KEYMAP1:    return cs->key_bitmap[1];
        case PV_CS_KEYMAP2:    return cs->key_bitmap[2];
        case PV_CS_KEYMAP3:    return cs->key_bitmap[3];
        case PV_CS_ARG0:       return cs->pv_arg[0];
        case PV_CS_ARG1:       return cs->pv_arg[1];
        case PV_CS_ARG2:       return cs->pv_arg[2];
        case PV_CS_ARG3:       return cs->pv_arg[3];
        case PV_CS_RES:        return cs->pv_res;
        case PV_CS_BLIT_CNT:   return cs->blit_count;
        case PV_CS_COP_CNT:    return cs->cop_count;
        case PV_CS_AUD_FRAMES: return cs->aud_frames;
        case PV_CS_RTG_FRAMES: return cs->rtg_frames;
        default:               return 0U;
    }
}

void amiga_chipset_hle_pv_write(amiga_chipset_hle_t *cs, uint32_t off, uint32_t val) {
    if (!cs) return;
    switch (off) {
        case PV_CS_CTL:  cs->pv_ctl = val; return;
        case PV_CS_ARG0: cs->pv_arg[0] = val; return;
        case PV_CS_ARG1: cs->pv_arg[1] = val; return;
        case PV_CS_ARG2: cs->pv_arg[2] = val; return;
        case PV_CS_ARG3: cs->pv_arg[3] = val; return;
        case PV_CS_CMD:  break;
        default:         return;
    }

    cs->pv_res = 0U;
    switch (val) {
        case CS_CMD_RESET:
            amiga_chipset_hle_reset(cs);
            break;
        case CS_CMD_PRESENT_RTG:
            cs->pv_res = amiga_chipset_hle_render_frame(cs, true) ? 0U : 1U;
            break;
        case CS_CMD_RUN_COPPER: {
            uint32_t lc = cs->pv_arg[0] ? cs->pv_arg[0] : cs_get_ptr_full(cs, 0x080U);
            cs->pv_res = amiga_chipset_hle_run_copper(cs, lc, 312U, 4096U);
            break;
        }
        case CS_CMD_MIX_AUDIO: {
            uint32_t frames = cs->pv_arg[0] ? cs->pv_arg[0] : 882U;
            if (frames > 2048U) frames = 2048U;
            int16_t pcm[2048 * 2];
            cs->pv_res = amiga_chipset_hle_mix_audio(cs, pcm, frames);
            break;
        }
        case CS_CMD_SET_USER_COP: {
            uint32_t pa = cs->pv_arg[0];
            uint32_t n  = cs->pv_arg[1];
            if (n > CS_MAX_USER_COP) n = CS_MAX_USER_COP;
            cs->user_cop_count = 0U;
            if (pa != 0U && cs->ram) {
                for (uint32_t i = 0; i < n && cs_dma_valid(cs, pa + i * 4U, 4U); i++) {
                    cs->user_cop[i].reg = cs_ram_r16(cs, pa + i * 4U);
                    cs->user_cop[i].val = cs_ram_r16(cs, pa + i * 4U + 2U);
                    cs->user_cop_count++;
                }
            }
            cs->pv_res = cs->user_cop_count;
            break;
        }
        case CS_CMD_AUD_PLAY: {
            uint32_t ch  = cs->pv_arg[0] & 3U;
            uint32_t pa  = cs->pv_arg[1];
            uint32_t len = cs->pv_arg[2];
            uint16_t per = (uint16_t)((cs->pv_arg[3] >> 16) & 0xFFFFU);
            uint16_t vol = (uint16_t)(cs->pv_arg[3] & 0xFFFFU);
            if (per < 64U) per = 322U;
            if (vol > 64U) vol = 64U;
            cs->aud[ch].lc          = pa;
            cs->aud[ch].len_words   = (uint16_t)(len >> 1);
            cs->aud[ch].cur_ptr     = pa;
            cs->aud[ch].rem_bytes   = len;
            cs->aud[ch].per         = per;
            cs->aud[ch].vol         = vol;
            cs->aud[ch].phase_16_16 = 0U;
            cs->aud[ch].one_shot    = 1U;
            cs->aud[ch].active      = (pa != 0U && len > 0U) ? 1U : 0U;
            cs->pv_res = cs->aud[ch].active ? 0U : 1U;
            break;
        }
        case CS_CMD_AUD_STOP: {
            uint32_t mask = cs->pv_arg[0] & 0x0FU;
            for (int ch = 0; ch < 4; ch++) {
                if (mask & (1U << ch)) {
                    cs->aud[ch].active = 0U;
                    cs->aud[ch].rem_bytes = 0U;
                }
            }
            break;
        }
        case CS_CMD_AUD_PERVOL: {
            uint32_t mask = cs->pv_arg[0] & 0x0FU;
            uint16_t per  = (uint16_t)((cs->pv_arg[1] >> 16) & 0xFFFFU);
            uint16_t vol  = (uint16_t)(cs->pv_arg[1] & 0xFFFFU);
            if (vol > 64U) vol = 64U;
            for (int ch = 0; ch < 4; ch++) {
                if (mask & (1U << ch)) {
                    if (per >= 64U) cs->aud[ch].per = per;
                    cs->aud[ch].vol = vol;
                }
            }
            break;
        }
        case CS_CMD_SET_MASTER_VOL: {
            uint32_t mv = cs->pv_arg[0];
            cs->master_vol = (uint8_t)(mv > 64U ? 64U : mv);
            break;
        }
        default:
            cs->pv_res = 1U;
            break;
    }
}
