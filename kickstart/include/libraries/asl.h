#ifndef LIBRARIES_ASL_H
#define LIBRARIES_ASL_H
#include "exec/types.h"
#include "utility/tagitem.h"
#include "graphics/text.h"
#include "intuition/intuition.h"

#define ASL_FileRequest       0U
#define ASL_FontRequest       1U
#define ASL_ScreenModeRequest 2U

#define ASL_TB          (TAG_USER + 0x80000U)
#define ASLFR_TitleText (ASL_TB + 1U)
#define ASLFR_InitialFile    (ASL_TB + 8U)
#define ASLFR_InitialDrawer  (ASL_TB + 9U)
#define ASLFR_InitialPattern (ASL_TB + 10U)
#define ASLFR_DoSaveMode     (ASL_TB + 44U)
#define ASLFR_DoMultiSelect  (ASL_TB + 45U)
#define ASLFR_DoPatterns     (ASL_TB + 46U)
#define ASLFR_DrawersOnly    (ASL_TB + 47U)
#define ASLFR_InitialShowAll (ASL_TB + 48U)
#define ASLFO_TitleText (ASL_TB + 1U)
#define ASLFO_InitialName (ASL_TB + 10U)
#define ASLFO_InitialSize (ASL_TB + 11U)
#define ASLFO_InitialStyle (ASL_TB + 12U)
#define ASLSM_TitleText (ASL_TB + 1U)
#define ASLSM_InitialDisplayID (ASL_TB + 100U)
#define ASLSM_InitialDisplayDepth (ASL_TB + 101U)

struct FileRequester {
    UBYTE  fr_Reserved0[4];   /*  0 */
    STRPTR fr_File;           /*  4 -> points to fr_FileBuf */
    STRPTR fr_Drawer;         /*  8 -> points to fr_DrawerBuf */
    UBYTE  fr_Reserved1[10];  /* 12 */
    WORD   fr_LeftEdge;       /* 22 */
    WORD   fr_TopEdge;        /* 24 */
    WORD   fr_Width;          /* 26 */
    WORD   fr_Height;         /* 28 */
    UBYTE  fr_Reserved2[2];   /* 30 */
    LONG   fr_NumArgs;        /* 32 */
    APTR   fr_ArgList;        /* 36 */
    APTR   fr_UserData;       /* 40 */
    UBYTE  fr_Reserved3[8];   /* 44 */
    STRPTR fr_Pattern;        /* 52 -> points to fr_PatternBuf */
    /* Clean-room inline backing buffers (after 56-byte NDK prefix) */
    char   fr_FileBuf[108];
    char   fr_DrawerBuf[192];
    char   fr_Title[64];
    char   fr_PatternBuf[64];
    BOOL   fr_SaveMode;
    BOOL   fr_DrawersOnly;
    BOOL   fr_ShowAll;
};

struct FontRequester {
    UBYTE  fo_Reserved0[8];   /*  0 */
    struct TextAttr fo_Attr;  /*  8 */
    UBYTE  fo_FrontPen;       /* 16 */
    UBYTE  fo_BackPen;        /* 17 */
    UBYTE  fo_DrawMode;       /* 18 */
    UBYTE  fo_Reserved1;      /* 19 */
    APTR   fo_UserData;       /* 20 */
    WORD   fo_LeftEdge;       /* 24 */
    WORD   fo_TopEdge;        /* 26 */
    WORD   fo_Width;          /* 28 */
    WORD   fo_Height;         /* 30 */
    UBYTE  fo_Reserved2[12];  /* 32..43 */
    /* Clean-room inline backing buffers (after 44-byte NDK prefix) */
    char   fo_Name[64];
    char   fo_Title[64];
    UBYTE  fo_FontKind;
};

struct ScreenModeRequester {
    ULONG sm_DisplayID;       /*  0 */
    ULONG sm_DisplayWidth;    /*  4 */
    ULONG sm_DisplayHeight;   /*  8 */
    UWORD sm_DisplayDepth;    /* 12 */
    UWORD sm_OverscanType;    /* 14 */
    BOOL  sm_AutoScroll;      /* 16 */
    ULONG sm_BitMapWidth;     /* 20 */
    ULONG sm_BitMapHeight;    /* 24 */
    WORD  sm_LeftEdge;        /* 28 */
    WORD  sm_TopEdge;         /* 30 */
    WORD  sm_Width;           /* 32 */
    WORD  sm_Height;          /* 34 */
    BOOL  sm_InfoOpened;      /* 36 */
    WORD  sm_InfoLeftEdge;    /* 40 */
    WORD  sm_InfoTopEdge;     /* 42 */
    APTR  sm_UserData;        /* 44 */
    /* Clean-room inline backing buffer (after 48-byte NDK prefix) */
    char  sm_Title[64];
};

APTR AllocFileRequest(void);
void FreeFileRequest(struct FileRequester *fileReq);
BOOL RequestFile(struct FileRequester *fileReq);
APTR AllocAslRequest(ULONG reqType, const struct TagItem *tagList);
void FreeAslRequest(APTR requester);
BOOL AslRequest(APTR requester, const struct TagItem *tagList);
void AbortAslRequest(APTR requester);
void ActivateAslRequest(APTR requester);

#endif
