#ifndef DATATYPES_DATATYPES_H
#define DATATYPES_DATATYPES_H
#include "exec/types.h"
#include "utility/tagitem.h"
#include "libraries/iffparse.h"

#define GID_SYSTEM    MAKE_ID('s','y','s','t')
#define GID_TEXT      MAKE_ID('t','e','x','t')
#define GID_DOCUMENT  MAKE_ID('d','o','c','u')
#define GID_SOUND     MAKE_ID('s','o','u','n')
#define GID_PICTURE   MAKE_ID('p','i','c','t')
#define GID_ANIMATION MAKE_ID('a','n','i','m')
#define GID_MOVIE     MAKE_ID('m','o','v','i')
#define GID_ARCHIVE   MAKE_ID('a','r','c','h')
#define GID_DISKIMAGE MAKE_ID('d','i','s','k')

#define DT_Dummy       (TAG_USER + 0x1000U)
#define DTA_SourceType (DT_Dummy + 1U)
#define DTA_GroupID    (DT_Dummy + 3U)
#define DTA_Name       (DT_Dummy + 4U)
#define DTA_MemoryPtr  (DT_Dummy + 5U)
#define DTA_MemoryLen  (DT_Dummy + 6U)
#define DTST_FILE      2U
#define DTST_MEMORY    5U

#define PDTA_BitMapHeader (DT_Dummy + 201U)
#define PDTA_BitMap       (DT_Dummy + 202U)
#define PDTA_ARGB32       (DT_Dummy + 203U)
#define PDTA_Width        (DT_Dummy + 204U)
#define PDTA_Height       (DT_Dummy + 205U)
#define TDTA_Buffer       (DT_Dummy + 301U)
#define TDTA_BufferLen    (DT_Dummy + 302U)
#define SDTA_Sample       (DT_Dummy + 401U)
#define SDTA_SampleLength (DT_Dummy + 402U)
#define SDTA_SamplesPerSec (DT_Dummy + 403U)
#define SDTA_PCM16         (DT_Dummy + 404U)
#define SDTA_PCM16Frames   (DT_Dummy + 405U)
#define SDTA_PCM16Channels (DT_Dummy + 406U)
#define ADTA_Frames          (DT_Dummy + 501U)
#define ADTA_FramesPerSecond (DT_Dummy + 502U)
#define ADTA_FrameArray      (DT_Dummy + 503U)
#define MDTA_Width           (DT_Dummy + 601U)
#define MDTA_Height          (DT_Dummy + 602U)
#define MDTA_FPS             (DT_Dummy + 603U)
#define MDTA_VideoFrames     (DT_Dummy + 604U)
#define MDTA_DurationMs      (DT_Dummy + 605U)
#define MDTA_VideoCodec      (DT_Dummy + 606U)
#define MDTA_AudioCodec      (DT_Dummy + 607U)
#define ARDTA_EntryCount     (DT_Dummy + 701U)
#define ARDTA_Entries        (DT_Dummy + 702U)
#define DIDTA_DiskFormat     (DT_Dummy + 801U)
#define DIDTA_Filesystem     (DT_Dummy + 802U)
#define DIDTA_VolumeLabel    (DT_Dummy + 803U)
#define DIDTA_Sectors        (DT_Dummy + 804U)
#define DIDTA_SectorSize     (DT_Dummy + 805U)
#define DIDTA_Partitions     (DT_Dummy + 806U)
#define DIDTA_MountedDev     (DT_Dummy + 807U)
#define MDTA_MidiFormat      (DT_Dummy + 901U)
#define MDTA_MidiTracks      (DT_Dummy + 902U)
#define MDTA_MidiBPM         (DT_Dummy + 903U)
#define MDTA_MidiEvents      (DT_Dummy + 904U)

#define DT_ANIM_MAX_FRAMES  48
#define DT_VIDEO_MAX_BYTES  2400000U
#define DT_AUDIO_MAX_FRAMES 576000U /* up to ~12s @ 48 kHz */

struct DataTypeHeader {
    char  dth_Name[32];
    char  dth_BaseName[24];
    char  dth_Pattern[48];
    ULONG dth_GroupID;
    ULONG dth_ID;
};

struct DataType {
    struct Node dtn_Node;
    struct DataTypeHeader dtn_Header;
};

typedef struct dt_frame {
    ULONG  w, h;
    ULONG *argb;
} dt_frame_t;

