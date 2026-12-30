#ifndef AIX_ICONSET_ENGINE_H
#define AIX_ICONSET_ENGINE_H

#include "exec/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Built-in clean-room icon sets (0..8) */
#define ICONSET_OS13          0
#define ICONSET_OS20          1
#define ICONSET_OS31          2
#define ICONSET_OS32          3   /* Default */
#define ICONSET_OS4           4
#define ICONSET_MAC           5
#define ICONSET_WINDOWS       6
#define ICONSET_BEOS          7
#define ICONSET_NEXT          8
#define ICONSET_BUILTIN_COUNT 9
#define ICONSET_MAX_TOTAL     24

/* Canonical semantic icon roles (16 per pack) */
#define ICON_ROLE_DISK         0
#define ICON_ROLE_RAMDISK      1
#define ICON_ROLE_GDRIVE       2
#define ICON_ROLE_DRAWER       3
#define ICON_ROLE_DRAWER_PREFS 4
#define ICON_ROLE_DRAWER_TOOLS 5
#define ICON_ROLE_TRASHCAN     6
#define ICON_ROLE_SHELL        7
#define ICON_ROLE_WEB          8
#define ICON_ROLE_PREFS        9
#define ICON_ROLE_TOOL         10
#define ICON_ROLE_DEV          11
#define ICON_ROLE_MEDIA        12
#define ICON_ROLE_DOC          13
#define ICON_ROLE_DOC_IMG      14
#define ICON_ROLE_DOC_AUDIO    15
#define ICON_ROLE_COUNT        16

#define ICONSET_IMG_W          40
#define ICONSET_IMG_H          36

struct DiskObject;

int         iconset_builtin_count(void);
int         iconset_count(void);
int         iconset_rescan_custom(void);
const char *iconset_get_slug(int id);
const char *iconset_get_name(int id);
const char *iconset_get_desc(int id);
BOOL        iconset_is_custom(int id);

int         iconset_find_by_name(const char *query);
int         iconset_for_theme_id(int theme_id);

int         iconset_get_active_id(void);
const char *iconset_get_active_slug(void);
int         iconset_set_active_id(int id);
BOOL        iconset_get_override(void);
void        iconset_set_override(BOOL ov);

int         iconset_classify_role(const char *path, int wb_type);
BOOL        iconset_render_role_argb(int id, int role, ULONG *nrm_out, ULONG *sel_out);
BOOL        iconset_apply_to_diskobject(struct DiskObject *dob, const char *path, BOOL is_deficon);

void        iconset_init_from_prefs(void);
int         wb_apply_iconset_id(int id, BOOL override_all, BOOL save_env, BOOL save_envarc);
int         wb_apply_iconset_slug(const char *slug, BOOL override_all, BOOL save_env, BOOL save_envarc);

#ifdef __cplusplus
}
#endif

#endif /* AIX_ICONSET_ENGINE_H */
