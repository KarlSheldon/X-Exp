#include "aerion.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *aerion_dt_group_name(uint32_t gid) {
    switch (gid) {
        case AE_GID_PICTURE:  return "PICTURE";
        case AE_GID_TEXT:     return "TEXT";
        case AE_GID_DOCUMENT: return "DOCUMENT";
        case AE_GID_SOUND:    return "SOUND";
        case AE_GID_MUSIC:    return "MUSIC";
        case AE_GID_INSTR:    return "INSTRUMENT";
        case AE_GID_ANIM:     return "ANIM";
        case AE_GID_MOVIE:    return "MOVIE";
        case AE_GID_SYSTEM:   return "SYSTEM";
        default:              return "DATA";
    }
}

static uint32_t dt_infer_group_from_mime(const char *mime, const char *name) {
    if (mime) {
        if (strncmp(mime, "image/", 6) == 0) return AE_GID_PICTURE;
        if (strncmp(mime, "audio/", 6) == 0) return AE_GID_SOUND;
        if (strncmp(mime, "text/", 5) == 0)  return AE_GID_TEXT;
        if (strstr(mime, "pdf"))             return AE_GID_DOCUMENT;
    }
    if (name) {
        const char *dot = strrchr(name, '.');
        if (dot) {
            if (strcasecmp(dot, ".png") == 0 || strcasecmp(dot, ".jpg") == 0 ||
                strcasecmp(dot, ".jpeg") == 0 || strcasecmp(dot, ".gif") == 0 ||
                strcasecmp(dot, ".bmp") == 0 || strcasecmp(dot, ".iff") == 0 ||
                strcasecmp(dot, ".ilbm") == 0 || strcasecmp(dot, ".svg") == 0 ||
                strcasecmp(dot, ".webp") == 0 || strcasecmp(dot, ".tif") == 0 ||
                strcasecmp(dot, ".tiff") == 0 || strcasecmp(dot, ".ico") == 0) {
                return AE_GID_PICTURE;
            }
            if (strcasecmp(dot, ".wav") == 0 || strcasecmp(dot, ".mp3") == 0 ||
                strcasecmp(dot, ".flac") == 0 || strcasecmp(dot, ".ogg") == 0 ||
                strcasecmp(dot, ".8svx") == 0 || strcasecmp(dot, ".aiff") == 0) {
                return AE_GID_SOUND;
            }
            if (strcasecmp(dot, ".pdf") == 0 || strcasecmp(dot, ".guide") == 0) {
                return AE_GID_DOCUMENT;
            }
            if (strcasecmp(dot, ".txt") == 0 || strcasecmp(dot, ".md") == 0 ||
                strcasecmp(dot, ".c") == 0 || strcasecmp(dot, ".h") == 0 ||
                strcasecmp(dot, ".rexx") == 0 || strcasecmp(dot, ".vcf") == 0) {
                return AE_GID_TEXT;
            }
        }
    }
    return AE_GID_SYSTEM;
}

void aerion_dt_probe_attach(aerion_attach_t *att) {
    if (!att || !att->used) return;
    if (att->probed) return;
    att->probed = true;
    memset(&att->dt_info, 0, sizeof(att->dt_info));
    if (att->path[0] && amiga_dt_probe(att->path, &att->dt_info) == 0 && att->dt_info.group_id != 0) {
        const char *gn = aerion_dt_group_name(att->dt_info.group_id);
        if (att->dt_info.group_id == AE_GID_PICTURE && att->dt_info.w > 0 && att->dt_info.h > 0) {
            snprintf(att->dt_summary, sizeof(att->dt_summary), "%s (%s) %ux%u",
                     att->dt_info.base_name[0] ? att->dt_info.base_name : "image",
                     gn, (unsigned)att->dt_info.w, (unsigned)att->dt_info.h);
        } else if (att->dt_info.group_id == AE_GID_SOUND && att->dt_info.pcm_rate > 0) {
            snprintf(att->dt_summary, sizeof(att->dt_summary), "%s (%s) %uHz",
                     att->dt_info.base_name[0] ? att->dt_info.base_name : "sound",
                     gn, (unsigned)att->dt_info.pcm_rate);
        } else {
            snprintf(att->dt_summary, sizeof(att->dt_summary), "%s (%s)",
                     att->dt_info.base_name[0] ? att->dt_info.base_name : "datatype", gn);
        }
        return;
    }
    att->dt_info.group_id = dt_infer_group_from_mime(att->mime, att->filename);
    snprintf(att->dt_summary, sizeof(att->dt_summary), "%s (%s)",
             att->mime[0] ? att->mime : "binary",
             aerion_dt_group_name(att->dt_info.group_id));
}

