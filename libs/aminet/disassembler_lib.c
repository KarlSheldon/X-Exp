/* Clean-room disassembler.library v40.5 (on-disk Amiga Hunk shared library).
 * Exact public disassembler_lib.fd ABI (bias -66: 6 reserved slots -30..-60,
 * -66 Disassemble(a0), -72 FindStartPosition(a0,d0,d1)).
 * 0 B ROM cost — staged into SYS:Libs/disassembler.library.
 */
#include "aminet_lib_common.h"

struct DisData {
    APTR  ds_From;
    APTR  ds_UpTo;
    APTR  ds_PC;
    APTR  ds_PutProc;
    APTR  ds_UserData;
    APTR  ds_UserBase;
    UWORD ds_Truncate;
    UWORD ds_reserved;
};

struct Library *dis_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 40;
    lib->lib_Revision = 5;
    return lib;
}

/* Amiga PutProc callback ABI: d0=char, a1=a3=UserData, a4=UserBase */
static void dis_call_put(APTR proc, UBYTE ch, APTR udata, APTR ubase) {
    if (!proc) return;
    __asm__ volatile (
        "movem.l %%d2-%%d7/%%a2-%%a6, -(%%sp)\n"
        "move.l  %0, %%a0\n"
        "moveq   #0, %%d0\n"
        "move.b  %1, %%d0\n"
        "move.l  %2, %%a1\n"
        "move.l  %2, %%a3\n"
        "move.l  %3, %%a4\n"
        "jsr     (%%a0)\n"
        "movem.l (%%sp)+, %%d2-%%d7/%%a2-%%a6\n"
        :
        : "g"(proc), "g"(ch), "g"(udata), "g"(ubase)
        : "d0", "d1", "a0", "a1", "cc", "memory"
    );
}

static void dis_emit_str(struct DisData *dd, const char *s, int *col) {
    while (*s) {
        if (dd->ds_Truncate && *col >= dd->ds_Truncate) break;
        dis_call_put(dd->ds_PutProc, (UBYTE)*s++, dd->ds_UserData, dd->ds_UserBase);
        (*col)++;
    }
}

static void dis_fmt_hex(char *out, ULONG val, int digits) {
    static const char hx[] = "0123456789ABCDEF";
    for (int i = digits - 1; i >= 0; i--) { out[i] = hx[val & 0xFU]; val >>= 4; }
    out[digits] = '\0';
}

static void dis_fmt_ea(char *out, int mode, int reg, const UWORD **pc, int sz) {
    char hb[12];
    switch (mode) {
        case 0: out[0] = 'D'; out[1] = (char)('0' + reg); out[2] = '\0'; break;
        case 1: out[0] = 'A'; out[1] = (char)('0' + reg); out[2] = '\0'; break;
        case 2: out[0] = '('; out[1] = 'A'; out[2] = (char)('0' + reg); out[3] = ')'; out[4] = '\0'; break;
        case 3: out[0] = '('; out[1] = 'A'; out[2] = (char)('0' + reg); out[3] = ')'; out[4] = '+'; out[5] = '\0'; break;
        case 4: out[0] = '-'; out[1] = '('; out[2] = 'A'; out[3] = (char)('0' + reg); out[4] = ')'; out[5] = '\0'; break;
        case 5: {
            WORD disp = (WORD)*(*pc)++;
            am_strcpy(out, "$"); dis_fmt_hex(hb, (UWORD)disp, 4); am_strcat(out, hb);
            am_strcat(out, "(A"); hb[0] = (char)('0' + reg); hb[1] = ')'; hb[2] = '\0'; am_strcat(out, hb);
            break;
        }
        case 7:
            if (reg == 0) {
                UWORD addr = *(*pc)++;
                am_strcpy(out, "$"); dis_fmt_hex(hb, addr, 4); am_strcat(out, hb);
            } else if (reg == 1) {
                ULONG hi = *(*pc)++, lo = *(*pc)++;
                am_strcpy(out, "$"); dis_fmt_hex(hb, (hi << 16) | lo, 8); am_strcat(out, hb);
            } else if (reg == 4) {
                if (sz == 4) {
                    ULONG hi = *(*pc)++, lo = *(*pc)++;
                    am_strcpy(out, "#$"); dis_fmt_hex(hb, (hi << 16) | lo, 8); am_strcat(out, hb);
                } else {
                    UWORD v = *(*pc)++;
                    am_strcpy(out, "#$"); dis_fmt_hex(hb, v, (sz == 1) ? 2 : 4); am_strcat(out, hb);
                }
            } else if (reg == 2) {
                WORD disp = (WORD)*(*pc)++;
                am_strcpy(out, "$"); dis_fmt_hex(hb, (UWORD)disp, 4); am_strcat(out, hb);
                am_strcat(out, "(PC)");
            } else am_strcpy(out, "?(PC)");
            break;
        default:
            am_strcpy(out, "ea");
            break;
    }
}

