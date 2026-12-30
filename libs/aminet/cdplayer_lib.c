/* Clean-room cdplayer.library v37.0 (on-disk Amiga Hunk shared library).
 * Exact public cdplayer_lib.sfd ABI (12 LVOs: -30..-96; NOTE io_ptr is in %a5!).
 * 0 B ROM cost — staged into SYS:Libs/cdplayer.library.
 */
#include "aminet_lib_common.h"

struct CD_TOC {
    UBYTE cdc_NumTracks;
    UBYTE cdc_ActTitle;
    UBYTE cdc_Flags[100];
    ULONG cdc_Addr[100];
};

struct CD_Time {
    ULONG cdt_TrackCurBase;
    ULONG cdt_TrackRemainBase;
    ULONG cdt_TrackCompleteBase;
    ULONG cdt_AllCurBase;
    ULONG cdt_AllRemainBase;
    ULONG cdt_AllCompleteBase;
};

struct CD_Volume {
    UBYTE cdv_Chan0;
    UBYTE cdv_Chan1;
    UBYTE cdv_Chan2;
    UBYTE cdv_Chan3;
};

struct CD_Info {
    BYTE  cdi_DeviceType;
    BOOL  cdi_RemovableMedium;
    BYTE  cdi_ANSIVersion;
    UBYTE cdi_VendorID[9];
    UBYTE cdi_ProductID[17];
    UBYTE cdi_ProductRev[5];
    UBYTE cdi_VendorSpec[21];
};

static int g_active = 0;
static int g_paused = 0;
static ULONG g_track = 1;
static ULONG g_pos_blocks = 0;
static struct CD_Volume g_vol = { 255, 255, 255, 255 };

struct Library *cdp_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 37;
    lib->lib_Revision = 0;
    g_active = 0; g_paused = 0; g_track = 1; g_pos_blocks = 0;
    g_vol.cdv_Chan0 = 255; g_vol.cdv_Chan1 = 255; g_vol.cdv_Chan2 = 255; g_vol.cdv_Chan3 = 255;
    return lib;
}

BYTE c_CDEject(APTR io) { (void)io; g_active = 0; g_paused = 0; return 0; }
BYTE c_CDPlay(ULONG start, ULONG end, APTR io) {
    (void)end; (void)io;
    g_track = (start & 0xFFU) ? (start & 0xFFU) : 1;
    g_pos_blocks = 0; g_active = 1; g_paused = 0;
    return 0;
}
BYTE c_CDResume(BOOL mode, APTR io) { (void)io; g_paused = mode ? 1 : 0; return 0; }
BYTE c_CDStop(APTR io) { (void)io; g_active = 0; g_paused = 0; g_pos_blocks = 0; return 0; }
BYTE c_CDJump(LONG blocks, APTR io) {
    (void)io;
    LONG np = (LONG)g_pos_blocks + blocks;
    g_pos_blocks = (np < 0) ? 0 : (ULONG)np;
    return 0;
}
BOOL c_CDActive(APTR io) { (void)io; return (g_active && !g_paused) ? TRUE : FALSE; }
ULONG c_CDCurrentTitle(APTR io) { (void)io; return g_track; }
BYTE c_CDTitleTime(struct CD_Time *t, APTR io) {
    (void)io;
    if (!t) return -1;
    ULONG total = 180UL * 75UL; /* 3:00 virtual track */
    t->cdt_TrackCurBase = g_pos_blocks;
    t->cdt_TrackRemainBase = (g_pos_blocks < total) ? (total - g_pos_blocks) : 0;
    t->cdt_TrackCompleteBase = total;
    t->cdt_AllCurBase = g_pos_blocks;
    t->cdt_AllRemainBase = t->cdt_TrackRemainBase;
    t->cdt_AllCompleteBase = total;
    return 0;
}
BYTE c_CDGetVolume(struct CD_Volume *v, APTR io) {
    (void)io;
    if (!v) return -1;
    *v = g_vol;
    return 0;
}
BYTE c_CDSetVolume(const struct CD_Volume *v, APTR io) {
    (void)io;
    if (!v) return -1;
    g_vol = *v;
    return 0;
}
BYTE c_CDReadTOC(struct CD_TOC *toc, APTR io) {
    (void)io;
    if (!toc) return -1;
    memset(toc, 0, sizeof(*toc));
    toc->cdc_NumTracks = 1;
    toc->cdc_ActTitle = (UBYTE)g_track;
    toc->cdc_Flags[0] = 0; /* audio */
    toc->cdc_Addr[0] = 0;
    toc->cdc_Addr[1] = 180UL * 75UL;
    return 0;
}
BYTE c_CDInfo(struct CD_Info *cdi, APTR io) {
    (void)io;
    if (!cdi) return -1;
    memset(cdi, 0, sizeof(*cdi));
    cdi->cdi_DeviceType = 5; /* CDROM_DEVICE */
    cdi->cdi_RemovableMedium = TRUE;
    cdi->cdi_ANSIVersion = 2; /* SCSI_2 */
    am_strncpy((char *)cdi->cdi_VendorID, "AmI x64", sizeof(cdi->cdi_VendorID));
    am_strncpy((char *)cdi->cdi_ProductID, "Virtual CD-DA", sizeof(cdi->cdi_ProductID));
    am_strncpy((char *)cdi->cdi_ProductRev, "37.0", sizeof(cdi->cdi_ProductRev));
    return 0;
}

