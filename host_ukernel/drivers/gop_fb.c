#include "ukernel.h"
#include "gpu_hw.h"

/* Crisp clean-room 8x16 VGA/ASCII bitmap font covering 0x20..0x7E */
static const uint8_t g_font8x16[95][16] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}, /* 0x20 ' ' */
    {0,0,0x18,0x3c,0x3c,0x3c,0x18,0x18,0x18,0,0x18,0x18,0,0,0,0}, /* ! */
    {0,0x66,0x66,0x66,0x24,0,0,0,0,0,0,0,0,0,0,0}, /* " */
    {0,0,0,0x6c,0x6c,0xfe,0x6c,0x6c,0x6c,0xfe,0x6c,0x6c,0,0,0,0}, /* # */
    {0x18,0x18,0x7c,0xc6,0xc2,0xc0,0x7c,0x06,0x06,0x86,0xc6,0x7c,0x18,0x18,0,0}, /* $ */
    {0,0,0,0,0xc2,0xc6,0x0c,0x18,0x30,0x60,0xc6,0x86,0,0,0,0}, /* % */
    {0,0,0x38,0x6c,0x6c,0x38,0x76,0xdc,0xcc,0xcc,0xcc,0x76,0,0,0,0}, /* & */
    {0,0x30,0x30,0x30,0x60,0,0,0,0,0,0,0,0,0,0,0}, /* ' */
    {0,0,0x0c,0x18,0x30,0x30,0x30,0x30,0x30,0x30,0x18,0x0c,0,0,0,0}, /* ( */
    {0,0,0x30,0x18,0x0c,0x0c,0x0c,0x0c,0x0c,0x0c,0x18,0x30,0,0,0,0}, /* ) */
    {0,0,0,0,0x66,0x3c,0xff,0x3c,0x66,0,0,0,0,0,0,0}, /* * */
    {0,0,0,0,0x18,0x18,0x7e,0x18,0x18,0,0,0,0,0,0,0}, /* + */
    {0,0,0,0,0,0,0,0,0,0x18,0x18,0x18,0x30,0,0,0}, /* , */
    {0,0,0,0,0,0,0xfe,0,0,0,0,0,0,0,0,0}, /* - */
    {0,0,0,0,0,0,0,0,0,0,0x18,0x18,0,0,0,0}, /* . */
    {0,0,0x02,0x06,0x0c,0x18,0x30,0x60,0xc0,0x80,0,0,0,0,0,0}, /* / */
    {0,0,0x7c,0xc6,0xce,0xde,0xf6,0xe6,0xc6,0xc6,0xc6,0x7c,0,0,0,0}, /* 0 */
    {0,0,0x18,0x38,0x78,0x18,0x18,0x18,0x18,0x18,0x18,0x7e,0,0,0,0}, /* 1 */
    {0,0,0x7c,0xc6,0x06,0x0c,0x18,0x30,0x60,0xc0,0xc6,0xfe,0,0,0,0}, /* 2 */
    {0,0,0x7c,0xc6,0x06,0x06,0x3c,0x06,0x06,0x06,0xc6,0x7c,0,0,0,0}, /* 3 */
    {0,0,0x0c,0x1c,0x3c,0x6c,0xcc,0xfe,0x0c,0x0c,0x0c,0x1e,0,0,0,0}, /* 4 */
    {0,0,0xfe,0xc0,0xc0,0xc0,0xfc,0x06,0x06,0x06,0xc6,0x7c,0,0,0,0}, /* 5 */
    {0,0,0x38,0x60,0xc0,0xc0,0xfc,0xc6,0xc6,0xc6,0xc6,0x7c,0,0,0,0}, /* 6 */
    {0,0,0xfe,0xc6,0x06,0x0c,0x18,0x30,0x30,0x30,0x30,0x30,0,0,0,0}, /* 7 */
    {0,0,0x7c,0xc6,0xc6,0xc6,0x7c,0xc6,0xc6,0xc6,0xc6,0x7c,0,0,0,0}, /* 8 */
    {0,0,0x7c,0xc6,0xc6,0xc6,0x7e,0x06,0x06,0x06,0x0c,0x78,0,0,0,0}, /* 9 */
    {0,0,0,0,0x18,0x18,0,0,0,0x18,0x18,0,0,0,0,0}, /* : */
    {0,0,0,0,0x18,0x18,0,0,0,0x18,0x18,0x30,0,0,0,0}, /* ; */
    {0,0,0x06,0x0c,0x18,0x30,0x60,0x30,0x18,0x0c,0x06,0,0,0,0,0}, /* < */
    {0,0,0,0,0,0x7e,0,0,0x7e,0,0,0,0,0,0,0}, /* = */
    {0,0,0x60,0x30,0x18,0x0c,0x06,0x0c,0x18,0x30,0x60,0,0,0,0,0}, /* > */
    {0,0,0x7c,0xc6,0xc6,0x0c,0x18,0x18,0x18,0,0x18,0x18,0,0,0,0}, /* ? */
    {0,0,0x7c,0xc6,0xc6,0xde,0xde,0xde,0xdc,0xc0,0xc6,0x7c,0,0,0,0}, /* @ */
    {0,0,0x10,0x38,0x6c,0xc6,0xc6,0xfe,0xc6,0xc6,0xc6,0xc6,0,0,0,0}, /* A */
    {0,0,0xfc,0x66,0x66,0x66,0x7c,0x66,0x66,0x66,0x66,0xfc,0,0,0,0}, /* B */
    {0,0,0x3c,0x66,0xc2,0xc0,0xc0,0xc0,0xc0,0xc2,0x66,0x3c,0,0,0,0}, /* C */
    {0,0,0xf8,0x6c,0x66,0x66,0x66,0x66,0x66,0x66,0x6c,0xf8,0,0,0,0}, /* D */
    {0,0,0xfe,0x66,0x62,0x68,0x78,0x68,0x60,0x62,0x66,0xfe,0,0,0,0}, /* E */
    {0,0,0xfe,0x66,0x62,0x68,0x78,0x68,0x60,0x60,0x60,0xf0,0,0,0,0}, /* F */
    {0,0,0x3c,0x66,0xc2,0xc0,0xc0,0xde,0xc6,0xc6,0x66,0x3a,0,0,0,0}, /* G */
    {0,0,0xc6,0xc6,0xc6,0xc6,0xfe,0xc6,0xc6,0xc6,0xc6,0xc6,0,0,0,0}, /* H */
    {0,0,0x3c,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x3c,0,0,0,0}, /* I */
    {0,0,0x1e,0x0c,0x0c,0x0c,0x0c,0x0c,0xcc,0xcc,0xcc,0x78,0,0,0,0}, /* J */
    {0,0,0xe6,0x66,0x6c,0x6c,0x78,0x6c,0x6c,0x66,0x66,0xe6,0,0,0,0}, /* K */
    {0,0,0xf0,0x60,0x60,0x60,0x60,0x60,0x60,0x62,0x66,0xfe,0,0,0,0}, /* L */
    {0,0,0xc6,0xee,0xfe,0xfe,0xd6,0xc6,0xc6,0xc6,0xc6,0xc6,0,0,0,0}, /* M */
    {0,0,0xc6,0xe6,0xf6,0xfe,0xde,0xce,0xc6,0xc6,0xc6,0xc6,0,0,0,0}, /* N */
    {0,0,0x7c,0xc6,0xc6,0xc6,0xc6,0xc6,0xc6,0xc6,0xc6,0x7c,0,0,0,0}, /* O */
    {0,0,0xfc,0x66,0x66,0x66,0x7c,0x60,0x60,0x60,0x60,0xf0,0,0,0,0}, /* P */
    {0,0,0x7c,0xc6,0xc6,0xc6,0xc6,0xc6,0xc6,0xd6,0xde,0x7c,0x0c,0x0e,0,0}, /* Q */
    {0,0,0xfc,0x66,0x66,0x66,0x7c,0x6c,0x66,0x66,0x66,0xe6,0,0,0,0}, /* R */
    {0,0,0x7c,0xc6,0xc6,0x60,0x38,0x0c,0x06,0xc6,0xc6,0x7c,0,0,0,0}, /* S */
    {0,0,0x7e,0x7e,0x5a,0x18,0x18,0x18,0x18,0x18,0x18,0x3c,0,0,0,0}, /* T */
    {0,0,0xc6,0xc6,0xc6,0xc6,0xc6,0xc6,0xc6,0xc6,0xc6,0x7c,0,0,0,0}, /* U */
    {0,0,0xc6,0xc6,0xc6,0xc6,0xc6,0xc6,0xc6,0x6c,0x38,0x10,0,0,0,0}, /* V */
    {0,0,0xc6,0xc6,0xc6,0xc6,0xd6,0xd6,0xfe,0xee,0xc6,0xc6,0,0,0,0}, /* W */
    {0,0,0xc6,0xc6,0x6c,0x7c,0x38,0x38,0x7c,0x6c,0xc6,0xc6,0,0,0,0}, /* X */
    {0,0,0x66,0x66,0x66,0x66,0x3c,0x18,0x18,0x18,0x18,0x3c,0,0,0,0}, /* Y */
    {0,0,0xfe,0xc6,0x86,0x0c,0x18,0x30,0x60,0xc2,0xc6,0xfe,0,0,0,0}, /* Z */
    {0,0,0x3c,0x30,0x30,0x30,0x30,0x30,0x30,0x30,0x30,0x3c,0,0,0,0}, /* [ */
    {0,0,0x80,0xc0,0xe0,0x70,0x38,0x1c,0x0e,0x06,0x02,0,0,0,0,0}, /* \ */
    {0,0,0x3c,0x0c,0x0c,0x0c,0x0c,0x0c,0x0c,0x0c,0x0c,0x3c,0,0,0,0}, /* ] */
    {0x10,0x38,0x6c,0xc6,0,0,0,0,0,0,0,0,0,0,0,0}, /* ^ */
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0xff,0,0}, /* _ */
    {0x30,0x30,0x18,0,0,0,0,0,0,0,0,0,0,0,0,0}, /* ` */
    {0,0,0,0,0,0x78,0x0c,0x7c,0xcc,0xcc,0xcc,0x76,0,0,0,0}, /* a */
    {0,0,0xe0,0x60,0x60,0x78,0x6c,0x66,0x66,0x66,0x66,0x7c,0,0,0,0}, /* b */
    {0,0,0,0,0,0x7c,0xc6,0xc0,0xc0,0xc0,0xc6,0x7c,0,0,0,0}, /* c */
    {0,0,0x1c,0x0c,0x0c,0x3c,0x6c,0xcc,0xcc,0xcc,0xcc,0x76,0,0,0,0}, /* d */
    {0,0,0,0,0,0x7c,0xc6,0xfe,0xc0,0xc0,0xc6,0x7c,0,0,0,0}, /* e */
    {0,0,0x38,0x6c,0x64,0x60,0xf0,0x60,0x60,0x60,0x60,0xf0,0,0,0,0}, /* f */
    {0,0,0,0,0,0x76,0xcc,0xcc,0xcc,0xcc,0x7c,0x0c,0xcc,0x78,0,0}, /* g */
    {0,0,0xe0,0x60,0x60,0x6c,0x76,0x66,0x66,0x66,0x66,0xe6,0,0,0,0}, /* h */
    {0,0,0x18,0x18,0,0x38,0x18,0x18,0x18,0x18,0x18,0x3c,0,0,0,0}, /* i */
    {0,0,0x06,0x06,0,0x0e,0x06,0x06,0x06,0x06,0x66,0x66,0x66,0x3c,0,0}, /* j */
    {0,0,0xe0,0x60,0x60,0x66,0x6c,0x78,0x78,0x6c,0x66,0xe6,0,0,0,0}, /* k */
    {0,0,0x38,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x3c,0,0,0,0}, /* l */
    {0,0,0,0,0,0xec,0xfe,0xd6,0xd6,0xd6,0xd6,0xc6,0,0,0,0}, /* m */
    {0,0,0,0,0,0xdc,0x66,0x66,0x66,0x66,0x66,0x66,0,0,0,0}, /* n */
    {0,0,0,0,0,0x7c,0xc6,0xc6,0xc6,0xc6,0xc6,0x7c,0,0,0,0}, /* o */
    {0,0,0,0,0,0xdc,0x66,0x66,0x66,0x66,0x7c,0x60,0x60,0xf0,0,0}, /* p */
    {0,0,0,0,0,0x76,0xcc,0xcc,0xcc,0xcc,0x7c,0x0c,0x0c,0x1e,0,0}, /* q */
    {0,0,0,0,0,0xdc,0x76,0x66,0x60,0x60,0x60,0xf0,0,0,0,0}, /* r */
    {0,0,0,0,0,0x7c,0xc6,0x60,0x38,0x0c,0xc6,0x7c,0,0,0,0}, /* s */
    {0,0,0x10,0x30,0x30,0xfc,0x30,0x30,0x30,0x30,0x36,0x1c,0,0,0,0}, /* t */
    {0,0,0,0,0,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0x76,0,0,0,0}, /* u */
    {0,0,0,0,0,0xc6,0xc6,0xc6,0xc6,0x6c,0x38,0x10,0,0,0,0}, /* v */
    {0,0,0,0,0,0xc6,0xc6,0xd6,0xd6,0xd6,0xfe,0x6c,0,0,0,0}, /* w */
    {0,0,0,0,0,0xc6,0x6c,0x38,0x38,0x38,0x6c,0xc6,0,0,0,0}, /* x */
    {0,0,0,0,0,0xc6,0xc6,0xc6,0xc6,0xc6,0x7e,0x06,0x0c,0xf8,0,0}, /* y */
    {0,0,0,0,0,0xfe,0xcc,0x18,0x30,0x60,0xc6,0xfe,0,0,0,0}, /* z */
    {0,0,0x0e,0x18,0x18,0x18,0x70,0x18,0x18,0x18,0x18,0x0e,0,0,0,0}, /* { */
    {0,0,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0,0,0,0}, /* | */
    {0,0,0x70,0x18,0x18,0x18,0x0e,0x18,0x18,0x18,0x18,0x70,0,0,0,0}, /* } */
    {0,0,0x76,0xdc,0,0,0,0,0,0,0,0,0,0,0,0}, /* ~ */
};

