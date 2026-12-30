#include "aixasm.h"
#include <stdio.h>
#include <string.h>

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint32_t rd32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

typedef struct lvo_map { int32_t off; const char *name; } lvo_map_t;
static const lvo_map_t g_lvo_table[] = {
    { -30,  "_LVOOpen/_LVOBltBitMap" },
    { -36,  "_LVOClose" },
    { -42,  "_LVORead" },
    { -48,  "_LVOWrite" },
    { -54,  "_LVOInput" },
    { -60,  "_LVOOutput/_LVOText" },
    { -66,  "_LVOSeek/_LVOCloseScreen" },
    { -72,  "_LVOCloseWindow/_LVODeleteFile" },
    { -84,  "_LVOLock" },
    { -90,  "_LVOUnLock" },
    { -132, "_LVOForbid/_LVOIoErr" },
    { -138, "_LVOPermit" },
    { -198, "_LVOAllocMem/_LVODelay" },
    { -204, "_LVOOpenWindow" },
    { -210, "_LVOFreeMem" },
    { -216, "_LVOAvailMem" },
    { -240, "_LVOAddHead/_LVOMove" },
    { -246, "_LVOAddTail/_LVODraw" },
    { -294, "_LVOFindTask" },
    { -306, "_LVORectFill/_LVOWindowToBack" },
    { -312, "_LVOWindowToFront" },
    { -318, "_LVOWait" },
    { -324, "_LVOSignal" },
    { -342, "_LVOSetAPen" },
    { -366, "_LVOPutMsg" },
    { -372, "_LVOGetMsg" },
    { -378, "_LVOReplyMsg" },
    { -384, "_LVOWaitPort" },
    { -390, "_LVOFindPort" },
    { -408, "_LVOOldOpenLibrary" },
    { -414, "_LVOCloseLibrary" },
    { -444, "_LVOOpenDevice" },
    { -450, "_LVOCloseDevice" },
    { -456, "_LVODoIO" },
    { -552, "_LVOOpenLibrary" },
    { -606, "_LVOOpenWindowTagList" },
    { -612, "_LVOOpenScreenTagList" },
    { -624, "_LVOCopyMem" },
    { -636, "_LVOCacheClearU" },
    { -666, "_LVOCreateMsgPort" },
    { -672, "_LVODeleteMsgPort" },
    { -684, "_LVOAllocVec" },
    { -690, "_LVOFreeVec" },
    { -942, "_LVOWriteChars" },
    { -948, "_LVOPutStr" },
    { -954, "_LVOVPrintf" },
    { 0, NULL }
};

const char *aixasm_lvo_name(const char *lib_hint, int32_t offset) {
    (void)lib_hint;
    if (offset >= 0) return NULL;
    for (int i = 0; g_lvo_table[i].name; i++) {
        if (g_lvo_table[i].off == offset) return g_lvo_table[i].name;
    }
    return NULL;
}

static const char *const g_cc[16] = {
    "t","f","hi","ls","cc","cs","ne","eq","vc","vs","pl","mi","ge","lt","gt","le"
};
static const char *const g_sz[4] = { ".b", ".w", ".l", ".?" };

