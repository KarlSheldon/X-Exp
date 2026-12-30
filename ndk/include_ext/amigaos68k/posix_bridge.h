#ifndef AMIGAOS68K_POSIX_BRIDGE_H
#define AMIGAOS68K_POSIX_BRIDGE_H

#include "amigaos68k/amiga_lvo.h"

/* Linux/m68k syscall #499 (SYS_AMIGA_LVO) contract for hybrid POSIX/glibc apps:
 *   op=0: OpenLibrary(d2=name_uva, d3=version) -> lib_base
 *   op=1: CloseLibrary(d2=lib_base) -> 0
 *   op=2: CallLVO(d2=lib_base, d3=neg_lvo, d4=regs14_uva, d5=ptr_mask) -> d0
 *   op=3: MountContainer(d2=image_uva, d3=dev_hint_uva, d4=out_dev32_uva) -> 0/-err
 *   op=4: UnmountContainer(d2=dev_uva) -> 0/-err
 *   op=5: DTProbe(d2=path_uva, d3=amiga_dt_info_t_uva) -> 0/-ENOENT
 *   op=6: GetSysBase() -> AbsExecBase
 */
#define SYS_AMIGA_LVO           499L
#define AMIGA_LVO_OPENLIB       0L
#define AMIGA_LVO_CLOSELIB      1L
#define AMIGA_LVO_CALL          2L
#define AMIGA_LVO_MOUNT         3L
#define AMIGA_LVO_UNMOUNT       4L
#define AMIGA_LVO_DTPROBE       5L
#define AMIGA_LVO_SYSBASE       6L
#define AMIGA_LVO_DT_DECODE_MEM 50L
#define AMIGA_LVO_AUD_PLAY      51L
#define AMIGA_LVO_AUD_STOP      52L

/* Shared in/out descriptor for SYS_AMIGA_LVO op 50 (in-memory DataTypes v47.4 decode) */
typedef struct amiga_dt_mem_req {
    char     hint[64];
    uint32_t in_ptr;         /* user VA of compressed file bytes */
    uint32_t in_len;         /* byte length (capped at 4 MiB in kernel) */
    uint32_t out_group;      /* GID_PICTURE / GID_SOUND / GID_ANIMATION / GID_MOVIE / ... */
    char     out_base[24];   /* DataType base name ("gif","svg","tiff","ico","mp3","mp4","ogg","flac","webp","webm") */
    char     out_vcodec[24];
    char     out_acodec[24];
    char     out_title[64];
    char     out_artist[64];
    uint32_t out_w;          /* decoded picture/frame width */
    uint32_t out_h;          /* decoded picture/frame height */
    uint32_t out_orig_w;     /* container video width */
    uint32_t out_orig_h;     /* container video height */
    uint32_t out_fps;
    uint32_t out_duration_ms;
    uint32_t out_frames;     /* number of video/anim frames decoded */
    uint32_t out_pcm_rate;
    uint32_t out_pcm_ch;     /* 1 or 2 */
    uint32_t out_pcm16_frames;
    uint32_t pix_buf;        /* user VA buffer for ARGB32 picture OR packed frames */
    uint32_t pix_cap;        /* byte capacity of pix_buf */
    uint32_t max_frames;     /* max frames to copy into pix_buf */
    uint32_t pcm_buf;        /* user VA buffer for int16_t native BE interleaved PCM */
    uint32_t pcm_cap;        /* byte capacity of pcm_buf */
    uint32_t out_frames_copied;
    uint32_t out_pcm_bytes_copied;
} amiga_dt_mem_req_t;

#endif /* AMIGAOS68K_POSIX_BRIDGE_H */