static uint32_t *g_fb = NULL;
static uint32_t *g_shadow_fb = NULL;
static uint64_t  g_shadow_cap_bytes = 0;
static uint32_t  g_w = 0, g_h = 0, g_pitch = 0, g_fmt = 0;
static uint32_t  g_boot_w = 0, g_boot_h = 0, g_boot_pitch = 0;
static uint64_t  g_fb_phys = 0, g_fb_size = 0;
static uint32_t  g_cx = 0, g_cy = 0;
static uint8_t   g_con_valid = 0U;
static uint32_t  g_fg = 0xFFFFFFFFU, g_bg = 0xFF0055AAU; /* Classic Amiga Workbench Blue! */
static const gpu_drv_ops_t *g_gpu_ops = NULL;

/* Monitor / VESA emulation state (flag bits match PV_FBF_* in m68060.h) */
#define FB_EMF_ASPECT_4_3  (1U << 0)
#define FB_EMF_SCANLINES   (1U << 1)
#define FB_EMF_INTERLACE   (1U << 2)
#define FB_EMF_OCS_12BIT   (1U << 3)
#define FB_EMF_MONO_A2024  (1U << 4)
#define FB_EMF_OVERSCAN    (1U << 5)
#define FB_EMF_VESA_NATIVE (1U << 6)

