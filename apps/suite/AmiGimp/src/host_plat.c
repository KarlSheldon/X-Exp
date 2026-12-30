#ifndef __AMIGA__

#include "ag.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *s_host_clip[10] = { NULL };
static size_t   s_host_clip_len[10] = { 0 };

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

int ag_plat_run(AgApp *app)
{
    app->plat_clip_write = host_clip_write;
    app->plat_clip_read  = host_clip_read;

    ag_render_app(app);
    printf("AmiGimp %s host build ready (%dx%d workspace rendered, %dx%d image, %d layers).\n",
           AG_VERSION, app->fb_w, app->fb_h, app->img.w, app->img.h, app->img.layer_count);
    return 0;
}

#endif /* !__AMIGA__ */
