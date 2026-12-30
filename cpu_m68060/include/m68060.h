#ifndef AMIGAOS68K_M68060_H
#define AMIGAOS68K_M68060_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* MC68060 Status Register bits */
#define M68K_SR_C    0x0001U
#define M68K_SR_V    0x0002U
#define M68K_SR_Z    0x0004U
#define M68K_SR_N    0x0008U
#define M68K_SR_X    0x0010U
#define M68K_SR_IPL  0x0700U
#define M68K_SR_M    0x1000U
#define M68K_SR_S    0x2000U
#define M68K_SR_T0   0x4000U
#define M68K_SR_T1   0x8000U

/* MC68060 PCR: Authentic Rev 1 MC68060 ID = 0x0430xxxx */
#define M68060_PCR_DEFAULT 0x04300100U

/* Exception vectors */
#define VEC_ACCESS_FAULT   2
#define VEC_ADDRESS_ERROR  3
#define VEC_ILLEGAL        4
#define VEC_DIV_ZERO       5
#define VEC_CHK            6
#define VEC_TRAPV          7
#define VEC_PRIV_VIOL      8
#define VEC_TRACE          9
#define VEC_LINE_A         10
#define VEC_LINE_F         11
#define VEC_FORMAT_ERR     14
#define VEC_AUTO_IRQ_BASE  24  /* + level 1..7 */
#define VEC_TRAP_BASE      32  /* + 0..15 */

/* 68060 Fault Status Long Word (FSLW) bits */
#define FSLW_READ     (1U << 24)
#define FSLW_WRITE    (1U << 23)
#define FSLW_TM_UDATA (1U << 16)
#define FSLW_TM_UCODE (2U << 16)
#define FSLW_TM_SDATA (5U << 16)
#define FSLW_TM_SCODE (6U << 16)
#define FSLW_TWE      (1U << 15) /* transfer write error */
#define FSLW_RE       (1U << 14) /* read error */
#define FSLW_SP       (1U << 12) /* supervisor protection */
#define FSLW_WP       (1U << 11) /* write protection (COW!) */
#define FSLW_TTR      (1U << 10)
#define FSLW_PTA      (1U << 9)
#define FSLW_PTB      (1U << 8)
#define FSLW_IL       (1U << 7)
#define FSLW_PF       (1U << 6)  /* page fault / invalid descriptor */
#define FSLW_SBE      (1U << 5)

/* IEEE-754 80-bit extended float aligned to native x87 tbyte layout (16 bytes) */
typedef struct {
    uint64_t mant;     /* +0: explicit integer bit at bit 63 */
    uint16_t exp_sign; /* +8: bit15 = sign, bits 14..0 = biased exponent (bias 16383) */
    uint16_t pad[3];   /* +10..15: zero padding */
} fp80_t;

/* Fast software ATC/TLB entry (4096 entries indexed by (va >> 12) & 0xFFF) */
#define M68K_ATC_SIZE 4096U
typedef struct {
    uint32_t va_tag;     /* va & 0xFFFFF000 (invalid if flags == 0) */
    uint32_t pa_base;    /* pa & 0xFFFFF000 */
    uint8_t *host_ptr;   /* direct host RAM pointer if RAM-backed, else NULL */
    uint8_t  flags;      /* bit0=valid, bit1=supervisor_only, bit2=write_protect, bit3=mmio */
    uint8_t  pad[3];
} m68k_atc_entry_t;

#define ATC_VALID   0x01U
#define ATC_SUPERV  0x02U
#define ATC_WP      0x04U
#define ATC_MMIO     0x08U
#define ATC_JIT_CODE 0x10U

/* Memory / MMIO / Paravirt host bridge callbacks */
typedef struct m68060_cpu m68060_cpu_t;
struct m68k_jit;

typedef struct {
    /* Translate a physical address to direct host pointer (or NULL for MMIO) */
    uint8_t *(*phys_to_host)(void *ctx, uint32_t paddr, uint32_t size, bool *out_readonly);
    /* Physical MMIO read/write (big-endian values returned/passed in host endian) */
    uint32_t (*mmio_read)(void *ctx, uint32_t paddr, int size);
    void     (*mmio_write)(void *ctx, uint32_t paddr, int size, uint32_t val);
    /* Optional hook for RESET / HALT / STOP */
    void     (*on_reset)(void *ctx);
    void     (*on_halt)(void *ctx, uint32_t reason);
    void    *ctx;
    /* Optional executable arena allocator for x86_64 JIT (appended to preserve positional initializers) */
    void    *(*alloc_exec)(void *ctx, size_t size);
} m68k_host_ops_t;

