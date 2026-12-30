#ifndef LIBRARIES_KEYMAP_H
#define LIBRARIES_KEYMAP_H
#include "exec/types.h"

struct KeyMap {
    const char *km_Name;
    const char  km_Unshifted[128];
    const char  km_Shifted[128];
    const char  km_Alt[128];
};

const struct KeyMap *AskKeyMapDefault(void);
void SetKeyMapDefault(const struct KeyMap *km);
WORD MapRawKey(UWORD rawkey, UWORD qual, char *buffer, LONG length, const struct KeyMap *km);
LONG MapANSI(const char *str, LONG count, char *buffer, LONG length, const struct KeyMap *km);
const struct KeyMap *keymap_load_by_name(const char *name);
const char *keymap_current_name(void);
BOOL keymap_load_amkm_mem(const UBYTE *buf, ULONG len, struct KeyMap *km, UBYTE dead_out[8][2]);
void keymap_reset_dead(void);

#endif
