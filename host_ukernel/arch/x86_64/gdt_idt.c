#include "ukernel.h"

typedef struct __attribute__((packed)) {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  gran;
    uint8_t  base_high;
} gdt_entry_t;

typedef struct __attribute__((packed)) {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  gran;
    uint8_t  base_high;
    uint32_t base_upper;
    uint32_t reserved;
} gdt_tss_entry_t;

typedef struct __attribute__((packed)) {
    uint32_t reserved0;
    uint64_t rsp[3];
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iopb;
} tss64_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} desc_ptr_t;

typedef struct __attribute__((packed)) {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t reserved;
} idt_entry_t;

extern void gdt_flush(desc_ptr_t *p);
extern void idt_load(desc_ptr_t *p);

typedef struct __attribute__((packed)) {
    gdt_entry_t     null;
    gdt_entry_t     kcode;
    gdt_entry_t     kdata;
    gdt_tss_entry_t tss;
} gdt_table_t;

static gdt_table_t g_gdt;
static tss64_t g_tss;
static uint8_t g_tss_stack[16384] __attribute__((aligned(16)));

#define AP_GDT_SLOTS 8U
static gdt_table_t g_ap_gdt[AP_GDT_SLOTS];
static tss64_t g_ap_tss[AP_GDT_SLOTS];
static uint8_t g_ap_tss_stack[AP_GDT_SLOTS][4096] __attribute__((aligned(16)));

static idt_entry_t g_idt[256];
static irq_handler_t g_irq_handlers[256];

static void gdt_setup_table(gdt_table_t *tbl, tss64_t *tss, uint8_t *stack, size_t stack_sz) {
    kmemset(tbl, 0, sizeof(*tbl));
    kmemset(tss, 0, sizeof(*tss));

    /* 0x08: 64-bit Kernel Code */
    tbl->kcode.access = 0x9A;
    tbl->kcode.gran   = 0x20;
    /* 0x10: Kernel Data */
    tbl->kdata.access = 0x92;
    tbl->kdata.gran   = 0x00;

    /* 0x18: 64-bit TSS */
    uint64_t base = (uint64_t)(uintptr_t)tss;
    uint32_t limit = (uint32_t)(sizeof(*tss) - 1);
    tss->rsp[0] = (uint64_t)(uintptr_t)(stack + stack_sz);
    tss->ist[0] = tss->rsp[0];
    tss->iopb   = sizeof(*tss);

    tbl->tss.limit_low  = (uint16_t)(limit & 0xFFFF);
    tbl->tss.base_low   = (uint16_t)(base & 0xFFFF);
    tbl->tss.base_mid   = (uint8_t)((base >> 16) & 0xFF);
    tbl->tss.access     = 0x89;
    tbl->tss.gran       = (uint8_t)((limit >> 16) & 0x0F);
    tbl->tss.base_high  = (uint8_t)((base >> 24) & 0xFF);
    tbl->tss.base_upper = (uint32_t)(base >> 32);
}

void gdt_init(void) {
    gdt_setup_table(&g_gdt, &g_tss, g_tss_stack, sizeof(g_tss_stack));
    desc_ptr_t gdtr = { sizeof(g_gdt) - 1, (uint64_t)(uintptr_t)&g_gdt };
    gdt_flush(&gdtr);
}

void gdt_load_ap(uint32_t cpu_slot) {
    if (cpu_slot == 0U || cpu_slot >= AP_GDT_SLOTS) return;
    gdt_setup_table(&g_ap_gdt[cpu_slot], &g_ap_tss[cpu_slot],
                    g_ap_tss_stack[cpu_slot], sizeof(g_ap_tss_stack[cpu_slot]));
    desc_ptr_t gdtr = { sizeof(g_ap_gdt[cpu_slot]) - 1, (uint64_t)(uintptr_t)&g_ap_gdt[cpu_slot] };
    gdt_flush(&gdtr);
}

static void idt_set_gate(uint8_t vec, void (*handler)(void), uint8_t ist, uint8_t attr) {
    uint64_t addr = (uint64_t)(uintptr_t)handler;
    g_idt[vec].offset_low  = (uint16_t)(addr & 0xFFFF);
    g_idt[vec].selector    = 0x08;
    g_idt[vec].ist         = ist;
    g_idt[vec].type_attr   = attr;
    g_idt[vec].offset_mid  = (uint16_t)((addr >> 16) & 0xFFFF);
    g_idt[vec].offset_high = (uint32_t)(addr >> 32);
    g_idt[vec].reserved    = 0;
}

