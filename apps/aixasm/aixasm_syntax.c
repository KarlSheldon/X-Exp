#include "aixasm.h"
#include <ctype.h>
#include <string.h>

static int eq_ci_n(const char *a, const char *b, int len) {
    for (int i = 0; i < len; i++) {
        if (!b[i]) return 0;
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
    }
    return b[len] == '\0';
}

static int in_list(const char *tok, int len, const char *const *list) {
    /* Strip optional .b/.w/.l/.s/.d/.x size suffix for mnemonic/directive match */
    int base = len;
    for (int i = 1; i < len; i++) {
        if (tok[i] == '.') { base = i; break; }
    }
    for (int i = 0; list[i]; i++) {
        if (eq_ci_n(tok, list[i], len) || (base != len && eq_ci_n(tok, list[i], base)))
            return 1;
    }
    return 0;
}

static const char *const g_mnemonics[] = {
    "move","movea","moveq","movem","movep","moves","movec","move16",
    "lea","pea","exg","swap","clr","neg","negx","not","ext","extb","tst",
    "add","adda","addi","addq","addx","sub","suba","subi","subq","subx",
    "mulu","muls","divu","divs","cmp","cmpa","cmpi","cmpm","chk","chk2","cmp2",
    "and","andi","or","ori","eor","eori","asl","asr","lsl","lsr","rol","ror","roxl","roxr",
    "btst","bset","bclr","bchg","bfchg","bfclr","bfexts","bfextu","bfffo","bfins","bfset","bftst",
    "bra","bsr","jmp","jsr","rts","rte","rtr","rtd","link","unlk","nop","stop","reset","illegal","trap","trapv",
    "beq","bne","bgt","bge","blt","ble","bhi","bls","bhs","blo","bcc","bcs","bmi","bpl","bvc","bvs",
    "dbeq","dbne","dbgt","dbge","dblt","dble","dbhi","dbls","dbcc","dbcs","dbmi","dbpl","dbra","dbf","dbt",
    "seq","sne","sgt","sge","slt","sle","shi","sls","scc","scs","smi","spl","st","sf","svc","svs",
    "tas","cas","cas2","abcd","sbcd","nbcd","pack","unpk","lpstop",
    "cinvl","cinvp","cinva","cpushl","cpushp","cpusha","pflush","pflusha","pflushn","pflushan","plpar","plpaw",
    "fmove","fmovem","fmovecr","fadd","fsub","fmul","fdiv","fsqrt","fabs","fneg","fcmp","ftst","fint","fintrz","fnop",
    "fbeq","fbne","fbgt","fbge","fblt","fble","fbogt","fboge","fbolt","fbole","fbor","fbun","fbst","fbsf",
    NULL
};

static const char *const g_directives[] = {
    "section","org","dc","ds","dcb","equ","set","include","incbin","macro","endm","mexit",
    "proc","endp","beginproc","endproc","xdef","xref","public","global","opt","even","cnop",
    "align","rs","rsreset","rsset","if","ifeq","ifne","ifgt","iflt","ifge","ifle","ifd","ifnd",
    "else","elseif","endc","endif","rept","endr","end","code","data","bss","text","chip","fast",
    "narg","idnt","ttl","list","nolist",
    NULL
};

static const char *const g_regs[] = {
    "d0","d1","d2","d3","d4","d5","d6","d7",
    "a0","a1","a2","a3","a4","a5","a6","a7","sp","pc","sr","ccr",
    "fp0","fp1","fp2","fp3","fp4","fp5","fp6","fp7","fpcr","fpsr","fpiar",
    "vbr","cacr","pcr","buscr","tc","urp","srp","itt0","itt1","dtt0","dtt1",
    "usp","isp","msp","sfc","dfc","caar",
    NULL
};

static int is_id_start(unsigned char c) { return isalpha(c) || c == '_' || c == '.'; }
static int is_id_char(unsigned char c)  { return isalnum(c) || c == '_' || c == '.' || c == '$'; }

