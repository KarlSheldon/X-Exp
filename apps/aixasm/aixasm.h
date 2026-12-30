#ifndef AIXASM_H
#define AIXASM_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "m68060.h"

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * AmI x64 Asm 1.0 — Clean-Room MC68000-MC68060 Assembly IDE, Assembler, Linker,
 * Disassembler, Debugger, Profiler, Monitor, Hunk/Hex/ASCII & Gemini AI
 * ========================================================================= */

#define AIXASM_MAX_SECS      8
#define AIXASM_MAX_SYMS      1024
#define AIXASM_MAX_RELOCS    2048
#define AIXASM_MAX_LINEMAP   4096
#define AIXASM_MAX_MACROS    128
#define AIXASM_MAX_INCDIRS   8
#define AIXASM_MAX_SEC_BYTES (128U * 1024U)
#define AIXASM_MAX_ERR       4096
#define AIXASM_MAX_BPS       32
#define AIXASM_MAX_WPS       16
#define AIXASM_MAX_PROF      1024
#define AIXASM_DBG_RAM_SIZE  (2U * 1024U * 1024U)
#define AIXASM_DBG_LOAD_BASE 0x00010000U
#define AIXASM_DBG_STACK_TOP 0x001E0000U
#define AIXASM_DBG_EXIT_PC   0x000000FEU
#define AIXASM_DBG_LVO_BASE  0x000F0000U
#define AIXASM_DBG_LVO_END   0x000F4000U
#define AIXASM_DBG_EXECBASE  0x000F0400U
#define AIXASM_DBG_DOSBASE   0x000F1400U
#define AIXASM_DBG_INTBASE   0x000F2400U
#define AIXASM_DBG_GFXBASE   0x000F3400U

/* Assembly output / addressing mode */
typedef enum aixasm_mode {
    AIXASM_MODE_FIXED = 0,   /* Fixed/relocatable (HUNK_RELOC32) */
    AIXASM_MODE_PIC   = 1,   /* Position-independent (auto PC-relative, 0 relocs) */
    AIXASM_MODE_RAW   = 2    /* Raw binary bytes at ORG */
} aixasm_mode_t;

/* Section types */
typedef enum aixasm_sec_type {
    AIXASM_SEC_CODE = 0,
    AIXASM_SEC_DATA = 1,
    AIXASM_SEC_BSS  = 2
} aixasm_sec_type_t;

/* Syntax highlighting token classes */
typedef enum asm_tok_cls {
    ASM_TOK_NORMAL    = 0,
    ASM_TOK_MNEMONIC  = 1,
    ASM_TOK_DIRECTIVE = 2,
    ASM_TOK_REGISTER  = 3,
    ASM_TOK_LABEL     = 4,
    ASM_TOK_MACRO     = 5,
    ASM_TOK_NUMBER    = 6,
    ASM_TOK_STRING    = 7,
    ASM_TOK_COMMENT   = 8,
    ASM_TOK_OPERATOR  = 9
} asm_tok_cls_t;

/* Hunk IDs (AmigaOS standard) */
#define AIX_HUNK_UNIT         0x03E7U
#define AIX_HUNK_NAME         0x03E8U
#define AIX_HUNK_CODE         0x03E9U
#define AIX_HUNK_DATA         0x03EAU
#define AIX_HUNK_BSS          0x03EBU
#define AIX_HUNK_RELOC32      0x03ECU
#define AIX_HUNK_EXT          0x03EFU
#define AIX_HUNK_SYMBOL       0x03F0U
#define AIX_HUNK_DEBUG        0x03F1U
#define AIX_HUNK_END          0x03F2U
#define AIX_HUNK_HEADER       0x03F3U
#define AIX_HUNK_RELOC32SHORT 0x03FCU
#define AIX_EXT_DEF           1U
#define AIX_EXT_ABS           2U
#define AIX_EXT_REF32         129U
#define AIX_EXT_REF16         131U
#define AIX_HUNKF_CHIP        0x40000000U
#define AIX_HUNKF_FAST        0x80000000U

typedef struct aixasm_sec {
    char              name[40];
    aixasm_sec_type_t type;
    uint32_t          mem_flags;   /* 0, AIX_HUNKF_CHIP, AIX_HUNKF_FAST */
    uint32_t          org_addr;    /* used in RAW mode or explicit ORG */
    int               has_org;
    uint32_t          size;        /* emitted bytes (or BSS size) */
    uint8_t          *data;        /* heap allocated for CODE/DATA */
    uint32_t          cap;
} aixasm_sec_t;

