/* Pascal SDK Graphics, Blitter & Sprite/GEL Support (Wave 1)
 * Provides clean-room MC68060 implementations that work identically in
 * AmigaDOS Hunk (-Tamiga) and POSIX ELF32 (-Tposix) programs, including
 * direct RTG ARGB software blitters, alpha blending, color-keying, scaling,
 * double-buffered canvas helpers, and Amiga graphics.library LVO bridges. */
#include "bp7_sdk_common.h"

/* Classic Amiga graphics.library LVO offsets */
#define LVO_GFX_BLTBITMAP          (-30)
#define LVO_GFX_BLTTEMPLATE        (-36)
#define LVO_GFX_CLEARREGION        (-42)
#define LVO_GFX_SETAPEN            (-342)
#define LVO_GFX_SETBPEN            (-348)
#define LVO_GFX_SETDRMD            (-354)
#define LVO_GFX_MOVE               (-240)
#define LVO_GFX_DRAW               (-246)
#define LVO_GFX_RECTFILL           (-306)
#define LVO_GFX_WRITEPIXEL         (-324)
#define LVO_GFX_READPIXEL          (-318)
#define LVO_GFX_TEXT               (-60)
#define LVO_GFX_OWNBLITTER         (-456)
#define LVO_GFX_DISOWNBLITTER      (-462)
#define LVO_GFX_WAITBLIT           (-228)
#define LVO_GFX_BLTBITMAPRP        (-606)
#define LVO_GFX_CLIPBLIT           (-552)
#define LVO_GFX_GETSPRITE          (-408)
#define LVO_GFX_FREESPRITE         (-414)
#define LVO_GFX_CHANGESPRITE       (-420)
#define LVO_GFX_MOVESPRITE         (-426)
#define LVO_GFX_INITGELS           (-120)
#define LVO_GFX_ADDVSPRITE         (-108)
#define LVO_GFX_REMVSPRITE         (-138)
#define LVO_GFX_ADDBOB             (-96)
#define LVO_GFX_REMIBOB            (-132)
#define LVO_GFX_SORTGLIST          (-150)
#define LVO_GFX_DRAWGLIST          (-114)
#define LVO_GFX_DOCOLLISION        (-102)
#define LVO_GFX_SETCOLLISION       (-144)
#define LVO_GFX_ANIMATE            (-162)
#define LVO_GFX_ALLOCSPRITEDATAA   (-1020)
#define LVO_GFX_FREESPRITEDATA     (-1026)
#define LVO_GFX_GETEXTSPRITEA      (-1032)
#define LVO_GFX_CHANGEEXTSPRITEA   (-1038)

static uint32_t g_gfx_base = 0;

static uint32_t gfx_base_u32(void) {
    if (!g_gfx_base) {
        static const uint8_t nm[] = { 16, 'g','r','a','p','h','i','c','s','.','l','i','b','r','a','r','y' };
        g_gfx_base = bp7_amiga_open_lib(nm, 39U);
    }
    return g_gfx_base;
}

void *bp7_gfx_open_base(void) {
    return (void *)(uintptr_t)gfx_base_u32();
}

void bp7_gfx_close_base(void) {
    if (g_gfx_base) {
        bp7_amiga_close_lib(g_gfx_base);
        g_gfx_base = 0;
    }
}

/* ==================== Amiga graphics.library LVO Wrappers ==================== */
void bp7_gfx_set_apen(uint32_t rp, uint32_t pen) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !rp) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = rp; r[0] = pen;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_SETAPEN, r);
}

void bp7_gfx_set_bpen(uint32_t rp, uint32_t pen) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !rp) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = rp; r[0] = pen;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_SETBPEN, r);
}

void bp7_gfx_set_drmd(uint32_t rp, uint32_t mode) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !rp) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = rp; r[0] = mode;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_SETDRMD, r);
}

void bp7_gfx_move(uint32_t rp, int32_t x, int32_t y) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !rp) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = rp; r[0] = (uint32_t)x; r[1] = (uint32_t)y;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_MOVE, r);
}

void bp7_gfx_draw(uint32_t rp, int32_t x, int32_t y) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !rp) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = rp; r[0] = (uint32_t)x; r[1] = (uint32_t)y;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_DRAW, r);
}

void bp7_gfx_rect_fill(uint32_t rp, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !rp) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = rp; r[0] = (uint32_t)x0; r[1] = (uint32_t)y0; r[2] = (uint32_t)x1; r[3] = (uint32_t)y1;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_RECTFILL, r);
}

int32_t bp7_gfx_write_pixel(uint32_t rp, int32_t x, int32_t y) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !rp) return -1;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = rp; r[0] = (uint32_t)x; r[1] = (uint32_t)y;
    return (int32_t)bp7sdk_call_lvo(gb, LVO_GFX_WRITEPIXEL, r);
}