void aixasm_highlight_line(const char *line, int len, uint8_t *out_cls) {
    if (!line || !out_cls || len <= 0) return;
    memset(out_cls, ASM_TOK_NORMAL, (size_t)len);

    int i = 0;
    /* Column-0 '*' comment (classic Amiga/Motorola syntax) */
    if (line[0] == '*') {
        memset(out_cls, ASM_TOK_COMMENT, (size_t)len);
        return;
    }

    int saw_op = 0;
    while (i < len) {
        unsigned char c = (unsigned char)line[i];
        if (c == ';') {
            memset(out_cls + i, ASM_TOK_COMMENT, (size_t)(len - i));
            return;
        }
        if (isspace(c)) { i++; continue; }
        if (c == '"' || c == '\'') {
            unsigned char q = c;
            int s = i++;
            while (i < len && (unsigned char)line[i] != q) {
                if (line[i] == '\\' && i + 1 < len) i++;
                i++;
            }
            if (i < len) i++;
            memset(out_cls + s, ASM_TOK_STRING, (size_t)(i - s));
            continue;
        }
        if (c == '\\' && i + 1 < len && (isalnum((unsigned char)line[i + 1]) || line[i + 1] == '@')) {
            out_cls[i] = ASM_TOK_MACRO;
            out_cls[i + 1] = ASM_TOK_MACRO;
            i += 2;
            continue;
        }
        if (c == '#') {
            out_cls[i++] = ASM_TOK_NUMBER;
            continue;
        }
        if (c == '$' && i + 1 < len && isxdigit((unsigned char)line[i + 1])) {
            int s = i++;
            while (i < len && isxdigit((unsigned char)line[i])) i++;
            memset(out_cls + s, ASM_TOK_NUMBER, (size_t)(i - s));
            continue;
        }
        if (c == '%' && i + 1 < len && (line[i + 1] == '0' || line[i + 1] == '1')) {
            int s = i++;
            while (i < len && (line[i] == '0' || line[i] == '1')) i++;
            memset(out_cls + s, ASM_TOK_NUMBER, (size_t)(i - s));
            continue;
        }
        if (isdigit(c)) {
            int s = i++;
            while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '$')) i++;
            if (i < len && line[i] == ':') {
                memset(out_cls + s, ASM_TOK_LABEL, (size_t)(i + 1 - s));
                i++;
            } else {
                memset(out_cls + s, ASM_TOK_NUMBER, (size_t)(i - s));
            }
            continue;
        }
        if (is_id_start(c)) {
            int s = i++;
            while (i < len && is_id_char((unsigned char)line[i])) i++;
            int tl = i - s;
            if (i < len && line[i] == ':') {
                memset(out_cls + s, ASM_TOK_LABEL, (size_t)(tl + 1));
                i++;
            } else if (in_list(line + s, tl, g_regs)) {
                memset(out_cls + s, ASM_TOK_REGISTER, (size_t)tl);
            } else if (in_list(line + s, tl, g_directives)) {
                memset(out_cls + s, ASM_TOK_DIRECTIVE, (size_t)tl);
                saw_op = 1;
            } else if (in_list(line + s, tl, g_mnemonics)) {
                memset(out_cls + s, ASM_TOK_MNEMONIC, (size_t)tl);
                saw_op = 1;
            } else if (!saw_op && s == 0) {
                memset(out_cls + s, ASM_TOK_LABEL, (size_t)tl);
            } else if (!saw_op && s > 0) {
                memset(out_cls + s, ASM_TOK_MACRO, (size_t)tl);
                saw_op = 1;
            } else {
                memset(out_cls + s, ASM_TOK_NORMAL, (size_t)tl);
            }
            continue;
        }
        out_cls[i++] = ASM_TOK_OPERATOR;
    }
}

uint32_t aixasm_tok_color(uint8_t cls) {
    switch (cls) {
        case ASM_TOK_MNEMONIC:  return 0xFF7FC8FFU; /* bright cyan-blue */
        case ASM_TOK_DIRECTIVE: return 0xFFE5A0FFU; /* magenta-violet */
        case ASM_TOK_REGISTER:  return 0xFFFFCB6BU; /* warm gold */
        case ASM_TOK_LABEL:     return 0xFF8BE98CU; /* crisp green */
        case ASM_TOK_MACRO:     return 0xFFFF9E64U; /* orange */
        case ASM_TOK_NUMBER:    return 0xFFF78C6CU; /* coral */
        case ASM_TOK_STRING:    return 0xFFC3E88DU; /* lime */
        case ASM_TOK_COMMENT:   return 0xFF7A88A0U; /* muted slate */
        case ASM_TOK_OPERATOR:  return 0xFFD0D8E8U; /* light grey */
        default:                return 0xFFE8EEF8U; /* near white */
    }
}
