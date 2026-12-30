/* Clean-room triton.h for AmI x64 v0.7 (triton.library v6.115) */
#ifndef LIBRARIES_TRITON_H
#define LIBRARIES_TRITON_H
#include <exec/types.h>
#include <utility/tagitem.h>
#define TRITONNAME "triton.library"
#define TRTG_PAT  TAG_USER
#define TRTG_OAT2 (TAG_USER + 0x80U)
#define TRWI_Title      (TRTG_PAT + 0x01U)
#define TRWI_Flags      (TRTG_PAT + 0x02U)
#define TRWI_ID         (TRTG_PAT + 0x0BU)
#define TRWI_Dimensions (TRTG_PAT + 0x0CU)
#define TRCA_Name       (TAG_USER + 1U)
#define TRCA_LongName   (TAG_USER + 2U)
#define TRAT_ID         (TRTG_OAT2 + 0x16U)
#define TRAT_Value      (TRTG_OAT2 + 0x18U)
#define TRAT_Text       (TRTG_OAT2 + 0x19U)
#define TRMS_CLOSEWINDOW 1UL
#define TRMS_NEWVALUE    2UL
#define TRMS_ACTION      3UL
#define TRMS_KEYPRESSED  4UL
#endif
