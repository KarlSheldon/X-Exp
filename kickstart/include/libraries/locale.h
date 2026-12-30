#ifndef LIBRARIES_LOCALE_H
#define LIBRARIES_LOCALE_H
#include "exec/types.h"

struct Locale {
    STRPTR loc_LocaleName;            /* 0x00 */
    STRPTR loc_LanguageName;          /* 0x04 */
    STRPTR loc_PrefLanguages[10];     /* 0x08 */
    ULONG  loc_Flags;                 /* 0x30 */
    ULONG  loc_CodeSet;               /* 0x34 */
    ULONG  loc_CountryCode;           /* 0x38 */
    ULONG  loc_TelephoneCode;         /* 0x3C */
    LONG   loc_GMTOffset;             /* 0x40 */
    UBYTE  loc_MeasuringSystem;       /* 0x44 */
    UBYTE  loc_CalendarType;          /* 0x45 */
    UBYTE  loc_Reserved0[2];          /* 0x46 */
    STRPTR loc_DateTimeFormat;        /* 0x48 */
    STRPTR loc_DateFormat;            /* 0x4C */
    STRPTR loc_TimeFormat;            /* 0x50 */
    STRPTR loc_ShortDateTimeFormat;   /* 0x54 */
    STRPTR loc_ShortDateFormat;       /* 0x58 */
    STRPTR loc_ShortTimeFormat;       /* 0x5C */
    STRPTR loc_DecimalPoint;          /* 0x60 */
    STRPTR loc_GroupSeparator;        /* 0x64 */
    STRPTR loc_FracGroupSeparator;    /* 0x68 */
    UBYTE *loc_Grouping;              /* 0x6C */
    UBYTE *loc_FracGrouping;          /* 0x70 */
    STRPTR loc_MonDecimalPoint;       /* 0x74 */
    STRPTR loc_MonGroupSeparator;     /* 0x78 */
    STRPTR loc_MonFracGroupSeparator; /* 0x7C */
    UBYTE *loc_MonGrouping;           /* 0x80 */
    UBYTE *loc_MonFracGrouping;       /* 0x84 */
    UBYTE  loc_MonFracDigits;         /* 0x88 */
    UBYTE  loc_MonIntFracDigits;      /* 0x89 */
    UBYTE  loc_Reserved1[2];          /* 0x8A */
    STRPTR loc_MonCS;                 /* 0x8C */
    STRPTR loc_MonSmallCS;            /* 0x90 */
    STRPTR loc_MonIntCS;              /* 0x94 */
    STRPTR loc_MonPositiveSign;       /* 0x98 */
    UBYTE  loc_MonPositiveSpaceSep;   /* 0x9C */
    UBYTE  loc_MonPositiveSignPos;    /* 0x9D */
    UBYTE  loc_MonPositiveCSPos;      /* 0x9E */
    UBYTE  loc_Reserved2;             /* 0x9F */
    STRPTR loc_MonNegativeSign;       /* 0xA0 */
    UBYTE  loc_MonNegativeSpaceSep;   /* 0xA4 */
    UBYTE  loc_MonNegativeSignPos;    /* 0xA5 */
    UBYTE  loc_MonNegativeCSPos;      /* 0xA6 */
    UBYTE  loc_Reserved3;             /* 0xA7 */
    /* Private backing storage (past public NDK struct Locale fields) */
    char   _loc_buf_locale[32];
    char   _loc_buf_lang[32];
    char   _loc_buf_dec[8];
    char   _loc_buf_grp[8];
    char   _loc_buf_date[24];
    char   _loc_buf_time[24];
    char   _loc_buf_dt[32];
    char   _loc_buf_cs[8];
    UBYTE  _loc_grouping[4];
};

struct Locale *OpenLocale(const char *name);
void CloseLocale(struct Locale *loc);
void locale_set_default(const char *name);
const char *locale_current_name(void);
BOOL loc_parse_country_mem(const UBYTE *buf, ULONG len, struct Locale *loc);
STRPTR GetLocaleStr(const struct Locale *loc, ULONG strNum);
BOOL Loc_IsAlNum(UBYTE c);
BOOL Loc_IsAlpha(UBYTE c);
BOOL Loc_IsDigit(UBYTE c);
BOOL Loc_IsSpace(UBYTE c);
ULONG ConvertHSBToRGB(ULONG h, ULONG s, ULONG b);
void ConvertRGBToHSB(ULONG rgb, ULONG *out_h, ULONG *out_s, ULONG *out_b);

#endif