int32_t bp7_gfx_read_pixel(uint32_t rp, int32_t x, int32_t y) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !rp) return -1;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = rp; r[0] = (uint32_t)x; r[1] = (uint32_t)y;
    return (int32_t)bp7sdk_call_lvo(gb, LVO_GFX_READPIXEL, r);
}

void bp7_gfx_text(uint32_t rp, const uint8_t *sstr) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !rp || !sstr) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = rp;
    r[8] = (uint32_t)(uintptr_t)(sstr + 1);
    r[0] = (uint32_t)sstr[0];
    (void)bp7sdk_call_lvo(gb, LVO_GFX_TEXT, r);
}

/* ==================== Blitter LVO Wrappers ==================== */
void bp7_blt_own(void) {
    uint32_t gb = gfx_base_u32();
    if (!gb) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    (void)bp7sdk_call_lvo(gb, LVO_GFX_OWNBLITTER, r);
}

void bp7_blt_disown(void) {
    uint32_t gb = gfx_base_u32();
    if (!gb) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    (void)bp7sdk_call_lvo(gb, LVO_GFX_DISOWNBLITTER, r);
}

void bp7_blt_wait(void) {
    uint32_t gb = gfx_base_u32();
    if (!gb) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    (void)bp7sdk_call_lvo(gb, LVO_GFX_WAITBLIT, r);
}

int32_t bp7_blt_bitmap(uint32_t src_bm, int32_t xs, int32_t ys, uint32_t dst_bm,
                       int32_t xd, int32_t yd, int32_t w, int32_t h, uint32_t minterm) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !src_bm || !dst_bm) return 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = src_bm; r[0] = (uint32_t)xs; r[1] = (uint32_t)ys;
    r[9] = dst_bm; r[2] = (uint32_t)xd; r[3] = (uint32_t)yd;
    r[4] = (uint32_t)w; r[5] = (uint32_t)h; r[6] = minterm; r[7] = 0xFFU;
    return (int32_t)bp7sdk_call_lvo(gb, LVO_GFX_BLTBITMAP, r);
}

void bp7_blt_bitmap_rp(uint32_t src_bm, int32_t xs, int32_t ys, uint32_t dst_rp,
                       int32_t xd, int32_t yd, int32_t w, int32_t h, uint32_t minterm) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !src_bm || !dst_rp) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = src_bm; r[0] = (uint32_t)xs; r[1] = (uint32_t)ys;
    r[9] = dst_rp; r[2] = (uint32_t)xd; r[3] = (uint32_t)yd;
    r[4] = (uint32_t)w; r[5] = (uint32_t)h; r[6] = minterm;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_BLTBITMAPRP, r);
}

void bp7_blt_clip(uint32_t src_rp, int32_t xs, int32_t ys, uint32_t dst_rp,
                  int32_t xd, int32_t yd, int32_t w, int32_t h, uint32_t minterm) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !src_rp || !dst_rp) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = src_rp; r[0] = (uint32_t)xs; r[1] = (uint32_t)ys;
    r[9] = dst_rp; r[2] = (uint32_t)xd; r[3] = (uint32_t)yd;
    r[4] = (uint32_t)w; r[5] = (uint32_t)h; r[6] = minterm;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_CLIPBLIT, r);
}

/* ==================== Sprite & GEL LVO Wrappers ==================== */
int32_t bp7_spr_get(uint32_t spr_ptr, int32_t num) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !spr_ptr) return -1;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = spr_ptr; r[0] = (uint32_t)num;
    return (int32_t)bp7sdk_call_lvo(gb, LVO_GFX_GETSPRITE, r);
}

void bp7_spr_free(int32_t num) {
    uint32_t gb = gfx_base_u32();
    if (!gb) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[0] = (uint32_t)num;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_FREESPRITE, r);
}

void bp7_spr_change(uint32_t vp, uint32_t spr_ptr, uint32_t newdata) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !spr_ptr) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = vp; r[9] = spr_ptr; r[10] = newdata;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_CHANGESPRITE, r);
}

void bp7_spr_move(uint32_t vp, uint32_t spr_ptr, int32_t x, int32_t y) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !spr_ptr) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = vp; r[9] = spr_ptr; r[0] = (uint32_t)x; r[1] = (uint32_t)y;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_MOVESPRITE, r);
}

void *bp7_spr_alloc_data(uint32_t bm, uint32_t tags) {
    uint32_t gb = gfx_base_u32();
    if (!gb) return NULL;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[10] = bm; r[9] = tags;
    return (void *)(uintptr_t)bp7sdk_call_lvo(gb, LVO_GFX_ALLOCSPRITEDATAA, r);
}