struct m68060_cpu {
    uint32_t d[8];
    uint32_t a[8];
    uint32_t usp, isp, msp;
    uint32_t pc;
    uint32_t fault_pc;
    uint16_t sr;
    uint32_t vbr;
    uint32_t sfc, dfc;
    uint32_t cacr;
    uint32_t pcr;
    /* 68060 Paged MMU control registers */
    uint32_t urp, srp;
    uint32_t tc;
    uint32_t itt0, itt1, dtt0, dtt1;
    uint32_t mmusr;
    uint32_t bus_error_addr;
    uint32_t bus_error_fslw;
    uint32_t save_a[8];
    uint32_t save_d[8];
    uint16_t save_sr;
    uint32_t exc_pc;
    uint32_t exc_isp;
    uint16_t exc_sr;
    bool     faulted;

    /* 68060 IEEE-754 FPU */
    fp80_t   fp[8];
    uint32_t fpcr, fpsr, fpiar;

    /* Runtime state */
    uint8_t  pending_irq; /* highest pending autovector level 0..7 */
    bool     stopped;
    bool     halted;
    bool     in_exc_frame;
    uint64_t cycles;
    uint64_t insns;

    m68k_host_ops_t host;
    m68k_atc_entry_t atc_r[2][M68K_ATC_SIZE]; /* [0]=user (URP), [1]=supervisor (SRP) */
    m68k_atc_entry_t atc_w[2][M68K_ATC_SIZE];

    /* Optional x86_64 JIT state (kept at end so hot register fields stay within disp8) */
    struct m68k_jit *jit;
    bool     jit_enabled;

    /* SetCPU / compatibility profile state (appended after jit_enabled to keep JIT offsets stable) */
    uint32_t cpu_profile;      /* 0=68000, 1=68010, 2=68020, 3=68030, 4=68040, 6=68060 */
    uint32_t compat_flags;     /* CPUCTL_COMPAT_* */
    uint32_t fpu_mode;         /* 0=NONE, 1=68881, 2=68882, 4=68040, 6=68060 */
    uint32_t mmu_ctl_flags;    /* CPUCTL_MMU_* */
    uint32_t enforcer_hits;
    uint32_t enforcer_last_pc;
    uint32_t enforcer_last_va;
};

#include "m68060_jit.h"

/* Core API */
void m68060_init(m68060_cpu_t *cpu, const m68k_host_ops_t *ops);
void m68060_reset(m68060_cpu_t *cpu);
void m68060_set_sr(m68060_cpu_t *cpu, uint16_t new_sr);
void m68060_set_irq(m68060_cpu_t *cpu, uint8_t level);
void m68060_raise_exception(m68060_cpu_t *cpu, int vec, uint32_t pc_frame);
void m68060_raise_access_fault(m68060_cpu_t *cpu, uint32_t fa, uint32_t fslw);
int  m68060_step(m68060_cpu_t *cpu);
uint64_t m68060_run(m68060_cpu_t *cpu, uint64_t max_insns);
uint32_t m68060_ea_index(m68060_cpu_t *c, uint32_t base, bool is_pc_base, uint32_t ext_pc);

/* MMU API */
void m68060_atc_flush_all(m68060_cpu_t *cpu);
void m68060_atc_flush_user(m68060_cpu_t *cpu);
void m68060_atc_flush_page(m68060_cpu_t *cpu, uint32_t va);
bool m68060_translate(m68060_cpu_t *cpu, uint32_t va, bool is_write, bool is_code,
                      bool is_super, uint32_t *out_pa, uint8_t **out_host, bool *out_mmio);

/* Checked Virtual Memory Accessors (big-endian) */
uint8_t  m68k_read8 (m68060_cpu_t *cpu, uint32_t va);
uint16_t m68k_read16(m68060_cpu_t *cpu, uint32_t va);
uint32_t m68k_read32(m68060_cpu_t *cpu, uint32_t va);
uint16_t m68k_fetch16(m68060_cpu_t *cpu);
uint32_t m68k_fetch32(m68060_cpu_t *cpu);
void     m68k_write8 (m68060_cpu_t *cpu, uint32_t va, uint8_t  val);
void     m68k_write16(m68060_cpu_t *cpu, uint32_t va, uint16_t val);
void     m68k_write32(m68060_cpu_t *cpu, uint32_t va, uint32_t val);