APTR c_Disassemble(struct DisData *dd) {
    if (!dd || !dd->ds_From) return NULL;
    const UWORD *p = (const UWORD *)dd->ds_From;
    const UWORD *end = dd->ds_UpTo ? (const UWORD *)dd->ds_UpTo : (p + 1);
    while (p < end) {
        const UWORD *inst_pc = p;
        UWORD op = *p++;
        char line[96], ea1[24], ea2[24], hb[12];
        line[0] = '\0';
        static const char *const cc[16] = {
            "T","F","HI","LS","CC","CS","NE","EQ","VC","VS","PL","MI","GE","LT","GT","LE"
        };
        if (op == 0x4E71) am_strcpy(line, "NOP");
        else if (op == 0x4E75) am_strcpy(line, "RTS");
        else if (op == 0x4E73) am_strcpy(line, "RTE");
        else if (op == 0x4E77) am_strcpy(line, "RTR");
        else if (op == 0x4E70) am_strcpy(line, "RESET");
        else if (op == 0x4AFC) am_strcpy(line, "ILLEGAL");
        else if ((op & 0xFFF0) == 0x4E40) {
            am_strcpy(line, "TRAP #"); dis_fmt_hex(hb, op & 15, 1); am_strcat(line, hb);
        } else if ((op & 0xFFF8) == 0x4E50) {
            WORD disp = (WORD)*p++;
            am_strcpy(line, "LINK A"); hb[0] = (char)('0' + (op & 7)); hb[1] = '\0'; am_strcat(line, hb);
            am_strcat(line, ",#$"); dis_fmt_hex(hb, (UWORD)disp, 4); am_strcat(line, hb);
        } else if ((op & 0xFFF8) == 0x4E58) {
            am_strcpy(line, "UNLK A"); hb[0] = (char)('0' + (op & 7)); hb[1] = '\0'; am_strcat(line, hb);
        } else if ((op & 0xFFC0) == 0x4EC0) {
            dis_fmt_ea(ea1, (op >> 3) & 7, op & 7, &p, 4);
            am_strcpy(line, "JMP "); am_strcat(line, ea1);
        } else if ((op & 0xFFC0) == 0x4E80) {
            dis_fmt_ea(ea1, (op >> 3) & 7, op & 7, &p, 4);
            am_strcpy(line, "JSR "); am_strcat(line, ea1);
        } else if ((op & 0xF100) == 0x7000) {
            BYTE imm = (BYTE)(op & 0xFF);
            am_strcpy(line, "MOVEQ #");
            if (imm < 0) { am_strcat(line, "-$"); dis_fmt_hex(hb, (UWORD)(-(int)imm), 2); am_strcat(line, hb); }
            else { am_strcat(line, "$"); dis_fmt_hex(hb, (UWORD)imm, 2); am_strcat(line, hb); }
            am_strcat(line, ",D"); hb[0] = (char)('0' + ((op >> 9) & 7)); hb[1] = '\0'; am_strcat(line, hb);
        } else if ((op & 0xF000) == 0x6000) {
            int cond = (op >> 8) & 15;
            LONG disp = (LONG)(BYTE)(op & 0xFF);
            if (disp == 0) disp = (LONG)(WORD)*p++;
            else if (disp == -1) { ULONG hi = *p++, lo = *p++; disp = (LONG)((hi << 16) | lo); }
            ULONG tgt = (ULONG)(uintptr_t)(inst_pc + 1) + (ULONG)disp;
            if (cond == 0) am_strcpy(line, "BRA $");
            else if (cond == 1) am_strcpy(line, "BSR $");
            else { am_strcpy(line, "B"); am_strcat(line, cc[cond]); am_strcat(line, " $"); }
            dis_fmt_hex(hb, tgt, 8); am_strcat(line, hb);
        } else if ((op & 0xC000) == 0x0000 && (op >> 12) >= 1 && (op >> 12) <= 3) {
            int top = op >> 12;
            int sz = (top == 1) ? 1 : (top == 3 ? 2 : 4);
            dis_fmt_ea(ea1, (op >> 3) & 7, op & 7, &p, sz);
            dis_fmt_ea(ea2, (op >> 6) & 7, (op >> 9) & 7, &p, sz);
            am_strcpy(line, ((op >> 6) & 7) == 1 ? "MOVEA." : "MOVE.");
            am_strcat(line, sz == 1 ? "B " : (sz == 2 ? "W " : "L "));
            am_strcat(line, ea1); am_strcat(line, ","); am_strcat(line, ea2);
        } else if ((op & 0xF1C0) == 0x41C0) {
            dis_fmt_ea(ea1, (op >> 3) & 7, op & 7, &p, 4);
            am_strcpy(line, "LEA "); am_strcat(line, ea1);
            am_strcat(line, ",A"); hb[0] = (char)('0' + ((op >> 9) & 7)); hb[1] = '\0'; am_strcat(line, hb);
        } else if ((op & 0xFFC0) == 0x4840) {
            dis_fmt_ea(ea1, (op >> 3) & 7, op & 7, &p, 4);
            am_strcpy(line, "PEA "); am_strcat(line, ea1);
        } else if ((op & 0xFF00) == 0x4200 || (op & 0xFF00) == 0x4A00) {
            int is_tst = ((op & 0xFF00) == 0x4A00);
            int sz_c = (op >> 6) & 3;
            int sz = (sz_c == 0) ? 1 : (sz_c == 1 ? 2 : 4);
            dis_fmt_ea(ea1, (op >> 3) & 7, op & 7, &p, sz);
            am_strcpy(line, is_tst ? "TST." : "CLR.");
            am_strcat(line, sz == 1 ? "B " : (sz == 2 ? "W " : "L "));
            am_strcat(line, ea1);
        } else if ((op & 0xF000) == 0x5000 && ((op >> 6) & 3) != 3) {
            int sz_c = (op >> 6) & 3;
            int sz = (sz_c == 0) ? 1 : (sz_c == 1 ? 2 : 4);
            int q = (op >> 9) & 7; if (!q) q = 8;
            dis_fmt_ea(ea1, (op >> 3) & 7, op & 7, &p, sz);
            am_strcpy(line, (op & 0x0100) ? "SUBQ." : "ADDQ.");
            am_strcat(line, sz == 1 ? "B #" : (sz == 2 ? "W #" : "L #"));
            hb[0] = (char)('0' + q); hb[1] = ','; hb[2] = '\0';
            am_strcat(line, hb); am_strcat(line, ea1);
        } else {
            am_strcpy(line, "DC.W $");
            dis_fmt_hex(hb, op, 4);
            am_strcat(line, hb);
        }
        int col = 0;
        dis_fmt_hex(hb, (ULONG)(uintptr_t)inst_pc, 8);
        dis_emit_str(dd, hb, &col);
        dis_emit_str(dd, (dd->ds_PC == (APTR)inst_pc) ? "* " : "  ", &col);
        dis_emit_str(dd, line, &col);
        dis_call_put(dd->ds_PutProc, '\n', dd->ds_UserData, dd->ds_UserBase);
    }
    return (APTR)p;
}