#define DECL_STUB(n) extern void isr_stub_##n(void)
DECL_STUB(0);  DECL_STUB(1);  DECL_STUB(2);  DECL_STUB(3);
DECL_STUB(4);  DECL_STUB(5);  DECL_STUB(6);  DECL_STUB(7);
DECL_STUB(8);  DECL_STUB(9);  DECL_STUB(10); DECL_STUB(11);
DECL_STUB(12); DECL_STUB(13); DECL_STUB(14); DECL_STUB(15);
DECL_STUB(16); DECL_STUB(17); DECL_STUB(18); DECL_STUB(19);
DECL_STUB(20); DECL_STUB(21); DECL_STUB(22); DECL_STUB(23);
DECL_STUB(24); DECL_STUB(25); DECL_STUB(26); DECL_STUB(27);
DECL_STUB(28); DECL_STUB(29); DECL_STUB(30); DECL_STUB(31);
DECL_STUB(32); DECL_STUB(33); DECL_STUB(34); DECL_STUB(35);
DECL_STUB(36); DECL_STUB(37); DECL_STUB(38); DECL_STUB(39);
DECL_STUB(40); DECL_STUB(41); DECL_STUB(42); DECL_STUB(43);
DECL_STUB(44); DECL_STUB(45); DECL_STUB(46); DECL_STUB(47);
DECL_STUB(48);
DECL_STUB(255);

void idt_init(void) {
    kmemset(g_idt, 0, sizeof(g_idt));
    kmemset(g_irq_handlers, 0, sizeof(g_irq_handlers));
    void (*exc[32])(void) = {
        isr_stub_0,  isr_stub_1,  isr_stub_2,  isr_stub_3,
        isr_stub_4,  isr_stub_5,  isr_stub_6,  isr_stub_7,
        isr_stub_8,  isr_stub_9,  isr_stub_10, isr_stub_11,
        isr_stub_12, isr_stub_13, isr_stub_14, isr_stub_15,
        isr_stub_16, isr_stub_17, isr_stub_18, isr_stub_19,
        isr_stub_20, isr_stub_21, isr_stub_22, isr_stub_23,
        isr_stub_24, isr_stub_25, isr_stub_26, isr_stub_27,
        isr_stub_28, isr_stub_29, isr_stub_30, isr_stub_31,
    };
    for (int i = 0; i < 32; i++) idt_set_gate((uint8_t)i, exc[i], (i == 8) ? 1 : 0, 0x8E);

    void (*irqs[16])(void) = {
        isr_stub_32, isr_stub_33, isr_stub_34, isr_stub_35,
        isr_stub_36, isr_stub_37, isr_stub_38, isr_stub_39,
        isr_stub_40, isr_stub_41, isr_stub_42, isr_stub_43,
        isr_stub_44, isr_stub_45, isr_stub_46, isr_stub_47,
    };
    for (int i = 0; i < 16; i++) idt_set_gate((uint8_t)(32 + i), irqs[i], 0, 0x8E);
    idt_set_gate(48, isr_stub_48, 0, 0x8E);
    idt_set_gate(255, isr_stub_255, 0, 0x8E);

    desc_ptr_t idtr = { sizeof(g_idt) - 1, (uint64_t)(uintptr_t)g_idt };
    idt_load(&idtr);
}

void idt_load_ap(void) {
    desc_ptr_t idtr = { sizeof(g_idt) - 1, (uint64_t)(uintptr_t)g_idt };
    idt_load(&idtr);
}

void idt_register_irq(uint8_t vector, irq_handler_t fn) {
    g_irq_handlers[vector] = fn;
}

void isr_common_handler(isr_frame_t *f) {
    uint8_t vec = (uint8_t)f->int_no;
    if (vec == 255) return;
    if (vec < 32) {
        uint64_t cr2 = 0;
        if (vec == 14) __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
        kprintf("\n[CPU EXCEPTION #%u] err=0x%lx rip=%p cs=0x%lx rsp=%p cr2=0x%lx\n",
                vec, f->err_code, (void *)f->rip, f->cs, (void *)f->rsp, cr2);
        kprintf("  rax=0x%lx rbx=0x%lx rcx=0x%lx rdx=0x%lx\n", f->rax, f->rbx, f->rcx, f->rdx);
        kprintf("  rsi=0x%lx rdi=0x%lx rbp=0x%lx rflags=0x%lx\n", f->rsi, f->rdi, f->rbp, f->rflags);
        kpanic("Unhandled x86_64 CPU exception");
    }
    if (g_irq_handlers[vec]) {
        g_irq_handlers[vec](f);
    }
    apic_eoi();
}
