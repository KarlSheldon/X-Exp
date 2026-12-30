/* Clean-room codesets.h for AmI x64 v0.7 (codesets.library v6.22) */
#ifndef LIBRARIES_CODESETS_H
#define LIBRARIES_CODESETS_H
#include <exec/types.h>
#include <exec/lists.h>
#include <utility/tagitem.h>
#define CODESETSNAME "codesets.library"
#define CODESETSVER  6
#define CSA_Base              0xFEC901F4UL
#define CSA_SourceLen         (CSA_Base + 1UL)
#define CSA_Source            (CSA_Base + 2UL)
#define CSA_Dest              (CSA_Base + 3UL)
#define CSA_DestLen           (CSA_Base + 4UL)
#define CSA_DestLenPtr        (CSA_Base + 6UL)
#define CSA_SourceCodeset     (CSA_Base + 7UL)
#define CSA_AllocIfNeeded     (CSA_Base + 10UL)
#define CSA_FallbackToDefault (CSA_Base + 12UL)
#define CSA_DestCodeset       (CSA_Base + 13UL)
#define CSA_CodesetList       (CSA_Base + 16UL)
#define CSA_ErrPtr            (CSA_Base + 19UL)
#define CSA_B64SourceString   (CSA_Base + 20UL)
#define CSA_B64SourceLen      (CSA_Base + 21UL)
#define CSA_B64DestPtr        (CSA_Base + 23UL)
#define CSA_SourceMIBenum     (CSA_Base + 31UL)
#define CSA_DestMIBenum       (CSA_Base + 32UL)
#endif
