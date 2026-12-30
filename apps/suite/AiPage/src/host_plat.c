#ifndef __AMIGA__

#include "ap.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* Host (Linux/POSIX) platform backend for CLI exports, headless rendering, and automated tests */

static uint8_t *s_host_clip[10] = { NULL };
static size_t   s_host_clip_len[10] = { 0 };

int fw_plat_list_dir(const char *dir, FwDirEntry *entries, int max_entries)
{
    DIR *dp;
    struct dirent *de;
    int cnt = 0;
    if (!dir || !entries || max_entries <= 0) return 0;
    dp = opendir(dir);
    if (!dp) return 0;
    while ((de = readdir(dp)) != NULL && cnt < max_entries) {
        char full[512];
        struct stat st;
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        fw_strlcpy(entries[cnt].name, de->d_name, sizeof(entries[cnt].name));
        snprintf(full, sizeof(full), "%s/%s", dir, de->d_name);
        if (stat(full, &st) == 0) {
            entries[cnt].is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
            entries[cnt].size   = (long)st.st_size;
        } else {
            entries[cnt].is_dir = 0;
            entries[cnt].size   = 0;
        }
        cnt++;
    }
    closedir(dp);
    return cnt;
}

static int host_clip_write(int unit, const uint8_t *data, size_t len)
{
    if (unit < 0 || unit > 9 || !data || len == 0) return 0;
    free(s_host_clip[unit]);
    s_host_clip[unit] = (uint8_t *)malloc(len);
    if (!s_host_clip[unit]) { s_host_clip_len[unit] = 0; return 0; }
    memcpy(s_host_clip[unit], data, len);
    s_host_clip_len[unit] = len;
    return 1;
}

static int host_clip_read(int unit, uint8_t **out, size_t *out_len)
{
    if (unit < 0 || unit > 9 || !out || !out_len) return 0;
    *out = NULL; *out_len = 0;
    if (!s_host_clip[unit] || s_host_clip_len[unit] == 0) return 0;
    *out = (uint8_t *)malloc(s_host_clip_len[unit]);
    if (!*out) return 0;
    memcpy(*out, s_host_clip[unit], s_host_clip_len[unit]);
    *out_len = s_host_clip_len[unit];
    return 1;
}

static void host_get_date_str(char *buf, size_t cap)
{
    time_t now = time(NULL);
    struct tm *tmv = localtime(&now);
    if (tmv) strftime(buf, cap, "%d-%b-%Y", tmv);
    else fw_strlcpy(buf, AP_DATE, cap);
}

int ap_plat_run(ApApp *app)
{
    app->plat_clip_write   = host_clip_write;
    app->plat_clip_read    = host_clip_read;
    app->plat_get_date_str = host_get_date_str;

    /* On host build, render one WYSIWYG frame and exit cleanly */
    ap_render_app(app);
    printf("AiPage %s host build ready (%dx%d framebuffer rendered, %d pages, %d fonts).\n",
           AP_VERSION, app->fb_w, app->fb_h, app->doc.page_count, fw_fonts_count());
    return 0;
}

#endif /* !__AMIGA__ */
