#ifndef _X11_X_H_
#define _X11_X_H_

#include <stdint.h>

typedef unsigned long XID;
typedef unsigned long Mask;
typedef unsigned long Atom;
typedef unsigned long VisualID;
typedef unsigned long Time;
typedef XID Window;
typedef XID Drawable;
typedef XID Font;
typedef XID Pixmap;
typedef XID Cursor;
typedef XID Colormap;
typedef XID GContext;
typedef XID KeySym;
typedef unsigned char KeyCode;

#define None            0L
#define ParentRelative  1L
#define CopyFromParent  0L
#define PointerWindow   0L
#define InputFocus      1L
#define PointerRoot     1L
#define AnyPropertyType 0L
#define AnyKey          0L
#define AnyButton       0L
#define AllTemporary    0L
#define CurrentTime     0L
#define NoSymbol        0L

#define Success           0
#define BadRequest        1
#define BadValue          2
#define BadWindow         3
#define BadPixmap         4
#define BadAtom           5
#define BadCursor         6
#define BadFont           7
#define BadMatch          8
#define BadDrawable       9
#define BadAccess         10
#define BadAlloc          11
#define BadColor          12
#define BadGC             13
#define BadIDChoice       14
#define BadName           15
#define BadLength         16
#define BadImplementation 17

/* Event masks */
#define NoEventMask              0L
#define KeyPressMask             (1L<<0)
#define KeyReleaseMask           (1L<<1)
#define ButtonPressMask          (1L<<2)
#define ButtonReleaseMask        (1L<<3)
#define EnterWindowMask          (1L<<4)
#define LeaveWindowMask          (1L<<5)
#define PointerMotionMask        (1L<<6)
#define PointerMotionHintMask    (1L<<7)
#define Button1MotionMask        (1L<<8)
#define ExposureMask             (1L<<15)
#define VisibilityChangeMask     (1L<<16)
#define StructureNotifyMask      (1L<<17)
#define SubstructureNotifyMask   (1L<<19)
#define SubstructureRedirectMask (1L<<20)
#define FocusChangeMask          (1L<<21)
#define PropertyChangeMask       (1L<<22)

/* Event types */
#define KeyPress         2
#define KeyRelease       3
#define ButtonPress      4
#define ButtonRelease    5
#define MotionNotify     6
#define EnterNotify      7
#define LeaveNotify      8
#define FocusIn          9
#define FocusOut         10
#define Expose           12
#define GraphicsExpose   13
#define NoExpose         14
#define UnmapNotify      18
#define MapNotify        19
#define ConfigureNotify  22
#define PropertyNotify   28
#define ClientMessage    33
#define MappingNotify    34
#define LASTEvent        36

/* Button/Mod masks */
#define ShiftMask    (1<<0)
#define LockMask     (1<<1)
#define ControlMask  (1<<2)
#define Mod1Mask     (1<<3)
#define Button1Mask  (1<<8)
#define Button2Mask  (1<<9)
#define Button3Mask  (1<<10)
#define Button1      1
#define Button2      2
#define Button3      3
#define Button4      4
#define Button5      5

/* Window classes & attributes */
#define InputOutput 1
#define InputOnly   2

#define CWBackPixmap       (1L<<0)
#define CWBackPixel        (1L<<1)
#define CWBorderPixmap     (1L<<2)
#define CWBorderPixel      (1L<<3)
#define CWBitGravity       (1L<<4)
#define CWWinGravity       (1L<<5)
#define CWBackingStore     (1L<<6)
#define CWOverrideRedirect (1L<<9)
#define CWEventMask        (1L<<11)
#define CWColormap         (1L<<13)
#define CWCursor           (1L<<14)

/* ConfigureWindow mask */
#define CWX           (1<<0)
#define CWY           (1<<1)
#define CWWidth       (1<<2)
#define CWHeight      (1<<3)
#define CWBorderWidth (1<<4)
#define CWSibling     (1<<5)
#define CWStackMode   (1<<6)

#define Above    0
#define Below    1
#define TopIf    2
#define BottomIf 3
#define Opposite 4

/* GC value mask & functions */
#define GCFunction          (1L<<0)
#define GCPlaneMask         (1L<<1)
#define GCForeground        (1L<<2)
#define GCBackground        (1L<<3)
#define GCLineWidth         (1L<<4)
#define GCLineStyle         (1L<<5)
#define GCCapStyle          (1L<<6)
#define GCJoinStyle         (1L<<7)
#define GCFillStyle         (1L<<8)
#define GCFont              (1L<<14)
#define GCSubwindowMode     (1L<<15)
#define GCGraphicsExposures (1L<<16)

#define GXclear   0x0
#define GXand     0x1
#define GXcopy    0x3
#define GXnoop    0x5
#define GXxor     0x6
#define GXor      0x7
#define GXinvert  0xa
#define GXset     0xf

#define LineSolid      0
#define FillSolid      0
#define CoordModeOrigin   0
#define CoordModePrevious 1
#define Complex        0
#define Nonconvex      1
#define Convex         2
#define ArcChord       0
#define ArcPieSlice    1

/* Image formats */
#define XYBitmap 0
#define XYPixmap 1
#define ZPixmap  2
#define LSBFirst 0
#define MSBFirst 1

/* Property modes */
#define PropModeReplace 0
#define PropModePrepend 1
#define PropModeAppend  2

/* Visual classes */
#define StaticGray  0
#define GrayScale   1
#define StaticColor 2
#define PseudoColor 3
#define TrueColor   4
#define DirectColor 5

#define IsUnmapped   0
#define IsUnviewable 1
#define IsViewable   2

#define RevertToNone        (int)None
#define RevertToPointerRoot (int)PointerRoot
#define RevertToParent      2

/* Core X11 Opcodes */
#define X_CreateWindow          1
#define X_ChangeWindowAttributes 2
#define X_GetWindowAttributes   3
#define X_DestroyWindow         4
#define X_MapWindow             8
#define X_UnmapWindow           10
#define X_ConfigureWindow       12
#define X_GetGeometry           14
#define X_InternAtom            16
#define X_GetAtomName           17
#define X_ChangeProperty        18
#define X_DeleteProperty        19
#define X_GetProperty           20
#define X_SendEvent             25
#define X_QueryPointer          38
#define X_SetInputFocus         42
#define X_GetInputFocus         43
#define X_OpenFont              45
#define X_CloseFont             46
#define X_QueryFont             47
#define X_CreatePixmap          53
#define X_FreePixmap            54
#define X_CreateGC              55
#define X_ChangeGC              56
#define X_FreeGC                60
#define X_ClearArea             61
#define X_CopyArea              62
#define X_PolyPoint             64
#define X_PolyLine              65
#define X_PolySegment           66
#define X_PolyRectangle         67
#define X_PolyArc               68
#define X_FillPoly              69
#define X_PolyFillRectangle     70
#define X_PolyFillArc           71
#define X_PutImage              72
#define X_GetImage              73
#define X_PolyText8             74
#define X_ImageText8            76
#define X_QueryExtension        98
#define X_ListExtensions        99
#define X_Bell                  104
#define X_NoOperation           127

#endif /* _X11_X_H_ */
