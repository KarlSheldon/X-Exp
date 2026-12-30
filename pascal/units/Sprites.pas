unit Sprites;
interface
uses Exec, Graphics;

{$I sprites.inc}

{ Classic Amiga Sprite & ExtSprite LVO calls (slots 0..7 + ext 8..31) }
function  GetSprite(SimpleSpr: Pointer; Num: LongInt): LongInt; external name 'bp7_spr_get';
procedure FreeSprite(Num: LongInt); external name 'bp7_spr_free';
procedure ChangeSprite(VP, SimpleSpr, NewData: Pointer); external name 'bp7_spr_change';
procedure MoveSprite(VP, SimpleSpr: Pointer; X, Y: LongInt); external name 'bp7_spr_move';
function  AllocSpriteDataA(BitMap, Tags: Pointer): Pointer; external name 'bp7_spr_alloc_data';
procedure FreeSpriteData(ExtSpr: Pointer); external name 'bp7_spr_free_data';
function  GetExtSpriteA(ExtSpr, Tags: Pointer): LongInt; external name 'bp7_spr_get_ext';
procedure ChangeExtSpriteA(VP, OldSpr, NewSpr, Tags: Pointer); external name 'bp7_spr_change_ext';

{ Classic Amiga GELs (VSprite / Bob / Collision) LVO calls }
procedure InitGels(Head, Tail, GelsInfo: Pointer); external name 'bp7_gel_init';
procedure AddVSprite(VS, RP: Pointer); external name 'bp7_gel_add_vsprite';
procedure RemVSprite(VS: Pointer); external name 'bp7_gel_rem_vsprite';
procedure AddBob(Bob, RP: Pointer); external name 'bp7_gel_add_bob';
procedure RemIBob(Bob, RP, VP: Pointer); external name 'bp7_gel_rem_ibob';
procedure SortGList(RP: Pointer); external name 'bp7_gel_sort';
procedure DrawGList(RP, VP: Pointer); external name 'bp7_gel_draw';
procedure DoCollision(RP: Pointer); external name 'bp7_gel_do_collision';
procedure SetCollision(Num: Cardinal; Routine, GelsInfo: Pointer); external name 'bp7_gel_set_collision';
procedure InitMasks(VS: Pointer); external name 'bp7_gel_init_masks';
procedure InitGMasks(AnOb: Pointer); external name 'bp7_gel_init_gmasks';
function  GetGBuffers(AnOb, RP: Pointer; DBuf: Boolean): Boolean; external name 'bp7_gel_get_gbuffers';
procedure FreeGBuffers(AnOb, RP: Pointer; DBuf: Boolean); external name 'bp7_gel_free_gbuffers';
procedure AddAnimOb(AnOb, AnKey, RP: Pointer); external name 'bp7_gel_add_animob';
procedure Animate(AnKey, RP: Pointer); external name 'bp7_gel_animate';
procedure RemBob(Bob: Pointer); external name 'bp7_gel_rem_bob';

{ Portable RTG 32-slot Sprite / Bob Compositor (works on -Tamiga & -Tposix) }
function  RtgSprAlloc(W, H: LongInt; PixelsPtr: Pointer): LongInt; external name 'bp7_rtg_spr_alloc';
procedure RtgSprFree(Id: LongInt); external name 'bp7_rtg_spr_free';
function  RtgSprPixels(Id: LongInt): Pointer; external name 'bp7_rtg_spr_pixels';
procedure RtgSprMove(Id, X, Y: LongInt); external name 'bp7_rtg_spr_move';
procedure RtgSprSetMasks(Id: LongInt; HitMask, MeMask: Cardinal; ZOrder: LongInt); external name 'bp7_rtg_spr_set_masks';
procedure RtgSprSetActive(Id: LongInt; Active: Boolean); external name 'bp7_rtg_spr_set_active';
procedure RtgSprDecodeClassic(Id: LongInt; WordsPtr: Pointer; Height, C1, C2, C3: Cardinal); external name 'bp7_rtg_spr_decode_classic';
procedure RtgSprDrawAll(DstBuf: Pointer; DW, DH: LongInt); external name 'bp7_rtg_spr_draw_all';
function  RtgSprCollide(AId, BId: LongInt): LongInt; external name 'bp7_rtg_spr_collide';

implementation
end.
