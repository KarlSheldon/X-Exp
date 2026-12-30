#ifndef UTILITY_TAGITEM_H
#define UTILITY_TAGITEM_H
#include "exec/types.h"

#ifndef TAG_SKIP
#define TAG_SKIP   3U
#endif
#define TAG_USER   0x80000000U
#define TAGFILTER_AND 0U
#define TAGFILTER_NOT 1U

struct TagItem *NextTagItem(struct TagItem **tagListPtr);
struct TagItem *FindTagItem(Tag tagVal, const struct TagItem *tagList);
IPTR GetTagData(Tag tagVal, IPTR defaultVal, const struct TagItem *tagList);
BOOL TagInArray(Tag tagVal, const Tag *tagArray);
ULONG FilterTagItems(struct TagItem *tagList, const Tag *filterArray, ULONG logic);
LONG Util_Stricmp(const char *s1, const char *s2);
LONG Util_Strnicmp(const char *s1, const char *s2, LONG len);
UBYTE Util_ToUpper(UBYTE c);
UBYTE Util_ToLower(UBYTE c);
LONG Util_SMult32(LONG a, LONG b);
ULONG Util_UMult32(ULONG a, ULONG b);
LONG Util_SDivMod32(LONG dividend, LONG divisor, LONG *rem);
ULONG Util_UDivMod32(ULONG dividend, ULONG divisor, ULONG *rem);

#endif