/* Physical helpers (used by MMU table walker) */
uint32_t m68k_phys_read32(m68060_cpu_t *cpu, uint32_t pa);
void     m68k_phys_write32(m68060_cpu_t *cpu, uint32_t pa, uint32_t val);

/* Soft-float 80-bit FPU API */
fp80_t fp80_from_int32(int32_t v);
int32_t fp80_to_int32(fp80_t x, int trunc);
fp80_t fp80_from_f32(uint32_t bits);
uint32_t fp80_to_f32(fp80_t x);
fp80_t fp80_from_f64(uint64_t bits);
uint64_t fp80_to_f64(fp80_t x);
fp80_t fp80_add(fp80_t a, fp80_t b);
fp80_t fp80_sub(fp80_t a, fp80_t b);
fp80_t fp80_mul(fp80_t a, fp80_t b);
fp80_t fp80_div(fp80_t a, fp80_t b);
fp80_t fp80_abs(fp80_t a);
fp80_t fp80_neg(fp80_t a);
fp80_t fp80_sqrt(fp80_t a);
fp80_t fp80_sin(fp80_t a);
fp80_t fp80_cos(fp80_t a);
fp80_t fp80_tan(fp80_t a);
fp80_t fp80_atan(fp80_t a);
fp80_t fp80_exp(fp80_t a);
fp80_t fp80_log(fp80_t a);
fp80_t fp80_log10(fp80_t a);
fp80_t fp80_scale(fp80_t dst, int32_t s);
fp80_t fp80_getexp(fp80_t x);
fp80_t fp80_getman(fp80_t x);
fp80_t fp80_fmod(fp80_t dst, fp80_t src);
fp80_t fp80_frem(fp80_t dst, fp80_t src);
int    fp80_cmp(fp80_t a, fp80_t b); /* -1, 0, 1, or 2 for NaN */
int    fp80_is_zero(fp80_t a);
int    fp80_is_neg(fp80_t a);
int    fp80_is_nan(fp80_t a);
int    fp80_is_inf(fp80_t a);
fp80_t fp80_const(int rom_offset);
void   m68060_exec_fline(m68060_cpu_t *cpu, uint16_t op);

/* Paravirtualized Hardware Bridge ($FF000000 - $FFFFFFFF) */
#define PV_BASE        0xFF000000U
#define PV_SYS_BASE    0xFF000000U
#define PV_SER_BASE    0xFF001000U
#define PV_FB_BASE     0xFF002000U
#define PV_HID_BASE    0xFF003000U
#define PV_BLK_BASE    0xFF004000U
#define PV_AUDIO_BASE  0xFF005000U
#define PV_PRN_BASE    0xFF006000U
#define PV_RTC_BASE    0xFF007000U
#define PV_TIMER_BASE  0xFF008000U

/* PV_SYS registers */
#define PV_SYS_MAGIC       0x00 /* RO: 0x414D3036 "AM06" */
#define PV_SYS_RAM_SIZE    0x04 /* RO: 68060 usable RAM bytes */
#define PV_SYS_ROM_BASE    0x08 /* RO: 0x00F80000 */
#define PV_SYS_ROM_SIZE    0x0C /* RO: 512KB */
#define PV_SYS_EXT_BASE    0x10 /* RO: 0x00E00000 */
#define PV_SYS_EXT_SIZE    0x14 /* RO: 1.5MB */
#define PV_SYS_KMOD_COUNT  0x18 /* RO */
#define PV_SYS_CMD         0x20 /* WO: 1=poweroff, 2=reboot, 3=kmod_info, 4=kmod_unload, 5=cpu_info */
#define PV_SYS_ARG0        0x24
#define PV_SYS_ARG1        0x28
#define PV_SYS_RESULT      0x2C
#define PV_SYS_CPU_COUNT   0x30
#define PV_SYS_PCI_COUNT   0x34

/* PV_SER registers */
#define PV_SER_TX          0x00 /* WO: write byte */
#define PV_SER_RX          0x04 /* RO: read byte or 0xFFFFFFFF */
#define PV_SER_STATUS      0x08 /* RO: bit0=rx_ready, bit1=tx_ready */