static uint32_t g_emu_lw = 0, g_emu_lh = 0, g_emu_depth = 32, g_emu_flags = 0;
static uint32_t g_emu_border = 0xFF0A0C10U;
static uint32_t g_view_x = 0, g_view_y = 0, g_view_w = 0, g_view_h = 0;
static int      g_bga_probed = 0;
static bool     g_bga_ok = false;
static uint64_t g_bga_vram = 0;

/* Bochs VBE / VESA DISPI registers */
#define VBE_DISPI_IOPORT_INDEX 0x01CEU
#define VBE_DISPI_IOPORT_DATA  0x01CFU
#define VBE_DISPI_INDEX_ID     0x00U
#define VBE_DISPI_INDEX_XRES   0x01U
#define VBE_DISPI_INDEX_YRES   0x02U
#define VBE_DISPI_INDEX_BPP    0x03U
#define VBE_DISPI_INDEX_ENABLE 0x04U
#define VBE_DISPI_INDEX_VIRT_W 0x06U
#define VBE_DISPI_INDEX_VIRT_H 0x07U
#define VBE_DISPI_INDEX_X_OFF  0x08U
#define VBE_DISPI_INDEX_Y_OFF  0x09U
#define VBE_DISPI_INDEX_VRAM64 0x0AU

static inline void bga_write(uint16_t idx, uint16_t val) {
    outw(VBE_DISPI_IOPORT_INDEX, idx);
    outw(VBE_DISPI_IOPORT_DATA, val);
}