static uint32_t *scale_argb_box(const uint32_t *src, int sw, int sh,
                                int max_w, int max_h, int *out_w, int *out_h) {
    if (!src || sw <= 0 || sh <= 0 || max_w <= 0 || max_h <= 0) return NULL;
    int dw = sw;
    int dh = sh;
    if (dw > max_w) { dh = (dh * max_w) / dw; dw = max_w; }
    if (dh > max_h) { dw = (dw * max_h) / dh; dh = max_h; }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    uint32_t *dst = (uint32_t *)malloc((size_t)dw * (size_t)dh * 4U);
    if (!dst) return NULL;
    for (int y = 0; y < dh; y++) {
        int sy = (y * sh) / dh;
        if (sy >= sh) sy = sh - 1;
        const uint32_t *srow = src + sy * sw;
        uint32_t *drow = dst + y * dw;
        for (int x = 0; x < dw; x++) {
            int sx = (x * sw) / dw;
            if (sx >= sw) sx = sw - 1;
            drow[x] = srow[sx];
        }
    }
    *out_w = dw;
    *out_h = dh;
    return dst;
}

int aerion_dt_decode_attach(aerion_attach_t *att, int max_w, int max_h) {
    if (!att || !att->used) return -1;
    aerion_dt_probe_attach(att);
    if (att->decoded &&
        ((att->preview_argb && att->preview_w > 0) ||
         (att->preview_text && att->preview_text_len > 0))) {
        return 0;
    }
    if (!att->path[0]) return -1;
    uint32_t gid = att->dt_info.group_id;

    if (gid == AE_GID_PICTURE || gid == AE_GID_ANIM) {
        size_t max_bytes = 512U * 512U * 4U;
        uint32_t *raw = (uint32_t *)malloc(max_bytes);
        if (!raw) return -1;
        amiga_dt_info_t info;
        memset(&info, 0, sizeof(info));
        int rc = amiga_dt_decode_argb(att->path, &info, raw, (unsigned long)max_bytes);
        if (rc == 0 && info.w > 0 && info.h > 0) {
            if (att->preview_argb) free(att->preview_argb);
            att->dt_info = info;
            att->preview_argb = scale_argb_box(raw, (int)info.w, (int)info.h,
                                               max_w, max_h, &att->preview_w, &att->preview_h);
            att->decoded = (att->preview_argb != NULL);
            snprintf(att->dt_summary, sizeof(att->dt_summary), "%s (PICTURE) %ux%u",
                     info.base_name[0] ? info.base_name : "picture",
                     (unsigned)info.w, (unsigned)info.h);
            free(raw);
            return att->decoded ? 0 : -1;
        }
        free(raw);
    }

    if (gid == AE_GID_TEXT || gid == AE_GID_DOCUMENT || gid == AE_GID_SYSTEM) {
        size_t tcap = 8192U;
        char *tbuf = (char *)calloc(1, tcap);
        if (!tbuf) return -1;
        amiga_dt_info_t info;
        memset(&info, 0, sizeof(info));
        int rc = amiga_dt_decode_text(att->path, &info, tbuf, (unsigned long)(tcap - 1U));
        if (rc == 0 && tbuf[0]) {
            if (att->preview_text) free(att->preview_text);
            att->preview_text = tbuf;
            att->preview_text_len = strlen(tbuf);
            att->decoded = true;
            if (info.group_id) att->dt_info = info;
            return 0;
        }
        /* Fallback direct file read for plain text / vCard / source */
        FILE *f = fopen(att->path, "rb");
        if (f) {
            size_t got = fread(tbuf, 1, tcap - 1U, f);
            fclose(f);
            if (got > 0) {
                tbuf[got] = '\0';
                if (att->preview_text) free(att->preview_text);
                att->preview_text = tbuf;
                att->preview_text_len = got;
                att->decoded = true;
                return 0;
            }
        }
        free(tbuf);
    }

    if (gid == AE_GID_SOUND || gid == AE_GID_MUSIC) {
        att->decoded = true;
        return 0;
    }

    return -1;
}

