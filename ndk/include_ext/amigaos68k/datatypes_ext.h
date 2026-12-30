#ifndef AMIGAOS68K_DATATYPES_EXT_H
#define AMIGAOS68K_DATATYPES_EXT_H

/* AmigaOS68k DataTypes v47.2 extensions: Modern Media, Archives & Disk Images. */
#ifndef GID_ARCHIVE
#define GID_ARCHIVE   0x61726368UL /* 'arch' */
#endif
#ifndef GID_DISKIMAGE
#define GID_DISKIMAGE 0x6469736BUL /* 'disk' */
#endif

/* Extended DiskImage attributes queried via GetDTAttrsA() (relative to DTA_Dummy 0x80001000) */
#ifndef DIDTA_DiskFormat
#define DIDTA_DiskFormat  (0x80001000UL + 0x200UL)
#define DIDTA_Filesystem  (0x80001000UL + 0x201UL)
#define DIDTA_VolumeLabel (0x80001000UL + 0x202UL)
#define DIDTA_Sectors     (0x80001000UL + 0x203UL)
#define DIDTA_SectorSize  (0x80001000UL + 0x204UL)
#define DIDTA_Partitions  (0x80001000UL + 0x205UL)
#define DIDTA_MountedDev  (0x80001000UL + 0x206UL)
#endif

/* Extended Media / Picture / Memory DataType tags for direct AmigaWeb & app access */
#ifndef DT_EXT_Dummy
#define DT_EXT_Dummy        0x80001000UL
#endif
#ifndef DTA_MemoryPtr
#define DTA_MemoryPtr       (DT_EXT_Dummy + 5UL)
#define DTA_MemoryLen       (DT_EXT_Dummy + 6UL)
#define PDTA_ARGB32         (DT_EXT_Dummy + 203UL)
#define PDTA_Width          (DT_EXT_Dummy + 204UL)
#define PDTA_Height         (DT_EXT_Dummy + 205UL)
#define SDTA_PCM16          (DT_EXT_Dummy + 404UL)
#define SDTA_PCM16Frames    (DT_EXT_Dummy + 405UL)
#define SDTA_PCM16Channels  (DT_EXT_Dummy + 406UL)
#define ADTA_FrameArray     (DT_EXT_Dummy + 503UL)
#define MDTA_VideoFrames    (DT_EXT_Dummy + 604UL)
#define MDTA_DurationMs     (DT_EXT_Dummy + 605UL)
#define MDTA_VideoCodec     (DT_EXT_Dummy + 606UL)
#define MDTA_AudioCodec     (DT_EXT_Dummy + 607UL)
#endif

/* Extended MIDI DataType attributes queried via GetDTAttrsA() (relative to DTA_Dummy 0x80001000) */
#ifndef MDTA_MidiFormat
#define MDTA_MidiFormat   (0x80001000UL + 901UL)
#define MDTA_MidiTracks   (0x80001000UL + 902UL)
#define MDTA_MidiBPM      (0x80001000UL + 903UL)
#define MDTA_MidiEvents   (0x80001000UL + 904UL)
#endif

/* Supported DataType base names (v47.4, 113 registered, SYS:Devs/DataTypes/):
 * Pictures:   ilbm, png, bmp, jpeg, gif, webp, tga, pnm, qoi, ico, svg, woff,
 *             acbm, amigaicon, degas, neochrome, gemimg, pict, macpaint, icns,
 *             koala, pcx, ansi, tiff, curani, wmfemf, xpmxbm
 * Audio:      8svx, wav, aiff, au, mp3, mp2, flac, midi, ogg,
 *             mod, 16sv, ym, caf, sid, voc
 * Video/Anim: anim, avi, mpg, mp4, webm, fli
 * Documents:  ascii, amigaguide, pdf, html, css, js, json, xml, woff2, mhtml,
 *             markdown, office, sqlite, csv, yaml,
 *             ftxt, amigafont, smusdr2d, plist, petscii, dbf, ole2, winmeta, linuxdoc
 * Archives:   zip, 7z, gzip, bzip2, xz, tar, lha, lhz, rar, brotli,
 *             xpk, atariarc, macbin, t64, cbmarc, dosarc, debar, rpm, cpio, zstdlz4
 * DiskImages: adf, adz, hdf, iso, bincue, diskimg, dms, ataridisk, atr, dmg, d64, vhd
 * System/Bin: wasm, hunk, tos, macho, rsrc, c64prg, dosexe, pe, elf
 */

#endif /* AMIGAOS68K_DATATYPES_EXT_H */