static inline uint16_t bga_read(uint16_t idx) {
    outw(VBE_DISPI_IOPORT_INDEX, idx);
    return inw(VBE_DISPI_IOPORT_DATA);
}

static void bga_probe(void) {
    if (g_bga_probed) return;
    g_bga_probed = 1;
    g_bga_ok = false;
    g_bga_vram = 0;
    const pci_dev_t *vga = NULL;
    for (int i = 0; i < pci_dev_count(); i++) {
        const pci_dev_t *d = pci_get_dev(i);
        if (!d || d->class_code != 0x03U) continue;
        if ((d->vendor_id == 0x1234U && d->device_id == 0x1111U) ||
            (d->vendor_id == 0x80EEU && d->device_id == 0xBEEFU)) {
            vga = d;
            break;
        }
    }
    if (!vga) return;
    uint16_t id = bga_read(VBE_DISPI_INDEX_ID);
    if (id < 0xB0C2U || id > 0xB0C6U) return;
    if (vga->bar_size[0] >= 1024ULL * 1024ULL) {
        g_bga_vram = vga->bar_size[0];
    } else {
        uint16_t v64 = bga_read(VBE_DISPI_INDEX_VRAM64);
        if (v64 > 0) g_bga_vram = (uint64_t)v64 * 65536ULL;
        else g_bga_vram = g_fb_size;
    }
    if (g_bga_vram >= 4ULL * 1024ULL * 1024ULL) g_bga_ok = true;
}

static bool bga_try_set_mode(uint32_t w, uint32_t h) {
    bga_probe();
    if (!g_bga_ok || !g_fb) return false;
    if ((w & 7U) != 0 || w < 640U || h < 400U || w > 1920U || h > 1200U) return false;
    uint64_t need = (uint64_t)w * (uint64_t)h * 4ULL;
    if (need > g_bga_vram) return false;
    if (g_fb_phys >= (4ULL << 30) && g_fb_size > 0 && need > g_fb_size) return false;
    bga_write(VBE_DISPI_INDEX_ENABLE, 0x00U);
    bga_write(VBE_DISPI_INDEX_XRES,   (uint16_t)w);
    bga_write(VBE_DISPI_INDEX_YRES,   (uint16_t)h);
    bga_write(VBE_DISPI_INDEX_BPP,    32U);
    bga_write(VBE_DISPI_INDEX_VIRT_W, (uint16_t)w);
    bga_write(VBE_DISPI_INDEX_VIRT_H, (uint16_t)h);
    bga_write(VBE_DISPI_INDEX_X_OFF,  0U);
    bga_write(VBE_DISPI_INDEX_Y_OFF,  0U);
    bga_write(VBE_DISPI_INDEX_ENABLE, 0x41U); /* ENABLED | LFB_ENABLED */
    if (bga_read(VBE_DISPI_INDEX_XRES) != (uint16_t)w ||
        bga_read(VBE_DISPI_INDEX_YRES) != (uint16_t)h) {
        return false;
    }
    g_w = w;
    g_h = h;
    g_pitch = w;
    if (g_gpu_ops && g_gpu_ops->reconfigure) {
        g_gpu_ops->reconfigure(w, h, w);
    }
    return true;
}

static inline uint32_t pack_px(uint32_t argb) {
    if (g_fmt == BI_FB_FMT_RGBX8888) {
        uint32_t r = (argb >> 16) & 0xFF;
        uint32_t g = (argb >> 8) & 0xFF;
        uint32_t b = argb & 0xFF;
        return (r) | (g << 8) | (b << 16);
    }
    return argb & 0x00FFFFFFU;
}