/* PV_FB registers */
#define PV_FB_WIDTH        0x00
#define PV_FB_HEIGHT       0x04
#define PV_FB_PITCH        0x08
#define PV_FB_CMD          0x0C /* 1=clear, 2=fill_rect, 3=draw_char, 4=blit, 5=console_putc, 6=set_emulated_mode, 7=blit_scaled_be, 8=accel_fill, 9=accel_blit, 10=accel_mask_blit, 11=gpu_info_str, 12=wait_vblank */
#define PV_FB_X            0x10
#define PV_FB_Y            0x14
#define PV_FB_W            0x18
#define PV_FB_H            0x1C
#define PV_FB_FG           0x20
#define PV_FB_BG           0x24
#define PV_FB_DATA         0x28 /* char or 68060 guest phys addr for blit */
#define PV_FB_STRIDE       0x2C /* RW: source pixel stride for CMD=4 blit (0 = fb_w) */
#define PV_FB_LOGICAL_W    0x30 /* RW: active monitor logical width */
#define PV_FB_LOGICAL_H    0x34 /* RW: active monitor logical height */
#define PV_FB_DEPTH        0x38 /* RW: active bit depth (1..32) */
#define PV_FB_MODE_FLAGS   0x3C /* RW: PV_FBF_* emulation flags */
#define PV_FB_BORDER_COLOR 0x40 /* RW: ARGB32 overscan border color */
#define PV_FB_VIEW_X       0x44 /* RO: viewport X inside physical GOP */
#define PV_FB_VIEW_Y       0x48 /* RO: viewport Y inside physical GOP */
#define PV_FB_VIEW_W       0x4C /* RO: viewport W inside physical GOP */
#define PV_FB_VIEW_H       0x50 /* RO: viewport H inside physical GOP */
#define PV_FB_OVERSCAN_XY  0x54 /* RW: (oscan_x & 0xFFFF) | ((oscan_y & 0xFFFF) << 16) */
#define PV_FB_SRC_PA       0x58 /* RW: guest phys addr of source ARGB32 buffer */
#define PV_FB_SRC_STRIDE   0x5C /* RW: source stride in pixels */
#define PV_FB_DST_PA       0x60 /* RW: guest phys addr of dest ARGB32 buffer */
#define PV_FB_DST_STRIDE   0x64 /* RW: dest stride in pixels */
#define PV_FB_OP_PARAM     0x68 /* RW: 0x00..0xF0=minterm, 0x100..0x1FF=alpha, 0x200=colorkey */
#define PV_FB_MASK_PA      0x6C /* RW: guest phys addr of 1-bit MSB-first BOB mask */
#define PV_FB_MASK_BPR     0x70 /* RW: mask bytes per row */
#define PV_FB_GPU_CAPS     0x74 /* RO: GPU_CAP_* bitmask */
#define PV_FB_GPU_VID_PID  0x78 /* RO: (vendor_id << 16) | device_id */
#define PV_FB_GPU_VRAM_MB  0x7C /* RO: detected VRAM / aperture MiB */

#define PV_FBF_ASPECT_4_3  (1U << 0)
#define PV_FBF_SCANLINES   (1U << 1)
#define PV_FBF_INTERLACE   (1U << 2)
#define PV_FBF_OCS_12BIT   (1U << 3)
#define PV_FBF_MONO_A2024  (1U << 4)
#define PV_FBF_OVERSCAN    (1U << 5)
#define PV_FBF_VESA_NATIVE (1U << 6)

/* PV_HID registers */
#define PV_HID_POLL        0x00 /* RO: 1 if event popped */
#define PV_HID_TYPE        0x04
#define PV_HID_KEY         0x08 /* rawkey | (ascii << 8) | (mod << 16) */
#define PV_HID_MOUSE_XY    0x0C /* dx | (dy << 16) */
#define PV_HID_BUTTONS     0x10