typedef struct aixasm_sym {
    char     name[48];
    uint32_t value;
    int      sec_idx;      /* -1 = ABS/EQU, >=0 = section index */
    uint8_t  defined;
    uint8_t  is_equ;
    uint8_t  is_xdef;
    uint8_t  is_xref;
    uint8_t  is_proc;
    uint8_t  is_local;
} aixasm_sym_t;

typedef struct aixasm_reloc {
    int      sec_idx;
    uint32_t offset;       /* byte offset in section */
    int      target_sec;   /* >=0 for internal section reloc */
    int      sym_idx;      /* >=0 for XREF external reloc */
    uint8_t  size;         /* 4 = 32-bit, 2 = 16-bit */
    uint8_t  pc_rel;       /* 1 if PC-relative external */
} aixasm_reloc_t;

typedef struct aixasm_linemap {
    int      line;         /* 1-based source line */
    int      sec_idx;
    uint32_t offset;       /* offset in section */
    uint32_t size;
} aixasm_linemap_t;

typedef struct aixasm_asm_opts {
    aixasm_mode_t mode;
    int           emit_obj;    /* 1 = HUNK_UNIT .o object */
    int           emit_syms;   /* 1 = include HUNK_SYMBOL */
    const char   *base_dir;
    const char   *inc_dirs[AIXASM_MAX_INCDIRS];
    int           inc_count;
} aixasm_asm_opts_t;

typedef struct aixasm_asm_result {
    int               ok;
    int               error_count;
    int               warn_count;
    int               first_err_line;
    aixasm_mode_t     effective_mode;
    int               sec_count;
    aixasm_sec_t      secs[AIXASM_MAX_SECS];
    int               sym_count;
    aixasm_sym_t      syms[AIXASM_MAX_SYMS];
    int               reloc_count;
    aixasm_reloc_t    relocs[AIXASM_MAX_RELOCS];
    int               lmap_count;
    aixasm_linemap_t  lmap[AIXASM_MAX_LINEMAP];
    uint8_t          *out_buf;      /* serialized Hunk exe / Hunk obj / raw bytes */
    size_t            out_size;
    char              log[AIXASM_MAX_ERR];
} aixasm_asm_result_t;

/* Parsed Hunk info (for Hunk Viewer & Linker) */
typedef struct aixasm_hunk_sym {
    char     name[48];
    uint32_t value;
    uint8_t  kind;         /* 0=SYM, 1=EXT_DEF, 2=EXT_ABS, 3=EXT_REF32, 4=EXT_REF16 */
    int      ref_count;
    uint32_t refs[32];
} aixasm_hunk_sym_t;

typedef struct aixasm_hunk_entry {
    int               index;
    uint32_t          type;          /* AIX_HUNK_CODE/DATA/BSS */
    uint32_t          mem_flags;
    uint32_t          alloc_size;    /* bytes from header/table */
    uint32_t          data_size;     /* actual payload bytes */
    uint32_t          data_off;      /* offset inside source file buffer */
    int               reloc_count;
    int               sym_count;
    char              name[40];
} aixasm_hunk_entry_t;

typedef struct aixasm_hunk_info {
    int                 is_valid;
    int                 is_object;     /* 1 = HUNK_UNIT (.o), 0 = HUNK_HEADER (exe) */
    char                unit_name[48];
    int                 hunk_count;
    int                 total_relocs;
    int                 total_syms;
    aixasm_hunk_entry_t hunks[16];
    aixasm_hunk_sym_t   syms[128];
} aixasm_hunk_info_t;

/* Disassembler symbol callback */
typedef const char *(*aixasm_sym_lookup_fn)(void *ctx, uint32_t addr);

/* Debugger & Profiler */
typedef struct aixasm_bp {
    uint32_t addr;
    uint8_t  enabled;
    uint8_t  temp;         /* 1 = step-over temp BP */
    uint32_t hits;
} aixasm_bp_t;

typedef struct aixasm_wp {
    uint32_t addr;
    uint32_t len;
    uint8_t  enabled;
    uint8_t  last_val;
} aixasm_wp_t;

typedef struct aixasm_prof_entry {
    uint32_t pc;
    char     sym[32];
    uint64_t hits;
    uint64_t cycles;
    uint64_t paired;
} aixasm_prof_entry_t;

