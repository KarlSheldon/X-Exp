#ifndef LIBRARIES_POPUPMENU_H
#define LIBRARIES_POPUPMENU_H
#include <exec/types.h>
#include <utility/tagitem.h>
#define POPUPMENUNAME "popupmenu.library"
#define PM_TAG_BASE   (TAG_USER + 0x504D0000UL)
#define PM_Item       (PM_TAG_BASE + 1UL)
#define PM_Title      (PM_TAG_BASE + 2UL)
#define PM_UserData   (PM_TAG_BASE + 3UL)
#define PM_ID         (PM_TAG_BASE + 4UL)
#define PM_Sub        (PM_TAG_BASE + 5UL)
#define PM_Checkit    (PM_TAG_BASE + 6UL)
#define PM_Checked    (PM_TAG_BASE + 7UL)
#define PM_Disabled   (PM_TAG_BASE + 8UL)
#endif