typedef struct dt_arc_entry {
    char  name[128];
    ULONG uncomp_size;
    ULONG comp_size;
    UWORD method;
    UBYTE is_dir;
    UBYTE reserved;
    ULONG crc32;
    ULONG data_offset;
} dt_arc_entry_t;

typedef struct dt_pack_item {
    const char  *name;
    const UBYTE *data;
    ULONG        len;
    BOOL         is_dir;
} dt_pack_item_t;

typedef struct dt_object {
    struct DataType dt_Type;
    char   dt_Name[160];
    ULONG  dt_GroupID; /* GID_PICTURE / GID_TEXT / GID_SOUND / GID_ANIMATION / GID_MOVIE / GID_ARCHIVE / GID_DISKIMAGE */
    /* Picture (ILBM / PNG / BMP / JPEG / GIF / WEBP / TGA / PNM / QOI / ICO / PDF) */
    ULONG  pic_w, pic_h;
    ULONG *pic_argb;
    /* Animation / Movie (ANIM / GIF / AVI / MPG / MP4) */
    int    anim_count;
    int    anim_cur;
    dt_frame_t anim_frames[DT_ANIM_MAX_FRAMES];
    ULONG  anim_fps;
    ULONG  orig_w;
    ULONG  orig_h;
    ULONG  duration_ms;
    char   video_codec[24];
    char   audio_codec[24];
    /* Text / AmigaGuide */
    char  *text_buf;
    ULONG  text_len;
    BOOL   is_amigaguide;
    /* Sound (8SVX / WAV / MP3 / MP2 / FLAC / AIFF / AU / Movie audio) */
    UBYTE   *pcm_samples; /* 8-bit unsigned mono normalized for waveform/SDTA_Sample */
    ULONG    pcm_len;
    ULONG    pcm_rate;
    UBYTE    pcm_bits;
    UBYTE    pcm_ch;
    int16_t *pcm16;       /* Optional 16-bit signed interleaved PCM for high-quality playback */
    ULONG    pcm16_frames;
    UBYTE    pcm16_ch;
    char     meta_title[64];
    char     meta_artist[64];
    char     meta_album[64];
    /* Archive (ZIP / 7Z / RAR / GZIP / BZIP2 / XZ / TAR / LHA / LHZ) & DiskImage */
    dt_arc_entry_t *arc_entries;
    int             arc_count;
    char            arc_format[24];
    ULONG           arc_total_uncomp;
    ULONG           arc_total_comp;
    /* Disk Image metadata (ADF / ADZ / HDF / ISO / BIN+CUE / IMG) */
    char            disk_format[24];
    char            disk_fs[24];
    char            disk_label[36];
    ULONG           disk_sectors;
    ULONG           disk_sector_size;
    int             disk_partitions;
    char            mounted_dev[16];
    /* Standard MIDI File (SMF / RMID) */
    UBYTE          *midi_raw;
    ULONG           midi_raw_len;
    UWORD           midi_format;
    UWORD           midi_tracks;
    UWORD           midi_bpm;
    ULONG           midi_events;
    /* EA IFF 85 Header & Metadata (ILBM/8SVX/FTXT/SMUS/ANIM/ACBM/HEAD/WORD) */
    struct BitMapHeader iff_bmhd;
    BOOL            iff_has_bmhd;
    ULONG           iff_camg;
    WORD            iff_grab_x, iff_grab_y;
    UWORD           iff_sprt;
    struct CRange   iff_crng[8];
    int             iff_crng_count;
    char            iff_copyright[64];
    char            iff_anno[96];
    char            iff_fver[64];
    ULONG           iff_chan;    /* 8SVX CHAN: 2=L, 4=R, 6=Stereo */
    LONG            iff_pan;     /* 8SVX PAN: Fixed 16.16 */
    LONG            iff_volume;  /* 8SVX VHDR volume Fixed 16.16 */
    ULONG           iff_oneshot;
    ULONG           iff_repeat;
    UBYTE           iff_octaves;
    UBYTE           iff_is_container; /* 1=LIST, 2=CAT */
    UWORD           iff_pad;
} dt_object_t;