void fb_init(const BootFramebuffer *bf) {
    if (!bf || !bf->fb_phys || !bf->width || !bf->height) {
        g_fb = NULL;
        return;
    }
    g_fb = (uint32_t *)(uintptr_t)bf->fb_phys;
    g_fb_phys = bf->fb_phys;
    g_fb_size = bf->fb_size;
    g_w = bf->width;
    g_h = bf->height;
    g_pitch = bf->pitch ? bf->pitch : bf->width;
    g_boot_w = g_w;
    g_boot_h = g_h;
    g_boot_pitch = g_pitch;
    g_fmt = bf->format;
    g_emu_lw = g_w;
    g_emu_lh = g_h;
    g_emu_depth = 32;
    g_emu_flags = 0;
    g_emu_border = 0xFF0A0C10U;
    g_view_x = 0; g_view_y = 0; g_view_w = g_w; g_view_h = g_h;
    g_cx = 0; g_cy = 0;
    g_con_valid = 0U;
    g_shadow_fb = NULL;
    g_shadow_cap_bytes = 0;
    fb_clear(g_bg);
}

void fb_shadow_init(void) {
    if (g_shadow_fb || !g_fb || !g_w || !g_h || !g_pitch) return;
#if defined(__x86_64__)
    uint64_t need = (uint64_t)g_h * (uint64_t)g_pitch * 4ULL;
    uint64_t cap  = 64ULL * 1024ULL * 1024ULL;
    if (need > 0 && need <= cap && pmm_free_bytes() > need * 2ULL + (64ULL << 20)) {
        size_t pages = (size_t)((need + 4095ULL) / 4096ULL);
        uint64_t sp = pmm_alloc_pages(pages);
        if (sp) {
            g_shadow_fb = (uint32_t *)(uintptr_t)sp;
            g_shadow_cap_bytes = (uint64_t)pages * 4096ULL;
            /* One-time seed from GOP boot banner so subsequent copies never read VRAM */
            kmemcpy(g_shadow_fb, g_fb, (size_t)need);
            kprintf("[FB] ShadowFB allocated: %u KiB @ 0x%llx (%ux%u pitch=%u)\n",
                    (uint32_t)(g_shadow_cap_bytes >> 10), (unsigned long long)sp,
                    g_w, g_h, g_pitch);
        }
    }
#endif
}

void fb_register_gpu_ops(const gpu_drv_ops_t *ops) { g_gpu_ops = ops; }
bool fb_available(void) { return g_fb != NULL; }
uint32_t fb_width(void) { return g_w; }
uint32_t fb_height(void) { return g_h; }
uint32_t fb_pitch(void) { return g_pitch; }
uint32_t *fb_ptr(void) { return g_fb; }
uint32_t *fb_shadow_ptr(void) {
    if (!g_shadow_fb) return NULL;
    uint64_t need = (uint64_t)g_h * (uint64_t)g_pitch * 4ULL;
    return (need > 0 && need <= g_shadow_cap_bytes) ? g_shadow_fb : NULL;
}
uint32_t fb_format(void) { return g_fmt; }
uint64_t fb_phys(void) { return g_fb_phys; }
uint64_t fb_size(void) { return g_fb_size; }

void fb_clear(uint32_t argb) {
    g_con_valid = 0U;
    if (g_gpu_ops && g_gpu_ops->clear) { g_gpu_ops->clear(argb); return; }
    if (!g_fb) return;
    gpu_shadow_fill_argb(g_fb, fb_shadow_ptr(), g_w, g_h, g_pitch, g_fmt, 0, 0, g_w, g_h, argb);
}

void fb_fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb) {
    if (g_gpu_ops && g_gpu_ops->fill_rect) { g_gpu_ops->fill_rect(x, y, w, h, argb); return; }
    if (!g_fb || x >= g_w || y >= g_h) return;
    gpu_shadow_fill_argb(g_fb, fb_shadow_ptr(), g_w, g_h, g_pitch, g_fmt, x, y, w, h, argb);
}

void fb_copy_rect(uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy, uint32_t w, uint32_t h) {
    if (g_gpu_ops && g_gpu_ops->copy_rect) { g_gpu_ops->copy_rect(sx, sy, dx, dy, w, h); return; }
    if (!g_fb || w == 0 || h == 0 || sx >= g_w || sy >= g_h || dx >= g_w || dy >= g_h) return;
    gpu_shadow_copy_rect(g_fb, fb_shadow_ptr(), g_w, g_h, g_pitch, sx, sy, dx, dy, w, h);
}

void fb_wait_vblank(void) {
    if (g_gpu_ops && g_gpu_ops->wait_vblank) { g_gpu_ops->wait_vblank(); return; }
    /* Fallback VGA status register 0x3DA bit 3 (vertical retrace) with bounded timeout */
    for (uint32_t t = 0; t < 200000U && (inb(0x3DA) & 0x08U); t++) cpu_pause();
    for (uint32_t t = 0; t < 200000U && !(inb(0x3DA) & 0x08U); t++) cpu_pause();
}

void fb_blit_rgb32(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint32_t *src, uint32_t src_pitch) {
    if (g_gpu_ops && g_gpu_ops->blit_argb) { g_gpu_ops->blit_argb(x, y, w, h, src, src_pitch); return; }
    if (!g_fb || !src || x >= g_w || y >= g_h) return;
    gpu_shadow_blit_argb(g_fb, fb_shadow_ptr(), g_w, g_h, g_pitch, g_fmt, x, y, w, h, src, src_pitch);
}

