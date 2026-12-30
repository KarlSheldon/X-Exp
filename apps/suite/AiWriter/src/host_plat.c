#ifndef __AMIGA__

#include "fw.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

void fw_plat_get_datetime(char *date_out, size_t dcap, char *time_out, size_t tcap)
{
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (tm) {
        if (date_out && dcap) strftime(date_out, dcap, "%m/%d/%Y", tm);
        if (time_out && tcap) strftime(time_out, tcap, "%H:%M", tm);
    } else {
        if (date_out && dcap) fw_strlcpy(date_out, FW_DATE, dcap);
        if (time_out && tcap) fw_strlcpy(time_out, "12:00", tcap);
    }
}

int fw_plat_file_exists(const char *path)
{
    struct stat st;
    if (!path || !*path) return 0;
    return stat(path, &st) == 0;
}

int fw_plat_backup_file(const char *path)
{
    char bak[300];
    FILE *src, *dst;
    uint8_t buf[4096];
    size_t n;
    if (!path || !*path) return 0;
    snprintf(bak, sizeof(bak), "%s.BAK", path);
    src = fopen(path, "rb");
    if (!src) return 0;
    dst = fopen(bak, "wb");
    if (!dst) { fclose(src); return 0; }
    while ((n = fread(buf, 1, sizeof(buf), src)) > 0) fwrite(buf, 1, n, dst);
    fclose(dst);
    fclose(src);
    return 1;
}

int fw_plat_list_dir(const char *dir, FwDirEntry *out, int max_out)
{
    DIR *d;
    struct dirent *de;
    int cnt = 0;
    if (!out || max_out <= 0) return 0;
    d = opendir(dir && *dir ? dir : ".");
    if (!d) return 0;
    while (cnt < max_out && (de = readdir(d)) != NULL) {
        char full[512];
        struct stat st;
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        snprintf(full, sizeof(full), "%s/%s", dir && *dir ? dir : ".", de->d_name);
        fw_strlcpy(out[cnt].name, de->d_name, sizeof(out[cnt].name));
        out[cnt].is_dir = 0;
        out[cnt].size = 0;
        if (stat(full, &st) == 0) {
            out[cnt].is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
            out[cnt].size = (uint32_t)st.st_size;
        }
        cnt++;
    }
    closedir(d);
    return cnt;
}

int fw_plat_parse_workbench(void *wbstartup, FwOptions *opts, FwPrefs *prefs)
{
    (void)wbstartup; (void)opts; (void)prefs;
    return 0;
}

int fw_plat_file_dialog(FwApp *app, int save_mode, const char *title,
                        const char *init_dir, char *out_path, size_t out_cap)
{
    (void)app; (void)save_mode; (void)title; (void)init_dir; (void)out_path; (void)out_cap;
    return -1; /* use built-in requester on host */
}

int fw_plat_run_gui(FwApp *app)
{
    fw_render(app);
    printf("AiWriter host build: rendered %dx%d frame (use --dump <out.ppm> to inspect).\n",
           app->win_w, app->win_h);
    return 0;
}

typedef struct HostClipSlot {
    uint8_t *data;
    size_t   len;
} HostClipSlot;

static HostClipSlot g_host_clip[10];

int fw_plat_clip_write(int unit, const uint8_t *iff_data, size_t iff_len)
{
    const char *env_path = getenv("AIWITER_CLIP_FILE");
    if (unit < 0 || unit > 9) unit = 0;
    free(g_host_clip[unit].data);
    g_host_clip[unit].data = NULL;
    g_host_clip[unit].len = 0;
    if (!iff_data || iff_len == 0) return 1;
    g_host_clip[unit].data = (uint8_t *)malloc(iff_len);
    if (!g_host_clip[unit].data) return 0;
    memcpy(g_host_clip[unit].data, iff_data, iff_len);
    g_host_clip[unit].len = iff_len;
    if (env_path && env_path[0] && unit == 0) {
        FILE *fp = fopen(env_path, "wb");
        if (fp) { fwrite(iff_data, 1, iff_len, fp); fclose(fp); }
    }
    return 1;
}