void bp7_spr_free_data(uint32_t ext_spr) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !ext_spr) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[10] = ext_spr;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_FREESPRITEDATA, r);
}

int32_t bp7_spr_get_ext(uint32_t ext_spr, uint32_t tags) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !ext_spr) return -1;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[10] = ext_spr; r[9] = tags;
    return (int32_t)bp7sdk_call_lvo(gb, LVO_GFX_GETEXTSPRITEA, r);
}

void bp7_spr_change_ext(uint32_t vp, uint32_t old_spr, uint32_t new_spr, uint32_t tags) {
    uint32_t gb = gfx_base_u32();
    if (!gb) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = vp; r[9] = old_spr; r[10] = new_spr; r[11] = tags;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_CHANGEEXTSPRITEA, r);
}

void bp7_gel_init(uint32_t head, uint32_t tail, uint32_t ginfo) {
    uint32_t gb = gfx_base_u32();
    if (!gb) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = head; r[9] = tail; r[10] = ginfo;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_INITGELS, r);
}

void bp7_gel_add_vsprite(uint32_t vs, uint32_t rp) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !vs) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = vs; r[9] = rp;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_ADDVSPRITE, r);
}

void bp7_gel_rem_vsprite(uint32_t vs) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !vs) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = vs;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_REMVSPRITE, r);
}

void bp7_gel_add_bob(uint32_t bob, uint32_t rp) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !bob) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = bob; r[9] = rp;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_ADDBOB, r);
}

void bp7_gel_rem_ibob(uint32_t bob, uint32_t rp, uint32_t vp) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !bob) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = bob; r[9] = rp; r[10] = vp;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_REMIBOB, r);
}

void bp7_gel_sort(uint32_t rp) {
    uint32_t gb = gfx_base_u32();
    if (!gb) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = rp;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_SORTGLIST, r);
}

void bp7_gel_draw(uint32_t rp, uint32_t vp) {
    uint32_t gb = gfx_base_u32();
    if (!gb) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = rp; r[8] = vp;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_DRAWGLIST, r);
}

void bp7_gel_do_collision(uint32_t rp) {
    uint32_t gb = gfx_base_u32();
    if (!gb) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = rp;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_DOCOLLISION, r);
}

void bp7_gel_set_collision(uint32_t num, uint32_t routine, uint32_t ginfo) {
    uint32_t gb = gfx_base_u32();
    if (!gb) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[0] = num; r[8] = routine; r[9] = ginfo;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_SETCOLLISION, r);
}

void bp7_blt_mask_rp(uint32_t src_bm, int32_t xs, int32_t ys, uint32_t dst_rp,
                     int32_t xd, int32_t yd, int32_t w, int32_t h, uint32_t mt, uint32_t mask) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !src_bm || !dst_rp) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = src_bm; r[0] = (uint32_t)xs; r[1] = (uint32_t)ys;
    r[9] = dst_rp; r[2] = (uint32_t)xd; r[3] = (uint32_t)yd;
    r[4] = (uint32_t)w; r[5] = (uint32_t)h; r[6] = mt; r[10] = mask;
    (void)bp7sdk_call_lvo(gb, -636, r);
}

void bp7_blt_template(uint32_t src, int32_t sx, int32_t smod, uint32_t dst_rp,
                      int32_t dx, int32_t dy, int32_t w, int32_t h) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !src || !dst_rp) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = src; r[0] = (uint32_t)sx; r[1] = (uint32_t)smod;
    r[9] = dst_rp; r[2] = (uint32_t)dx; r[3] = (uint32_t)dy;
    r[4] = (uint32_t)w; r[5] = (uint32_t)h;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_BLTTEMPLATE, r);
}

void bp7_blt_pattern(uint32_t dst_rp, uint32_t mask, int32_t x0, int32_t y0,
                     int32_t x1, int32_t y1, uint32_t mask_bpr) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !dst_rp) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = dst_rp; r[8] = mask; r[0] = (uint32_t)x0; r[1] = (uint32_t)y0;
    r[2] = (uint32_t)x1; r[3] = (uint32_t)y1; r[4] = mask_bpr;
    (void)bp7sdk_call_lvo(gb, -312, r);
}

void bp7_blt_clear(uint32_t mem_ptr, uint32_t byte_cnt, uint32_t flags) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !mem_ptr) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = mem_ptr; r[0] = byte_cnt; r[1] = flags;
    (void)bp7sdk_call_lvo(gb, -300, r);
}

void bp7_blt_qblit(uint32_t node_ptr) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !node_ptr) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = node_ptr;
    (void)bp7sdk_call_lvo(gb, -276, r);
}

