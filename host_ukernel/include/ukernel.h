#ifndef AMIGAOS68K_UKERNEL_H
#define AMIGAOS68K_UKERNEL_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "bootinfo.h"

/* Compiler / asm helpers */
static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}
static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}
static inline void outw(uint16_t port, uint16_t val) {
    __asm__ volatile("outw %0, %1" : : "a"(val), "Nd"(port));
}
static inline uint16_t inw(uint16_t port) {
    uint16_t ret;
    __asm__ volatile("inw %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}
static inline void outl(uint16_t port, uint32_t val) {
    __asm__ volatile("outl %0, %1" : : "a"(val), "Nd"(port));
}
static inline uint32_t inl(uint16_t port) {
    uint32_t ret;
    __asm__ volatile("inl %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}
static inline void io_wait(void) { outb(0x80, 0); }

static inline uint64_t rdmsr(uint32_t msr) {
    uint32_t lo, hi;
    __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((uint64_t)hi << 32) | lo;
}
static inline void wrmsr(uint32_t msr, uint64_t val) {
    __asm__ volatile("wrmsr" : : "c"(msr), "a"((uint32_t)val), "d"((uint32_t)(val >> 32)));
}
static inline uint64_t read_cr3(void) {
    uint64_t val;
    __asm__ volatile("mov %%cr3, %0" : "=r"(val));
    return val;
}
static inline void write_cr3(uint64_t val) {
    __asm__ volatile("mov %0, %%cr3" : : "r"(val) : "memory");
}
static inline uint64_t read_rflags(void) {
    uint64_t val;
    __asm__ volatile("pushfq; pop %0" : "=r"(val));
    return val;
}
static inline void irq_disable(void) { __asm__ volatile("cli" : : : "memory"); }
static inline void irq_enable(void)  { __asm__ volatile("sti" : : : "memory"); }
static inline uint64_t irq_save(void) {
    uint64_t f = read_rflags();
    irq_disable();
    return f;
}
static inline void irq_restore(uint64_t f) {
    if (f & (1ULL << 9)) irq_enable();
}
static inline void cpu_pause(void) { __asm__ volatile("pause"); }
static inline void cpu_halt(void)  { __asm__ volatile("hlt"); }

/* Spinlock */
typedef struct { volatile uint32_t lock; } spinlock_t;
static inline void spin_lock(spinlock_t *s) {
    while (__sync_lock_test_and_set(&s->lock, 1)) {
        while (s->lock) cpu_pause();
    }
}
static inline void spin_unlock(spinlock_t *s) {
    __sync_lock_release(&s->lock);
}
static inline uint64_t spin_lock_irqsave(spinlock_t *s) {
    uint64_t f = irq_save();
    spin_lock(s);
    return f;
}
static inline void spin_unlock_irqrestore(spinlock_t *s, uint64_t f) {
    spin_unlock(s);
    irq_restore(f);
}

/* Freestanding string/mem utils */
void *kmemset(void *dst, int c, size_t n);
void *kmemcpy(void *dst, const void *src, size_t n);
void *kmemmove(void *dst, const void *src, size_t n);
int   kmemcmp(const void *a, const void *b, size_t n);
size_t kstrlen(const char *s);
int   kstrcmp(const char *a, const char *b);
int   kstrncmp(const char *a, const char *b, size_t n);
char *kstrncpy(char *dst, const char *src, size_t n);

/* Console / Serial / Panic */
void serial_init(void);
void serial_putc(char c);
void serial_puts(const char *s);
int  serial_try_getc(void);
void kprintf(const char *fmt, ...);
void ksnprintf(char *buf, size_t sz, const char *fmt, ...);
void kpanic(const char *msg);

/* RTC */
typedef struct {
    uint16_t year;
    uint8_t  month, day, hour, minute, second;
} uk_rtc_time_t;
void rtc_read_time(uk_rtc_time_t *out);
uint64_t rtc_to_unix_epoch(const uk_rtc_time_t *t);

/* PMM / VMM / Heap / DMA */
void     pmm_init(const BootInfo *bi);
uint64_t pmm_alloc_pages(size_t count);
void     pmm_free_pages(uint64_t phys, size_t count);
uint64_t pmm_total_bytes(void);
uint64_t pmm_free_bytes(void);
uint64_t mm_total_ram_bytes(void);   /* all usable RAM (low PMM + high pool), no 4 GiB cap */

/* Extended (high) memory pool: all usable RAM >= 4 GiB, managed in 2 MiB chunks.
 * Chunks are identity mapped by vmm_init (1 GiB / 2 MiB pages) and are NOT zeroed.
 * When the high pool is empty, chunks are donated from low PMM memory while more
 * than HMEM_LOW_RESERVE bytes remain free there (keeps DMA/trampolines safe). */
#define HMEM_CHUNK_SIZE   (2ULL << 20)
#define HMEM_LOW_RESERVE  (64ULL << 20)
void     hmem_init(const BootInfo *bi);   /* call after vmm_init(); prints [HMEM] banner */
uint64_t hmem_alloc_chunk(void);          /* returns phys (== virt) of a 2 MiB chunk, or 0 */
void     hmem_free_chunk(uint64_t phys);
uint64_t hmem_total_bytes(void);
uint64_t hmem_free_bytes(void);

#define VMM_PRESENT  (1ULL << 0)
#define VMM_WRITABLE (1ULL << 1)
#define VMM_USER     (1ULL << 2)
#define VMM_PWT      (1ULL << 3)
#define VMM_PCD      (1ULL << 4)
#define VMM_PAT      (1ULL << 7)
#define VMM_NOEXEC   (1ULL << 63)

void vmm_init(const BootInfo *bi);
void vmm_map_page(uint64_t virt, uint64_t phys, uint64_t flags);
void vmm_map_mmio(uint64_t phys, uint64_t size);
bool vmm_map_wc(uint64_t phys, uint64_t size);
bool vmm_has_pat_wc(void);
uint64_t vmm_pml4_phys(void);
void vmm_sync_pat_ap(void);
uint32_t vmm_tlb_gen(void);

void  heap_init(void);
void *kmalloc(size_t size);
void *kzalloc(size_t size);
void  kfree(void *ptr);
void *dma_alloc_coherent(size_t size, uint64_t *out_phys);

/* Arch: GDT / IDT / ACPI / APIC / Timer / SMP */
void gdt_init(void);
void gdt_load_ap(uint32_t cpu_slot);
void idt_init(void);
void idt_load_ap(void);
typedef struct {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t int_no, err_code;
    uint64_t rip, cs, rflags, rsp, ss;
} isr_frame_t;
typedef void (*irq_handler_t)(isr_frame_t *frame);
void idt_register_irq(uint8_t vector, irq_handler_t fn);

typedef struct {
    uint64_t lapic_phys;
    uint64_t ioapic_phys;
    uint32_t ioapic_gsi_base;
    uint32_t cpu_count;
    uint8_t  cpu_apic_ids[64];
    uint64_t mcfg_ecam_phys;
    uint8_t  mcfg_bus_start;
    uint8_t  mcfg_bus_end;
    uint32_t pm_timer_port;
    uint32_t pm1a_cnt_port;
    uint16_t slp_typ_a;
} uk_acpi_info_t;
extern uk_acpi_info_t g_acpi;
void acpi_init(uint64_t rsdp_phys);
void acpi_poweroff(void);
void acpi_reboot(void);

void apic_init(void);
void apic_enable_ap(void);
void apic_eoi(void);
void apic_route_irq(uint8_t gsi, uint8_t vector, uint8_t dest_apic);
void apic_send_ipi(uint8_t dest_apic, uint8_t vector);
void apic_send_ipi_all_others(uint8_t vector);
uint32_t apic_id(void);
void timer_init(uint32_t hz);
uint64_t timer_ticks(void);
uint64_t timer_ms(void);
void timer_sleep_ms(uint64_t ms);
void smp_init(void);
uint32_t smp_online_cpus(void);

/* Scheduler & IPC */
typedef void (*kthread_fn_t)(void *arg);
void sched_init(void);
int  kthread_create(const char *name, kthread_fn_t fn, void *arg, int priority);
void kthread_yield(void);
void sched_tick(void);

typedef struct {
    uint32_t capacity;
    uint32_t head;
    uint32_t tail;
    uint32_t elem_size;
    uint8_t *buf;
    spinlock_t lock;
} uk_ring_t;
uk_ring_t *ipc_ring_create(uint32_t elem_size, uint32_t capacity);
int ipc_ring_push(uk_ring_t *r, const void *elem);
int ipc_ring_pop(uk_ring_t *r, void *out);

/* GOP / RTG Framebuffer */
typedef struct {
    const char *name;
    uint32_t (*get_width)(void);
    uint32_t (*get_height)(void);
    void (*clear)(uint32_t argb);
    void (*fill_rect)(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb);
    void (*blit_argb)(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint32_t *src, uint32_t src_pitch);
    void (*reconfigure)(uint32_t w, uint32_t h, uint32_t pitch);
    void (*blit_argb_be)(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t *src_be, uint32_t src_stride);
    void (*copy_rect)(uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy, uint32_t w, uint32_t h);
    void (*wait_vblank)(void);
    void (*flush)(void);
} gpu_drv_ops_t;

void fb_init(const BootFramebuffer *bf);
bool fb_available(void);
uint32_t fb_width(void);
uint32_t fb_height(void);
uint32_t fb_pitch(void);
uint32_t *fb_ptr(void);
uint32_t *fb_shadow_ptr(void);
void fb_shadow_init(void);
uint32_t fb_format(void);
uint64_t fb_phys(void);
uint64_t fb_size(void);
void fb_clear(uint32_t argb);
void fb_fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb);
void fb_copy_rect(uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy, uint32_t w, uint32_t h);
void fb_wait_vblank(void);
void fb_async_wait(void);
void fb_draw_char(uint32_t x, uint32_t y, char ch, uint32_t fg, uint32_t bg);
void fb_blit_rgb32(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint32_t *src, uint32_t src_pitch);
void fb_blit_rgb32_be(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t *src_be, uint32_t src_stride);
void fb_set_emulated_mode(uint32_t lw, uint32_t lh, uint32_t depth, uint32_t flags, uint32_t border_argb, int16_t oscan_x, int16_t oscan_y);
void fb_get_view_rect(uint32_t *vx, uint32_t *vy, uint32_t *vw, uint32_t *vh);
void fb_blit_scaled_be(const uint8_t *src_be, uint32_t src_w, uint32_t src_h, uint32_t src_stride);
void fb_console_putc(char c);
void fb_console_puts(const char *s);
void fb_console_set_colors(uint32_t fg, uint32_t bg);
void fb_register_gpu_ops(const gpu_drv_ops_t *ops);

/* PCIe */
typedef struct {
    uint8_t  bus, dev, func;
    uint16_t vendor_id, device_id;
    uint16_t subsys_vendor_id, subsys_id;
    uint8_t  class_code, subclass, prog_if, rev_id;
    uint8_t  header_type, irq_line, irq_pin;
    uint64_t bar[6];
    uint64_t bar_size[6];
    bool     bar_is_io[6];
} pci_dev_t;
void pci_init(void);
uint32_t pci_cfg_read32(uint8_t bus, uint8_t dev, uint8_t func, uint16_t off);
void     pci_cfg_write32(uint8_t bus, uint8_t dev, uint8_t func, uint16_t off, uint32_t val);
uint16_t pci_cfg_read16(uint8_t bus, uint8_t dev, uint8_t func, uint16_t off);
void     pci_cfg_write16(uint8_t bus, uint8_t dev, uint8_t func, uint16_t off, uint16_t val);
void     pci_enable_busmaster(const pci_dev_t *d);
int      pci_dev_count(void);
const pci_dev_t *pci_get_dev(int idx);

/* Block Device Registry (NVMe, AHCI, USB MSC) */
#define UK_BLK_MAX_DEVS 16
#define UK_BLK_TYPE_DISK      0U
#define UK_BLK_TYPE_USB_STICK 1U
#define UK_BLK_TYPE_SD        2U
#define UK_BLK_TYPE_USB_HDD   3U
#define UK_BLK_TYPE_OPTICAL   4U

typedef struct uk_blk_dev {
    char     name[24];          /* e.g. "nvme0n1", "sda", "usb0", "cd0" */
    char     model[40];
    uint64_t total_sectors;
    uint32_t sector_size;
    bool     read_only;
    bool     removable;
    bool     present;
    uint8_t  dev_type;          /* UK_BLK_TYPE_* */
    void    *priv;
    int (*read)(struct uk_blk_dev *dev, uint64_t lba, uint32_t count, void *buf);
    int (*write)(struct uk_blk_dev *dev, uint64_t lba, uint32_t count, const void *buf);
    int (*flush)(struct uk_blk_dev *dev);
    int (*eject)(struct uk_blk_dev *dev);
} uk_blk_dev_t;
int uk_blk_register(uk_blk_dev_t *dev);
int uk_blk_count(void);
uk_blk_dev_t *uk_blk_get(int idx);
uk_blk_dev_t *uk_blk_find(const char *name);
uint32_t uk_blk_generation(void);
void uk_blk_notify_change(void);
void xhci_poll_hotplug(void);

/* HID Events (Keyboard, Mouse, Gamepad) */
#define UK_HID_KEY_DOWN   1
#define UK_HID_KEY_UP     2
#define UK_HID_MOUSE_MOVE 3
#define UK_HID_GAMEPAD    4
#define UK_HID_MOUSE_ABS  5

typedef struct {
    uint8_t  type;
    uint8_t  amiga_rawkey;  /* Amiga rawkey code (0x00..0x7F) */
    uint8_t  ascii;         /* translated ASCII or 0 */
    uint8_t  modifiers;     /* bit0=shift, bit1=ctrl, bit2=alt, bit3=meta */
    int16_t  dx, dy;        /* mouse delta */
    uint16_t buttons;       /* bit0=L, bit1=R, bit2=M */
} uk_hid_event_t;
void hid_init(void);
void hid_push_event(const uk_hid_event_t *ev);
int  hid_pop_event(uk_hid_event_t *out);
void hid_poll_drivers(void);
void hid_register_poller(void (*poll_fn)(void));

/* Audio & Printer hooks */
typedef struct {
    const char *name;
    int (*open)(uint32_t rate, uint8_t channels, uint8_t bits);
    int (*write_pcm)(const void *samples, uint32_t bytes);
    void (*close)(void);
    void (*stop)(void);
    void (*poll)(void);
} uk_audio_ops_t;
void uk_audio_register(const uk_audio_ops_t *ops);
const uk_audio_ops_t *uk_audio_get(void);
void uk_audio_poll(void);

typedef struct {
    const char *name;
    int (*write_bytes)(const void *data, uint32_t len);
    int (*get_status)(void);
    int (*reset)(void);
    int (*flush_job)(void);
    uint32_t (*total_bytes)(void);
    uint32_t (*job_count)(void);
    int (*read_bytes)(void *buf, uint32_t max_len);
    int (*get_device_info)(char *out_buf, uint32_t max_len);
} uk_printer_ops_t;
void uk_printer_register(const uk_printer_ops_t *ops);
const uk_printer_ops_t *uk_printer_get(void);

/* USB-MIDI 1.0 (Class 0x01 / SubClass 0x03) + Virtual Loopback/Through hooks */
typedef struct {
    const char *name;
    int (*send_packet)(uint32_t pkt);
    int (*recv_packet)(uint32_t *out_pkt);
    void (*set_thru)(bool on);
    bool (*get_thru)(void);
    void (*set_loopback)(bool on);
    int (*inject_rx)(uint32_t pkt);
    uint32_t (*read_tx_capture)(uint32_t *out, uint32_t max_pkts);
    int (*reset)(void);
    int (*get_status)(void);
    int (*get_device_info)(char *out_buf, uint32_t max_len);
    void (*poll)(void);
    uint32_t (*tx_count)(void);
    uint32_t (*rx_count)(void);
    uint32_t (*thru_count)(void);
} uk_midi_ops_t;
void uk_midi_register(const uk_midi_ops_t *ops);
const uk_midi_ops_t *uk_midi_get(void);
void uk_midi_poll(void);

/* USB Scanner Interface (Class 0x06 Still Image / Epson/HP/Canon 0xFF Bulk + Virtual Fallback) */
typedef struct uk_scanner_ops {
    const char *name;
    int      (*get_status)(void);
    int      (*get_info)(char *out_buf, uint32_t max_len);
    int      (*reset)(void);
    int      (*xfer_out)(const uint8_t *buf, uint32_t len, uint32_t arg0);
    int      (*xfer_in)(uint8_t *buf, uint32_t max_len, uint32_t arg0);
    uint32_t (*get_vid_pid)(void);
} uk_scanner_ops_t;
void uk_scanner_register(const uk_scanner_ops_t *ops);
const uk_scanner_ops_t *uk_scanner_get(void);

/* USB Serial (CDC-ACM 0x02/0x0A, FTDI, CP210x, CH340/CH341, PL2303 + Virtual Fallback) */
typedef struct uk_usb_serial_ops {
    const char *name;
    int      (*write_bytes)(uint32_t unit, const void *data, uint32_t len);
    int      (*read_bytes)(uint32_t unit, void *buf, uint32_t max_len);
    int      (*set_line_coding)(uint32_t unit, uint32_t baud, uint8_t data_bits,
                                uint8_t parity, uint8_t stop_bits, uint8_t modem_ctl);
    int      (*send_break)(uint32_t unit, uint32_t duration_ms);
    int      (*reset)(uint32_t unit);
    int      (*flush)(uint32_t unit);
    int      (*get_status)(uint32_t unit);
    int      (*get_device_info)(uint32_t unit, char *out_buf, uint32_t max_len);
    void     (*set_loopback)(uint32_t unit, bool on);
    uint32_t (*read_tx_capture)(uint32_t unit, void *out_buf, uint32_t max_len);
    void     (*poll)(void);
    uint32_t (*tx_count)(uint32_t unit);
    uint32_t (*rx_count)(uint32_t unit);
    uint32_t (*rx_avail)(uint32_t unit);
} uk_usb_serial_ops_t;
void uk_usb_serial_register(const uk_usb_serial_ops_t *ops);
const uk_usb_serial_ops_t *uk_usb_serial_get(void);
void uk_usb_serial_poll(void);

uint8_t  uk_inb(uint16_t port);
void     uk_outb(uint16_t port, uint8_t val);
uint16_t uk_inw(uint16_t port);
void     uk_outw(uint16_t port, uint16_t val);
uint32_t uk_inl(uint16_t port);
void     uk_outl(uint16_t port, uint32_t val);

/* Loadable .kmod ELF64 Driver Manager */
#define KMOD_MAX_LOADED 32
typedef struct {
    char     name[32];
    char     desc[64];
    uint32_t version;
    bool     active;
    uint64_t base_addr;
    uint64_t mem_size;
    int    (*exit_fn)(void);
} uk_kmod_info_t;

void kmod_init_subsystem(void);
int  kmod_load_memory(const char *name, const void *elf_data, size_t size);
int  kmod_unload(const char *name);
int  kmod_count(void);
const uk_kmod_info_t *kmod_get(int idx);

/* Export macro for .kmod drivers */
typedef int (*kmod_entry_t)(void);
typedef struct {
    const char *name;
    uint64_t    addr;
} kmod_export_t;

/* Network Device Interface (Intel e1000/e1000e, VirtIO-Net) */
typedef struct uk_net_ops {
    const char *name;
    uint8_t     mac[6];
    bool        link_up;
    int  (*send)(const void *frame, uint32_t len);
    int  (*recv)(void *buf, uint32_t max_len); /* returns bytes >0, 0 if empty, <0 on err */
    void (*poll)(void);
} uk_net_ops_t;
void uk_net_register(const uk_net_ops_t *ops);
const uk_net_ops_t *uk_net_get(void);

/* Bluetooth HCI Detection & Status Registry */
void bluetooth_driver_init(void);
int  bluetooth_ctrl_count(void);
bool bluetooth_fw_loaded(void);
const char *bluetooth_ctrl_name(void);
void bluetooth_notify_usb_hci(uint16_t vid, uint16_t pid);
bool bluetooth_l2cap_ready(void);

/* Supervised Native x86_64 App Host & Inter-CPU Message Port Bridge */
#define X64_CAP_SYSTEM  (1U << 0)
#define X64_CAP_NETWORK (1U << 1)
#define X64_CAP_SCREEN  (1U << 2)
#define X64_CAP_SOUND   (1U << 3)
#define X64_CAP_IPC     (1U << 4)
#define X64_CAP_AREXX   (1U << 5)

typedef struct uk_x64_ops {
    int (*get_count)(void);
    int (*get_info)(int idx, char *out_buf, uint32_t max_len);
    int (*set_auth)(int idx, bool auth);
    int (*set_caps)(int idx, uint32_t caps);
    int (*set_suspend)(int idx, bool susp);
    int (*send_msg)(int idx, uint32_t op, char *buf, uint32_t req_len, uint32_t max_len);
    int (*arexx_cmd)(int idx, char *buf, uint32_t req_len, uint32_t max_len);
} uk_x64_ops_t;
void uk_x64_register(const uk_x64_ops_t *ops);
const uk_x64_ops_t *uk_x64_get(void);
void x64_host_init(void);

/* Drivers init (built-in or .kmod) */
int nvme_driver_init(void);
int ahci_driver_init(void);
int xhci_driver_init(void);
int ps2_hid_init(void);
int hda_driver_init(void);
int printer_driver_init(void);
int midi_driver_init(void);
int scanner_driver_init(void);
int usb_serial_driver_init(void);
int net_driver_init(void);

/* USB class registration inside xHCI */
typedef struct {
    uint8_t  slot_id;
    uint8_t  iface_num;
    uint8_t  iface_class;
    uint8_t  iface_subclass;
    uint8_t  iface_proto;
    uint8_t  ep_in;
    uint8_t  ep_in_type;
    uint16_t ep_in_maxpkt;
    uint8_t  ep_out;
    uint8_t  ep_out_type;
    uint16_t ep_out_maxpkt;
    uint16_t vendor_id;
    uint16_t product_id;
    void    *ctrl_priv;
} uk_usb_iface_t;

int  xhci_control_xfer(uk_usb_iface_t *u, uint8_t req_type, uint8_t req,
                       uint16_t val, uint16_t idx, void *buf, uint16_t len);
int  xhci_bulk_xfer(uk_usb_iface_t *u, bool dir_in, void *buf, uint32_t len, uint32_t *actual);
int  xhci_intr_poll(uk_usb_iface_t *u, void *buf, uint16_t len, uint32_t *actual);
void xhci_bulk_in_arm(uk_usb_iface_t *u);
void xhci_register_bulk_in_cb(void (*cb)(uint8_t slot_id, uint8_t ep_id, const uint8_t *buf, uint32_t len));
void xhci_poll_events(void);
void usb_hid_bind(uk_usb_iface_t *u);
void usb_msc_bind(uk_usb_iface_t *u);
void usb_printer_bind(uk_usb_iface_t *u);
void usb_midi_bind(uk_usb_iface_t *u);
void usb_scanner_bind(uk_usb_iface_t *u);
void usb_serial_bind(uk_usb_iface_t *u);

/* Launch MC68060 Emulator & Unified Kernel */
void m68060_boot_and_run(const BootInfo *bi);
bool m68060_was_explicit_poweroff(void);

#endif /* AMIGAOS68K_UKERNEL_H */