void fb_blit_rgb32_be(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t *src_be, uint32_t src_stride) {
    if (!src_be || x >= g_w || y >= g_h || w == 0 || h == 0) return;
    if (src_stride == 0) src_stride = w;
    if (x + w > g_w) w = g_w - x;
    if (y + h > g_h) h = g_h - y;
    if (g_gpu_ops && g_gpu_ops->blit_argb_be) {
        g_gpu_ops->blit_argb_be(x, y, w, h, src_be, src_stride);
        return;
    }
    if (g_gpu_ops && g_gpu_ops->blit_argb) {
        uint32_t rowbuf[2048];
        for (uint32_t r = 0; r < h; r++) {
            const uint8_t *p = src_be + (size_t)r * src_stride * 4U;
            uint32_t cw = (w > 2048U) ? 2048U : w;
            for (uint32_t c = 0; c < cw; c++) {
                rowbuf[c] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                            ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
                p += 4;
            }
            g_gpu_ops->blit_argb(x, y + r, cw, 1, rowbuf, cw);
        }
        return;
    }
    if (!g_fb) return;
    gpu_shadow_blit_argb_be(g_fb, fb_shadow_ptr(), g_w, g_h, g_pitch, g_fmt, x, y, w, h, src_be, src_stride);
}

void fb_draw_char(uint32_t x, uint32_t y, char ch, uint32_t fg, uint32_t bg) {
    if (!g_fb || x + 8 > g_w || y + 16 > g_h) return;
    int idx = (int)(uint8_t)ch - 32;
    if (idx < 0 || idx >= 95) idx = 0;
    uint32_t fgp = pack_px(fg);
    uint32_t bgp = pack_px(bg);
    uint32_t *sh = fb_shadow_ptr();
    for (int row = 0; row < 16; row++) {
        uint8_t bits = g_font8x16[idx][row];
        size_t off = (size_t)(y + (uint32_t)row) * g_pitch + x;
        uint32_t *dst = g_fb + off;
        uint32_t *sd  = sh ? (sh + off) : NULL;
        for (int col = 0; col < 8; col++) {
            uint32_t px = (bits & (0x80 >> col)) ? fgp : bgp;
            dst[col] = px;
            if (sd) sd[col] = px;
        }
    }
}

void fb_console_set_colors(uint32_t fg, uint32_t bg) { g_fg = fg; g_bg = bg; }

#define CON_MAX_COLS 320U
#define CON_MAX_ROWS 128U
static uint8_t  g_con_ch[CON_MAX_ROWS * CON_MAX_COLS];
static uint32_t g_con_fg[CON_MAX_ROWS * CON_MAX_COLS];
static uint32_t g_con_bg[CON_MAX_ROWS * CON_MAX_COLS];

static void con_grid_reset(uint32_t bg) {
    uint32_t total = CON_MAX_ROWS * CON_MAX_COLS;
    for (uint32_t i = 0; i < total; i++) {
        g_con_ch[i] = ' ';
        g_con_fg[i] = g_fg;
        g_con_bg[i] = bg;
    }
    g_con_valid = 1U;
}

static void con_put_cell(uint32_t cx, uint32_t cy, char c, uint32_t fg, uint32_t bg) {
    if (!g_con_valid) con_grid_reset(bg);
    if (cx < CON_MAX_COLS && cy < CON_MAX_ROWS) {
        uint32_t idx = cy * CON_MAX_COLS + cx;
        g_con_ch[idx] = (uint8_t)c;
        g_con_fg[idx] = fg;
        g_con_bg[idx] = bg;
    }
    fb_draw_char(cx * 8U, cy * 16U, c, fg, bg);
}

static void fb_scroll_up(void) {
    if (!g_fb || g_h <= 16U) return;
    uint32_t cols = g_w / 8U;
    uint32_t rows = g_h / 16U;
    if (cols > 0U && rows > 1U && cols <= CON_MAX_COLS && rows <= CON_MAX_ROWS) {
        if (!g_con_valid) con_grid_reset(g_bg);
        for (uint32_t r = 0; r < rows - 1U; r++) {
            uint32_t dst_row = r * CON_MAX_COLS;
            uint32_t src_row = (r + 1U) * CON_MAX_COLS;
            for (uint32_t c = 0; c < cols; c++) {
                uint8_t  nch = g_con_ch[src_row + c];
                uint32_t nfg = g_con_fg[src_row + c];
                uint32_t nbg = g_con_bg[src_row + c];
                if (nch != g_con_ch[dst_row + c] ||
                    nfg != g_con_fg[dst_row + c] ||
                    nbg != g_con_bg[dst_row + c]) {
                    g_con_ch[dst_row + c] = nch;
                    g_con_fg[dst_row + c] = nfg;
                    g_con_bg[dst_row + c] = nbg;
                    fb_draw_char(c * 8U, r * 16U, (char)nch, nfg, nbg);
                }
            }
        }
        uint32_t last_row = (rows - 1U) * CON_MAX_COLS;
        for (uint32_t c = 0; c < cols; c++) {
            if (g_con_ch[last_row + c] != ' ' ||
                g_con_fg[last_row + c] != g_fg ||
                g_con_bg[last_row + c] != g_bg) {
                g_con_ch[last_row + c] = ' ';
                g_con_fg[last_row + c] = g_fg;
                g_con_bg[last_row + c] = g_bg;
                fb_draw_char(c * 8U, (rows - 1U) * 16U, ' ', g_fg, g_bg);
            }
        }
        return;
    }
    uint32_t pxrows = g_h - 16U;
    fb_copy_rect(0, 16U, 0, 0, g_w, pxrows);
    fb_fill_rect(0, pxrows, g_w, 16U, g_bg);
}