void bp7_blt_qbsblit(uint32_t node_ptr) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !node_ptr) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[9] = node_ptr;
    (void)bp7sdk_call_lvo(gb, -294, r);
}

void bp7_gel_init_masks(uint32_t vs) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !vs) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = vs;
    (void)bp7sdk_call_lvo(gb, -126, r);
}

void bp7_gel_init_gmasks(uint32_t anob) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !anob) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = anob;
    (void)bp7sdk_call_lvo(gb, -174, r);
}

uint8_t bp7_gel_get_gbuffers(uint32_t anob, uint32_t rp, uint8_t dbuf) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !anob) return 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = anob; r[9] = rp; r[0] = dbuf ? 1U : 0U;
    return bp7sdk_call_lvo(gb, -168, r) ? 1U : 0U;
}

void bp7_gel_free_gbuffers(uint32_t anob, uint32_t rp, uint8_t dbuf) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !anob) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = anob; r[9] = rp; r[0] = dbuf ? 1U : 0U;
    (void)bp7sdk_call_lvo(gb, -600, r);
}

void bp7_gel_add_animob(uint32_t anob, uint32_t ankey, uint32_t rp) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !anob || !ankey) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = anob; r[9] = ankey; r[10] = rp;
    (void)bp7sdk_call_lvo(gb, -156, r);
}

void bp7_gel_animate(uint32_t ankey, uint32_t rp) {
    uint32_t gb = gfx_base_u32();
    if (!gb || !ankey) return;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    r[8] = ankey; r[9] = rp;
    (void)bp7sdk_call_lvo(gb, LVO_GFX_ANIMATE, r);
}

void bp7_gel_rem_bob(uint32_t bob_ptr) {
    if (!bob_ptr) return;
    uint16_t *fl = (uint16_t *)(uintptr_t)bob_ptr;
    *fl |= 0x0400U; /* BOBSAWAY */
}

uint8_t bp7_gfx_gpu_info(uint32_t info_ptr) {
    if (!info_ptr) return 0;
#ifdef __AMIGAOS68K_POSIX__
    return (amiga_gpu_ctl(0, (void *)(uintptr_t)info_ptr, 0) == 0) ? 1U : 0U;
#else
    volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)0xFF002000UL;
    uint32_t vp = fb[0x78U >> 2];
    uint8_t *dst = (uint8_t *)(uintptr_t)info_ptr;
    dst[0] = (uint8_t)((vp >> 24) & 0xFFU);
    dst[1] = (uint8_t)((vp >> 16) & 0xFFU);
    dst[2] = (uint8_t)((vp >> 8)  & 0xFFU);
    dst[3] = (uint8_t)(vp & 0xFFU);
    uint32_t caps = fb[0x74U >> 2];
    uint32_t vram = fb[0x7CU >> 2];
    *(uint32_t *)(dst + 4) = caps;
    *(uint32_t *)(dst + 8) = vram;
    fb[0x28U >> 2] = info_ptr + 12U;
    fb[0x0CU >> 2] = 11U;
    dst[75] = 0;
    return 1U;
#endif
}

/* ==================== High-Speed RTG ARGB Software Blitter & Canvas ==================== */
static uint32_t rtg_mt_px(uint32_t sp, uint32_t dp, uint32_t mt_hi) {
    switch (mt_hi) {
        case 0x00U: return 0xFF000000U;
        case 0x30U: return 0xFF000000U | ((~sp) & 0x00FFFFFFU);
        case 0x50U: return 0xFF000000U | ((~dp) & 0x00FFFFFFU);
        case 0x60U: return 0xFF000000U | ((sp ^ dp) & 0x00FFFFFFU);
        case 0x80U: return 0xFF000000U | ((sp & dp) & 0x00FFFFFFU);
        case 0xC0U: return sp;
        case 0xE0U: return ((sp >> 24) == 0) ? dp : (0xFF000000U | ((sp | dp) & 0x00FFFFFFU));
        case 0xF0U: return 0xFFFFFFFFU;
        default:    return sp;
    }
}

void bp7_rtg_clear(uint32_t dst_ptr, int32_t w, int32_t h, uint32_t argb) {
    if (!dst_ptr || w <= 0 || h <= 0) return;
    uint32_t *d = (uint32_t *)(uintptr_t)dst_ptr;
    uint32_t n = (uint32_t)w * (uint32_t)h;
    for (uint32_t i = 0; i < n; i++) d[i] = argb;
}

