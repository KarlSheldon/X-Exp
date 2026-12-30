#ifndef AMIGAOS68K_COMMODITIES_EXT_H
#define AMIGAOS68K_COMMODITIES_EXT_H

/* Clean-room AmigaOS68k extension header exposing standard Exchange controller
 * functions (CopyBrokerList, FreeBrokerList, BrokerCommand) and BrokerCopy
 * layout matching commodities.library v47.2 LVOs -186, -192, -198.
 * Uses __amiga_lvo_call() so GCC 13 m68k frame pointer (%a6/%fp) is preserved. */

#include <exec/types.h>
#include <exec/lists.h>
#include <exec/nodes.h>
#include <libraries/commodities.h>
#include <amigaos68k/amiga_lvo.h>

#ifndef COF_ACTIVE
#define COF_ACTIVE 0x02
#endif

#ifndef CXCMD_LIST_CHG
#define CXCMD_LIST_CHG 27
#endif

#ifndef _AMIGAOS68K_BROKERCOPY_DEFINED
#define _AMIGAOS68K_BROKERCOPY_DEFINED
struct BrokerCopy {
    struct Node bc_Node;
    char        bc_Name[CBD_NAMELEN];
    char        bc_Title[CBD_TITLELEN];
    char        bc_Descr[CBD_DESCRLEN];
    APTR        bc_Task;
    APTR        bc_Dummy1;
    APTR        bc_Dummy2;
    UWORD       bc_Flags;
};
#endif

#if defined(__GNUC__) && defined(__m68k__)
#ifndef CX_EXT_BASE_NAME
#define CX_EXT_BASE_NAME CxBase
#endif

static inline LONG CopyBrokerList(struct List *blist) {
    unsigned long _r[14] = {0};
    _r[8] = (unsigned long)(uintptr_t)(blist);
    return (LONG)__amiga_lvo_call((void *)(CX_EXT_BASE_NAME), -186L, _r);
}

static inline void FreeBrokerList(struct List *list) {
    unsigned long _r[14] = {0};
    _r[8] = (unsigned long)(uintptr_t)(list);
    (void)__amiga_lvo_call((void *)(CX_EXT_BASE_NAME), -192L, _r);
}

static inline LONG BrokerCommand(CONST_STRPTR name, LONG id) {
    unsigned long _r[14] = {0};
    _r[8] = (unsigned long)(uintptr_t)(name);
    _r[0] = (unsigned long)(uintptr_t)(id);
    return (LONG)__amiga_lvo_call((void *)(CX_EXT_BASE_NAME), -198L, _r);
}
#endif

#endif /* AMIGAOS68K_COMMODITIES_EXT_H */