static int fmt_ea(const uint8_t *buf, size_t len, size_t *pos, uint32_t pc,
                  int mode, int reg, int sz_bytes,
                  aixasm_sym_lookup_fn sym_fn, void *sym_ctx,
                  char *out, size_t cap, char *note, size_t note_cap) {
    size_t p = *pos;
    if (mode == 0) { return snprintf(out, cap, "d%d", reg); }
    if (mode == 1) { return snprintf(out, cap, "a%d", reg); }
    if (mode == 2) { return snprintf(out, cap, "(a%d)", reg); }
    if (mode == 3) { return snprintf(out, cap, "(a%d)+", reg); }
    if (mode == 4) { return snprintf(out, cap, "-(a%d)", reg); }
    if (mode == 5) {
        if (p + 2 > len) return snprintf(out, cap, "?(a%d)", reg);
        int16_t d = (int16_t)rd16(buf + p); p += 2; *pos = p;
        if (reg == 6 && d < 0 && note && note_cap) {
            const char *lv = aixasm_lvo_name(NULL, d);
            if (lv) snprintf(note, note_cap, "; %s", lv);
        }
        if (d < 0) return snprintf(out, cap, "-$%x(a%d)", (unsigned)(-d), reg);
        return snprintf(out, cap, "$%x(a%d)", (unsigned)d, reg);
    }
    if (mode == 6) {
        if (p + 2 > len) return snprintf(out, cap, "?(a%d,x)", reg);
        uint16_t ext = rd16(buf + p); p += 2; *pos = p;
        int xreg = (ext >> 12) & 7;
        char xk = (ext & 0x8000U) ? 'a' : 'd';
        char xs = (ext & 0x0800U) ? 'l' : 'w';
        int sc = 1 << ((ext >> 9) & 3);
        int8_t d = (int8_t)(ext & 0xFFU);
        if (sc > 1) return snprintf(out, cap, "%d(a%d,%c%d.%c*%d)", (int)d, reg, xk, xreg, xs, sc);
        return snprintf(out, cap, "%d(a%d,%c%d.%c)", (int)d, reg, xk, xreg, xs);
    }
    if (mode == 7) {
        if (reg == 0) {
            if (p + 2 > len) return snprintf(out, cap, "?.w");
            int32_t v = (int16_t)rd16(buf + p); p += 2; *pos = p;
            return snprintf(out, cap, "$%x.w", (unsigned)(v & 0xFFFFU));
        }
        if (reg == 1) {
            if (p + 4 > len) return snprintf(out, cap, "?.l");
            uint32_t v = rd32(buf + p); p += 4; *pos = p;
            if (sym_fn) {
                const char *sn = sym_fn(sym_ctx, v);
                if (sn) return snprintf(out, cap, "%s", sn);
            }
            return snprintf(out, cap, "$%08x", v);
        }
        if (reg == 2) {
            if (p + 2 > len) return snprintf(out, cap, "?(pc)");
            uint32_t ext_pc = pc + (uint32_t)p;
            int16_t d = (int16_t)rd16(buf + p); p += 2; *pos = p;
            uint32_t tgt = (uint32_t)((int32_t)ext_pc + d);
            if (sym_fn) {
                const char *sn = sym_fn(sym_ctx, tgt);
                if (sn) return snprintf(out, cap, "%s(pc)", sn);
            }
            return snprintf(out, cap, "$%08x(pc)", tgt);
        }
        if (reg == 3) {
            if (p + 2 > len) return snprintf(out, cap, "?(pc,x)");
            uint32_t ext_pc = pc + (uint32_t)p;
            uint16_t ext = rd16(buf + p); p += 2; *pos = p;
            int xreg = (ext >> 12) & 7;
            char xk = (ext & 0x8000U) ? 'a' : 'd';
            char xs = (ext & 0x0800U) ? 'l' : 'w';
            int sc = 1 << ((ext >> 9) & 3);
            int8_t d = (int8_t)(ext & 0xFFU);
            uint32_t tgt = (uint32_t)((int32_t)ext_pc + d);
            if (sc > 1) return snprintf(out, cap, "$%08x(pc,%c%d.%c*%d)", tgt, xk, xreg, xs, sc);
            return snprintf(out, cap, "$%08x(pc,%c%d.%c)", tgt, xk, xreg, xs);
        }
        if (reg == 4) {
            if (sz_bytes == 4) {
                if (p + 4 > len) return snprintf(out, cap, "#?");
                uint32_t v = rd32(buf + p); p += 4; *pos = p;
                return snprintf(out, cap, "#$%x", v);
            }
            if (p + 2 > len) return snprintf(out, cap, "#?");
            uint16_t v = rd16(buf + p); p += 2; *pos = p;
            if (sz_bytes == 1) v &= 0xFFU;
            return snprintf(out, cap, "#$%x", (unsigned)v);
        }
    }
    return snprintf(out, cap, "dc.w");
}

static const char *creg_name(uint16_t cr) {
    switch (cr) {
        case 0x000: return "sfc";
        case 0x001: return "dfc";
        case 0x002: return "cacr";
        case 0x003: return "tc";
        case 0x004: return "itt0";
        case 0x005: return "itt1";
        case 0x006: return "dtt0";
        case 0x007: return "dtt1";
        case 0x008: return "buscr";
        case 0x800: return "usp";
        case 0x801: return "vbr";
        case 0x803: return "msp";
        case 0x804: return "isp";
        case 0x806: return "urp";
        case 0x807: return "srp";
        case 0x808: return "pcr";
        default:    return "creg";
    }
}