void bp7_rtg_fill_rect(uint32_t dst_ptr, int32_t dw, int32_t dh,
                       int32_t x, int32_t y, int32_t rw, int32_t rh, uint32_t argb) {
    if (!dst_ptr || dw <= 0 || dh <= 0 || rw <= 0 || rh <= 0) return;
    int32_t x0 = x < 0 ? 0 : x;
    int32_t y0 = y < 0 ? 0 : y;
    int32_t x1 = (x + rw > dw) ? dw : (x + rw);
    int32_t y1 = (y + rh > dh) ? dh : (y + rh);
    uint32_t *d = (uint32_t *)(uintptr_t)dst_ptr;
    uint32_t a = (argb >> 24) & 0xFFU;
    for (int32_t py = y0; py < y1; py++) {
        uint32_t *row = d + (uint32_t)py * (uint32_t)dw;
        if (a == 255U || a == 0U) {
            uint32_t c = (a == 0U) ? 0xFF000000U | argb : argb;
            for (int32_t px = x0; px < x1; px++) row[px] = c;
        } else {
            for (int32_t px = x0; px < x1; px++) row[px] = bp7sdk_lerp_argb(row[px], argb, a);
        }
    }
}

void bp7_rtg_blit_mt(uint32_t src_ptr, int32_t sw, int32_t sh, int32_t sx, int32_t sy,
                     uint32_t dst_ptr, int32_t dw, int32_t dh, int32_t dx, int32_t dy,
                     int32_t bw, int32_t bh, uint32_t minterm) {
    if (!src_ptr || !dst_ptr || bw <= 0 || bh <= 0) return;
    const uint32_t *s = (const uint32_t *)(uintptr_t)src_ptr;
    uint32_t *d = (uint32_t *)(uintptr_t)dst_ptr;
    uint32_t mt_hi = minterm & 0xF0U;
    int32_t rs = 0, re = bh, rst = 1, cs = 0, ce = bw, cst = 1;
    if (src_ptr == dst_ptr) {
        if (dy > sy) { rs = bh - 1; re = -1; rst = -1; }
        else if (dy == sy && dx > sx) { cs = bw - 1; ce = -1; cst = -1; }
    }
    for (int32_t r = rs; r != re; r += rst) {
        int32_t yy0 = sy + r, yy1 = dy + r;
        if (yy0 < 0 || yy0 >= sh || yy1 < 0 || yy1 >= dh) continue;
        for (int32_t c = cs; c != ce; c += cst) {
            int32_t xx0 = sx + c, xx1 = dx + c;
            if (xx0 < 0 || xx0 >= sw || xx1 < 0 || xx1 >= dw) continue;
            uint32_t *dp = &d[(uint32_t)yy1 * (uint32_t)dw + (uint32_t)xx1];
            *dp = rtg_mt_px(s[(uint32_t)yy0 * (uint32_t)sw + (uint32_t)xx0], *dp, mt_hi);
        }
    }
}

void bp7_rtg_blit_alpha(uint32_t src_ptr, int32_t sw, int32_t sh,
                        uint32_t dst_ptr, int32_t dw, int32_t dh,
                        int32_t dx, int32_t dy, uint32_t global_alpha) {
    if (!src_ptr || !dst_ptr || sw <= 0 || sh <= 0) return;
    const uint32_t *s = (const uint32_t *)(uintptr_t)src_ptr;
    uint32_t *d = (uint32_t *)(uintptr_t)dst_ptr;
    if (global_alpha > 255U) global_alpha = 255U;
    for (int32_t y = 0; y < sh; y++) {
        int32_t yy = dy + y;
        if (yy < 0 || yy >= dh) continue;
        for (int32_t x = 0; x < sw; x++) {
            int32_t xx = dx + x;
            if (xx < 0 || xx >= dw) continue;
            uint32_t sp = s[(uint32_t)y * (uint32_t)sw + (uint32_t)x];
            uint32_t sa = ((sp >> 24) & 0xFFU) * global_alpha / 255U;
            if (sa == 0U) continue;
            uint32_t *dp = &d[(uint32_t)yy * (uint32_t)dw + (uint32_t)xx];
            *dp = (sa == 255U) ? (0xFF000000U | sp) : bp7sdk_lerp_argb(*dp, sp, sa);
        }
    }
}

void bp7_rtg_blit_colorkey(uint32_t src_ptr, int32_t sw, int32_t sh,
                           uint32_t dst_ptr, int32_t dw, int32_t dh,
                           int32_t dx, int32_t dy, uint32_t key_rgb) {
    if (!src_ptr || !dst_ptr || sw <= 0 || sh <= 0) return;
    const uint32_t *s = (const uint32_t *)(uintptr_t)src_ptr;
    uint32_t *d = (uint32_t *)(uintptr_t)dst_ptr;
    uint32_t k = key_rgb & 0x00FFFFFFU;
    for (int32_t y = 0; y < sh; y++) {
        int32_t yy = dy + y;
        if (yy < 0 || yy >= dh) continue;
        for (int32_t x = 0; x < sw; x++) {
            int32_t xx = dx + x;
            if (xx < 0 || xx >= dw) continue;
            uint32_t sp = s[(uint32_t)y * (uint32_t)sw + (uint32_t)x];
            if ((sp & 0x00FFFFFFU) == k) continue;
            d[(uint32_t)yy * (uint32_t)dw + (uint32_t)xx] = 0xFF000000U | sp;
        }
    }
}

