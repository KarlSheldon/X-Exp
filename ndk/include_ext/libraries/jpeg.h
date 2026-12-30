/* Clean-room jpeg.h for AmI x64 v0.7 (jpeg.library v6.2) */
#ifndef LIBRARIES_JPEG_H
#define LIBRARIES_JPEG_H
#include <exec/types.h>
#include <utility/tagitem.h>
#define JPEGNAME "jpeg.library"
#define JPG_TB                (TAG_USER + 0x80000UL)
#define JPG_SrcMemStream      (JPG_TB + 1UL)
#define JPG_SrcMemStreamSize  (JPG_TB + 2UL)
#define JPG_DestMemStream     (JPG_TB + 3UL)
#define JPG_DestMemStreamSize (JPG_TB + 4UL)
#define JPG_SrcFile           (JPG_TB + 5UL)
#define JPG_DestFile          (JPG_TB + 6UL)
#define JPG_DestRGBBuffer     (JPG_TB + 7UL)
#define JPG_SrcRGBBuffer      (JPG_TB + 12UL)
#define JPG_Width             (JPG_TB + 20UL)
#define JPG_Height            (JPG_TB + 21UL)
#define JPG_BytesPerPixel     (JPG_TB + 22UL)
#define JPG_RowSize           (JPG_TB + 23UL)
#define JPG_ColourSpace       (JPG_TB + 24UL)
#define JPG_Quality           (JPG_TB + 25UL)
#define JPG_SrcFilename       (JPG_TB + 42UL)
#define JPCS_GRAYSCALE 1UL
#define JPCS_RGB       2UL
#endif