void datatypes_init(void);
int  datatypes_refresh(const char *dir);
int  datatypes_count(void);
const struct DataType *datatypes_get(int idx);
struct DataType *ObtainDataTypeA(ULONG type, APTR handle, const struct TagItem *attrs);
void ReleaseDataType(struct DataType *dt);
dt_object_t *NewDTObjectA(const char *name, const struct TagItem *attrs);
dt_object_t *dt_open_memory(const char *name, const UBYTE *buf, ULONG len);
void DisposeDTObject(dt_object_t *dto);
ULONG GetDTAttrsA(dt_object_t *dto, struct TagItem *attrs);
void dt_play_sound(const dt_object_t *dto);
void dt_stop_sound(void);

/* Shared clean-room helpers */
int   dt_inflate_raw(const UBYTE *src, ULONG slen, UBYTE *dst, ULONG dcap, ULONG *out_len);
int   dt_deflate_raw(const UBYTE *in, ULONG in_len, UBYTE **out, ULONG *out_len);
int   dt_gzip_decompress(const UBYTE *d, ULONG len, UBYTE **out_buf, ULONG *out_len, char *fname, size_t fn_sz);
int   dt_bzip2_decompress(const UBYTE *d, ULONG len, UBYTE **out_buf, ULONG *out_len);
int   dt_xz_decompress(const UBYTE *d, ULONG len, UBYTE **out_buf, ULONG *out_len);
ULONG dt_crc32(const UBYTE *data, ULONG len);
void  dt_scale_argb_fit(const ULONG *src, ULONG sw, ULONG sh, ULONG max_w, ULONG max_h,
                        ULONG **out_px, ULONG *out_w, ULONG *out_h);
void  dt_ycbcr_to_argb_fit(const UBYTE *y_plane, ULONG y_stride,
                           const UBYTE *u_plane, const UBYTE *v_plane, ULONG uv_stride,
                           ULONG w, ULONG h, BOOL is_420,
                           ULONG **out_px, ULONG *out_w, ULONG *out_h);
int   dt_push_video_frame(dt_object_t *out, ULONG *argb, ULONG w, ULONG h, ULONG *used_bytes);
void  dt_pcm16_set(dt_object_t *out, const int16_t *pcm, ULONG frames, ULONG rate, UBYTE ch, BOOL force_16bit);

