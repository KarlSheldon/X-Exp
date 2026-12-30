#include "aixasm.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static uint32_t parse_hex(const char *s) {
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '$') s++;
    else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    return (uint32_t)strtoul(s, NULL, 16);
}

static int mon_read(aixasm_mon_ctx_t *m, uint32_t addr, uint8_t *dst, uint32_t len) {
    if (m->target_pid >= 0 && m->mem_read) {
        return m->mem_read(m->user_ctx, m->target_pid, addr, dst, len);
    }
    if (!m->dbg || !m->dbg->ram || addr >= m->dbg->ram_size) return -1;
    uint32_t avail = m->dbg->ram_size - addr;
    uint32_t n = len < avail ? len : avail;
    memcpy(dst, m->dbg->ram + addr, n);
    return (int)n;
}

static int mon_write(aixasm_mon_ctx_t *m, uint32_t addr, const uint8_t *src, uint32_t len) {
    if (m->target_pid >= 0 && m->mem_write) {
        return m->mem_write(m->user_ctx, m->target_pid, addr, src, len);
    }
    if (!m->dbg || !m->dbg->ram || addr + len > m->dbg->ram_size) return -1;
    memcpy(m->dbg->ram + addr, src, len);
    return (int)len;
}

static void mon_append(aixasm_mon_ctx_t *m, const char *s) {
    if (!m || !s) return;
    size_t l = strlen(s);
    if (m->out_len + l + 1 >= sizeof(m->out_buf)) {
        size_t keep = sizeof(m->out_buf) / 2U;
        memmove(m->out_buf, m->out_buf + m->out_len - keep, keep);
        m->out_len = keep;
        m->out_buf[m->out_len] = 0;
    }
    if (l >= sizeof(m->out_buf) - m->out_len - 1U) l = sizeof(m->out_buf) - m->out_len - 1U;
    memcpy(m->out_buf + m->out_len, s, l);
    m->out_len += l;
    m->out_buf[m->out_len] = 0;
}

void aixasm_mon_init(aixasm_mon_ctx_t *m, aixasm_dbg_t *dbg) {
    memset(m, 0, sizeof(*m));
    m->dbg = dbg;
    m->target_pid = -1;
    m->cur_addr = dbg ? dbg->entry_pc : AIXASM_DBG_LOAD_BASE;
    mon_append(m, "AiXMon 1.0 (MC68060 Monitor) — type HELP for commands.\n");
}

