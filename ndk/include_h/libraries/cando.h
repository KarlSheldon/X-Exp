/* Clean-room public header for cando.library v3.0 */
#ifndef LIBRARIES_CANDO_H
#define LIBRARIES_CANDO_H

#include <exec/types.h>
#include <exec/libraries.h>

struct CanDoBase {
    struct Library  Lib;
    APTR            SegList;
    struct Library *DOSBase;
    struct Library *IntuitionBase;
};

struct CanDoDeckInfo {
    ULONG ci_CardCount;
    ULONG ci_ButtonCount;
    ULONG ci_AudioHunks;
    ULONG ci_ImageHunks;
};

#ifdef __cplusplus
extern "C" {
#endif

LONG CanDoRunDeck(LONG arglen, STRPTR argptr, APTR wb_msg);
APTR LoadDeck(CONST_STRPTR path);
VOID UnloadDeck(APTR deck);
LONG GetDeckInfo(APTR deck, ULONG *out4);
LONG SwitchCard(APTR deck, ULONG card_idx);
LONG SetCanDoVar(CONST_STRPTR key, CONST_STRPTR val);
STRPTR GetCanDoVar(CONST_STRPTR key);
APTR FindResource(APTR deck, CONST_STRPTR name);
LONG PlayDeckSound(CONST_STRPTR path);
APTR ShowDeckBrush(CONST_STRPTR path);
LONG DispatchEvent(ULONG evt_id, APTR data);
LONG SendARexxCmd(CONST_STRPTR cmd);
APTR RegisterCallback(APTR fn);
struct Library *OpenCanDoGfx(void);
struct Library *OpenInovaMusic(void);
ULONG GetCanDoVersion(void);
VOID ResetRuntime(void);

#ifdef __cplusplus
}
#endif

#endif /* LIBRARIES_CANDO_H */
