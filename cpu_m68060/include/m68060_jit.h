#ifndef AMIGAOS68K_M68060_JIT_H
#define AMIGAOS68K_M68060_JIT_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct m68060_cpu m68060_cpu_t;

typedef struct {
    uint64_t blocks_compiled;
    uint64_t jit_hits;
    uint64_t jit_insns;
    uint64_t interp_insns;
    uint64_t flushes;
    uint64_t code_bytes_used;
    uint64_t code_bytes_cap;
    uint64_t chains_patched;
    uint64_t fpu_insns;
    bool     active;
} m68k_jit_stats_t;

bool     m68060_jit_init(m68060_cpu_t *cpu);
void     m68060_jit_destroy(m68060_cpu_t *cpu);
void     m68060_jit_flush(m68060_cpu_t *cpu);
void     m68060_jit_set_enabled(m68060_cpu_t *cpu, bool enabled);
void     m68060_jit_set_threshold(m68060_cpu_t *cpu, uint32_t thresh);
void     m68060_jit_get_stats(const m68060_cpu_t *cpu, m68k_jit_stats_t *out);
bool     m68060_jit_page_has_code(const m68060_cpu_t *cpu, uint32_t pa_page);
void     m68060_jit_on_write(m68060_cpu_t *cpu, uint32_t pa, uint32_t size);
void     m68060_jit_invalidate_page(m68060_cpu_t *cpu, uint32_t pa);
void     m68060_jit_on_pflush(m68060_cpu_t *cpu);
void     m68060_jit_note_interp(m68060_cpu_t *cpu);
uint64_t m68060_jit_exec_block(m68060_cpu_t *cpu, uint64_t max_insns);

#ifdef __cplusplus
}
#endif

#endif /* AMIGAOS68K_M68060_JIT_H */
