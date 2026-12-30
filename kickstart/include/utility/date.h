#ifndef UTILITY_DATE_H
#define UTILITY_DATE_H
#include "exec/types.h"

struct ClockData {
    UWORD sec;
    UWORD min;
    UWORD hour;
    UWORD mday;
    UWORD month;
    UWORD year;
    UWORD wday;
};

void  Amiga2Date(ULONG seconds, struct ClockData *result);
ULONG Date2Amiga(const struct ClockData *date);
ULONG CheckDate(const struct ClockData *date);

#endif