void fb_console_putc(char c) {
    if (!g_fb) return;
    uint32_t cols = g_w / 8U;
    uint32_t rows = g_h / 16U;
    if (cols == 0 || rows == 0) return;

    if (c == '\r') { g_cx = 0; return; }
    if (c == '\n') {
        g_cx = 0;
        g_cy++;
    } else if (c == '\b') {
        if (g_cx > 0) {
            g_cx--;
            con_put_cell(g_cx, g_cy, ' ', g_fg, g_bg);
        }
        return;
    } else if (c == '\t') {
        g_cx = (g_cx + 8U) & ~7U;
    } else if ((uint8_t)c >= 32 && (uint8_t)c <= 126) {
        con_put_cell(g_cx, g_cy, c, g_fg, g_bg);
        g_cx++;
    }
    if (g_cx >= cols) { g_cx = 0; g_cy++; }
    if (g_cy >= rows) { fb_scroll_up(); g_cy = rows - 1U; }
}

void fb_console_puts(const char *s) {
    while (s && *s) fb_console_putc(*s++);
}

void fb_get_view_rect(uint32_t *vx, uint32_t *vy, uint32_t *vw, uint32_t *vh) {
    if (vx) *vx = g_view_w ? g_view_x : 0U;
    if (vy) *vy = g_view_w ? g_view_y : 0U;
    if (vw) *vw = g_view_w ? g_view_w : g_w;
    if (vh) *vh = g_view_h ? g_view_h : g_h;
}

void fb_set_emulated_mode(uint32_t lw, uint32_t lh, uint32_t depth, uint32_t flags,
                          uint32_t border_argb, int16_t oscan_x, int16_t oscan_y) {
    if (!g_fb) return;
    if (lw == 0) lw = g_boot_w ? g_boot_w : g_w;
    if (lh == 0) lh = g_boot_h ? g_boot_h : g_h;
    if (lw < 160U) lw = 160U;
    if (lw > 1920U) lw = 1920U;
    if (lh < 160U) lh = 160U;
    if (lh > 1200U) lh = 1200U;
    if (depth == 0 || depth > 32U) depth = 32U;

    g_emu_lw = lw;
    g_emu_lh = lh;
    g_emu_depth = depth;
    g_emu_flags = flags;
    g_emu_border = border_argb ? border_argb : 0xFF0A0C10U;

    uint32_t visual_flags = flags & ~FB_EMF_VESA_NATIVE;

    /* Native VESA/BGA hardware mode switch when available & no CRT/overscan emulation requested */
    if ((flags & FB_EMF_VESA_NATIVE) && visual_flags == 0 && oscan_x == 0 && oscan_y == 0) {
        if (bga_try_set_mode(lw, lh)) {
            g_view_x = 0U;
            g_view_y = 0U;
            g_view_w = g_w;
            g_view_h = g_h;
            fb_clear(0xFF0A0C10U);
            return;
        }
    }

    /* Emulated / scaled GOP fallback: restore boot GOP resolution if BGA was switched earlier */
    if (g_bga_ok && g_boot_w && g_boot_h && (g_w != g_boot_w || g_h != g_boot_h)) {
        (void)bga_try_set_mode(g_boot_w, g_boot_h);
    }

    uint32_t mx = 0U, my = 0U;
    if (oscan_x > 0) mx = (uint32_t)oscan_x;
    else if (flags & FB_EMF_OVERSCAN) mx = 16U;
    if (oscan_y > 0) my = (uint32_t)oscan_y;
    else if (flags & FB_EMF_OVERSCAN) my = 16U;
    if (mx > g_w / 8U) mx = g_w / 8U;
    if (my > g_h / 8U) my = g_h / 8U;

    uint32_t avail_w = (g_w > 2U * mx) ? (g_w - 2U * mx) : g_w;
    uint32_t avail_h = (g_h > 2U * my) ? (g_h - 2U * my) : g_h;
    uint32_t vw = avail_w, vh = avail_h;

    if (flags & FB_EMF_ASPECT_4_3) {
        uint32_t w43 = (avail_h * 4U) / 3U;
        if (w43 <= avail_w) { vw = w43; vh = avail_h; }
        else                { vw = avail_w; vh = (avail_w * 3U) / 4U; }
    } else {
        uint64_t lhs = (uint64_t)avail_w * (uint64_t)lh;
        uint64_t rhs = (uint64_t)avail_h * (uint64_t)lw;
        if (lhs <= rhs) {
            vw = avail_w;
            vh = (uint32_t)(lhs / (uint64_t)lw);
        } else {
            vh = avail_h;
            vw = (uint32_t)(rhs / (uint64_t)lh);
        }
    }
    if (vw == 0) vw = 1U;
    if (vh == 0) vh = 1U;
    g_view_x = (g_w > vw) ? ((g_w - vw) / 2U) : 0U;
    g_view_y = (g_h > vh) ? ((g_h - vh) / 2U) : 0U;
    g_view_w = vw;
    g_view_h = vh;

    /* Paint outer CRT bezel and optional overscan border */
    fb_clear(0xFF0A0C10U);
    if (mx > 0 || my > 0) {
        uint32_t fx = (g_view_x > mx) ? (g_view_x - mx) : 0U;
        uint32_t fy = (g_view_y > my) ? (g_view_y - my) : 0U;
        uint32_t fw = vw + (g_view_x - fx) * 2U;
        uint32_t fh = vh + (g_view_y - fy) * 2U;
        if (fx + fw > g_w) fw = g_w - fx;
        if (fy + fh > g_h) fh = g_h - fy;
        fb_fill_rect(fx, fy, fw, fh, g_emu_border);
    }
}