void bp7_rtg_blit_scale(uint32_t src_ptr, int32_t sw, int32_t sh,
                        uint32_t dst_ptr, int32_t dw, int32_t dh,
                        int32_t dx, int32_t dy, int32_t tw, int32_t th) {
    if (!src_ptr || !dst_ptr || sw <= 0 || sh <= 0 || tw <= 0 || th <= 0) return;
    const uint32_t *s = (const uint32_t *)(uintptr_t)src_ptr;
    uint32_t *d = (uint32_t *)(uintptr_t)dst_ptr;
    uint32_t xstep = ((uint32_t)sw << 16) / (uint32_t)tw;
    uint32_t ystep = ((uint32_t)sh << 16) / (uint32_t)th;
    uint32_t fy = 0;
    for (int32_t y = 0; y < th; y++, fy += ystep) {
        int32_t yy = dy + y;
        if (yy < 0 || yy >= dh) continue;
        int32_t sy = (int32_t)(fy >> 16);
        if (sy >= sh) sy = sh - 1;
        uint32_t fx = 0;
        for (int32_t x = 0; x < tw; x++, fx += xstep) {
            int32_t xx = dx + x;
            if (xx < 0 || xx >= dw) continue;
            int32_t sx = (int32_t)(fx >> 16);
            if (sx >= sw) sx = sw - 1;
            uint32_t sp = s[(uint32_t)sy * (uint32_t)sw + (uint32_t)sx];
            if ((sp >> 24) == 0U) continue;
            d[(uint32_t)yy * (uint32_t)dw + (uint32_t)xx] = 0xFF000000U | sp;
        }
    }
}

void bp7_rtg_draw_line(uint32_t dst_ptr, int32_t dw, int32_t dh,
                       int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t argb) {
    if (!dst_ptr || dw <= 0 || dh <= 0) return;
    uint32_t *d = (uint32_t *)(uintptr_t)dst_ptr;
    int32_t dx = (int32_t)bp7sdk_abs_i32(x1 - x0);
    int32_t dy = -(int32_t)bp7sdk_abs_i32(y1 - y0);
    int32_t sx = (x0 < x1) ? 1 : -1;
    int32_t sy = (y0 < y1) ? 1 : -1;
    int32_t err = dx + dy;
    for (;;) {
        if (x0 >= 0 && x0 < dw && y0 >= 0 && y0 < dh) {
            d[(uint32_t)y0 * (uint32_t)dw + (uint32_t)x0] = argb;
        }
        if (x0 == x1 && y0 == y1) break;
        int32_t e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Minimal 5x7 ASCII bitmap font for crisp RTG canvas labels */
static uint8_t glyph5x7_row(uint8_t ch, int r) {
    static const uint8_t digits[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
        {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}
    };
    static const uint8_t alpha[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C},
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x07,0x02,0x02,0x02,0x12,0x12,0x0C},
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
        {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}
    };
    if (ch >= '0' && ch <= '9') return digits[ch - '0'][r];
    if (ch >= 'a' && ch <= 'z') ch = (uint8_t)(ch - 32);
    if (ch >= 'A' && ch <= 'Z') return alpha[ch - 'A'][r];
    switch (ch) {
        case ':': return (r == 2 || r == 4) ? 0x04 : 0x00;
        case '.': return (r == 6) ? 0x04 : 0x00;
        case ',': return (r == 5) ? 0x04 : (r == 6 ? 0x08 : 0x00);
        case '-': return (r == 3) ? 0x1F : 0x00;
        case '+': return (r == 3) ? 0x1F : ((r >= 1 && r <= 5) ? 0x04 : 0x00);
        case '=': return (r == 2 || r == 4) ? 0x1F : 0x00;
        case '/': { static const uint8_t sl[7] = {0x01,0x02,0x02,0x04,0x08,0x08,0x10}; return sl[r]; }
        case '$': { static const uint8_t dl[7] = {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}; return dl[r]; }
        case '(': { static const uint8_t lp[7] = {0x02,0x04,0x08,0x08,0x08,0x04,0x02}; return lp[r]; }
        case ')': { static const uint8_t rp[7] = {0x08,0x04,0x02,0x02,0x02,0x04,0x08}; return rp[r]; }
        case '!': { static const uint8_t ex[7] = {0x04,0x04,0x04,0x04,0x04,0x00,0x04}; return ex[r]; }
        case '_': return (r == 6) ? 0x1F : 0x00;
        case '[': return (r == 0 || r == 6) ? 0x0E : 0x08;
        case ']': return (r == 0 || r == 6) ? 0x0E : 0x02;
        case '#': return (r == 2 || r == 4) ? 0x1F : 0x0A;
        case '%': { static const uint8_t pc[7] = {0x19,0x19,0x02,0x04,0x08,0x13,0x13}; return pc[r]; }
        case '&': { static const uint8_t am[7] = {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}; return am[r]; }
        case '~': { static const uint8_t tl[7] = {0x00,0x00,0x08,0x15,0x02,0x00,0x00}; return tl[r]; }
        default: return 0x00;
    }
}

