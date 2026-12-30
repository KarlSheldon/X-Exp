{ gfx2d.inc - 2D Primitives & Vector Engine Constants and Types }
const
  G2D_STROKE = 0;
  G2D_FILL   = 1;

  G2D_GRAD_HORIZ = 0;
  G2D_GRAD_VERT  = 1;

  AMIGAVECTOR_NAME = 'amigavector.library';

type
  TVectorPoint = record
    X: Double;
    Y: Double;
  end;