int fw_plat_clip_read(int unit, uint8_t **out_iff, size_t *out_len)
{
    const char *env_path = getenv("AIWITER_CLIP_FILE");
    if (!out_iff || !out_len) return 0;
    *out_iff = NULL;
    *out_len = 0;
    if (unit < 0 || unit > 9) unit = 0;
    if (g_host_clip[unit].data && g_host_clip[unit].len > 0) {
        uint8_t *cp = (uint8_t *)malloc(g_host_clip[unit].len);
        if (!cp) return 0;
        memcpy(cp, g_host_clip[unit].data, g_host_clip[unit].len);
        *out_iff = cp;
        *out_len = g_host_clip[unit].len;
        return 1;
    }
    if (env_path && env_path[0] && unit == 0) {
        FILE *fp = fopen(env_path, "rb");
        if (fp) {
            long sz;
            fseek(fp, 0, SEEK_END);
            sz = ftell(fp);
            fseek(fp, 0, SEEK_SET);
            if (sz > 0 && sz <= 8 * 1024 * 1024) {
                uint8_t *buf = (uint8_t *)malloc((size_t)sz);
                if (buf && fread(buf, 1, (size_t)sz, fp) == (size_t)sz) {
                    fclose(fp);
                    *out_iff = buf;
                    *out_len = (size_t)sz;
                    return 1;
                }
                free(buf);
            }
            fclose(fp);
        }
    }
    return 0;
}

int fw_plat_clip_inspect(int unit, char *form_id_out, size_t *size_out)
{
    const uint8_t *data = NULL;
    size_t len = 0;
    uint8_t *tmp = NULL;
    if (form_id_out) form_id_out[0] = '\0';
    if (size_out) *size_out = 0;
    if (unit < 0 || unit > 9) unit = 0;
    if (g_host_clip[unit].data && g_host_clip[unit].len >= 12) {
        data = g_host_clip[unit].data;
        len = g_host_clip[unit].len;
    } else if (unit == 0 && fw_plat_clip_read(0, &tmp, &len) && tmp && len >= 12) {
        data = tmp;
    }
    if (!data || len < 12 || memcmp(data, "FORM", 4) != 0) {
        free(tmp);
        return 0;
    }
    if (form_id_out) {
        form_id_out[0] = (char)data[8];
        form_id_out[1] = (char)data[9];
        form_id_out[2] = (char)data[10];
        form_id_out[3] = (char)data[11];
        form_id_out[4] = '\0';
    }
    if (size_out) *size_out = len;
    free(tmp);
    return 1;
}

void fw_plat_clip_clear(int unit)
{
    if (unit < 0 || unit > 9) unit = 0;
    free(g_host_clip[unit].data);
    g_host_clip[unit].data = NULL;
    g_host_clip[unit].len = 0;
}

int fw_plat_dt_probe(const char *path, char *group_out, size_t gcap, char *name_out, size_t ncap)
{
    (void)path;
    if (group_out && gcap) group_out[0] = '\0';
    if (name_out && ncap) name_out[0] = '\0';
    return 0;
}

int fw_plat_dt_load_picture(const char *path, uint32_t **out_argb, int *out_w, int *out_h)
{
    (void)path; (void)out_argb; (void)out_w; (void)out_h;
    return 0;
}

int fw_plat_dt_load_text(const char *path, char **out_text, size_t *out_len)
{
    (void)path; (void)out_text; (void)out_len;
    return 0;
}

int fw_plat_dt_clip_picture(int unit, uint32_t **out_argb, int *out_w, int *out_h)
{
    (void)unit; (void)out_argb; (void)out_w; (void)out_h;
    return 0;
}

int fw_plat_arexx_set_var(FwApp *app, const char *name, const char *val)
{
    (void)app; (void)name; (void)val;
    return 0;
}

int fw_plat_arexx_get_var(FwApp *app, const char *name, char *out, size_t cap)
{
    (void)app; (void)name;
    if (out && cap) out[0] = '\0';
    return 0;
}

int fw_plat_arexx_launch(FwApp *app, const char *script_or_cmd, int is_string)
{
    (void)app; (void)script_or_cmd; (void)is_string;
    return 0;
}

void fw_plat_arexx_window_op(FwApp *app, int op)
{
    (void)app; (void)op;
}

void fw_plat_shutdown(void)
{
    int i;
    for (i = 0; i < 10; i++) {
        free(g_host_clip[i].data);
        g_host_clip[i].data = NULL;
        g_host_clip[i].len = 0;
    }
}

#endif /* !__AMIGA__ */
