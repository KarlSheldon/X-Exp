#ifndef HARDWARE_BLIT_H
#define HARDWARE_BLIT_H
#include <exec/types.h>

/* Standard Amiga Blitter Minterm & Control Constants */
#define ABC             0x80U
#define ABNC            0x40U
#define ANBC            0x20U
#define ANBNC           0x10U
#define NABC            0x08U
#define NABNC           0x04U
#define NANBC           0x02U
#define NANBNC          0x01U

#define DEST            0x0100U
#define SRCC            0x0200U
#define SRCB            0x0400U
#define SRCA            0x0800U

#define ASHIFTSHIFT     12
#define BSHIFTSHIFT     12

#define LINEMODE        0x0001U
#define BLITREVERSE     0x0002U
#define FILL_CARRYIN    0x0004U
#define FILL_OR         0x0008U
#define FILL_XOR        0x0010U
#define SIGNFLAG        0x0040U
#define ONEDOT          0x0002U

#define BC0B_DEST       8
#define BC0B_SRCC       9
#define BC0B_SRCB       10
#define BC0B_SRCA       11
#define BC0F_DEST       0x0100U
#define BC0F_SRCC       0x0200U
#define BC0F_SRCB       0x0400U
#define BC0F_SRCA       0x0800U

#define CLEANME         0x40U
#define CLEANUP         0x40U

struct bltnode {
    struct bltnode *n;
    LONG          (*function)(APTR custom);
    BYTE            stat;
    BYTE            pad;
    WORD            blitsize;
    WORD            beamsync;
    LONG          (*cleanup)(void);
};

#endif /* HARDWARE_BLIT_H */
