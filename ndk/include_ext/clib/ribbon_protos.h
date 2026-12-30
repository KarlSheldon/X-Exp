#ifndef CLIB_RIBBON_PROTOS_H
#define CLIB_RIBBON_PROTOS_H

/*
** $VER: ribbon_protos.h 47.1 (29.12.2026)
** Clean-room C prototypes for ribbon.library v47.1
*/

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif
#ifndef INTUITION_INTUITION_H
#include <intuition/intuition.h>
#endif
#ifndef NDK_LIBRARIES_RIBBON_H
#include <libraries/ribbon.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

APTR  RB_CreateA(struct TagItem *tags);
APTR  RB_CreateTags(Tag tag1, ...);
VOID  RB_Dispose(APTR rb);
LONG  RB_AddTabA(APTR rb, struct TagItem *tags);
LONG  RB_AddTabTags(APTR rb, Tag tag1, ...);
BOOL  RB_RemoveTab(APTR rb, ULONG tabID);
LONG  RB_AddGroupA(APTR rb, ULONG tabID, struct TagItem *tags);
LONG  RB_AddGroupTags(APTR rb, ULONG tabID, Tag tag1, ...);
BOOL  RB_AddItemA(APTR rb, ULONG tabID, ULONG groupID, struct TagItem *tags);
BOOL  RB_AddItemTags(APTR rb, ULONG tabID, ULONG groupID, Tag tag1, ...);
BOOL  RB_AddItemStruct(APTR rb, ULONG tabID, ULONG groupID, struct RibbonItem *item);
BOOL  RB_AttachWindow(struct Window *win, APTR rb, ULONG dockEdge);
BOOL  RB_DetachWindow(struct Window *win, ULONG dockEdge);
BOOL  RB_SetActiveTab(APTR rb, ULONG tabID);
ULONG RB_GetActiveTab(APTR rb);
BOOL  RB_SetCollapsed(APTR rb, ULONG collapsed);
BOOL  RB_IsCollapsed(APTR rb);
ULONG RB_SetItemAttrsA(APTR rb, ULONG itemID, struct TagItem *tags);
ULONG RB_SetItemAttrsTags(APTR rb, ULONG itemID, Tag tag1, ...);
ULONG RB_GetItemAttrsA(APTR rb, ULONG itemID, struct TagItem *tags);
ULONG RB_GetItemAttrsTags(APTR rb, ULONG itemID, Tag tag1, ...);
ULONG RB_SetAttrsA(APTR rb, struct TagItem *tags);
ULONG RB_SetAttrsTags(APTR rb, Tag tag1, ...);
ULONG RB_GetAttrsA(APTR rb, struct TagItem *tags);
ULONG RB_GetAttrsTags(APTR rb, Tag tag1, ...);
BOOL  RB_TriggerItem(struct Window *win, ULONG dockEdge, ULONG itemID);
BOOL  RB_GetRect(struct Window *win, ULONG dockEdge, struct IBox *outBox);
VOID  RB_RefreshWindow(struct Window *win);

#ifdef __cplusplus
}
#endif

#endif /* CLIB_RIBBON_PROTOS_H */
