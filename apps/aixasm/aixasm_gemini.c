#define _POSIX_C_SOURCE 200809L
#include "aixasm.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef AIXASM_HAS_CURL
#include <curl/curl.h>
#endif

void aixasm_gemini_cfg_default(aixasm_gemini_cfg_t *cfg) {
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    const char *envk = getenv("GEMINI_API_KEY");
    if (envk && envk[0]) strncpy(cfg->api_key, envk, sizeof(cfg->api_key) - 1);
    strcpy(cfg->model, "gemini-2.5-flash");
    strcpy(cfg->endpoint, "https://generativelanguage.googleapis.com/v1beta/models");
}

int aixasm_gemini_cfg_load(aixasm_gemini_cfg_t *cfg, const char *path) {
    aixasm_gemini_cfg_default(cfg);
    if (!cfg) return -1;
    const char *paths[3] = {
        path,
        "/sys/Prefs/Env-Archive/AmI x64 Asm_Gemini.cfg",
        "SYS:Prefs/Env-Archive/AmI x64 Asm_Gemini.cfg"
    };
    FILE *f = NULL;
    for (int i = 0; i < 3; i++) {
        if (!paths[i] || !paths[i][0]) continue;
        f = fopen(paths[i], "r");
        if (f) break;
    }
    if (!f) return -1;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
        if (strncmp(line, "api_key=", 8) == 0 && line[8]) {
            strncpy(cfg->api_key, line + 8, sizeof(cfg->api_key) - 1);
        } else if (strncmp(line, "model=", 6) == 0 && line[6]) {
            strncpy(cfg->model, line + 6, sizeof(cfg->model) - 1);
        } else if (strncmp(line, "endpoint=", 9) == 0 && line[9]) {
            strncpy(cfg->endpoint, line + 9, sizeof(cfg->endpoint) - 1);
        }
    }
    fclose(f);
    return 0;
}

int aixasm_gemini_cfg_save(const aixasm_gemini_cfg_t *cfg, const char *path) {
    if (!cfg) return -1;
    const char *dst = (path && path[0]) ? path : "/sys/Prefs/Env-Archive/AmI x64 Asm_Gemini.cfg";
    FILE *f = fopen(dst, "w");
    if (!f) return -1;
    fprintf(f, "api_key=%s\nmodel=%s\nendpoint=%s\n", cfg->api_key, cfg->model, cfg->endpoint);
    fclose(f);
    return 0;
}

static size_t json_esc(char *dst, size_t cap, const char *src) {
    size_t o = 0;
    if (!src) return 0;
    for (size_t i = 0; src[i] && o + 8 < cap; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '"')       { dst[o++] = '\\'; dst[o++] = '"'; }
        else if (c == '\\') { dst[o++] = '\\'; dst[o++] = '\\'; }
        else if (c == '\n') { dst[o++] = '\\'; dst[o++] = 'n'; }
        else if (c == '\r') { dst[o++] = '\\'; dst[o++] = 'r'; }
        else if (c == '\t') { dst[o++] = '\\'; dst[o++] = 't'; }
        else if (c < 32)    { o += (size_t)snprintf(dst + o, cap - o, "\\u%04x", c); }
        else dst[o++] = (char)c;
    }
    dst[o] = 0;
    return o;
}

int aixasm_gemini_build_request(aixasm_ai_mode_t mode, const char *query,
                                const char *code_block, char *out_json, size_t cap) {
    if (!out_json || cap < 64) return -1;
    const char *role =
        (mode == AIXASM_AI_EXPLAIN)  ? "Explain this Motorola MC68060 / AmigaOS assembly code clearly and concisely:\n" :
        (mode == AIXASM_AI_OPTIMIZE) ? "Analyze this MC68060 assembly for pOEP/sOEP superscalar pairing, cache, and cycle optimization:\n" :
        (mode == AIXASM_AI_DEBUG)    ? "Diagnose any bugs, register corruption, or AmigaOS ABI issues in this 68060 assembly:\n" :
                                       "Answer this MC68060 / AmigaOS 3.1/3.2 assembly programming reference question concisely:\n";
    size_t p = 0;
    p += (size_t)snprintf(out_json + p, cap - p, "{\"contents\":[{\"parts\":[{\"text\":\"");
    p += json_esc(out_json + p, cap - p - 16, role);
    if (query && query[0]) {
        p += json_esc(out_json + p, cap - p - 16, query);
        p += json_esc(out_json + p, cap - p - 16, "\n");
    }
    if (code_block && code_block[0]) {
        p += json_esc(out_json + p, cap - p - 16, "```asm\n");
        p += json_esc(out_json + p, cap - p - 16, code_block);
        p += json_esc(out_json + p, cap - p - 16, "\n```");
    }
    p += (size_t)snprintf(out_json + p, cap - p, "\"}]}]}");
    return (int)p;
}