APTR c_FindStartPosition(APTR startpc, ULONG minoff, ULONG maxoff) {
    (void)minoff; (void)maxoff;
    ULONG addr = (ULONG)(uintptr_t)startpc;
    return (APTR)(uintptr_t)(addr & ~1UL);
}

ULONG c_dis_resv(void) { return 0; }

AMINET_LIB_BASE_STUBS(dis, dis_init)
LVO_FN0(lvo_dis_resv,  c_dis_resv)
LVO_FN1(lvo_dis_dis,   c_Disassemble,       "%a0")
LVO_FN3(lvo_dis_find,  c_FindStartPosition, "%a0", "%d0", "%d1")

static const APTR g_dis_functable[] = {
    (APTR)_dis_open_entry,
    (APTR)_dis_close_entry,
    (APTR)_dis_expunge_entry,
    (APTR)_dis_extfunc_entry,
    (APTR)lvo_dis_resv, /* -30 reserved */
    (APTR)lvo_dis_resv, /* -36 reserved */
    (APTR)lvo_dis_resv, /* -42 reserved */
    (APTR)lvo_dis_resv, /* -48 reserved */
    (APTR)lvo_dis_resv, /* -54 reserved */
    (APTR)lvo_dis_resv, /* -60 reserved */
    (APTR)lvo_dis_dis,  /* -66 Disassemble */
    (APTR)lvo_dis_find, /* -72 FindStartPosition */
    (APTR)-1
};

AMINET_LIB_ROMTAG(dis, "disassembler.library", "disassembler 40.5 (Clean-Room)", 40)
