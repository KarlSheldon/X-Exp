#include <stdint.h>

/* Compiled with m68k-linux-gnu-gcc -m68060 -O2 -ffreestanding -nostdlib
 * Executed inside our clean-room MC68060 emulator to validate real GCC codegen! */
static uint32_t crc32_calc(const char *s) {
    uint32_t crc = 0xFFFFFFFFU;
    while (*s) {
        crc ^= (uint8_t)*s++;
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320U : 0U);
    }
    return ~crc;
}

static void qsort_u32(uint32_t *a, int lo, int hi) {
    if (lo >= hi) return;
    uint32_t p = a[(lo + hi) / 2];
    int i = lo, j = hi;
    while (i <= j) {
        while (a[i] < p) i++;
        while (a[j] > p) j--;
        if (i <= j) { uint32_t t = a[i]; a[i] = a[j]; a[j] = t; i++; j--; }
    }
    if (lo < j) qsort_u32(a, lo, j);
    if (i < hi) qsort_u32(a, i, hi);
}

__attribute__((section(".text.start")))
void _start(void) {
    volatile uint32_t *out = (volatile uint32_t *)0x00008000U;
    uint32_t arr[8] = { 42, 7, 99, 1, 13, 55, 3, 28 };
    qsort_u32(arr, 0, 7);
    out[0] = crc32_calc("AmigaOS68k-MC68060");
    out[1] = arr[0];
    out[2] = arr[7];
    uint64_t big = 0x12345678ULL * 0x10000002ULL;
    out[3] = (uint32_t)(big >> 32);
    out[4] = (uint32_t)big;
    __asm__ volatile("stop #0x2700");
}