int aixasm_mon_exec(aixasm_mon_ctx_t *m, const char *cmdline, char *reply, size_t reply_cap) {
    if (!m || !cmdline) return -1;
    char buf[2048];
    buf[0] = 0;
    while (*cmdline == ' ' || *cmdline == '\t') cmdline++;
    char cmd[16] = "";
    size_t ci = 0;
    while (cmdline[ci] && !isspace((unsigned char)cmdline[ci]) && ci < 15) {
        cmd[ci] = (char)toupper((unsigned char)cmdline[ci]);
        ci++;
    }
    cmd[ci] = 0;
    const char *args = cmdline + ci;
    while (*args == ' ' || *args == '\t') args++;

    if (!cmd[0]) { if (reply && reply_cap) reply[0] = 0; return 0; }

    if (strcmp(cmd, "HELP") == 0 || strcmp(cmd, "?") == 0) {
        snprintf(buf, sizeof(buf),
            "Commands: M <addr> [len] | D <addr> [insns] | A <addr> <insn> | R [reg=val]\n"
            "  E <addr> <b1 b2..> | F <addr> <len> <byte> | C <src> <dst> <len>\n"
            "  T <addr> <len> <hex/text> | H <addr> [len] | TS (tasks) | IM <addr> | IT <pid>\n"
            "  G [addr] | S [n] | B <addr> | BC [addr] | P (profile)\n");
    } else if (strcmp(cmd, "M") == 0 || strcmp(cmd, "H") == 0) {
        uint32_t addr = args[0] ? parse_hex(args) : m->cur_addr;
        uint32_t len = 128;
        const char *sp = strchr(args, ' ');
        if (sp) { uint32_t l = (uint32_t)strtoul(sp + 1, NULL, 0); if (l > 0 && l <= 1024) len = l; }
        uint8_t tmp[1024];
        int got = mon_read(m, addr, tmp, len);
        if (got <= 0) snprintf(buf, sizeof(buf), "Read failed at $%08X (target pid=%ld)\n", addr, m->target_pid);
        else {
            aixasm_format_hex_view(tmp, (size_t)got, addr, 0, (got + 15) / 16, buf, sizeof(buf));
            m->cur_addr = addr + (uint32_t)got;
        }
    } else if (strcmp(cmd, "D") == 0) {
        uint32_t addr = args[0] ? parse_hex(args) : m->cur_addr;
        int nins = 12;
        const char *sp = strchr(args, ' ');
        if (sp) { int n = (int)strtol(sp + 1, NULL, 0); if (n > 0 && n <= 40) nins = n; }
        uint8_t tmp[256];
        int got = mon_read(m, addr, tmp, sizeof(tmp));
        if (got <= 0) snprintf(buf, sizeof(buf), "Read failed at $%08X\n", addr);
        else {
            aixasm_disasm_block(tmp, (size_t)got, addr, nins,
                                m->dbg ? aixasm_dbg_sym_lookup : NULL, m->dbg, buf, sizeof(buf));
            m->cur_addr = addr + 16U;
        }
    } else if (strcmp(cmd, "A") == 0) {
        uint32_t addr = parse_hex(args);
        const char *sp = strchr(args, ' ');
        if (!sp) snprintf(buf, sizeof(buf), "Usage: A <hex_addr> <68060 instruction>\n");
        else {
            uint8_t code[16];
            int sz = aixasm_assemble_line(sp + 1, addr, code, sizeof(code));
            if (sz <= 0) snprintf(buf, sizeof(buf), "Assemble error: %s\n", sp + 1);
            else if (mon_write(m, addr, code, (uint32_t)sz) < 0) snprintf(buf, sizeof(buf), "Write failed at $%08X\n", addr);
            else {
                m->cur_addr = addr + (uint32_t)sz;
                snprintf(buf, sizeof(buf), "Assembled %d byte(s) at $%08X\n", sz, addr);
            }
        }
    } else if (strcmp(cmd, "R") == 0) {
        if (!m->dbg) snprintf(buf, sizeof(buf), "No debugger CPU context.\n");
        else if (args[0] && strchr(args, '=')) {
            char rn[8] = "";
            const char *eq = strchr(args, '=');
            size_t rl = (size_t)(eq - args);
            if (rl > 7) rl = 7;
            memcpy(rn, args, rl); rn[rl] = 0;
            uint32_t val = parse_hex(eq + 1);
            if (strcasecmp(rn, "pc") == 0) m->dbg->cpu.pc = val;
            else if (strcasecmp(rn, "sr") == 0) m->dbg->cpu.sr = (uint16_t)val;
            else if (strcasecmp(rn, "sp") == 0) m->dbg->cpu.a[7] = val;
            else if ((rn[0] == 'd' || rn[0] == 'D') && rn[1] >= '0' && rn[1] <= '7') m->dbg->cpu.d[rn[1] - '0'] = val;
            else if ((rn[0] == 'a' || rn[0] == 'A') && rn[1] >= '0' && rn[1] <= '7') m->dbg->cpu.a[rn[1] - '0'] = val;
            aixasm_dbg_format_regs(m->dbg, buf, sizeof(buf));
        } else {
            aixasm_dbg_format_regs(m->dbg, buf, sizeof(buf));
        }
    } else if (strcmp(cmd, "E") == 0) {
        uint32_t addr = parse_hex(args);
        const char *p = strchr(args, ' ');
        int wrote = 0;
        uint8_t bytes[64];
        while (p && wrote < 64) {
            while (*p == ' ' || *p == '\t') p++;
            if (!*p) break;
            bytes[wrote++] = (uint8_t)strtoul(p, NULL, 16);
            p = strchr(p, ' ');
        }
        if (wrote > 0 && mon_write(m, addr, bytes, (uint32_t)wrote) > 0)
            snprintf(buf, sizeof(buf), "Wrote %d byte(s) to $%08X\n", wrote, addr);
        else
            snprintf(buf, sizeof(buf), "Usage: E <addr> <hex_byte> [...]\n");
    } else if (strcmp(cmd, "F") == 0) {
        uint32_t addr = 0, len = 0, val = 0;
        if (sscanf(args, "%x %u %x", &addr, &len, &val) == 3 && len > 0 && len <= 4096) {
            uint8_t tmp[256];
            memset(tmp, (int)(val & 0xFFU), sizeof(tmp));
            uint32_t rem = len, cur = addr;
            while (rem > 0) {
                uint32_t ch = rem < sizeof(tmp) ? rem : (uint32_t)sizeof(tmp);
                if (mon_write(m, cur, tmp, ch) < 0) break;
                cur += ch; rem -= ch;
            }
            snprintf(buf, sizeof(buf), "Filled $%08X..$%08X with $%02X\n", addr, addr + len - 1U, val & 0xFFU);
        } else snprintf(buf, sizeof(buf), "Usage: F <hex_addr> <dec_len> <hex_byte>\n");
    } else if (strcmp(cmd, "C") == 0) {
        uint32_t src = 0, dst = 0, len = 0;
        if (sscanf(args, "%x %x %u", &src, &dst, &len) == 3 && len > 0 && len <= 4096) {
            uint8_t tmp[1024];
            uint32_t c = len < sizeof(tmp) ? len : (uint32_t)sizeof(tmp);
            if (mon_read(m, src, tmp, c) > 0 && mon_write(m, dst, tmp, c) > 0)
                snprintf(buf, sizeof(buf), "Copied %u byte(s) $%08X -> $%08X\n", c, src, dst);
            else snprintf(buf, sizeof(buf), "Copy failed\n");
        } else snprintf(buf, sizeof(buf), "Usage: C <src_hex> <dst_hex> <dec_len>\n");
    } else if (strcmp(cmd, "T") == 0) {
        uint32_t addr = 0, len = 0;
        char pat[64] = "";
        if (sscanf(args, "%x %u %63s", &addr, &len, pat) == 3 && len > 0 && len <= 4096) {
            uint8_t *tmp = (uint8_t *)malloc(len);
            int got = tmp ? mon_read(m, addr, tmp, len) : -1;
            size_t pl = strlen(pat);
            int hits = 0;
            size_t o = 0;
            for (int i = 0; i + (int)pl <= got && hits < 16; i++) {
                if (memcmp(tmp + i, pat, pl) == 0) {
                    o += (size_t)snprintf(buf + o, sizeof(buf) - o, "Found '%s' at $%08X\n", pat, addr + (uint32_t)i);
                    hits++;
                }
            }
            free(tmp);
            if (!hits) snprintf(buf, sizeof(buf), "Pattern '%s' not found.\n", pat);
        } else snprintf(buf, sizeof(buf), "Usage: T <hex_addr> <dec_len> <text>\n");
    } else if (strcmp(cmd, "TS") == 0) {
        if (m->list_tasks) m->list_tasks(m->user_ctx, buf, sizeof(buf));
        else snprintf(buf, sizeof(buf), "Live task inspection unavailable (target pid=%ld).\n", m->target_pid);
    } else if (strcmp(cmd, "IM") == 0) {
        m->target_pid = 0;
        if (args[0]) m->cur_addr = parse_hex(args);
        snprintf(buf, sizeof(buf), "Target switched to LIVE SYSTEM MEMORY at $%08X\n", m->cur_addr);
    } else if (strcmp(cmd, "IT") == 0) {
        long pid = strtol(args, NULL, 0);
        m->target_pid = pid;
        snprintf(buf, sizeof(buf), "Target switched to TASK PID=%ld\n", pid);
    } else if (strcmp(cmd, "G") == 0) {
        if (m->dbg) {
            if (args[0]) m->dbg->cpu.pc = parse_hex(args);
            int st = aixasm_dbg_continue(m->dbg, 100000U);
            snprintf(buf, sizeof(buf), "Ran %d step(s) | %s\n", st, m->dbg->stop_reason);
        }
    } else if (strcmp(cmd, "S") == 0) {
        if (m->dbg) {
            int n = args[0] ? (int)strtol(args, NULL, 0) : 1;
            if (n < 1) n = 1;
            if (n > 1000) n = 1000;
            for (int i = 0; i < n; i++) if (aixasm_dbg_step_into(m->dbg) <= 0) break;
            snprintf(buf, sizeof(buf), "%s | PC=$%08X D0=$%08X\n", m->dbg->stop_reason, m->dbg->cpu.pc, m->dbg->cpu.d[0]);
        }
    } else if (strcmp(cmd, "B") == 0) {
        if (m->dbg && args[0]) {
            uint32_t a = parse_hex(args);
            aixasm_dbg_bp_add(m->dbg, a, 0);
            snprintf(buf, sizeof(buf), "Breakpoint set at $%08X\n", a);
        } else snprintf(buf, sizeof(buf), "Usage: B <hex_addr>\n");
    } else if (strcmp(cmd, "BC") == 0) {
        if (m->dbg) {
            if (args[0]) { aixasm_dbg_bp_del(m->dbg, parse_hex(args)); strcpy(buf, "Breakpoint removed.\n"); }
            else { aixasm_dbg_bp_clear(m->dbg); strcpy(buf, "All breakpoints cleared.\n"); }
        }
    } else if (strcmp(cmd, "P") == 0) {
        if (m->dbg) aixasm_dbg_prof_report(m->dbg, buf, sizeof(buf), 12);
    } else {
        snprintf(buf, sizeof(buf), "Unknown monitor cmd '%s' (try HELP)\n", cmd);
    }

    mon_append(m, "> ");
    mon_append(m, cmdline);
    mon_append(m, "\n");
    mon_append(m, buf);
    if (reply && reply_cap) {
        strncpy(reply, buf, reply_cap - 1);
        reply[reply_cap - 1] = 0;
    }
    return 0;
}