static int json_extract_str(const char *json, const char *key, char *out, size_t cap) {
    const char *p = strstr(json, key);
    if (!p) return -1;
    p += strlen(key);
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == ':') p++;
    if (*p != '"') return -1;
    p++;
    size_t o = 0;
    while (*p && *p != '"' && o + 2 < cap) {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n') out[o++] = '\n';
            else if (*p == 'r') out[o++] = '\r';
            else if (*p == 't') out[o++] = '\t';
            else if (*p == '"') out[o++] = '"';
            else if (*p == '\\') out[o++] = '\\';
            else if (*p == '/') out[o++] = '/';
            else if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) {
                unsigned code = 0;
                sscanf(p + 1, "%4x", &code);
                out[o++] = (code < 128U) ? (char)code : '?';
                p += 4;
            } else out[o++] = *p;
            p++;
        } else {
            out[o++] = *p++;
        }
    }
    out[o] = 0;
    return 0;
}

int aixasm_gemini_parse_response(const char *json, char *out_text, size_t cap,
                                 char *out_err, size_t err_cap) {
    if (!json || !out_text || cap == 0) return -1;
    out_text[0] = 0;
    if (out_err && err_cap) out_err[0] = 0;

    if (strstr(json, "\"error\"")) {
        if (out_err && err_cap) json_extract_str(json, "\"message\"", out_err, err_cap);
        return -1;
    }
    const char *cand = strstr(json, "\"candidates\"");
    const char *search = cand ? cand : json;
    if (json_extract_str(search, "\"text\"", out_text, cap) == 0 && out_text[0]) {
        return 0;
    }
    if (out_err && err_cap) strncpy(out_err, "No text field in Gemini response", err_cap - 1);
    return -1;
}

