#ifndef UTILITY_HOOKS_H
#define UTILITY_HOOKS_H
#include "exec/types.h"

struct Hook {
    struct MinNode h_MinNode;
    ULONG (*h_Entry)(struct Hook *hook, APTR object, APTR message);
    APTR  h_SubEntry;
    APTR  h_Data;
};

ULONG CallHookPkt(struct Hook *hook, APTR object, APTR paramPacket);

#endif
