unit VectorGfx;
interface
uses Exec, Graphics, Gfx2D;

function  OpenAmigaVector: Pointer; external name 'bp7_av_open';
procedure VecIdentity; external name 'bp7_vec_identity';
procedure VecTranslate(TX, TY: Double); external name 'bp7_vec_translate';
procedure VecScale(SX, SY: Double); external name 'bp7_vec_scale';
procedure VecRotate(Radians: Double); external name 'bp7_vec_rotate';
procedure VecBeginPath; external name 'bp7_vec_begin';
procedure VecMoveTo(X, Y: Double); external name 'bp7_vec_moveto';
procedure VecLineTo(X, Y: Double); external name 'bp7_vec_lineto';
procedure VecCurveTo(CX1, CY1, CX2, CY2, EX, EY: Double); external name 'bp7_vec_curveto';
procedure VecStrokePath(Buf: Pointer; DW, DH: LongInt; Color: Cardinal; Closed: LongInt); external name 'bp7_vec_stroke';
procedure VecFillPath(Buf: Pointer; DW, DH: LongInt; Color: Cardinal); external name 'bp7_vec_fill';

implementation
end.
