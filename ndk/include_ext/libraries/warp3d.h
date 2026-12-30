#ifndef LIBRARIES_WARP3D_H
#define LIBRARIES_WARP3D_H

#include <stdint.h>

#define WARP3D_NAME "warp3d.library"
#define WARP3D_VER  4

#define W3D_FLAG_ZTEST   0x0001U
#define W3D_FLAG_ZWRITE  0x0002U
#define W3D_FLAG_GOURAUD 0x0004U

typedef struct W3DVertex2D {
    int32_t  sx;
    int32_t  sy;
    int32_t  sz;
    uint32_t color;
} W3DVertex2D;

/* LVO offsets */
#define LVO_W3D_CREATE_CTX   (-30)
#define LVO_W3D_DESTROY_CTX  (-36)
#define LVO_W3D_CLEAR        (-42)
#define LVO_W3D_SET_STATE    (-48)
#define LVO_W3D_DRAW_TRI     (-54)
#define LVO_W3D_DRAW_LINE    (-60)
#define LVO_W3D_QUERY_DRIVER (-66)

#endif /* LIBRARIES_WARP3D_H */
