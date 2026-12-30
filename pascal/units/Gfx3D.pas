unit Gfx3D;
interface
uses Graphics, Warp3D;

function  G3DInit(Buf: Pointer; W, H: LongInt): LongInt; external name 'bp7_g3d_init';
procedure G3DShutdown; external name 'bp7_g3d_shutdown';
procedure G3DSetViewport(X, Y, W, H: LongInt); external name 'bp7_g3d_viewport';
procedure G3DClearZ; external name 'bp7_g3d_clear_z';
procedure G3DSetCamera(Dist, FOV: Double); external name 'bp7_g3d_set_camera';
procedure G3DSetWireframe(Mode: LongInt); external name 'bp7_g3d_set_wireframe';
function  G3DTrisDrawn: Cardinal; external name 'bp7_g3d_tris_drawn';
procedure G3DDrawCube(TX, TY, TZ, Size, RX, RY, RZ: Double; Color: Cardinal); external name 'bp7_g3d_draw_cube';
procedure G3DDrawPyramid(TX, TY, TZ, Size, RX, RY, RZ: Double; Color: Cardinal); external name 'bp7_g3d_draw_pyramid';
procedure G3DDrawSphere(TX, TY, TZ, Radius: Double; Segs: LongInt; Color: Cardinal); external name 'bp7_g3d_draw_sphere';

implementation
end.
