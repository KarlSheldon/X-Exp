{ gfx3d.inc - 3D Engine & Warp3D Constants and Types }
const
  WARP3D_NAME = 'warp3d.library';

  W3D_FLAG_ZTEST   = $0001;
  W3D_FLAG_ZWRITE  = $0002;
  W3D_FLAG_GOURAUD = $0004;

  G3D_SHADED    = 0;
  G3D_WIREFRAME = 1;

type
  TW3DVertex = record
    SX: LongInt;
    SY: LongInt;
    SZ: LongInt;
    Color: Cardinal;
  end;