static int ci_has(const char *hay, const char *ndl) {
    if (!hay || !ndl || !ndl[0]) return 0;
    size_t nl = strlen(ndl);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)ndl[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

int aixasm_local_ref_search(aixasm_ai_mode_t mode, const char *query,
                            const char *code_block, char *out, size_t cap) {
    const char *q = (query && query[0]) ? query : (code_block ? code_block : "");
    size_t p = 0;
    p += (size_t)snprintf(out + p, cap - p,
        "[Local 68060 Ref - Set Gemini API Key in Gemini AI -> Settings for live Google Gemini]\n\n");

    if (mode == AIXASM_AI_OPTIMIZE) {
        p += (size_t)snprintf(out + p, cap - p,
            "MC68060 Optimization Checklist:\n"
            "1. Dual-issue superscalar (pOEP + sOEP): keep independent reg ops adjacent.\n"
            "2. Avoid write-after-read/write hazards on the same Dn/An between pairs.\n"
            "3. Prefer MOVEQ #-128..127,Dn over MOVE.L #imm,Dn (1 byte word, pOEP/sOEP).\n"
            "4. Replace unimplemented 68060 64-bit MUL/DIV/MOVEP with 32-bit MULS.L/DIVS.L.\n"
            "5. Align hot loops on 16-byte boundaries (CNOP 0,16) for branch cache hits.\n"
            "6. Use PC-relative LEA label(PC),Ax for zero-reloc PIC code & faster load.\n");
        return (int)p;
    }
    if (ci_has(q, "poep") || ci_has(q, "soep") || ci_has(q, "pair") || ci_has(q, "superscalar")) {
        p += (size_t)snprintf(out + p, cap - p,
            "MC68060 pOEP/sOEP Superscalar Pairing:\n"
            "- Both pipelines decode simple integer ops in parallel (1 cycle for 2 ops!).\n"
            "- pOEP-only: shifts by reg, MULU/MULS, DIV, FPU, MOVEC, branch mispredicts.\n"
            "- Hazard rule: sOEP cannot read a register modified by pOEP in the same cycle.\n"
            "- Enable via PCR bit 0 (PCR_ESS = $00000001).\n");
    } else if (ci_has(q, "pcr") || ci_has(q, "cacr") || ci_has(q, "mmu") || ci_has(q, "movec")) {
        p += (size_t)snprintf(out + p, cap - p,
            "MC68060 Control Registers (Supervisor MOVEC):\n"
            "- PCR   ($808): [31:16]=$0430 Rev1 ID, bit0=ESS (superscalar), bit1=DFP.\n"
            "- CACR  ($002): bit31=ED (D-Cache), bit29=ESB, bit23=BC (Branch), bit15=EI.\n"
            "- VBR   ($801): Vector Base Register (relocates exception vectors).\n"
            "- TC    ($003): bit15=Enable MMU, bit14=8K page size.\n"
            "- URP/SRP ($806/$807): User/Supervisor Root Pointers (3-level page table).\n"
            "Include: hardware/mc68060.i\n");
    } else if (ci_has(q, "lvo") || ci_has(q, "openlibrary") || ci_has(q, "putstr") || ci_has(q, "dos") || ci_has(q, "exec")) {
        p += (size_t)snprintf(out + p, cap - p,
            "AmigaOS Exec / DOS Key LVOs (JSR _LVO...(A6)):\n"
            "- ExecBase at $4.w (preserve D2-D7/A2-A6 across library calls!).\n"
            "- _LVOOpenLibrary  = -552  (A1=name, D0=ver -> D0=libBase)\n"
            "- _LVOCloseLibrary = -414  (A1=libBase)\n"
            "- _LVOAllocMem     = -198  (D0=size, D1=flags -> D0=ptr)\n"
            "- _LVOFreeMem      = -210  (A1=ptr, D0=size)\n"
            "- _LVOAllocVec     = -684  (D0=size, D1=flags -> D0=ptr)\n"
            "- _LVOFreeVec      = -690  (A1=ptr)\n"
            "- _LVOPutStr       = -948  (A6=DOSBase, D1=cstr)\n"
            "- _LVOOutput       = -60   (A6=DOSBase -> D0=fh)\n"
            "- _LVOWrite        = -48   (A6=DOSBase, D1=fh, D2=buf, D3=len)\n"
            "Include: exec/exec_lib.i, dos/dos_lib.i\n");
    } else if (ci_has(q, "hunk") || ci_has(q, "reloc") || ci_has(q, "pic")) {
        p += (size_t)snprintf(out + p, cap - p,
            "AmigaOS Hunk Format & PIC Mode:\n"
            "- Executable magic: $000003F3 (HUNK_HEADER), Object magic: $000003E7.\n"
            "- Sections: CODE=$03E9, DATA=$03EA, BSS=$03EB, RELOC32=$03EC, END=$03F2.\n"
            "- Use OPT PIC (or Mode: PC-Relative) for zero-reloc PC-relative code.\n"
            "- Multi-module linking: export via XDEF, import via XREF, assemble --obj,\n"
            "  then link with AiXAsm --link out.exe mod1.o mod2.o.\n");
    } else if (ci_has(q, "fpu") || ci_has(q, "fsqrt") || ci_has(q, "fmove")) {
        p += (size_t)snprintf(out + p, cap - p,
            "MC68060 FPU Notes (FP0-FP7, FPCR/FPSR/FPIAR):\n"
            "- Native hardware: FMOVE, FADD, FSUB, FMUL, FDIV, FSQRT, FABS, FNEG, FCMP.\n"
            "- Transcendentals (FSIN/FCOS/FATAN) trap to FPSP on real 68060.\n"
            "- Note: sizes .B/.W/.L/.S/.D/.X supported in AmI x64 Asm & debugger.\n");
    } else {
        p += (size_t)snprintf(out + p, cap - p,
            "AmI x64 Asm 1.0 Quick Reference Topics (try searching these):\n"
            "- '68060 pOEP pairing'   (superscalar pipeline & timing rules)\n"
            "- 'PCR CACR MMU'         (68060 control registers & hardware/mc68060.i)\n"
            "- 'OpenLibrary PutStr'   (Exec/DOS LVOs & register conventions)\n"
            "- 'Hunk PIC reloc'       (Amiga Hunk exe/obj format & zero-reloc PIC)\n"
            "- 'FPU FMOVE FSQRT'      (68060 floating-point unit notes)\n");
    }
    return (int)p;
}

#ifdef AIXASM_HAS_CURL
typedef struct gm_mb { char *data; size_t len; size_t cap; } gm_mb_t;
static size_t gm_cb(void *ptr, size_t sz, size_t nm, void *ud) {
    gm_mb_t *m = (gm_mb_t *)ud;
    size_t add = sz * nm;
    if (m->len + add + 1 > m->cap) {
        size_t nc = m->cap ? m->cap * 2U : 8192U;
        if (nc < m->len + add + 1) nc = m->len + add + 1;
        if (nc > 65536U) return 0;
        char *nb = (char *)realloc(m->data, nc);
        if (!nb) return 0;
        m->data = nb; m->cap = nc;
    }
    memcpy(m->data + m->len, ptr, add);
    m->len += add;
    m->data[m->len] = 0;
    return add;
}
#endif

int aixasm_gemini_query(const aixasm_gemini_cfg_t *cfg, aixasm_ai_mode_t mode,
                        const char *query, const char *code_block,
                        aixasm_gemini_resp_t *out) {
    if (!out) return -1;
    memset(out, 0, sizeof(*out));
    aixasm_gemini_cfg_t eff;
    if (cfg && cfg->api_key[0]) eff = *cfg;
    else (void)aixasm_gemini_cfg_load(&eff, NULL);

#ifdef AIXASM_HAS_CURL
    if (eff.api_key[0]) {
        char req_body[8192];
        if (aixasm_gemini_build_request(mode, query, code_block, req_body, sizeof(req_body)) > 0) {
            char url[512];
            snprintf(url, sizeof(url), "%s/%s:generateContent?key=%s",
                     eff.endpoint[0] ? eff.endpoint : "https://generativelanguage.googleapis.com/v1beta/models",
                     eff.model[0] ? eff.model : "gemini-2.5-flash",
                     eff.api_key);
            CURL *curl = curl_easy_init();
            if (curl) {
                gm_mb_t mb = { NULL, 0, 0 };
                struct curl_slist *hdrs = curl_slist_append(NULL, "Content-Type: application/json");
                curl_easy_setopt(curl, CURLOPT_URL, url);
                curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
                curl_easy_setopt(curl, CURLOPT_POSTFIELDS, req_body);
                curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, gm_cb);
                curl_easy_setopt(curl, CURLOPT_WRITEDATA, &mb);
                curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
                curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 8L);
                curl_easy_setopt(curl, CURLOPT_CAINFO, "/etc/ssl/certs/ca-certificates.crt");
                CURLcode rc = curl_easy_perform(curl);
                long hcode = 0;
                curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &hcode);
                out->http_status = (int)hcode;
                curl_slist_free_all(hdrs);
                curl_easy_cleanup(curl);
                if (rc == CURLE_OK && mb.data && hcode >= 200 && hcode < 300) {
                    if (aixasm_gemini_parse_response(mb.data, out->text, sizeof(out->text),
                                                     out->err, sizeof(out->err)) == 0) {
                        free(mb.data);
                        out->ok = 1;
                        out->used_live_api = 1;
                        return 0;
                    }
                } else {
                    snprintf(out->err, sizeof(out->err), "Gemini HTTP %ld (%s)", hcode,
                             curl_easy_strerror(rc));
                }
                free(mb.data);
            }
        }
    }
#endif
    /* Clean fallback to built-in 68060 & AmigaOS LVO reference */
    aixasm_local_ref_search(mode, query, code_block, out->text, sizeof(out->text));
    out->ok = 1;
    out->used_live_api = 0;
    return 0;
}
