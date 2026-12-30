#ifndef LIBRARIES_AMIGAVECTOR_H
#define LIBRARIES_AMIGAVECTOR_H

#include <stdint.h>

#define AMIGAVECTOR_NAME "amigavector.library"
#define AMIGAVECTOR_VER  1

/* LVO offsets */
#define LVO_AV_CREATE_CTX   (-30)
#define LVO_AV_DESTROY_CTX  (-36)
#define LVO_AV_SET_COLOR    (-42)
#define LVO_AV_SET_XFORM    (-48)
#define LVO_AV_BEGIN_PATH   (-54)
#define LVO_AV_MOVE_TO      (-60)
#define LVO_AV_LINE_TO      (-66)
#define LVO_AV_STROKE_PATH  (-72)
#define LVO_AV_FILL_PATH    (-78)
#define LVO_AV_DRAW_ELLIPSE (-84)

#endif /* LIBRARIES_AMIGAVECTOR_H */