void bp7_rtg_draw_text(uint32_t dst_ptr, int32_t dw, int32_t dh,
                       int32_t x, int32_t y, const uint8_t *sstr, uint32_t argb, int32_t scale) {
    if (!dst_ptr || !sstr || dw <= 0 || dh <= 0) return;
    if (scale < 1) scale = 1;
    uint32_t *d = (uint32_t *)(uintptr_t)dst_ptr;
    uint32_t len = (uint32_t)sstr[0];
    int32_t cx = x;
    for (uint32_t i = 0; i < len; i++) {
        uint8_t ch = sstr[1 + i];
        for (int r = 0; r < 7; r++) {
            uint8_t bits = glyph5x7_row(ch, r);
            for (int c = 0; c < 5; c++) {
                if (!(bits & (uint8_t)(0x10U >> c))) continue;
                for (int sy = 0; sy < scale; sy++) {
                    int32_t py = y + r * scale + sy;
                    if (py < 0 || py >= dh) continue;
                    for (int sx = 0; sx < scale; sx++) {
                        int32_t px = cx + c * scale + sx;
                        if (px < 0 || px >= dw) continue;
                        d[(uint32_t)py * (uint32_t)dw + (uint32_t)px] = argb;
                    }
                }
            }
        }
        cx += 6 * scale;
    }
}

/* ==================== Portable RTG Sprite / BOB Pool (32 slots) ==================== */
#define BP7_MAX_RTG_SPRITES 32

typedef struct bp7_rtg_spr {
    uint8_t   used;
    uint8_t   active;
    uint16_t  flags;
    int32_t   x, y;
    int32_t   w, h;
    uint32_t  colorkey;
    uint32_t  pixels; /* owned ARGB buffer ptr if owned */
    uint8_t   owns_px;
    uint8_t   hit_mask;
    uint8_t   me_mask;
    uint8_t   pad;
    int32_t   z_order;
} bp7_rtg_spr_t;

static bp7_rtg_spr_t g_rtg_spr[BP7_MAX_RTG_SPRITES];

int32_t bp7_rtg_spr_alloc(int32_t w, int32_t h, uint32_t pixels_ptr) {
    if (w <= 0 || h <= 0) return -1;
    for (int32_t i = 0; i < BP7_MAX_RTG_SPRITES; i++) {
        if (!g_rtg_spr[i].used) {
            bp7_fillchar(&g_rtg_spr[i], (uint32_t)sizeof(g_rtg_spr[i]), 0);
            g_rtg_spr[i].used = 1;
            g_rtg_spr[i].active = 1;
            g_rtg_spr[i].w = w;
            g_rtg_spr[i].h = h;
            g_rtg_spr[i].hit_mask = 1;
            g_rtg_spr[i].me_mask = 1;
            g_rtg_spr[i].z_order = i;
            if (pixels_ptr) {
                g_rtg_spr[i].pixels = pixels_ptr;
                g_rtg_spr[i].owns_px = 0;
            } else {
                uint32_t bytes = (uint32_t)w * (uint32_t)h * 4U;
                g_rtg_spr[i].pixels = bp7_alloc_zero(bytes);
                g_rtg_spr[i].owns_px = 1;
            }
            return i;
        }
    }
    return -1;
}

void bp7_rtg_spr_free(int32_t id) {
    if (id < 0 || id >= BP7_MAX_RTG_SPRITES || !g_rtg_spr[id].used) return;
    if (g_rtg_spr[id].owns_px && g_rtg_spr[id].pixels) {
        bp7_free(g_rtg_spr[id].pixels);
    }
    g_rtg_spr[id].used = 0;
    g_rtg_spr[id].active = 0;
    g_rtg_spr[id].pixels = 0;
}