void aerion_dt_free_attach(aerion_attach_t *att) {
    if (!att) return;
    if (att->preview_argb) { free(att->preview_argb); att->preview_argb = NULL; }
    if (att->preview_text) { free(att->preview_text); att->preview_text = NULL; }
    att->preview_w = att->preview_h = 0;
    att->preview_text_len = 0;
    att->decoded = false;
}

void aerion_dt_free_all(aerion_app_t *app) {
    if (!app) return;
    for (int i = 0; i < AERION_MAX_MSGS; i++) {
        for (int a = 0; a < AERION_MAX_ATTACH; a++) {
            aerion_dt_free_attach(&app->msgs[i].attach[a]);
        }
    }
}

int aerion_dt_play_audio(aerion_app_t *app, int msg_idx, int att_idx) {
    if (!app || msg_idx < 0 || msg_idx >= AERION_MAX_MSGS) return -1;
    if (att_idx < 0 || att_idx >= AERION_MAX_ATTACH) return -1;
    aerion_attach_t *att = &app->msgs[msg_idx].attach[att_idx];
    if (!att->used || !att->path[0]) return -1;
    FILE *f = fopen(att->path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 44 || sz > 262144) { fclose(f); return -1; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return -1; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    /* Parse standard PCM WAV header if present */
    uint8_t *pcm = buf;
    unsigned long pcm_len = (unsigned long)got;
    unsigned long rate = 11025UL;
    if (got >= 44 && memcmp(buf, "RIFF", 4) == 0 && memcmp(buf + 8, "WAVE", 4) == 0) {
        rate = (unsigned long)buf[24] | ((unsigned long)buf[25] << 8) |
               ((unsigned long)buf[26] << 16) | ((unsigned long)buf[27] << 24);
        if (rate < 4000 || rate > 48000) rate = 11025UL;
        pcm = buf + 44;
        pcm_len = (unsigned long)(got - 44);
    }
    int rc = amiga_audio_ctl(0, pcm, pcm_len, rate);
    free(buf);
    if (rc == 0) {
        app->audio_playing = true;
        app->audio_att_msg = msg_idx;
        app->audio_att_idx = att_idx;
        snprintf(app->status, sizeof(app->status), "Playing audio attachment: %s (%lu Hz)", att->filename, rate);
    } else {
        snprintf(app->status, sizeof(app->status), "Audio DataType queued: %s", att->filename);
    }
    return rc;
}

void aerion_dt_stop_audio(aerion_app_t *app) {
    (void)amiga_audio_ctl(1, NULL, 0, 0);
    if (app) {
        app->audio_playing = false;
        app->audio_att_msg = -1;
        app->audio_att_idx = -1;
    }
}

int aerion_dt_open_external(const aerion_attach_t *att) {
    if (!att || !att->used || !att->path[0]) return -1;
    return amiga_wb_open_file(att->path);
}

int aerion_dt_save_to_downloads(const aerion_attach_t *att, char *saved_path, size_t cap) {
    if (!att || !att->used || !att->path[0]) return -1;
    char ddir[160];
    ddir[0] = '\0';
    if (amiga_downloads_get_dir(ddir, sizeof(ddir), 1) != 0 || !ddir[0]) {
        snprintf(ddir, sizeof(ddir), "/ram");
    }
    char dst[256];
    snprintf(dst, sizeof(dst), "%s/%s", ddir, att->filename[0] ? att->filename : "attachment.bin");
    FILE *fi = fopen(att->path, "rb");
    if (!fi) return -1;
    FILE *fo = fopen(dst, "wb");
    if (!fo) { fclose(fi); return -1; }
    uint8_t tmp[4096];
    size_t n;
    while ((n = fread(tmp, 1, sizeof(tmp), fi)) > 0) {
        fwrite(tmp, 1, n, fo);
    }
    fclose(fi);
    fclose(fo);
    if (saved_path && cap > 0) snprintf(saved_path, cap, "%s", dst);
    return 0;
}
