#ifndef AMIGAWEB_MEDIA_H
#define AMIGAWEB_MEDIA_H

#include "aw_common.h"

/* 68k-optimized image decoders & animation helpers (aw_media.c) */
int  aw_dec_webp_fast(const uint8_t *d, size_t len, uint32_t **out, int *ow, int *oh);
int  aw_dec_webp_anim(const uint8_t *d, size_t len, aw_anim_frame_t **out_frames, int *out_count, int *out_w, int *out_h);
int  aw_dec_gif_anim(const uint8_t *d, size_t len, aw_anim_frame_t **out_frames, int *out_count, int *out_w, int *out_h);
int  aw_dec_tiff(const uint8_t *d, size_t len, uint32_t **out, int *ow, int *oh);
int  aw_dec_ico(const uint8_t *d, size_t len, uint32_t **out, int *ow, int *oh);
int  aw_gunzip_bytes(const uint8_t *d, size_t len, uint8_t **out, size_t *out_len);

/* Kickstart datatypes.library v47.4 bridge (exposes all 113 DataTypes to AmigaWeb) */
int  aw_dt_decode_picture_mem(const char *hint, const uint8_t *data, size_t len,
                              uint32_t **out_argb, int *out_w, int *out_h);
int  aw_dt_decode_media_mem(const char *hint, const uint8_t *data, size_t len, aw_media_slot_t *slot);

/* Native 68k WebM EBML/Matroska demuxer + VP8 keyframe decoder (via libwebpdecoder) */
int  aw_webm_decode_mem(const uint8_t *data, size_t len, aw_media_slot_t *slot);

/* Unified HTML5 media loader (MP3, FLAC, OGG, WAV, 8SVX, MP4, AVI, MPG, WebM) */
int  aw_media_load_bytes(const char *url_hint, const uint8_t *data, size_t len, aw_media_slot_t *slot);
void aw_media_slot_free(aw_media_slot_t *slot);
void aw_tab_clear_media(aw_tab_t *tab);

/* Playback & AUDIO: output */
void aw_media_play_pcm_async(const aw_media_slot_t *slot);
void aw_media_stop_audio(void);
bool aw_media_tick(aw_app_t *app, uint32_t now_ms);
bool aw_anim_tick(aw_app_t *app, uint32_t now_ms);

/* Animated image cache helper */
int  aw_img_cache_put_anim(aw_app_t *app, const char *key, aw_anim_frame_t *frames,
                           int count, int w, int h);

#endif /* AMIGAWEB_MEDIA_H */