typedef struct aixasm_dbg {
    m68060_cpu_t        cpu;
    uint8_t            *ram;
    uint32_t            ram_size;
    uint32_t            load_base;
    uint32_t            code_end;
    uint32_t            entry_pc;
    uint32_t            last_pc;
    uint16_t            last_opcode;
    int                 loaded;
    int                 running;
    int                 exited;
    int                 hit_bp;
    int                 hit_fault;
    uint32_t            exit_code;
    char                stop_reason[96];

    aixasm_bp_t         bps[AIXASM_MAX_BPS];
    int                 bp_count;
    aixasm_wp_t         wps[AIXASM_MAX_WPS];
    int                 wp_count;

    uint32_t            alloc_cur;
    uint32_t            open_libs[16];
    char                console_buf[2048];
    size_t              console_len;

    /* Symbol table copied from assembled result (optional) */
    int                 sym_count;
    aixasm_sym_t        syms[256];
    uint32_t            sec_bases[AIXASM_MAX_SECS];

    /* Profiler */
    int                 prof_enabled;
    uint64_t            prof_insns;
    uint64_t            prof_cycles;
    uint64_t            prof_paired;
    uint64_t            prof_int;
    uint64_t            prof_fpu;
    uint64_t            prof_branch;
    uint64_t            prof_mem;
    uint32_t            prev_rd_mask;
    uint32_t            prev_wr_mask;
    uint8_t             prev_can_pair;
    aixasm_prof_entry_t prof[AIXASM_MAX_PROF];
    int                 prof_count;
} aixasm_dbg_t;

/* Monitor memory access callbacks (for live OS RAM/task memory or debugger RAM) */
typedef int (*aixasm_mon_read_fn)(void *ctx, long pid, uint32_t addr, uint8_t *dst, uint32_t len);
typedef int (*aixasm_mon_write_fn)(void *ctx, long pid, uint32_t addr, const uint8_t *src, uint32_t len);
typedef int (*aixasm_mon_tasks_fn)(void *ctx, char *out_text, size_t cap);

typedef struct aixasm_mon_ctx {
    aixasm_dbg_t       *dbg;
    long                target_pid;     /* -1 = debugger RAM, 0 = host/sys RAM, >0 = task PID */
    aixasm_mon_read_fn  mem_read;
    aixasm_mon_write_fn mem_write;
    aixasm_mon_tasks_fn list_tasks;
    void               *user_ctx;
    uint32_t            cur_addr;
    char                out_buf[8192];
    size_t              out_len;
} aixasm_mon_ctx_t;

/* Gemini AI config & response */
typedef enum aixasm_ai_mode {
    AIXASM_AI_QUERY    = 0,
    AIXASM_AI_EXPLAIN  = 1,
    AIXASM_AI_OPTIMIZE = 2,
    AIXASM_AI_DEBUG    = 3
} aixasm_ai_mode_t;

typedef struct aixasm_gemini_cfg {
    char api_key[160];
    char model[64];
    char endpoint[160];
} aixasm_gemini_cfg_t;

typedef struct aixasm_gemini_resp {
    int  ok;
    int  used_live_api;
    int  http_status;
    char text[8192];
    char err[256];
} aixasm_gemini_resp_t;

/* ==================== Syntax Highlighter (aixasm_syntax.c) ==================== */
void     aixasm_highlight_line(const char *line, int len, uint8_t *out_cls);
uint32_t aixasm_tok_color(uint8_t cls);

/* ==================== Assembler (aixasm_asm.c) ==================== */
void aixasm_result_init(aixasm_asm_result_t *res);
void aixasm_result_free(aixasm_asm_result_t *res);
int  aixasm_assemble(const char *src, const aixasm_asm_opts_t *opts, aixasm_asm_result_t *out);
int  aixasm_assemble_file(const char *path, const aixasm_asm_opts_t *opts, aixasm_asm_result_t *out);
int  aixasm_assemble_line(const char *line, uint32_t pc, uint8_t *out_bytes, int max_bytes);

/* ==================== Hunk Emitter, Linker & Viewers (aixasm_hunk.c) ==================== */
int aixasm_emit_hunk_exe(aixasm_asm_result_t *res, int include_syms);
int aixasm_emit_hunk_obj(aixasm_asm_result_t *res);
int aixasm_link_objects(const char **obj_paths, int obj_count, const char *out_exe,
                        char *log_buf, size_t log_cap);