void fb_blit_scaled_be(const uint8_t *src_be, uint32_t src_w, uint32_t src_h, uint32_t src_stride) {
    if (!g_fb || !src_be || src_w == 0 || src_h == 0) return;
    if (src_stride == 0) src_stride = src_w;
    if (g_view_w == 0 || g_view_h == 0) {
        g_view_x = 0U; g_view_y = 0U; g_view_w = g_w; g_view_h = g_h;
    }
    uint32_t visual_flags = g_emu_flags & ~FB_EMF_VESA_NATIVE;
    if (g_view_x == 0 && g_view_y == 0 && g_view_w == g_w && g_view_h == g_h &&
        src_w == g_w && src_h == g_h && visual_flags == 0 && g_emu_depth >= 24U) {
        fb_blit_rgb32_be(0, 0, g_w, g_h, src_be, src_stride);
        return;
    }

    static const uint32_t a2024_lut[4] = {
        0xFF141814U, 0xFF556055U, 0xFFA0ACA0U, 0xFFE8F0E8U
    };
    uint32_t vx = g_view_x, vy = g_view_y;
    uint32_t vw = g_view_w, vh = g_view_h;
    if (vx >= g_w || vy >= g_h) return;
    if (vx + vw > g_w) vw = g_w - vx;
    if (vy + vh > g_h) vh = g_h - vy;
    if (vw > 2048U) vw = 2048U;

    uint32_t x_step = (src_w << 16) / (g_view_w ? g_view_w : 1U);
    uint32_t y_step = (src_h << 16) / (g_view_h ? g_view_h : 1U);
    uint32_t scan = (visual_flags & (FB_EMF_SCANLINES | FB_EMF_INTERLACE)) ? 1U : 0U;
    uint32_t mono = (visual_flags & FB_EMF_MONO_A2024) ? 1U : 0U;
    uint32_t ocs  = (visual_flags & FB_EMF_OCS_12BIT) ? 1U : 0U;
    uint32_t dep  = g_emu_depth;

    uint32_t rowbuf[2048];
    uint32_t sy_fp = 0U;
    for (uint32_t dy = 0; dy < vh; dy++) {
        uint32_t sy = sy_fp >> 16;
        if (sy >= src_h) sy = src_h - 1U;
        sy_fp += y_step;
        const uint8_t *srow = src_be + (size_t)sy * (size_t)src_stride * 4U;
        uint32_t dim = (scan && (((vy + dy) & 1U) != 0U)) ? 1U : 0U;
        uint32_t sx_fp = 0U;
        for (uint32_t dx = 0; dx < vw; dx++) {
            uint32_t sx = sx_fp >> 16;
            if (sx >= src_w) sx = src_w - 1U;
            sx_fp += x_step;
            const uint8_t *p = srow + (size_t)sx * 4U;
            uint32_t r = p[1], g = p[2], b = p[3];
            if (mono) {
                uint32_t luma = (r * 77U + g * 150U + b * 29U) >> 8;
                uint32_t c = a2024_lut[(luma >> 6) & 3U];
                r = (c >> 16) & 0xFFU;
                g = (c >> 8) & 0xFFU;
                b = c & 0xFFU;
            } else if (ocs || (dep > 2U && dep <= 4U)) {
                r = (r & 0xF0U) | (r >> 4);
                g = (g & 0xF0U) | (g >> 4);
                b = (b & 0xF0U) | (b >> 4);
            } else if (dep <= 2U) {
                r = (r & 0xC0U) | ((r & 0xC0U) >> 2) | ((r & 0xC0U) >> 4) | ((r & 0xC0U) >> 6);
                g = (g & 0xC0U) | ((g & 0xC0U) >> 2) | ((g & 0xC0U) >> 4) | ((g & 0xC0U) >> 6);
                b = (b & 0xC0U) | ((b & 0xC0U) >> 2) | ((b & 0xC0U) >> 4) | ((b & 0xC0U) >> 6);
            } else if (dep == 16U) {
                r = (r & 0xF8U) | (r >> 5);
                g = (g & 0xFCU) | (g >> 6);
                b = (b & 0xF8U) | (b >> 5);
            }
            if (dim) {
                r = (r * 3U) >> 2;
                g = (g * 3U) >> 2;
                b = (b * 3U) >> 2;
            }
            rowbuf[dx] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
        if (g_gpu_ops && g_gpu_ops->blit_argb) {
            g_gpu_ops->blit_argb(vx, vy + dy, vw, 1U, rowbuf, vw);
        } else {
            uint32_t *dst = g_fb + (size_t)(vy + dy) * g_pitch + vx;
            for (uint32_t dx = 0; dx < vw; dx++) dst[dx] = pack_px(rowbuf[dx]);
        }
    }
}