static void fmt_movem_mask(uint16_t mask, int predec, char *out, size_t cap) {
    size_t o = 0;
    out[0] = 0;
    int first = 1;
    for (int i = 0; i < 16 && o + 6 < cap; i++) {
        int bit = predec ? (15 - i) : i;
        if (mask & (1U << bit)) {
            if (!first) out[o++] = '/';
            o += (size_t)snprintf(out + o, cap - o, "%c%d", (i < 8) ? 'd' : 'a', i & 7);
            first = 0;
        }
    }
    if (first) snprintf(out, cap, "#$0");
}

int aixasm_disasm_one(const uint8_t *buf, size_t len, uint32_t pc,
                      aixasm_sym_lookup_fn sym_fn, void *sym_ctx,
                      char *out, size_t out_cap) {
    if (!buf || len < 2 || !out || out_cap == 0) return 0;
    uint16_t op = rd16(buf);
    size_t pos = 2;
    uint32_t grp = (op >> 12) & 0xFU;
    char ea1[64] = "", ea2[64] = "", note[64] = "";

    /* Exact single-word control opcodes */
    if (op == 0x4E71U) { snprintf(out, out_cap, "nop"); return 2; }
    if (op == 0x4E75U) { snprintf(out, out_cap, "rts"); return 2; }
    if (op == 0x4E73U) { snprintf(out, out_cap, "rte"); return 2; }
    if (op == 0x4E77U) { snprintf(out, out_cap, "rtr"); return 2; }
    if (op == 0x4E70U) { snprintf(out, out_cap, "reset"); return 2; }
    if (op == 0x4E76U) { snprintf(out, out_cap, "trapv"); return 2; }
    if (op == 0x4AFCU) { snprintf(out, out_cap, "illegal"); return 2; }
    if (op == 0x4E72U && pos + 2 <= len) {
        snprintf(out, out_cap, "stop    #$%04x", rd16(buf + pos)); return 4;
    }
    if (op == 0x46FCU && pos + 2 <= len) {
        snprintf(out, out_cap, "move.w  #$%04x,sr", rd16(buf + pos)); return 4;
    }
    if (op == 0x44FCU && pos + 2 <= len) {
        snprintf(out, out_cap, "move.w  #$%04x,ccr", rd16(buf + pos)); return 4;
    }
    if ((op & 0xFFF0U) == 0x4E40U) {
        snprintf(out, out_cap, "trap    #%d", op & 0xFU); return 2;
    }
    if ((op & 0xFFF8U) == 0x4E50U && pos + 2 <= len) {
        snprintf(out, out_cap, "link.w  a%d,#%d", op & 7, (int)(int16_t)rd16(buf + pos)); return 4;
    }
    if ((op & 0xFFF8U) == 0x4E58U) {
        snprintf(out, out_cap, "unlk    a%d", op & 7); return 2;
    }
    if ((op & 0xFFFEU) == 0x4E7AU && pos + 2 <= len) {
        uint16_t ext = rd16(buf + pos); pos += 2;
        int rn = (ext >> 12) & 7;
        char rk = (ext & 0x8000U) ? 'a' : 'd';
        const char *cr = creg_name(ext & 0x0FFFU);
        if (op & 1) snprintf(out, out_cap, "movec   %c%d,%s", rk, rn, cr);
        else        snprintf(out, out_cap, "movec   %s,%c%d", cr, rk, rn);
        return (int)pos;
    }
    if ((op & 0xFFF0U) == 0xF400U || (op & 0xFFF0U) == 0xF440U ||
        (op & 0xFFF0U) == 0xF480U || (op & 0xFFF0U) == 0xF4C0U ||
        (op & 0xFF00U) == 0xF400U) {
        int kind = (op >> 5) & 1;
        int cache = (op >> 6) & 3;
        int scope = (op >> 3) & 3;
        static const char *const cn[4] = { "nc", "dc", "ic", "bc" };
        static const char *const sn[4] = { "?", "l", "p", "a" };
        if (scope == 3) snprintf(out, out_cap, "%s%s  %s", kind ? "cpush" : "cinv", sn[scope], cn[cache]);
        else snprintf(out, out_cap, "%s%s  %s,(a%d)", kind ? "cpush" : "cinv", sn[scope], cn[cache], op & 7);
        return 2;
    }
    if ((op & 0xFFE0U) == 0xF500U) {
        int m = (op >> 3) & 3;
        if (m == 0) snprintf(out, out_cap, "pflushn (a%d)", op & 7);
        else if (m == 1) snprintf(out, out_cap, "pflush  (a%d)", op & 7);
        else if (m == 2) snprintf(out, out_cap, "pflushan");
        else snprintf(out, out_cap, "pflusha");
        return 2;
    }
    if ((op & 0xFFF8U) == 0xF620U && pos + 2 <= len) {
        uint16_t ext = rd16(buf + pos); pos += 2;
        snprintf(out, out_cap, "move16  (a%d)+,(a%d)+", op & 7, (ext >> 12) & 7);
        return (int)pos;
    }
    if (op == 0xF800U && pos + 2 <= len) {
        snprintf(out, out_cap, "lpstop  #$%04x", rd16(buf + pos)); return 4;
    }

    /* F-Line FPU (0xF2xx) */
    if ((op & 0xFF80U) == 0xF280U && (op & 0x0040U) == 0) {
        static const char *const fcc[32] = {
            "f","eq","ogt","oge","olt","ole","ogl","or","un","ueq","ugt","uge","ult","ule","ne","t",
            "sf","seq","gt","ge","lt","le","gl","gle","ngle","ngl","nle","nlt","nge","ngt","sne","st"
        };
        int cond = op & 0x1FU;
        int is_l = (op & 0x0040U) != 0;
        if (pos + 2 <= len) {
            int16_t d = (int16_t)rd16(buf + pos);
            uint32_t tgt = (uint32_t)((int32_t)(pc + 2) + d);
            (void)is_l;
            if (op == 0xF280U && d == 0) snprintf(out, out_cap, "fnop");
            else snprintf(out, out_cap, "fb%s.w  $%08x", fcc[cond], tgt);
            return 4;
        }
    }
    if ((op & 0xFFC0U) == 0xF200U && pos + 2 <= len) {
        uint16_t cmd = rd16(buf + pos); pos += 2;
        int rmf = (cmd >> 14) & 1;
        int dir_to_mem = ((cmd >> 13) & 1) && rmf;
        int fmt = (cmd >> 10) & 7;
        int dst = (cmd >> 7) & 7;
        int fop = cmd & 0x7FU;
        static const char *const fmts[8] = { ".l",".s",".x",".p",".w",".d",".b",".p" };
        static const int fsz[8] = { 4, 4, 12, 12, 2, 8, 1, 12 };
        const char *fn = "fmove";
        if (fop == 0x00) fn = "fmove";
        else if (fop == 0x01) fn = "fint";
        else if (fop == 0x03) fn = "fintrz";
        else if (fop == 0x04) fn = "fsqrt";
        else if (fop == 0x18) fn = "fabs";
        else if (fop == 0x1A) fn = "fneg";
        else if (fop == 0x20) fn = "fdiv";
        else if (fop == 0x22) fn = "fadd";
        else if (fop == 0x23) fn = "fmul";
        else if (fop == 0x28) fn = "fsub";
        else if (fop == 0x38) fn = "fcmp";
        else if (fop == 0x3A) fn = "ftst";
        if (!rmf) {
            int src = fmt;
            if (fop == 0x3A) snprintf(out, out_cap, "ftst.x  fp%d", src);
            else snprintf(out, out_cap, "%-7s fp%d,fp%d", fn, src, dst);
            return (int)pos;
        }
        int ea_mode = (op >> 3) & 7, ea_reg = op & 7;
        if (dir_to_mem) {
            fmt_ea(buf, len, &pos, pc, ea_mode, ea_reg, fsz[fmt], sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "fmove%s fp%d,%s", fmts[fmt], dst, ea1);
        } else {
            fmt_ea(buf, len, &pos, pc, ea_mode, ea_reg, fsz[fmt], sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "%s%s  %s,fp%d", fn, fmts[fmt], ea1, dst);
        }
        return (int)pos;
    }

    /* MOVEQ (0x7xxx) */
    if (grp == 7 && ((op & 0x0100U) == 0)) {
        int8_t imm = (int8_t)(op & 0xFFU);
        snprintf(out, out_cap, "moveq   #%d,d%d", (int)imm, (op >> 9) & 7);
        return 2;
    }

    /* MOVE / MOVEA (groups 1, 2, 3) */
    if (grp >= 1 && grp <= 3) {
        int sz = (grp == 1) ? 0 : (grp == 3) ? 1 : 2;
        int szb = (sz == 0) ? 1 : (sz == 1) ? 2 : 4;
        int sm = (op >> 3) & 7, sr = op & 7;
        int dm = (op >> 6) & 7, dr = (op >> 9) & 7;
        fmt_ea(buf, len, &pos, pc, sm, sr, szb, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
        fmt_ea(buf, len, &pos, pc, dm, dr, szb, sym_fn, sym_ctx, ea2, sizeof(ea2), note, sizeof(note));
        snprintf(out, out_cap, "%s%s  %s,%s%s%s", (dm == 1) ? "movea" : "move", g_sz[sz],
                 ea1, ea2, note[0] ? "  " : "", note);
        return (int)pos;
    }

    /* Branches Bcc / BRA / BSR (group 6) */
    if (grp == 6) {
        uint32_t cc = (op >> 8) & 0xFU;
        const char *mn = (cc == 0) ? "bra" : (cc == 1) ? "bsr" : g_cc[cc];
        char mnbuf[8];
        if (cc >= 2) snprintf(mnbuf, sizeof(mnbuf), "b%s", mn);
        else snprintf(mnbuf, sizeof(mnbuf), "%s", mn);
        int8_t d8 = (int8_t)(op & 0xFFU);
        int32_t disp = d8;
        const char *sfx = ".s";
        if (d8 == 0 && pos + 2 <= len) { disp = (int16_t)rd16(buf + pos); pos += 2; sfx = ".w"; }
        else if (d8 == -1 && pos + 4 <= len) { disp = (int32_t)rd32(buf + pos); pos += 4; sfx = ".l"; }
        uint32_t tgt = (uint32_t)((int32_t)(pc + 2) + disp);
        if (sym_fn) {
            const char *sn = sym_fn(sym_ctx, tgt);
            if (sn) { snprintf(out, out_cap, "%s%s   %s", mnbuf, sfx, sn); return (int)pos; }
        }
        snprintf(out, out_cap, "%s%s   $%08x", mnbuf, sfx, tgt);
        return (int)pos;
    }

    /* Group 4 (LEA, PEA, JMP, JSR, CLR, TST, NEG, NOT, SWAP, EXT, EXTB, MOVEM, MULS.L, DIVS.L) */
    if (grp == 4) {
        int m = (op >> 3) & 7, r = op & 7;
        if ((op & 0xF1C0U) == 0x41C0U) {
            fmt_ea(buf, len, &pos, pc, m, r, 4, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "lea     %s,a%d", ea1, (op >> 9) & 7);
            return (int)pos;
        }
        if ((op & 0xFFC0U) == 0x4840U && m != 0) {
            fmt_ea(buf, len, &pos, pc, m, r, 4, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "pea     %s", ea1);
            return (int)pos;
        }
        if ((op & 0xFFF8U) == 0x4840U) { snprintf(out, out_cap, "swap    d%d", r); return 2; }
        if ((op & 0xFFF8U) == 0x4880U) { snprintf(out, out_cap, "ext.w   d%d", r); return 2; }
        if ((op & 0xFFF8U) == 0x48C0U) { snprintf(out, out_cap, "ext.l   d%d", r); return 2; }
        if ((op & 0xFFF8U) == 0x49C0U) { snprintf(out, out_cap, "extb.l  d%d", r); return 2; }
        if ((op & 0xFFC0U) == 0x4E80U || (op & 0xFFC0U) == 0x4EC0U) {
            fmt_ea(buf, len, &pos, pc, m, r, 4, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "%s     %s%s%s", (op & 0x40U) ? "jmp" : "jsr", ea1,
                     note[0] ? "  " : "", note);
            return (int)pos;
        }
        if ((op & 0xFFC0U) == 0x4C00U && pos + 2 <= len) {
            uint16_t ext = rd16(buf + pos); pos += 2;
            fmt_ea(buf, len, &pos, pc, m, r, 4, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "mul%c.l  %s,d%d", (ext & 0x0800U) ? 's' : 'u', ea1, (ext >> 12) & 7);
            return (int)pos;
        }
        if ((op & 0xFFC0U) == 0x4C40U && pos + 2 <= len) {
            uint16_t ext = rd16(buf + pos); pos += 2;
            fmt_ea(buf, len, &pos, pc, m, r, 4, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "div%c.l  %s,d%d", (ext & 0x0800U) ? 's' : 'u', ea1, (ext >> 12) & 7);
            return (int)pos;
        }
        if (((op & 0xFF80U) == 0x4880U || (op & 0xFF80U) == 0x4C80U) && m >= 2 && pos + 2 <= len) {
            int to_reg = (op & 0x0400U) != 0;
            const char *szs = (op & 0x0040U) ? ".l" : ".w";
            uint16_t mask = rd16(buf + pos); pos += 2;
            char ml[64];
            fmt_movem_mask(mask, (!to_reg && m == 4), ml, sizeof(ml));
            fmt_ea(buf, len, &pos, pc, m, r, 4, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            if (to_reg) snprintf(out, out_cap, "movem%s %s,%s", szs, ea1, ml);
            else        snprintf(out, out_cap, "movem%s %s,%s", szs, ml, ea1);
            return (int)pos;
        }
        int sz = (op >> 6) & 3;
        int szb = (sz == 0) ? 1 : (sz == 1) ? 2 : 4;
        if ((op & 0xFF00U) == 0x4200U && sz < 3) {
            fmt_ea(buf, len, &pos, pc, m, r, szb, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "clr%s   %s", g_sz[sz], ea1); return (int)pos;
        }
        if ((op & 0xFF00U) == 0x4A00U && sz < 3) {
            fmt_ea(buf, len, &pos, pc, m, r, szb, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "tst%s   %s", g_sz[sz], ea1); return (int)pos;
        }
        if ((op & 0xFF00U) == 0x4400U && sz < 3) {
            fmt_ea(buf, len, &pos, pc, m, r, szb, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "neg%s   %s", g_sz[sz], ea1); return (int)pos;
        }
        if ((op & 0xFF00U) == 0x4600U && sz < 3) {
            fmt_ea(buf, len, &pos, pc, m, r, szb, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "not%s   %s", g_sz[sz], ea1); return (int)pos;
        }
    }

    /* Group 5 (ADDQ, SUBQ, Scc, DBcc) */
    if (grp == 5) {
        int m = (op >> 3) & 7, r = op & 7;
        int sz = (op >> 6) & 3;
        if (sz == 3) {
            int cc = (op >> 8) & 0xFU;
            if (m == 1 && pos + 2 <= len) {
                int16_t d = (int16_t)rd16(buf + pos); pos += 2;
                uint32_t tgt = (uint32_t)((int32_t)(pc + 2) + d);
                snprintf(out, out_cap, "db%s   d%d,$%08x", (cc == 1) ? "ra" : g_cc[cc], r, tgt);
                return (int)pos;
            }
            fmt_ea(buf, len, &pos, pc, m, r, 1, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "s%s     %s", g_cc[cc], ea1);
            return (int)pos;
        }
        int q = (op >> 9) & 7; if (!q) q = 8;
        int szb = (sz == 0) ? 1 : (sz == 1) ? 2 : 4;
        fmt_ea(buf, len, &pos, pc, m, r, szb, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
        snprintf(out, out_cap, "%s%s  #%d,%s", (op & 0x0100U) ? "subq" : "addq", g_sz[sz], q, ea1);
        return (int)pos;
    }

    /* Groups 8/9/B/C/D (OR, SUB, CMP/EOR, AND/EXG, ADD) */
    if (grp == 8 || grp == 9 || grp == 0xBU || grp == 0xCU || grp == 0xDU) {
        int dn = (op >> 9) & 7;
        int opm = (op >> 6) & 7;
        int m = (op >> 3) & 7, r = op & 7;
        const char *mn = (grp == 8) ? "or" : (grp == 9) ? "sub" : (grp == 0xB) ? "cmp" :
                         (grp == 0xC) ? "and" : "add";
        if ((grp == 9 || grp == 0xB || grp == 0xD) && (opm == 3 || opm == 7)) {
            int szb = (opm == 3) ? 2 : 4;
            fmt_ea(buf, len, &pos, pc, m, r, szb, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "%sa%s  %s,a%d", mn, (opm == 3) ? ".w" : ".l", ea1, dn);
            return (int)pos;
        }
        if (grp == 0xCU && (opm == 3 || opm == 7)) {
            fmt_ea(buf, len, &pos, pc, m, r, 2, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "mul%c.w  %s,d%d", (opm == 7) ? 's' : 'u', ea1, dn);
            return (int)pos;
        }
        if (grp == 8 && (opm == 3 || opm == 7)) {
            fmt_ea(buf, len, &pos, pc, m, r, 2, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "div%c.w  %s,d%d", (opm == 7) ? 's' : 'u', ea1, dn);
            return (int)pos;
        }
        int sz = opm & 3;
        if (sz < 3) {
            int szb = (sz == 0) ? 1 : (sz == 1) ? 2 : 4;
            fmt_ea(buf, len, &pos, pc, m, r, szb, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            if (grp == 0xBU && (opm & 4))
                snprintf(out, out_cap, "eor%s   d%d,%s", g_sz[sz], dn, ea1);
            else if (opm & 4)
                snprintf(out, out_cap, "%s%s   d%d,%s", mn, g_sz[sz], dn, ea1);
            else
                snprintf(out, out_cap, "%s%s   %s,d%d", mn, g_sz[sz], ea1, dn);
            return (int)pos;
        }
    }

    /* Group E (Shifts / Rotates & Bitfields BF*) */
    if (grp == 0xEU) {
        if ((op & 0xF8C0U) == 0xE8C0U && pos + 2 <= len) {
            uint16_t ext = rd16(buf + pos); pos += 2;
            static const char *const bfn[8] = { "bftst","bfextu","bfchg","bfexts","bfclr","bfffo","bfset","bfins" };
            int bi = (op >> 8) & 7;
            fmt_ea(buf, len, &pos, pc, (op >> 3) & 7, op & 7, 4, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            int off = (ext >> 6) & 31, wid = ext & 31;
            if (bi == 1 || bi == 3 || bi == 5)
                snprintf(out, out_cap, "%-7s %s{%d:%d},d%d", bfn[bi], ea1, off, wid ? wid : 32, (ext >> 12) & 7);
            else if (bi == 7)
                snprintf(out, out_cap, "%-7s d%d,%s{%d:%d}", bfn[bi], (ext >> 12) & 7, ea1, off, wid ? wid : 32);
            else
                snprintf(out, out_cap, "%-7s %s{%d:%d}", bfn[bi], ea1, off, wid ? wid : 32);
            return (int)pos;
        }
        static const char *const sh[4] = { "as","ls","rox","ro" };
        int sz = (op >> 6) & 3;
        if (sz < 3) {
            int kind = (op >> 3) & 3;
            int dir = (op >> 8) & 1;
            int cnt = (op >> 9) & 7;
            if ((op & 0x20U) == 0) { if (!cnt) cnt = 8; snprintf(out, out_cap, "%s%c%s   #%d,d%d", sh[kind], dir ? 'l' : 'r', g_sz[sz], cnt, op & 7); }
            else snprintf(out, out_cap, "%s%c%s   d%d,d%d", sh[kind], dir ? 'l' : 'r', g_sz[sz], cnt, op & 7);
            return 2;
        }
    }

    /* Group 0 (Immediate ORI/ANDI/SUBI/ADDI/EORI/CMPI & BTST/BCHG/BCLR/BSET) */
    if (grp == 0) {
        int m = (op >> 3) & 7, r = op & 7;
        int top = (op >> 8) & 0xFU;
        if (top == 0 || top == 2 || top == 4 || top == 6 || top == 10 || top == 12) {
            static const char *const inames[13] = { "ori","","andi","","subi","","addi","","","","eori","","cmpi" };
            int sz = (op >> 6) & 3;
            if (sz < 3) {
                int szb = (sz == 0) ? 1 : (sz == 1) ? 2 : 4;
                uint32_t imm = 0;
                if (szb == 4 && pos + 4 <= len) { imm = rd32(buf + pos); pos += 4; }
                else if (pos + 2 <= len) { imm = rd16(buf + pos); pos += 2; if (szb == 1) imm &= 0xFFU; }
                fmt_ea(buf, len, &pos, pc, m, r, szb, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
                snprintf(out, out_cap, "%s%s  #$%x,%s", inames[top], g_sz[sz], imm, ea1);
                return (int)pos;
            }
        }
        if (top == 8 && pos + 2 <= len) {
            static const char *const bn[4] = { "btst","bchg","bclr","bset" };
            uint16_t bit = rd16(buf + pos) & 0xFFU; pos += 2;
            fmt_ea(buf, len, &pos, pc, m, r, 1, sym_fn, sym_ctx, ea1, sizeof(ea1), note, sizeof(note));
            snprintf(out, out_cap, "%s    #%u,%s", bn[(op >> 6) & 3], bit, ea1);
            return (int)pos;
        }
    }

    snprintf(out, out_cap, "dc.w    $%04x", op);
    return 2;
}

int aixasm_disasm_block(const uint8_t *buf, size_t len, uint32_t base_pc,
                        int max_insns, aixasm_sym_lookup_fn sym_fn, void *sym_ctx,
                        char *out, size_t out_cap) {
    if (!buf || !out || out_cap == 0) return 0;
    out[0] = 0;
    size_t off = 0, o = 0;
    int n = 0;
    while (off + 2 <= len && n < max_insns && o + 96 < out_cap) {
        char mnem[96];
        int step = aixasm_disasm_one(buf + off, len - off, base_pc + (uint32_t)off,
                                     sym_fn, sym_ctx, mnem, sizeof(mnem));
        if (step <= 0) break;
        const char *sn = sym_fn ? sym_fn(sym_ctx, base_pc + (uint32_t)off) : NULL;
        if (sn && o + 56 < out_cap) {
            o += (size_t)snprintf(out + o, out_cap - o, "%s:\n", sn);
        }
        o += (size_t)snprintf(out + o, out_cap - o, "%08X: ", base_pc + (uint32_t)off);
        int shown = (step > 6) ? 6 : step;
        for (int b = 0; b < 6; b++) {
            if (b < shown) o += (size_t)snprintf(out + o, out_cap - o, "%02X", buf[off + (size_t)b]);
            else o += (size_t)snprintf(out + o, out_cap - o, "  ");
            if (b & 1) o += (size_t)snprintf(out + o, out_cap - o, " ");
        }
        o += (size_t)snprintf(out + o, out_cap - o, "%s\n", mnem);
        off += (size_t)step;
        n++;
    }
    return n;
}

int aixasm_disasm_to_source(const uint8_t *buf, size_t len, uint32_t base_pc,
                            int max_insns, char *out, size_t out_cap) {
    if (!buf || !out || out_cap == 0) return 0;
    size_t o = 0, off = 0;
    o += (size_t)snprintf(out + o, out_cap - o,
        "; Disassembled by AmI x64 Asm 1.0 (MC68060)\n"
        "        INCLUDE \"exec/exec_lib.i\"\n"
        "        INCLUDE \"dos/dos_lib.i\"\n"
        "        ORG     $%08X\n\nstart:\n", base_pc);
    int n = 0;
    while (off + 2 <= len && n < max_insns && o + 96 < out_cap) {
        char mnem[96];
        int step = aixasm_disasm_one(buf + off, len - off, base_pc + (uint32_t)off,
                                     NULL, NULL, mnem, sizeof(mnem));
        if (step <= 0) break;
        o += (size_t)snprintf(out + o, out_cap - o, "        %s\n", mnem);
        off += (size_t)step;
        n++;
    }
    o += (size_t)snprintf(out + o, out_cap - o, "        END\n");
    return (int)o;
}
