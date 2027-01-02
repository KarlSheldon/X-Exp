#ifndef K68_GFX_SCREEN_SPRITE_ENGINE_H
#define K68_GFX_SCREEN_SPRITE_ENGINE_H

#include "exec/types.h"
#include "graphics/gfx.h"
#include "graphics/view.h"
#include "intuition/intuition.h"

/* Clean-room Multi-Screen Mixed-Mode Z-Order Compositor, Enhanced Sprite Engine
 * (SimpleSprite + ExtSprite, ViewPort binding, AGA 16/32/64-px, attached pairs,
 * pixel-accurate collision), View/ViewPort/DBufInfo, and SYS_AMIGA_LVO op 40
 * scene controller. Pure C11, host-testable, placed in .text to preserve .extrom. */

/* Screen list & mixed-mode Z-order compositor */
void gfx_set_screen_list_head(struct Screen **head_ptr);
BOOL gfx_is_multi_screen_active(struct Screen *front_screen);
void gfx_screen_classify_mode(struct Screen *s, ULONG display_id, UWORD w, UWORD h, UWORD depth);
struct BitMap *gfx_screen_alloc_backing(UWORD w, UWORD h, UWORD depth, ULONG mode_flags);
void gfx_screen_free_backing(struct BitMap *bm);
void gfx_composite_screens_zorder(struct BitMap *dst_bm, struct Screen *front_screen);
BOOL gfx_composite_active_multiscreen(struct BitMap *dst_bm);

/* View / ViewPort / DBufInfo */
ULONG MakeVPort(APTR view, struct ViewPort *vp);
ULONG MrgCop(APTR view);
void  LoadView(APTR view);
void  ScrollVPort(struct ViewPort *vp);
ULONG VideoControl(struct ColorMap *cm, struct TagItem *tags);
void  ChangeVPBitMap(struct ViewPort *vp, struct BitMap *bm, APTR dbi);
APTR  AllocDBufInfo(struct ViewPort *vp);
void  FreeDBufInfo(APTR dbi);
struct View *gfx_get_active_view(void);

/* Enhanced Hardware Sprites (SimpleSprite + ExtSprite) */
WORD GetSprite(APTR sprite, WORD num);
void FreeSprite(WORD num);
void ChangeSprite(struct ViewPort *vp, APTR sprite, APTR newdata);
void MoveSprite(struct ViewPort *vp, APTR sprite, WORD x, WORD y);
APTR AllocSpriteDataA(const struct BitMap *bm, const struct TagItem *tags);
void FreeSpriteData(APTR extSprite);
LONG GetExtSpriteA(APTR sprite, const struct TagItem *tags);
ULONG ChangeExtSpriteA(struct ViewPort *vp, APTR oldsprite, APTR newsprite, const struct TagItem *tags);

BOOL gfx_has_active_sprites(void);
BOOL gfx_get_sprite_dirty_bounds(LONG *x0, LONG *y0, LONG *x1, LONG *y1);
void gfx_composite_sprites_before_present(struct BitMap *scr_bm);
void gfx_restore_sprites_after_present(struct BitMap *scr_bm);
void gfx_composite_viewport_sprites(struct BitMap *dst_bm, const struct ViewPort *vp,
                                    LONG dst_x, LONG dst_y, LONG vis_w, LONG vis_h,
                                    LONG sx_num, LONG sx_den, LONG sy_num, LONG sy_den);

ULONG gfx_sprite_get_collisions(void);
ULONG gfx_sprite_peek_collisions(void);
void  gfx_sprite_set_zpriority(WORD num, WORD zpri);
void  gfx_sprite_set_viewport(WORD num, struct ViewPort *vp);
void  gfx_sprite_reset_all(void);

/* Syscall-level scene controller (SYS_AMIGA_LVO op 40) */
LONG  gfx_scene_ctl(LONG subop, IPTR a1, IPTR a2, IPTR a3);
LONG  gfx_sprite_scene_op(LONG subop, IPTR a1, IPTR a2, IPTR a3);
ULONG gfx_scene_spr_buf_bytes(LONG slot, UWORD fmt);
ULONG gfx_scene_bob_buf_bytes(LONG handle);

/* GELs collision query hook (implemented in gels_bobs_engine.c) */
ULONG gels_get_last_collision_mask(void);

#endif /* K68_GFX_SCREEN_SPRITE_ENGINE_H */