/* Individual clean-room decoders (also directly testable) */
int dt_decode_ilbm(const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_bmp (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_png (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_jpeg(const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_jpeg_opts(const UBYTE *data, ULONG len, dt_object_t *out, BOOL allow_default_dht);
int dt_decode_gif (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_webp(const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_tga (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_pnm (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_qoi (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_ico (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_pdf (const UBYTE *data, ULONG len, dt_object_t *out);

int dt_decode_8svx(const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_wav (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_mp3 (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_mp2 (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_flac(const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_aiff(const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_au  (const UBYTE *data, ULONG len, dt_object_t *out);

int dt_decode_anim(const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_avi (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_mpg (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_mp4 (const UBYTE *data, ULONG len, dt_object_t *out);

int dt_decode_zip  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_7z   (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_gzip (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_tar  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_lha  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_lhz  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_rar  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_bzip2(const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_xz   (const UBYTE *data, ULONG len, dt_object_t *out);

/* Clean-room disk image DataType APIs (implemented in filesystems/modules/dt_diskimage.c) */
int dt_decode_diskimage(const UBYTE *d, ULONG len, const char *filename, dt_object_t *out);
int dt_diskimage_extract_all(const UBYTE *d, ULONG len, const char *filename, const char *dest_dir, int *out_files);

/* Clean-room archive extraction, single-member read & creation APIs */
int dt_archive_extract_all(const char *arc_path, const char *dest_dir, int *out_files, char *err_buf, size_t err_sz);
int dt_archive_extract_mem(const UBYTE *data, ULONG len, const char *name_hint, const char *dest_dir,
                           int *out_files, char *err_buf, size_t err_sz);
int dt_archive_read_entry_mem(const UBYTE *arc, ULONG arc_len, const char *fmt_hint,
                              const char *entry_name, UBYTE **out_buf, ULONG *out_len);
int dt_archive_create(const char *format, const dt_pack_item_t *items, int count,
                      UBYTE **out_buf, ULONG *out_len);
int dt_zip_create(const char *zip_path, const char *const *in_paths, int n_paths, char *err_buf, size_t err_sz);

/* Codec internal helper exported between dt_audio_codecs.c & dt_video_codecs.c */
int dt_decode_ima_adpcm_wav(const UBYTE *src, ULONG slen, UWORD ch, UWORD block_align,
                            ULONG rate, dt_object_t *out);

/* Clean-room Web Format DataTypes (implemented in kickstart/libs/datatypes_web.c) */
int dt_decode_html  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_css   (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_js    (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_json  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_xml   (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_svg   (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_woff  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_woff2 (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_ogg   (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_webm  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_brotli(const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_wasm  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_mhtml   (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_markdown(const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_office  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_sqlite  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_csv     (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_yaml    (const UBYTE *data, ULONG len, dt_object_t *out);

/* Clean-room Retro Platform DataTypes (kickstart/libs/dt_retro_platforms.c) */
/* Amiga (10) */
int dt_decode_acbm        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_amiga_icon  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_ftxt        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_mod         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_16sv        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_dms         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_xpk         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_hunk        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_amigafont   (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_smus_dr2d   (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_head        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_word        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_pref        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_iff_container(const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
/* Atari (8) */
int dt_decode_degas       (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_neo         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_gemimg      (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_ym          (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_atarist_disk(const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_decode_atr         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_tos         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_atari_arc   (const UBYTE *data, ULONG len, dt_object_t *out);
/* Apple Mac (9) */
int dt_decode_pict        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_macpaint    (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_icns        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_caf         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_macbin      (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_dmg         (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_decode_macho       (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_plist       (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_rsrc        (const UBYTE *data, ULONG len, dt_object_t *out);
/* Commodore (7) */
int dt_decode_koala       (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_sid         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_d64         (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_decode_t64         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_c64prg      (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_decode_petscii     (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_cbm_arc     (const UBYTE *data, ULONG len, dt_object_t *out);
/* Retro disk & archive extraction hooks */
int dt_retro_disk_extract (const UBYTE *d, ULONG len, const char *filename, const char *dest_dir, int *out_files);
int dt_retro_arc_extract  (const UBYTE *d, ULONG len, const char *name_hint, const char *dest_dir, int *out_files);

/* Clean-room MS-DOS / Windows / Linux Platform DataTypes (kickstart/libs/dt_pc_unix_platforms.c) */
/* MS-DOS (7) */
int dt_decode_pcx         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_fli         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_voc         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_ansi        (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_decode_dosexe      (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_decode_dbf         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_dos_arc     (const UBYTE *data, ULONG len, dt_object_t *out);
/* MS Windows (7) */
int dt_decode_tiff        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_cur_ani     (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_wmf_emf     (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_pe          (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_ole2        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_winmeta     (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_decode_vhd         (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
/* Linux / UNIX (7) */
int dt_decode_xpm_xbm     (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_decode_elf         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_deb_ar      (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_decode_rpm         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_cpio        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_zstd_lz4    (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_linux_doc   (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
/* PC/UNIX archive extraction hook */
int dt_pcunix_arc_extract (const UBYTE *d, ULONG len, const char *name_hint, const char *dest_dir, int *out_files);

/* Clean-room Aminet util/dtype DataTypes v47.5 (kickstart/libs/dt_aminet_gfx.c) - 32 decoders */
int dt_decode_faxx        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_deep        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_rgfx        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_rgbx        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_yuvn        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_nail        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_iffpbm      (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_reko        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_psd         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_dds         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_sunraster   (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_sgi         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_qrt         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_msp         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_wbmp        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_zxscr       (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_riscossprite(const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_ql          (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_decode_palmimg     (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_pcd         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_jp2         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_avif        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_heic        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_jxl         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_cr2         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_wpg         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_bescreen    (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_dxf         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_xfig        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_amf         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_postscript  (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_vtx         (const UBYTE *data, ULONG len, dt_object_t *out);

/* Clean-room Aminet util/dtype DataTypes v47.5 (kickstart/libs/dt_aminet_media.c) - 22 decoders */
int dt_decode_qoa         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_wavpack     (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_amr         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_aac         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_bonk        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_aud         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_smp         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_tx16w       (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_hsn         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_macsnd      (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_rsnd        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_cdxl        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_film        (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_mng         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_dfa         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_binary      (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_decode_directory   (const char *path, dt_object_t *out);
int dt_decode_docdt       (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_decode_lzx         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_catalog     (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_ttf         (const UBYTE *data, ULONG len, dt_object_t *out);
int dt_decode_script      (const UBYTE *data, ULONG len, const char *name, dt_object_t *out);
int dt_lzx_extract        (const UBYTE *d, ULONG len, const char *dest_dir, int *out_files);

#endif
