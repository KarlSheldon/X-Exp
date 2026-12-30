#ifndef AMIGAOS68K_FILEREQ_H
#define AMIGAOS68K_FILEREQ_H

/*
 * AmI x64 Unified File Open / Save / Folder Dialog Library
 *
 * Provides a consistent, browsable graphical file and folder requester across
 * all AmI x64 applications (POSIX/ELF apps, productivity suite, and native
 * Kickstart/Workbench apps via asl.library).
 *
 * Features:
 *   - Mounted volume quick-jump sidebar (SYS:, RAM:, WORK:, CLOUD:, etc.)
 *   - Quick places (Apps, Documents, Samples, Examples, Prefs, T:)
 *   - Folder-first sorted browsing with file sizes and scrollbar
 *   - Parent, Home, and New Folder buttons
 *   - Wildcard pattern filter supporting both Amiga (#?.ext) and POSIX (*.ext)
 *   - Save mode with editable filename and overwrite confirmation prompt
 *   - Folder-only selection mode
 *   - Full keyboard (Enter/Esc/Up/Down/PgUp/PgDn) and mouse/double-click nav
 */

#include "amigaos68k/amiga_lvo.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline int aix_file_open_dialog(const char *title, const char *init_dir,
                                       const char *pattern,
                                       char *out_path, unsigned long out_cap)
{
    return amiga_wb_open_file_dialog(title, init_dir, pattern, out_path, out_cap);
}

static inline int aix_file_save_dialog(const char *title, const char *init_dir,
                                       const char *init_file, const char *pattern,
                                       char *out_path, unsigned long out_cap)
{
    return amiga_wb_save_file_dialog(title, init_dir, init_file, pattern, out_path, out_cap);
}

static inline int aix_folder_select_dialog(const char *title, const char *init_dir,
                                           char *out_path, unsigned long out_cap)
{
    return amiga_wb_select_folder_dialog(title, init_dir, out_path, out_cap);
}

#ifdef __cplusplus
}
#endif

#endif /* AMIGAOS68K_FILEREQ_H */