void *bp7_rtg_spr_pixels(int32_t id) {
    if (id < 0 || id >= BP7_MAX_RTG_SPRITES || !g_rtg_spr[id].used) return NULL;
    return (void *)(uintptr_t)g_rtg_spr[id].pixels;
}

void bp7_rtg_spr_move(int32_t id, int32_t x, int32_t y) {
    if (id < 0 || id >= BP7_MAX_RTG_SPRITES || !g_rtg_spr[id].used) return;
    g_rtg_spr[id].x = x;
    g_rtg_spr[id].y = y;
}

void bp7_rtg_spr_set_masks(int32_t id, uint32_t hit_mask, uint32_t me_mask, int32_t z_order) {
    if (id < 0 || id >= BP7_MAX_RTG_SPRITES || !g_rtg_spr[id].used) return;
    g_rtg_spr[id].hit_mask = (uint8_t)hit_mask;
    g_rtg_spr[id].me_mask = (uint8_t)me_mask;
    g_rtg_spr[id].z_order = z_order;
}

void bp7_rtg_spr_set_active(int32_t id, uint8_t active) {
    if (id < 0 || id >= BP7_MAX_RTG_SPRITES || !g_rtg_spr[id].used) return;
    g_rtg_spr[id].active = active ? 1U : 0U;
}

void bp7_rtg_spr_decode_classic(int32_t id, uint32_t words_ptr, uint32_t height,
                                uint32_t c1, uint32_t c2, uint32_t c3) {
    if (id < 0 || id >= BP7_MAX_RTG_SPRITES || !g_rtg_spr[id].used || !words_ptr) return;
    bp7_rtg_spr_t *s = &g_rtg_spr[id];
    if (!s->pixels) return;
    const uint16_t *w = (const uint16_t *)(uintptr_t)words_ptr;
    uint32_t pal[4] = { 0x00000000U, c1 | 0xFF000000U, c2 | 0xFF000000U, c3 | 0xFF000000U };
    uint32_t *dst = (uint32_t *)(uintptr_t)s->pixels;
    uint32_t max_h = (height < (uint32_t)s->h) ? height : (uint32_t)s->h;
    for (uint32_t r = 0; r < max_h; r++) {
        uint16_t p0 = w[2U + r * 2U];
        uint16_t p1 = w[3U + r * 2U];
        for (uint32_t c = 0; c < 16U && c < (uint32_t)s->w; c++) {
            uint16_t bit = (uint16_t)(0x8000U >> c);
            uint32_t ci = ((p0 & bit) ? 1U : 0U) | ((p1 & bit) ? 2U : 0U);
            dst[r * (uint32_t)s->w + c] = pal[ci];
        }
    }
}

void bp7_rtg_spr_draw_all(uint32_t dst_ptr, int32_t dw, int32_t dh) {
    if (!dst_ptr || dw <= 0 || dh <= 0) return;
    int32_t order[BP7_MAX_RTG_SPRITES];
    int32_t n = 0;
    for (int32_t i = 0; i < BP7_MAX_RTG_SPRITES; i++) {
        if (g_rtg_spr[i].used && g_rtg_spr[i].active && g_rtg_spr[i].pixels) {
            order[n++] = i;
        }
    }
    /* Sort by z_order then y */
    for (int32_t i = 1; i < n; i++) {
        int32_t k = order[i], j = i - 1;
        while (j >= 0 && (g_rtg_spr[order[j]].z_order > g_rtg_spr[k].z_order ||
                          (g_rtg_spr[order[j]].z_order == g_rtg_spr[k].z_order &&
                           g_rtg_spr[order[j]].y > g_rtg_spr[k].y))) {
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = k;
    }
    for (int32_t i = 0; i < n; i++) {
        bp7_rtg_spr_t *s = &g_rtg_spr[order[i]];
        bp7_rtg_blit_alpha(s->pixels, s->w, s->h, dst_ptr, dw, dh, s->x, s->y, 255U);
    }
}

int32_t bp7_rtg_spr_collide(int32_t a_id, int32_t b_id) {
    if (a_id < 0 || a_id >= BP7_MAX_RTG_SPRITES || b_id < 0 || b_id >= BP7_MAX_RTG_SPRITES) return 0;
    bp7_rtg_spr_t *a = &g_rtg_spr[a_id];
    bp7_rtg_spr_t *b = &g_rtg_spr[b_id];
    if (!a->used || !b->used || !a->active || !b->active) return 0;
    if ((a->hit_mask & b->me_mask) == 0 && (b->hit_mask & a->me_mask) == 0) return 0;
    return (a->x < b->x + b->w && a->x + a->w > b->x &&
            a->y < b->y + b->h && a->y + a->h > b->y) ? 1 : 0;
}