/* PV_BLK registers */
#define PV_BLK_COUNT       0x00 /* RO: number of block devs */
#define PV_BLK_SEL         0x04 /* RW: selected disk index */
#define PV_BLK_SEC_SIZE    0x08 /* RO */
#define PV_BLK_TOTAL_LO    0x0C /* RO */
#define PV_BLK_TOTAL_HI    0x10 /* RO */
#define PV_BLK_LBA_LO      0x14 /* RW */
#define PV_BLK_LBA_HI      0x18 /* RW */
#define PV_BLK_NSEC        0x1C /* RW */
#define PV_BLK_BUF_PA      0x20 /* RW: 68060 guest phys buffer addr */
#define PV_BLK_CMD         0x24 /* WO: 1=read, 2=write, 3=flush, 4=copy_name, 5=copy_model, 6=eject, 7=poll_hotplug */
#define PV_BLK_STATUS      0x28 /* RO: 0=ok, else error */
#define PV_BLK_FLAGS       0x2C /* RO: bit0=ro, bit1=removable, bit2=present, bits8..15=dev_type */
#define PV_BLK_GEN         0x30 /* RO: hotplug generation counter */

/* PV_AUDIO / PV_PRN / PV_RTC / PV_TIMER */
#define PV_AUD_CMD         0x00 /* 1=open, 2=write, 3=close, 4=stop */
#define PV_AUD_RATE        0x04
#define PV_AUD_FMT         0x08
#define PV_AUD_BUF_PA      0x0C
#define PV_AUD_LEN         0x10
#define PV_AUD_STATUS      0x14

#define PV_PRN_DATA        0x00 /* WO byte */
#define PV_PRN_STATUS      0x04 /* RO */
#define PV_PRN_BUF_PA      0x08 /* RW: guest phys buffer */
#define PV_PRN_LEN         0x0C /* RW: byte length (max 65536) */
#define PV_PRN_CMD         0x10 /* WO: 1=WRITE_BUF, 2=RESET/INIT, 3=FLUSH_JOB, 4=GET_DEV_INFO, 5=READ_BUF */
#define PV_PRN_TOTAL_BYTES 0x14 /* RO: total bytes spooled/sent */
#define PV_PRN_JOBS        0x18 /* RO: completed print jobs */
#define PV_PRN_RES         0x1C /* RO: last command result */

#define PV_RTC_EPOCH_LO    0x00
#define PV_RTC_EPOCH_HI    0x04
#define PV_RTC_MS_LO       0x08
#define PV_RTC_MS_HI       0x0C

#define PV_NET_BASE    0xFF009000U

/* PV_NET registers */
#define PV_NET_STATUS      0x00 /* RO: bit0=present, bit1=link_up, bit2=rx_ready */
#define PV_NET_MAC_LO      0x04 /* RO: mac[0]<<24 | mac[1]<<16 | mac[2]<<8 | mac[3] */
#define PV_NET_MAC_HI      0x08 /* RO: mac[4]<<8 | mac[5] */
#define PV_NET_TX_PA       0x0C /* RW: guest phys addr of Ethernet frame */
#define PV_NET_TX_LEN      0x10 /* RW: frame byte length (max 1518) */
#define PV_NET_TX_CMD      0x14 /* WO: 1=transmit */
#define PV_NET_RX_PA       0x18 /* RW: guest phys addr of RX buffer */
#define PV_NET_RX_MAX      0x1C /* RW: max RX buffer bytes */
#define PV_NET_RX_CMD      0x20 /* WO: 1=poll & dequeue 1 frame */
#define PV_NET_RX_LEN      0x24 /* RO: received bytes (0 if none) */
#define PV_NET_RESULT      0x28 /* RO: last TX/RX status (0=OK) */

#define PV_MIDI_BASE       0xFF00A000U
#define PV_MIDI_STATUS     0x00 /* RO: bit0=present, bit1=usb_hw, bit2=rx_ready, bit3=thru, bit4=loopback */
#define PV_MIDI_TX_PKT     0x04 /* WO: 4-byte USB-MIDI Event Packet (BE: cin/cable<<24 | m0<<16 | m1<<8 | m2) */
#define PV_MIDI_RX_PKT     0x08 /* RO: pop 1 4-byte USB-MIDI Event Packet (0 if empty) */
#define PV_MIDI_CMD        0x0C /* WO: 1=RESET, 2=FLUSH_RX, 3=SET_THRU, 4=GET_DEV_INFO, 5=INJECT_RX, 6=SET_LOOPBACK, 7=READ_TX_CAP */
#define PV_MIDI_ARG0       0x10 /* RW: command argument */
#define PV_MIDI_BUF_PA     0x14 /* RW: guest phys buffer */
#define PV_MIDI_LEN        0x18 /* RW: buffer length */
#define PV_MIDI_RES        0x1C /* RO: command result */
#define PV_MIDI_TX_CNT     0x20 /* RO: total TX packets */
#define PV_MIDI_RX_CNT     0x24 /* RO: total RX packets */
#define PV_MIDI_THRU_CNT   0x28 /* RO: total THRU forwarded packets */

