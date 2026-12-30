#ifndef LIBRARIES_GUIGFX_H
#define LIBRARIES_GUIGFX_H
#include <exec/types.h>
#include <utility/tagitem.h>
#define GUIGFXNAME      "guigfx.library"
#define GGFX_Base       (TAG_USER + 0x47470000UL)
#define GGFX_Width      (GGFX_Base + 1UL)
#define GGFX_Height     (GGFX_Base + 2UL)
#define GGFX_PixFmt     (GGFX_Base + 3UL)
#define GGFX_DestWidth  (GGFX_Base + 4UL)
#define GGFX_DestHeight (GGFX_Base + 5UL)
#define PICMTHD_SCALE   1UL
#endif
