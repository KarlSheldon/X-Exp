unit Gfx2D;
interface
uses Graphics;

{$I gfx2d.inc}

procedure DrawLineAA(Buf: Pointer; DW, DH, X0, Y0, X1, Y1: LongInt; Color: Cardinal); external name 'bp7_g2d_line_aa';
procedure DrawCircle(Buf: Pointer; DW, DH, CX, CY, Radius: LongInt; Color: Cardinal; Filled: LongInt); external name 'bp7_g2d_circle';
procedure DrawEllipse(Buf: Pointer; DW, DH, CX, CY, RX, RY: LongInt; Color: Cardinal; Filled: LongInt); external name 'bp7_g2d_ellipse';
procedure DrawRoundRect(Buf: Pointer; DW, DH, X, Y, W, H, Radius: LongInt; Color: Cardinal; Filled: LongInt); external name 'bp7_g2d_round_rect';
procedure FillGradientRect(Buf: Pointer; DW, DH, X, Y, W, H: LongInt; C0, C1: Cardinal; Vertical: LongInt); external name 'bp7_g2d_grad_rect';

implementation
end.