#define PV_SCAN_BASE       0xFF00B000U
#define PV_SCAN_STATUS     0x00 /* RO: bit0=present, bit1=usb_hw, bit2=rx_ready */
#define PV_SCAN_CMD        0x04 /* WO: 1=RESET, 2=GET_INFO, 3=XFER_OUT, 4=XFER_IN */
#define PV_SCAN_ARG0       0x08 /* RW: command argument */
#define PV_SCAN_BUF_PA     0x0C /* RW: guest phys buffer */
#define PV_SCAN_LEN        0x10 /* RW: buffer length */
#define PV_SCAN_RES        0x14 /* RO: command result */
#define PV_SCAN_VID_PID    0x18 /* RO: (vid << 16) | pid for USB hardware */

#define PV_TMR_PERIOD_MS   0x00 /* RW: 0 disables, else Level 6 IRQ period */
#define PV_TMR_ACK         0x04 /* WO: acknowledge Level 6 timer IRQ */

/* PV_HMEM: extended (host >4 GiB / PC pool) memory - RAM-disk extents + 2 GiB bank window.
 * All registers 32-bit, supervisor access via DTT0 like every other PV page. */
#define PV_HMEM_BASE       0xFF00C000U
#define PV_HMEM_TOTAL_LO   0x00 /* RO: pool total bytes (low 32) */
#define PV_HMEM_TOTAL_HI   0x04 /* RO: pool total bytes (high 32) */
#define PV_HMEM_FREE_LO    0x08 /* RO: pool bytes still allocatable (low 32) */
#define PV_HMEM_FREE_HI    0x0C /* RO: (high 32) */
#define PV_HMEM_WIN_BASE   0x10 /* RO: 68k physical base of bank window (0x80000000) */
#define PV_HMEM_WIN_SIZE   0x14 /* RO: window bytes (0x7F000000 = 2032 MiB) */
#define PV_HMEM_BANK_SEL   0x18 /* RW: bank mapped into window; write = MAP_BANK */
#define PV_HMEM_BANK_COUNT 0x1C /* RO: banks available (ceil(total / WIN_SIZE)) */
#define PV_HMEM_HANDLE     0x20 /* RW: extent handle (1..PV_HMEM_MAX_HANDLES) */
#define PV_HMEM_OFF_LO     0x24 /* RW: byte offset inside extent (low 32) */
#define PV_HMEM_OFF_HI     0x28 /* RW: (high 32) */
#define PV_HMEM_LEN        0x2C /* RW: ALLOC: MiB; READ/WRITE/ZERO: bytes */
#define PV_HMEM_BUF_PA     0x30 /* RW: 68060 guest phys buffer (must be inside guest RAM) */
#define PV_HMEM_CMD        0x34 /* WO: PV_HMEM_CMD_* (synchronous) */
#define PV_HMEM_STATUS     0x38 /* RO: PV_HMEM_ST_* of last command */
#define PV_HMEM_RESULT     0x3C /* RO: command result (handle / MiB / count) */
#define PV_HMEM_PIN_BYTES  0x40 /* RW: window bytes [0, PIN) always show bank 0 (Exec Fast RAM), 2 MiB granular */

#define PV_HMEM_CMD_ALLOC        1U /* LEN=MiB -> RESULT=HANDLE (committed, lazily backed, reads 0) */
#define PV_HMEM_CMD_FREE         2U /* HANDLE */
#define PV_HMEM_CMD_READ         3U /* extent[HANDLE]+OFF -> guest BUF_PA, LEN bytes */
#define PV_HMEM_CMD_WRITE        4U /* guest BUF_PA -> extent[HANDLE]+OFF, LEN bytes */
#define PV_HMEM_CMD_ZERO         5U /* zero extent[HANDLE] [OFF, OFF+LEN) */
#define PV_HMEM_CMD_MAP_BANK     6U /* map bank OFF_LO (same as writing BANK_SEL) */
#define PV_HMEM_CMD_INFO         7U /* refresh totals; RESULT = live handle count */
#define PV_HMEM_CMD_QUERY_SIZE   8U /* HANDLE -> RESULT = size in MiB */
#define PV_HMEM_CMD_BANK_RELEASE 9U /* drop backing of bank OFF_LO (contents lost, chunks returned) */