AMINET_LIB_BASE_STUBS(cdp, cdp_init)
LVO_FN1(lvo_cdp_eject,  c_CDEject,        "%a5")
LVO_FN3(lvo_cdp_play,   c_CDPlay,         "%a0", "%a1", "%a5")
LVO_FN2(lvo_cdp_resume, c_CDResume,       "%a0", "%a5")
LVO_FN1(lvo_cdp_stop,   c_CDStop,         "%a5")
LVO_FN2(lvo_cdp_jump,   c_CDJump,         "%a0", "%a5")
LVO_FN1(lvo_cdp_active, c_CDActive,       "%a5")
LVO_FN1(lvo_cdp_title,  c_CDCurrentTitle, "%a5")
LVO_FN2(lvo_cdp_time,   c_CDTitleTime,    "%a0", "%a5")
LVO_FN2(lvo_cdp_gvol,   c_CDGetVolume,    "%a0", "%a5")
LVO_FN2(lvo_cdp_svol,   c_CDSetVolume,    "%a0", "%a5")
LVO_FN2(lvo_cdp_toc,    c_CDReadTOC,      "%a0", "%a5")
LVO_FN2(lvo_cdp_info,   c_CDInfo,         "%a0", "%a5")

static const APTR g_cdp_functable[] = {
    (APTR)_cdp_open_entry,
    (APTR)_cdp_close_entry,
    (APTR)_cdp_expunge_entry,
    (APTR)_cdp_extfunc_entry,
    (APTR)lvo_cdp_eject,  /* -30 */
    (APTR)lvo_cdp_play,   /* -36 */
    (APTR)lvo_cdp_resume, /* -42 */
    (APTR)lvo_cdp_stop,   /* -48 */
    (APTR)lvo_cdp_jump,   /* -54 */
    (APTR)lvo_cdp_active, /* -60 */
    (APTR)lvo_cdp_title,  /* -66 */
    (APTR)lvo_cdp_time,   /* -72 */
    (APTR)lvo_cdp_gvol,   /* -78 */
    (APTR)lvo_cdp_svol,   /* -84 */
    (APTR)lvo_cdp_toc,    /* -90 */
    (APTR)lvo_cdp_info,   /* -96 */
    (APTR)-1
};

AMINET_LIB_ROMTAG(cdp, "cdplayer.library", "cdplayer 37.0 (Clean-Room)", 37)