int aixasm_parse_hunk(const uint8_t *buf, size_t sz, aixasm_hunk_info_t *out);
int aixasm_format_hunk_report(const aixasm_hunk_info_t *hi, char *out, size_t cap);
int aixasm_format_hex_view(const uint8_t *buf, size_t sz, uint32_t base_addr,
                           int start_row, int max_rows, char *out, size_t cap);
int aixasm_format_ascii_strings(const uint8_t *buf, size_t sz, uint32_t base_addr,
                                int min_len, char *out, size_t cap);
int aixasm_write_file(const char *path, const void *buf, size_t sz);
uint8_t *aixasm_read_file(const char *path, size_t *out_sz);

/* ==================== Disassembler (aixasm_disasm.c) ==================== */
const char *aixasm_lvo_name(const char *lib_hint, int32_t offset);
int aixasm_disasm_one(const uint8_t *buf, size_t len, uint32_t pc,
                      aixasm_sym_lookup_fn sym_fn, void *sym_ctx,
                      char *out, size_t out_cap);
int aixasm_disasm_block(const uint8_t *buf, size_t len, uint32_t base_pc,
                        int max_insns, aixasm_sym_lookup_fn sym_fn, void *sym_ctx,
                        char *out, size_t out_cap);
int aixasm_disasm_to_source(const uint8_t *buf, size_t len, uint32_t base_pc,
                            int max_insns, char *out, size_t out_cap);

/* ==================== Debugger & Profiler (aixasm_dbg.c) ==================== */
int  aixasm_dbg_init(aixasm_dbg_t *dbg);
void aixasm_dbg_free(aixasm_dbg_t *dbg);
void aixasm_dbg_reset(aixasm_dbg_t *dbg);
void aixasm_dbg_import_syms(aixasm_dbg_t *dbg, const aixasm_asm_result_t *res);
int  aixasm_dbg_load_hunk(aixasm_dbg_t *dbg, const uint8_t *buf, size_t sz,
                          char *log_buf, size_t log_cap);
int  aixasm_dbg_load_raw(aixasm_dbg_t *dbg, const uint8_t *buf, size_t sz, uint32_t org);
int  aixasm_dbg_step_into(aixasm_dbg_t *dbg);
int  aixasm_dbg_step_over(aixasm_dbg_t *dbg, uint32_t max_steps);
int  aixasm_dbg_continue(aixasm_dbg_t *dbg, uint32_t max_steps);
int  aixasm_dbg_bp_add(aixasm_dbg_t *dbg, uint32_t addr, int is_temp);
int  aixasm_dbg_bp_del(aixasm_dbg_t *dbg, uint32_t addr);
void aixasm_dbg_bp_clear(aixasm_dbg_t *dbg);
int  aixasm_dbg_bp_has(const aixasm_dbg_t *dbg, uint32_t addr);
int  aixasm_dbg_wp_add(aixasm_dbg_t *dbg, uint32_t addr, uint32_t len);
int  aixasm_dbg_prof_report(const aixasm_dbg_t *dbg, char *out, size_t cap, int max_rows);
const char *aixasm_dbg_sym_lookup(void *ctx, uint32_t addr);
void aixasm_dbg_format_regs(const aixasm_dbg_t *dbg, char *out, size_t cap);

/* ==================== Monitor (aixasm_mon.c) ==================== */
void aixasm_mon_init(aixasm_mon_ctx_t *m, aixasm_dbg_t *dbg);
int  aixasm_mon_exec(aixasm_mon_ctx_t *m, const char *cmdline, char *reply, size_t reply_cap);

/* ==================== Google Gemini AI Search (aixasm_gemini.c) ==================== */
void aixasm_gemini_cfg_default(aixasm_gemini_cfg_t *cfg);
int  aixasm_gemini_cfg_load(aixasm_gemini_cfg_t *cfg, const char *path);
int  aixasm_gemini_cfg_save(const aixasm_gemini_cfg_t *cfg, const char *path);
int  aixasm_gemini_build_request(aixasm_ai_mode_t mode, const char *query,
                                 const char *code_block, char *out_json, size_t cap);
int  aixasm_gemini_parse_response(const char *json, char *out_text, size_t cap,
                                  char *out_err, size_t err_cap);
int  aixasm_local_ref_search(aixasm_ai_mode_t mode, const char *query,
                             const char *code_block, char *out, size_t cap);
int  aixasm_gemini_query(const aixasm_gemini_cfg_t *cfg, aixasm_ai_mode_t mode,
                         const char *query, const char *code_block,
                         aixasm_gemini_resp_t *out);

#ifdef __cplusplus
}
#endif

#endif /* AIXASM_H */