#define PV_HMEM_ST_OK       0U
#define PV_HMEM_ST_EINVAL   1U /* bad command / argument */
#define PV_HMEM_ST_ENOMEM   2U /* pool exhausted / no free handle */
#define PV_HMEM_ST_EBOUNDS  3U /* BUF_PA+LEN outside guest RAM or OFF+LEN outside extent */
#define PV_HMEM_ST_EBADH    4U /* unknown handle */
#define PV_HMEM_ST_ENODEV   5U /* no extended memory backend */

#define PV_HMEM_WIN_BASE_ADDR 0x80000000U
#define PV_HMEM_WIN_BYTES     0x7F000000U /* stops below PV_BASE */
#define PV_HMEM_CHUNK         0x00200000U /* 2 MiB backing granule */
#define PV_HMEM_MAX_HANDLES   16U
#define PV_HMEM_MAX_XFER      0x01000000U /* max READ/WRITE/ZERO length per command: 16 MiB */

/* PV_CPUCTL ($FF00D000): CPU/FPU/MMU compatibility profile, caches, JIT, Enforcer & perf counters */
#define PV_CPUCTL_BASE        0xFF00D000U
#define PV_CPUCTL_MAGIC       0x00U /* RO: 0x43505536 ("CPU6") */
#define PV_CPUCTL_PROFILE     0x04U /* RW: 0=68000, 1=68010, 2=68020, 3=68030, 4=68040, 6=68060 */
#define PV_CPUCTL_COMPAT      0x08U /* RW: CPUCTL_COMPAT_* */
#define PV_CPUCTL_FPU_MODE    0x0CU /* RW: 0=NONE, 1=68881, 2=68882, 4=68040, 6=68060 */
#define PV_CPUCTL_MMU_FLAGS   0x10U /* RW: CPUCTL_MMU_* */
#define PV_CPUCTL_CACR        0x14U /* RW: CPU CACR */
#define PV_CPUCTL_PCR         0x18U /* RO/RW: CPU PCR */
#define PV_CPUCTL_JIT         0x1CU /* RW: 0=interpreter, 1=JIT enabled */
#define PV_CPUCTL_TC          0x20U /* RO: MMU TC */
#define PV_CPUCTL_URP         0x24U /* RO: MMU URP */
#define PV_CPUCTL_SRP         0x28U /* RO: MMU SRP */
#define PV_CPUCTL_DTT0        0x2CU /* RO: MMU DTT0 */
#define PV_CPUCTL_FPCR        0x30U /* RW: FPU FPCR */
#define PV_CPUCTL_FPSR        0x34U /* RW: FPU FPSR */
#define PV_CPUCTL_ENF_HITS    0x38U /* RW: Enforcer page-0 hit count (write 0 to clear) */
#define PV_CPUCTL_ENF_PC      0x3CU /* RO: last Enforcer hit PC */
#define PV_CPUCTL_ENF_VA      0x40U /* RO: last Enforcer hit VA */
#define PV_CPUCTL_CYCLES_LO   0x44U /* RO: executed cycles (low 32) */
#define PV_CPUCTL_CYCLES_HI   0x48U /* RO: executed cycles (high 32) */
#define PV_CPUCTL_INSNS_LO    0x4CU /* RO: executed instructions (low 32) */
#define PV_CPUCTL_INSNS_HI    0x50U /* RO: executed instructions (high 32) */
#define PV_CPUCTL_FLUSH       0x54U /* WO: bit0=ATC flush, bit1=JIT flush */
#define PV_CPUCTL_INV_PAGE    0x58U /* WO: invalidate JIT slots for physical page addr */

#define PV_CPUCTL_MAGIC_VAL   0x43505536U

#define CPUCTL_COMPAT_MOVESR  (1U << 0) /* Emulate user MOVE SR,<ea> as MOVE CCR */
#define CPUCTL_COMPAT_ADDR24  (1U << 1) /* Mask high byte on unmapped user EA (24-bit apps) */
#define CPUCTL_COMPAT_SELFMOD (1U << 2) /* Force interpreter / strict cache coherence */
#define CPUCTL_COMPAT_ISP     (1U << 3) /* 68060 Integer Support Package */
#define CPUCTL_COMPAT_FPSP    (1U << 4) /* 68060 Floating-Point Support Package */

#define CPUCTL_MMU_ENFORCER   (1U << 0) /* Guard page 0 (except reads of $0004..$0007) */
#define CPUCTL_MMU_FASTROM    (1U << 1) /* Write-protect shadowed Kickstart ROM */

/* PV_X64 ($FF00E000): Supervised Native x86_64 App Host & Inter-CPU Message Ports */
#define PV_X64_BASE           0xFF00E000U
#define PV_X64_MAGIC          0x00U /* RO: 0x58363450 ("X64P") */
#define PV_X64_COUNT          0x04U /* RO: registered x64 app count */
#define PV_X64_CMD            0x08U /* WO: 1=INFO,2=AUTH,3=CAPS,4=SUSP,5=MSG,6=AREXX */
#define PV_X64_ARG0           0x0CU /* RW: app index */
#define PV_X64_ARG1           0x10U /* RW: arg (auth/caps/susp/op) */
#define PV_X64_BUF_PA         0x14U /* RW: guest phys buffer */
#define PV_X64_LEN            0x18U /* RW: buffer length (req_len in low 16, max in high 16 for MSG/AREXX) */
#define PV_X64_RES            0x1CU /* RO: result (>=0 bytes, -1 err, -2 denied) */
#define PV_X64_MAGIC_VAL      0x58363450U

/* PV_USBSER ($FF010000): Host USB Serial (CDC-ACM/FTDI/CP210x/CH34x/PL2303 + Virtual) */
#define PV_USBSER_BASE        0xFF010000U
#define PV_USBSER_MAGIC       0x00U /* RO: 0x55534552 ("USER") */
#define PV_USBSER_STATUS      0x04U /* RO: status bitmask for selected unit */
#define PV_USBSER_BAUD        0x08U /* RW: baud rate (default 115200) */
#define PV_USBSER_LINE        0x0CU /* RW: b0-7=bits, b8-15=parity, b16-23=stop, b24-31=modem */
#define PV_USBSER_BUF_PA      0x10U /* RW: 68k guest phys buffer (< ram_size) */
#define PV_USBSER_LEN         0x14U /* RW: transfer byte length */
#define PV_USBSER_ARG0        0x18U /* RW: command arg (loopback 0/1, break_ms) */
#define PV_USBSER_CMD         0x1CU /* WO: 1=WRITE,2=READ,3=SET_LINE,4=RESET,5=FLUSH,6=BREAK,7=INFO,8=LOOPBACK,9=TX_CAP,10=POLL */
#define PV_USBSER_RES         0x20U /* RO: last command result */
#define PV_USBSER_TX_CNT      0x24U /* RO: total TX bytes for unit */
#define PV_USBSER_RX_CNT      0x28U /* RO: total RX bytes for unit */
#define PV_USBSER_RX_AVAIL    0x2CU /* RO: unread RX FIFO bytes for unit */
#define PV_USBSER_UNIT        0x30U /* RW: selected USB serial unit (0..3) */
#define PV_USBSER_MAGIC_VAL   0x55534552U

/* PV_WIFI ($FF013000): PCIe/USB Wi-Fi discovery, scan list & WPA1/WPA2 supplicant */
#define PV_WIFI_BASE          0xFF013000U
#define PV_WIFI_MAGIC         0x00U /* RO: 0x57494649 ("WIFI") */
#define PV_WIFI_CMD           0x04U /* WO: 1=STATUS,2=SCAN,3=GET_AP,4=CONNECT,5=DISCONNECT,6=LOAD_FW */
#define PV_WIFI_ARG0          0x08U /* RW: adapter index or AP index */
#define PV_WIFI_BUF_PA        0x0CU /* RW: guest phys buffer */
#define PV_WIFI_BUF_LEN       0x10U /* RW: buffer cap / input byte length */
#define PV_WIFI_RES           0x14U /* RO: signed int32 result */
#define PV_WIFI_DEV_CNT       0x18U /* RO: detected Wi-Fi adapter count */
#define PV_WIFI_AP_CNT        0x1CU /* RO: discovered AP count */
#define PV_WIFI_STATE         0x20U /* RO: wifi_state_t of adapter 0/ARG0 */
#define PV_WIFI_MAGIC_VAL     0x57494649U

void m68060_set_compat_profile(m68060_cpu_t *cpu, uint32_t profile);

#ifdef __cplusplus
}
#endif

#endif /* AMIGAOS68K_M68060_H */
