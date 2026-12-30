#include "wb_port.h"
#include "workbench/workbench.h"
#include "libraries/iffparse.h"

/* Clean-room icon.library v46.5:
 * - Reads/writes authentic AmigaOS 3.1 planar .info DiskObject files (magic 0xE310)
 * - Supports OS 3.2/3.5 GlowIcons FORM ICON extension (FACE/IMAG/ARGB chunks)
 * - Full DrawerData, DefaultTool, ToolTypes[], StackSize, CurrentX/Y snapshot
 * - Procedural crisp 40x36 GlowIcons-style deficons for Disk/Drawer/Tool/Project/Trashcan! */

static const ULONG g_os31_pal[16] = {
    0xFFAAAAAAU, 0xFF000000U, 0xFFFFFFFFU, 0xFF6688BBU,
    0xFFEE4444U, 0xFF44AA44U, 0xFFEEAA22U, 0xFF777777U,
    0xFF335588U, 0xFFCCCCDDU, 0xFF88AAEEU, 0xFFDDBB66U,
    0xFF666666U, 0xFF224466U, 0xFF88CC88U, 0xFFFFCC44U
};

static void build_info_path(const char *name, char *out, size_t out_sz) {
    size_t l = wb_strlen(name);
    if (l >= 5 && wb_stricmp(name + l - 5, ".info") == 0) {
        wb_strncpy(out, name, out_sz - 1);
        out[out_sz - 1] = '\0';
    } else {
        wb_snprintf(out, out_sz, "%s.info", name);
    }
}

static void fill_px(ULONG *buf, int w, int h, int x, int y, ULONG c) {
    if (x >= 0 && x < w && y >= 0 && y < h) buf[y * w + x] = c;
}
static void fill_box(ULONG *buf, int w, int h, int x, int y, int bw, int bh, ULONG c) {
    for (int r = 0; r < bh; r++) for (int k = 0; k < bw; k++) fill_px(buf, w, h, x + k, y + r, c);
}
static void frame_box(ULONG *buf, int w, int h, int x, int y, int bw, int bh, ULONG hi, ULONG lo) {
    fill_box(buf, w, h, x, y, bw, 1, hi);
    fill_box(buf, w, h, x, y, 1, bh, hi);
    fill_box(buf, w, h, x, y + bh - 1, bw, 1, lo);
    fill_box(buf, w, h, x + bw - 1, y, 1, bh, lo);
}

static void make_procedural_icon(int wb_type, const char *hint, ULONG *nrm, ULONG *sel, int w, int h) {
    wb_memset(nrm, 0, (size_t)w * (size_t)h * 4);
    wb_memset(sel, 0, (size_t)w * (size_t)h * 4);
    ULONG blk = 0xFF000000U, wht = 0xFFFFFFFFU, gry = 0xFFAAAAAAU, dgy = 0xFF686868U;
    ULONG blu = 0xFF5580BBU, dbl = 0xFF2B4C7EU, lbu = 0xFF99BBEAU, gld = 0xFFEFB838U;
    ULONG red = 0xFFDD4433U, grn = 0xFF44AA55U, org = 0xFFEE8822U;

    if (wb_type == WBDISK || wb_type == WBDEVICE) {
        /* Clean-room glossy Amiga HD/Disk icon */
        fill_box(nrm, w, h, 3, 9, 34, 21, gry);
        frame_box(nrm, w, h, 3, 9, 34, 21, wht, blk);
        fill_box(nrm, w, h, 5, 11, 30, 11, blu);
        fill_box(nrm, w, h, 5, 11, 30, 3, lbu);
        fill_box(nrm, w, h, 9, 25, 16, 2, dgy);
        fill_box(nrm, w, h, 29, 24, 5, 3, grn);
        if (hint && (wb_strstr(hint, "RAM") || wb_strstr(hint, "ram"))) {
            fill_box(nrm, w, h, 5, 11, 30, 11, gld);
            fill_box(nrm, w, h, 10, 14, 20, 5, wht);
            fill_box(nrm, w, h, 12, 16, 4, 2, dbl);
            fill_box(nrm, w, h, 18, 16, 4, 2, dbl);
            fill_box(nrm, w, h, 24, 16, 4, 2, dbl);
        } else if (hint && (wb_strstr(hint, "GDRIVE") || wb_strstr(hint, "gdrive") ||
                            wb_strstr(hint, "GD0") || wb_strstr(hint, "Google"))) {
            ULONG gblu = 0xFF4285F4U, ggrn = 0xFF34A853U, gylw = 0xFFFBBC05U, sky = 0xFF4A9BE8U;
            fill_box(nrm, w, h, 5, 11, 30, 11, sky);
            fill_box(nrm, w, h, 5, 11, 30, 2, lbu);
            /* Crisp cloud silhouette */
            fill_box(nrm, w, h, 12, 17, 16, 4, wht);
            fill_box(nrm, w, h, 14, 14, 11, 4, wht);
            fill_box(nrm, w, h, 17, 12, 6, 3, wht);
            /* Google Drive tri-color accent stripe along front bezel */
            fill_box(nrm, w, h, 6, 25, 7, 2, gblu);
            fill_box(nrm, w, h, 13, 25, 7, 2, ggrn);
            fill_box(nrm, w, h, 20, 25, 7, 2, gylw);
        }
        /* Selected: glowing gold LED & lifted highlight */
        wb_memcpy(sel, nrm, (size_t)w * (size_t)h * 4);
        fill_box(sel, w, h, 5, 11, 30, 11, org);
        fill_box(sel, w, h, 29, 24, 5, 3, gld);
        frame_box(sel, w, h, 2, 8, 36, 23, gld, blk);
    } else if (wb_type == WBDRAWER) {
        /* Classic closed AmigaOS drawer (normal) -> open drawer with papers (selected)! */
        fill_box(nrm, w, h, 3, 8, 34, 22, blu);
        frame_box(nrm, w, h, 3, 8, 34, 22, lbu, blk);
        fill_box(nrm, w, h, 5, 10, 30, 2, dbl);
        fill_box(nrm, w, h, 5, 13, 30, 14, (hint && wb_strstr(hint, "NDK")) ? gld : gry);
        frame_box(nrm, w, h, 5, 13, 30, 14, wht, dgy);
        fill_box(nrm, w, h, 15, 18, 10, 3, blk);
        fill_box(nrm, w, h, 16, 18, 8, 2, gld);

        /* Open drawer! */
        fill_box(sel, w, h, 3, 8, 34, 15, blu);
        frame_box(sel, w, h, 3, 8, 34, 15, lbu, blk);
        fill_box(sel, w, h, 8, 5, 22, 11, wht);
        frame_box(sel, w, h, 8, 5, 22, 11, wht, dgy);
        fill_box(sel, w, h, 11, 8, 16, 1, dbl);
        fill_box(sel, w, h, 11, 11, 12, 1, blu);
        fill_box(sel, w, h, 2, 16, 36, 16, gry);
        frame_box(sel, w, h, 2, 16, 36, 16, wht, blk);
        fill_box(sel, w, h, 14, 22, 12, 3, blk);
        fill_box(sel, w, h, 15, 22, 10, 2, gld);
    } else if (wb_type == WBGARBAGE) {
        /* Trashcan closed / open */
        fill_box(nrm, w, h, 10, 10, 20, 22, gry);
        frame_box(nrm, w, h, 10, 10, 20, 22, wht, blk);
        fill_box(nrm, w, h, 14, 14, 2, 14, dgy);
        fill_box(nrm, w, h, 19, 14, 2, 14, dgy);
        fill_box(nrm, w, h, 24, 14, 2, 14, dgy);
        fill_box(nrm, w, h, 8, 7, 24, 4, blu);
        frame_box(nrm, w, h, 8, 7, 24, 4, lbu, blk);
        fill_box(nrm, w, h, 16, 4, 8, 3, dgy);
        wb_memcpy(sel, nrm, (size_t)w * (size_t)h * 4);
        fill_box(sel, w, h, 6, 3, 24, 4, red);
        frame_box(sel, w, h, 6, 3, 24, 4, wht, blk);
    } else if (wb_type == WBTOOL) {
        /* Crisp Tool icon with wrench/gear/screen emblem */
        fill_box(nrm, w, h, 4, 5, 32, 26, gry);
        frame_box(nrm, w, h, 4, 5, 32, 26, wht, blk);
        fill_box(nrm, w, h, 6, 7, 28, 5, blu);
        ULONG accent = org;
        if (hint && (wb_strstr(hint, "Calc") || wb_strstr(hint, "calc"))) accent = grn;
        else if (hint && (wb_strstr(hint, "Clock") || wb_strstr(hint, "clock"))) accent = lbu;
        else if (hint && (wb_strstr(hint, "Font") || wb_strstr(hint, "font"))) accent = gld;
        else if (hint && (wb_strstr(hint, "Multi") || wb_strstr(hint, "View"))) accent = red;
        else if (hint && (wb_strstr(hint, "Shell") || wb_strstr(hint, "shell"))) accent = dbl;
        else if (hint && (wb_strstr(hint, "Palette") || wb_strstr(hint, "palette"))) accent = gld;
        fill_box(nrm, w, h, 7, 14, 26, 14, accent);
        frame_box(nrm, w, h, 7, 14, 26, 14, wht, blk);
        /* Tiny inner motif */
        fill_box(nrm, w, h, 11, 17, 6, 3, wht);
        fill_box(nrm, w, h, 19, 17, 10, 2, blk);
        fill_box(nrm, w, h, 11, 22, 18, 2, wht);
        wb_memcpy(sel, nrm, (size_t)w * (size_t)h * 4);
        frame_box(sel, w, h, 3, 4, 34, 28, gld, blk);
        fill_box(sel, w, h, 6, 7, 28, 5, gld);
    } else {
        /* Project / Document icon with folded corner */
        fill_box(nrm, w, h, 7, 4, 26, 28, wht);
        frame_box(nrm, w, h, 7, 4, 26, 28, wht, blk);
        fill_box(nrm, w, h, 27, 4, 6, 6, gry);
        frame_box(nrm, w, h, 27, 4, 6, 6, blk, blk);
        ULONG stripe = blu;
        if (hint && (wb_strstr(hint, ".png") || wb_strstr(hint, ".ilbm") || wb_strstr(hint, ".bmp") ||
                     wb_strstr(hint, ".jpg") || wb_strstr(hint, ".jpeg") || wb_strstr(hint, ".gif") ||
                     wb_strstr(hint, ".webp") || wb_strstr(hint, ".tga") || wb_strstr(hint, ".qoi") ||
                     wb_strstr(hint, ".ppm") || wb_strstr(hint, ".ico"))) stripe = red;
        else if (hint && (wb_strstr(hint, ".8svx") || wb_strstr(hint, ".wav") || wb_strstr(hint, ".mp3") ||
                          wb_strstr(hint, ".mp2") || wb_strstr(hint, ".flac") || wb_strstr(hint, ".aiff") ||
                          wb_strstr(hint, ".au") || wb_strstr(hint, ".m4a"))) stripe = grn;
        else if (hint && wb_strstr(hint, ".guide")) stripe = gld;
        else if (hint && (wb_strstr(hint, ".anim") || wb_strstr(hint, ".mp4") || wb_strstr(hint, ".m4v") ||
                          wb_strstr(hint, ".mov") || wb_strstr(hint, ".avi") || wb_strstr(hint, ".mpg") ||
                          wb_strstr(hint, ".mpeg"))) stripe = org;
        else if (hint && (wb_strstr(hint, ".zip") || wb_strstr(hint, ".7z") || wb_strstr(hint, ".gz") ||
                          wb_strstr(hint, ".tgz") || wb_strstr(hint, ".tar") || wb_strstr(hint, ".lha") ||
                          wb_strstr(hint, ".lzh") || wb_strstr(hint, ".lhz") || wb_strstr(hint, ".rar") ||
                          wb_strstr(hint, ".bz2") || wb_strstr(hint, ".xz"))) stripe = dbl;
        else if (hint && (wb_strstr(hint, ".adf") || wb_strstr(hint, ".adz") || wb_strstr(hint, ".hdf") ||
                          wb_strstr(hint, ".iso") || wb_strstr(hint, ".bin") || wb_strstr(hint, ".cue") ||
                          wb_strstr(hint, ".img") || wb_strstr(hint, ".ima"))) stripe = lbu;
        fill_box(nrm, w, h, 10, 8, 14, 5, stripe);
        for (int row = 16; row <= 26; row += 3) fill_box(nrm, w, h, 10, row, 19, 1, dgy);
        wb_memcpy(sel, nrm, (size_t)w * (size_t)h * 4);
        fill_box(sel, w, h, 10, 8, 14, 5, org);
        frame_box(sel, w, h, 6, 3, 28, 30, gld, blk);
    }
}

struct DiskObject *icon_make_deficon_for_path(const char *path, BOOL is_dir, int wb_type) {
    struct DiskObject *dob = (struct DiskObject *)wb_zalloc(sizeof(struct DiskObject));
    if (!dob) return NULL;
    dob->do_Magic = WB_DISKMAGIC;
    dob->do_Version = WB_DISKVERSION;
    dob->do_Type = (UBYTE)(wb_type ? wb_type : (is_dir ? WBDRAWER : WBPROJECT));
    dob->do_CurrentX = NO_ICON_POSITION;
    dob->do_CurrentY = NO_ICON_POSITION;
    dob->do_StackSize = 16384;
    dob->do_ImgW = 40;
    dob->do_ImgH = 36;
    dob->do_Gadget.Width = 40;
    dob->do_Gadget.Height = 36;
    dob->do_ARGBNormal = (ULONG *)wb_zalloc(40U * 36U * 4U);
    dob->do_ARGBSelected = (ULONG *)wb_zalloc(40U * 36U * 4U);
    dob->do_HasGlow = TRUE;
    make_procedural_icon(dob->do_Type, path ? path : "", dob->do_ARGBNormal, dob->do_ARGBSelected, 40, 36);
    {
        extern BOOL iconset_apply_to_diskobject(struct DiskObject *dob, const char *path, BOOL is_deficon);
        (void)iconset_apply_to_diskobject(dob, path ? path : "", TRUE);
    }
    if (dob->do_Type == WBDISK || dob->do_Type == WBDRAWER || dob->do_Type == WBGARBAGE) {
        dob->do_DrawerData = (struct DrawerData *)wb_zalloc(sizeof(struct DrawerData));
        dob->do_DrawerData->dd_NewWindow.LeftEdge = 80;
        dob->do_DrawerData->dd_NewWindow.TopEdge = 60;
        dob->do_DrawerData->dd_NewWindow.Width = 460;
        dob->do_DrawerData->dd_NewWindow.Height = 290;
        dob->do_DrawerData->dd_Flags = DDFLAGS_SHOWICONS;
        dob->do_DrawerData->dd_ViewModes = DDVM_BYICON;
    }
    if (dob->do_Type == WBPROJECT) {
        const char *tool = "SYS:Utilities/MultiView";
        dob->do_DefaultTool = (STRPTR)wb_malloc(wb_strlen(tool) + 1);
        wb_strcpy(dob->do_DefaultTool, tool);
    }
    return dob;
}

static UBYTE nearest_pen(ULONG argb) {
    if ((argb >> 24) < 128) return 0;
    int r = (int)((argb >> 16) & 0xFF), g = (int)((argb >> 8) & 0xFF), b = (int)(argb & 0xFF);
    int best = 0, best_d = 0x7FFFFFFF;
    for (int i = 0; i < 8; i++) {
        int pr = (int)((g_os31_pal[i] >> 16) & 0xFF);
        int pg = (int)((g_os31_pal[i] >> 8) & 0xFF);
        int pb = (int)(g_os31_pal[i] & 0xFF);
        int d = (r-pr)*(r-pr) + (g-pg)*(g-pg) + (b-pb)*(b-pb);
        if (d < best_d) { best_d = d; best = i; }
    }
    return (UBYTE)best;
}

static void write_planar_image(UBYTE **pbuf, ULONG *psz, ULONG *pcap, const ULONG *argb, int w, int h, int depth) {
    int word_w = (w + 15) / 16;
    ULONG plane_bytes = (ULONG)(word_w * 2 * h);
    ULONG total = 20U + plane_bytes * (ULONG)depth;
    if (*psz + total > *pcap) {
        ULONG ncap = (*pcap ? *pcap : 4096U) * 2U;
        while (ncap < *psz + total) ncap *= 2U;
        UBYTE *nb = (UBYTE *)wb_malloc(ncap);
        if (*pbuf) { wb_memcpy(nb, *pbuf, *psz); wb_free(*pbuf); }
        *pbuf = nb; *pcap = ncap;
    }
    UBYTE *o = *pbuf + *psz;
    wb_memset(o, 0, total);
    wb_wbe16(o + 4, (UWORD)w);
    wb_wbe16(o + 6, (UWORD)h);
    wb_wbe16(o + 8, (UWORD)depth);
    o[14] = (UBYTE)((1U << depth) - 1U); /* PlanePick */
    UBYTE *pl = o + 20;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            UBYTE pen = nearest_pen(argb[y * w + x]);
            for (int d = 0; d < depth; d++) {
                if (pen & (1U << d)) {
                    pl[(ULONG)d * plane_bytes + (ULONG)(y * word_w * 2 + (x / 8))] |= (UBYTE)(0x80U >> (x & 7));
                }
            }
        }
    }
    *psz += total;
}

static void buf_append(UBYTE **pbuf, ULONG *psz, ULONG *pcap, const void *src, ULONG len) {
    if (*psz + len > *pcap) {
        ULONG ncap = (*pcap ? *pcap : 4096U) * 2U;
        while (ncap < *psz + len) ncap *= 2U;
        UBYTE *nb = (UBYTE *)wb_malloc(ncap);
        if (*pbuf) { wb_memcpy(nb, *pbuf, *psz); wb_free(*pbuf); }
        *pbuf = nb; *pcap = ncap;
    }
    if (len > 0) wb_memcpy(*pbuf + *psz, src, len);
    *psz += len;
}

static void buf_append_bstr(UBYTE **pbuf, ULONG *psz, ULONG *pcap, const char *s) {
    ULONG len = s ? (ULONG)wb_strlen(s) + 1U : 0U;
    UBYTE hdr[4]; wb_wbe32(hdr, len);
    buf_append(pbuf, psz, pcap, hdr, 4);
    if (len > 0) buf_append(pbuf, psz, pcap, s, len);
}

BOOL icon_write_info_buf(const struct DiskObject *dob, UBYTE **out_buf, ULONG *out_len) {
    if (!dob || !out_buf || !out_len) return FALSE;
    UBYTE *buf = NULL; ULONG sz = 0, cap = 0;
    UBYTE hdr[78];
    wb_memset(hdr, 0, sizeof(hdr));
    wb_wbe16(hdr + 0, WB_DISKMAGIC);
    wb_wbe16(hdr + 2, WB_DISKVERSION);
    wb_wbe16(hdr + 12, dob->do_ImgW ? dob->do_ImgW : 40);
    wb_wbe16(hdr + 14, dob->do_ImgH ? dob->do_ImgH : 36);
    wb_wbe32(hdr + 22, dob->do_ARGBNormal ? 1U : 0U);
    wb_wbe32(hdr + 26, dob->do_ARGBSelected ? 1U : 0U);
    hdr[48] = dob->do_Type;
    wb_wbe32(hdr + 50, dob->do_DefaultTool ? 1U : 0U);
    wb_wbe32(hdr + 54, dob->do_ToolTypeCount > 0 ? 1U : 0U);
    wb_wbe32(hdr + 58, (ULONG)dob->do_CurrentX);
    wb_wbe32(hdr + 62, (ULONG)dob->do_CurrentY);
    wb_wbe32(hdr + 66, dob->do_DrawerData ? 1U : 0U);
    wb_wbe32(hdr + 74, dob->do_StackSize ? (ULONG)dob->do_StackSize : 16384U);
    buf_append(&buf, &sz, &cap, hdr, 78);

    if (dob->do_DrawerData) {
        UBYTE dd[56]; wb_memset(dd, 0, sizeof(dd));
        wb_wbe16(dd + 0, (UWORD)dob->do_DrawerData->dd_NewWindow.LeftEdge);
        wb_wbe16(dd + 2, (UWORD)dob->do_DrawerData->dd_NewWindow.TopEdge);
        wb_wbe16(dd + 4, (UWORD)dob->do_DrawerData->dd_NewWindow.Width);
        wb_wbe16(dd + 6, (UWORD)dob->do_DrawerData->dd_NewWindow.Height);
        wb_wbe32(dd + 42, (ULONG)dob->do_DrawerData->dd_CurrentX);
        wb_wbe32(dd + 46, (ULONG)dob->do_DrawerData->dd_CurrentY);
        wb_wbe32(dd + 50, dob->do_DrawerData->dd_Flags);
        wb_wbe16(dd + 54, dob->do_DrawerData->dd_ViewModes);
        buf_append(&buf, &sz, &cap, dd, 56);
    }

    int iw = dob->do_ImgW ? dob->do_ImgW : 40;
    int ih = dob->do_ImgH ? dob->do_ImgH : 36;
    if (dob->do_ARGBNormal) write_planar_image(&buf, &sz, &cap, dob->do_ARGBNormal, iw, ih, 3);
    if (dob->do_ARGBSelected) write_planar_image(&buf, &sz, &cap, dob->do_ARGBSelected, iw, ih, 3);
    if (dob->do_DefaultTool) buf_append_bstr(&buf, &sz, &cap, dob->do_DefaultTool);
    if (dob->do_ToolTypeCount > 0 && dob->do_ToolTypes) {
        UBYTE cntb[4]; wb_wbe32(cntb, (ULONG)((dob->do_ToolTypeCount + 1) * 4));
        buf_append(&buf, &sz, &cap, cntb, 4);
        for (int i = 0; i < dob->do_ToolTypeCount; i++) {
            buf_append_bstr(&buf, &sz, &cap, dob->do_ToolTypes[i] ? dob->do_ToolTypes[i] : "");
        }
    }

    /* Append OS 3.2/3.5 FORM ICON GlowIcons chunk preserving full 32-bit ARGB color! */
    if (dob->do_ARGBNormal && iw > 0 && ih > 0) {
        ULONG px_cnt = (ULONG)iw * (ULONG)ih;
        ULONG argb_sz = px_cnt * 4U * (dob->do_ARGBSelected ? 2U : 1U);
        ULONG form_sz = 4U + (8U + 12U) + (8U + argb_sz);
        UBYTE ihdr[12];
        wb_wbe32(ihdr + 0, ID_FORM);
        wb_wbe32(ihdr + 4, form_sz);
        wb_wbe32(ihdr + 8, MAKE_ID('I','C','O','N'));
        buf_append(&buf, &sz, &cap, ihdr, 12);

        /* FACE chunk */
        UBYTE face[20];
        wb_wbe32(face + 0, MAKE_ID('F','A','C','E'));
        wb_wbe32(face + 4, 12U);
        wb_wbe16(face + 8, (UWORD)iw);
        wb_wbe16(face + 10, (UWORD)ih);
        face[12] = dob->do_ARGBSelected ? 2 : 1;
        face[13] = 0; /* flags */
        wb_wbe16(face + 14, 0x0101U);
        wb_wbe32(face + 16, 0U);
        buf_append(&buf, &sz, &cap, face, 20);

        /* ARGB chunk (raw big-endian 32-bit ARGB pixels, clean-room GlowIcons extension) */
        UBYTE ahdr[8];
        wb_wbe32(ahdr + 0, MAKE_ID('A','R','G','B'));
        wb_wbe32(ahdr + 4, argb_sz);
        buf_append(&buf, &sz, &cap, ahdr, 8);
        for (ULONG i = 0; i < px_cnt; i++) {
            UBYTE px[4]; wb_wbe32(px, dob->do_ARGBNormal[i]);
            buf_append(&buf, &sz, &cap, px, 4);
        }
        if (dob->do_ARGBSelected) {
            for (ULONG i = 0; i < px_cnt; i++) {
                UBYTE px[4]; wb_wbe32(px, dob->do_ARGBSelected[i]);
                buf_append(&buf, &sz, &cap, px, 4);
            }
        }
    }

    *out_buf = buf;
    *out_len = sz;
    return TRUE;
}

static ULONG *read_planar_image(const UBYTE *buf, ULONG len, ULONG *pos, UWORD *out_w, UWORD *out_h) {
    if (*pos + 20 > len) return NULL;
    const UBYTE *o = buf + *pos;
    UWORD w = wb_be16(o + 4);
    UWORD h = wb_be16(o + 6);
    UWORD depth = wb_be16(o + 8);
    *pos += 20;
    if (w == 0 || h == 0 || w > 128 || h > 128 || depth > 8) return NULL;
    ULONG word_w = ((ULONG)w + 15U) / 16U;
    ULONG plane_bytes = word_w * 2U * (ULONG)h;
    ULONG need = plane_bytes * (ULONG)depth;
    if (*pos + need > len) return NULL;
    const UBYTE *pl = buf + *pos;
    *pos += need;
    ULONG *argb = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
    if (!argb) return NULL;
    for (UWORD y = 0; y < h; y++) {
        for (UWORD x = 0; x < w; x++) {
            ULONG pen = 0;
            for (UWORD d = 0; d < depth; d++) {
                UBYTE byte = pl[(ULONG)d * plane_bytes + (ULONG)(y * word_w * 2U + (x / 8U))];
                if (byte & (0x80U >> (x & 7U))) pen |= (1U << d);
            }
            argb[(ULONG)y * w + x] = (pen == 0) ? 0x00000000U : g_os31_pal[pen & 15U];
        }
    }
    *out_w = w; *out_h = h;
    return argb;
}

static char *read_bstr(const UBYTE *buf, ULONG len, ULONG *pos) {
    if (*pos + 4 > len) return NULL;
    ULONG sl = wb_be32(buf + *pos); *pos += 4;
    if (sl == 0 || *pos + sl > len) return NULL;
    char *s = (char *)wb_malloc(sl + 1U);
    if (!s) return NULL;
    wb_memcpy(s, buf + *pos, sl);
    s[sl] = '\0';
    *pos += sl;
    return s;
}

struct DiskObject *icon_read_info_buf(const UBYTE *buf, ULONG len) {
    if (!buf || len < 78) return NULL;
    if (wb_be16(buf + 0) != WB_DISKMAGIC) return NULL;
    struct DiskObject *dob = (struct DiskObject *)wb_zalloc(sizeof(struct DiskObject));
    if (!dob) return NULL;
    dob->do_Magic = WB_DISKMAGIC;
    dob->do_Version = wb_be16(buf + 2);
    dob->do_ImgW = wb_be16(buf + 12);
    dob->do_ImgH = wb_be16(buf + 14);
    ULONG has_nrm = wb_be32(buf + 22);
    ULONG has_sel = wb_be32(buf + 26);
    dob->do_Type = buf[48];
    ULONG has_dt  = wb_be32(buf + 50);
    ULONG has_tt  = wb_be32(buf + 54);
    dob->do_CurrentX = wb_bes32(buf + 58);
    dob->do_CurrentY = wb_bes32(buf + 62);
    ULONG has_dd  = wb_be32(buf + 66);
    dob->do_StackSize = wb_bes32(buf + 74);
    if (dob->do_StackSize <= 0) dob->do_StackSize = 16384;

    ULONG pos = 78;
    if (has_dd && pos + 56 <= len) {
        dob->do_DrawerData = (struct DrawerData *)wb_zalloc(sizeof(struct DrawerData));
        const UBYTE *dd = buf + pos;
        dob->do_DrawerData->dd_NewWindow.LeftEdge = (WORD)wb_be16(dd + 0);
        dob->do_DrawerData->dd_NewWindow.TopEdge  = (WORD)wb_be16(dd + 2);
        dob->do_DrawerData->dd_NewWindow.Width    = (WORD)wb_be16(dd + 4);
        dob->do_DrawerData->dd_NewWindow.Height   = (WORD)wb_be16(dd + 6);
        dob->do_DrawerData->dd_CurrentX = wb_bes32(dd + 42);
        dob->do_DrawerData->dd_CurrentY = wb_bes32(dd + 46);
        dob->do_DrawerData->dd_Flags    = wb_be32(dd + 50);
        dob->do_DrawerData->dd_ViewModes = wb_be16(dd + 54);
        pos += 56;
    }
    if (has_nrm) {
        UWORD iw = 0, ih = 0;
        dob->do_ARGBNormal = read_planar_image(buf, len, &pos, &iw, &ih);
        if (iw && ih) { dob->do_ImgW = iw; dob->do_ImgH = ih; }
    }
    if (has_sel) {
        UWORD iw = 0, ih = 0;
        dob->do_ARGBSelected = read_planar_image(buf, len, &pos, &iw, &ih);
    }
    if (has_dt) dob->do_DefaultTool = read_bstr(buf, len, &pos);
    if (has_tt && pos + 4 <= len) {
        ULONG tbl_sz = wb_be32(buf + pos); pos += 4;
        int cnt = (tbl_sz >= 4) ? (int)(tbl_sz / 4U) - 1 : 0;
        if (cnt > 0 && cnt < 64) {
            dob->do_ToolTypes = (STRPTR *)wb_zalloc((size_t)(cnt + 1) * sizeof(STRPTR));
            for (int i = 0; i < cnt; i++) dob->do_ToolTypes[i] = read_bstr(buf, len, &pos);
            dob->do_ToolTypeCount = cnt;
        }
    }

    /* Check for appended OS 3.2/3.5 FORM ICON GlowIcons extension! */
    if (pos + 12 <= len && wb_be32(buf + pos) == ID_FORM &&
        wb_be32(buf + pos + 8) == MAKE_ID('I','C','O','N')) {
        ULONG form_len = wb_be32(buf + pos + 4);
        ULONG end = pos + 8 + form_len;
        if (end > len) end = len;
        pos += 12;
        UWORD fw = 0, fh = 0;
        UBYTE nimgs = 1;
        while (pos + 8 <= end) {
            ULONG cid = wb_be32(buf + pos);
            ULONG csz = wb_be32(buf + pos + 4);
            pos += 8;
            if (pos + csz > end) break;
            if (cid == MAKE_ID('F','A','C','E') && csz >= 6) {
                fw = wb_be16(buf + pos + 0);
                fh = wb_be16(buf + pos + 2);
                nimgs = buf[pos + 4];
            } else if (cid == MAKE_ID('A','R','G','B') && fw > 0 && fh > 0 && fw <= 128 && fh <= 128) {
                ULONG pxc = (ULONG)fw * (ULONG)fh;
                if (csz >= pxc * 4U) {
                    if (dob->do_ARGBNormal) wb_free(dob->do_ARGBNormal);
                    dob->do_ARGBNormal = (ULONG *)wb_malloc(pxc * 4U);
                    for (ULONG i = 0; i < pxc; i++) dob->do_ARGBNormal[i] = wb_be32(buf + pos + i * 4U);
                    dob->do_ImgW = fw; dob->do_ImgH = fh;
                    dob->do_HasGlow = TRUE;
                }
                if (nimgs >= 2 && csz >= pxc * 8U) {
                    if (dob->do_ARGBSelected) wb_free(dob->do_ARGBSelected);
                    dob->do_ARGBSelected = (ULONG *)wb_malloc(pxc * 4U);
                    for (ULONG i = 0; i < pxc; i++) dob->do_ARGBSelected[i] = wb_be32(buf + pos + (pxc + i) * 4U);
                }
            }
            pos += csz;
            if (csz & 1U) pos++;
        }
    }

    if (!dob->do_ARGBNormal) {
        dob->do_ImgW = 40; dob->do_ImgH = 36;
        dob->do_ARGBNormal = (ULONG *)wb_zalloc(40U * 36U * 4U);
        dob->do_ARGBSelected = (ULONG *)wb_zalloc(40U * 36U * 4U);
        make_procedural_icon(dob->do_Type, "", dob->do_ARGBNormal, dob->do_ARGBSelected, 40, 36);
    }
    if (!dob->do_ARGBSelected) {
        ULONG pxc = (ULONG)dob->do_ImgW * (ULONG)dob->do_ImgH;
        dob->do_ARGBSelected = (ULONG *)wb_malloc(pxc * 4U);
        for (ULONG i = 0; i < pxc; i++) {
            ULONG c = dob->do_ARGBNormal[i];
            dob->do_ARGBSelected[i] = (c >> 24) ? ((c & 0xFF000000U) | ((~c) & 0x00FFFFFFU)) : 0;
        }
    }
    dob->do_Gadget.Width = (WORD)dob->do_ImgW;
    dob->do_Gadget.Height = (WORD)dob->do_ImgH;
    return dob;
}

struct DiskObject *GetDiskObject(const char *name) {
    if (!name) return NULL;
    char ipath[256]; build_info_path(name, ipath, sizeof(ipath));
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(ipath, &buf, &len) != 0) return NULL;
    struct DiskObject *dob = icon_read_info_buf(buf, len);
    wb_free(buf);
    if (dob) {
        extern BOOL iconset_apply_to_diskobject(struct DiskObject *dob, const char *path, BOOL is_deficon);
        (void)iconset_apply_to_diskobject(dob, name, FALSE);
    }
    return dob;
}

static struct DiskObject *g_def_icons[9];

struct DiskObject *GetDiskObjectNew(const char *name) {
    struct DiskObject *dob = GetDiskObject(name);
    if (dob) return dob;
    BOOL is_dir = FALSE;
    int wt = WBPROJECT;
    if (name && name[0]) {
        size_t l = wb_strlen(name);
        if (name[l - 1] == ':') {
            is_dir = TRUE;
            wt = WBDISK;
        }
#ifdef PFS3_FREESTANDING
        if (!is_dir) {
            fs_stat_t st;
            if (vfs_stat(name, &st) == 0 && (st.mode & FS_MODE_IFDIR)) {
                is_dir = TRUE;
                wt = wb_strstr(name, "Trashcan") ? WBGARBAGE : WBDRAWER;
            }
        }
#endif
    }
    return icon_make_deficon_for_path(name, is_dir, wt);
}

BOOL PutDiskObject(const char *name, const struct DiskObject *diskobj) {
    if (!name || !diskobj) return FALSE;
    char ipath[256]; build_info_path(name, ipath, sizeof(ipath));
    UBYTE *buf = NULL; ULONG len = 0;
    if (!icon_write_info_buf(diskobj, &buf, &len)) return FALSE;
    int rc = wb_file_write_all(ipath, buf, len);
    wb_free(buf);
    return rc == 0;
}

BOOL DeleteDiskObject(const char *name) {
    if (!name) return FALSE;
    char ipath[256]; build_info_path(name, ipath, sizeof(ipath));
    return wb_file_delete(ipath) == 0;
}

void FreeDiskObject(struct DiskObject *dob) {
    if (!dob) return;
    if (dob->do_DefaultTool) wb_free(dob->do_DefaultTool);
    if (dob->do_ToolWindow) wb_free(dob->do_ToolWindow);
    if (dob->do_DrawerData) wb_free(dob->do_DrawerData);
    if (dob->do_ToolTypes) {
        for (int i = 0; i < dob->do_ToolTypeCount; i++) if (dob->do_ToolTypes[i]) wb_free(dob->do_ToolTypes[i]);
        wb_free(dob->do_ToolTypes);
    }
    if (dob->do_ARGBNormal) wb_free(dob->do_ARGBNormal);
    if (dob->do_ARGBSelected) wb_free(dob->do_ARGBSelected);
    wb_free(dob);
}

struct DiskObject *GetDefDiskObject(LONG type) {
    if (type >= 1 && type <= 8 && g_def_icons[type]) {
        return DupDiskObjectA(g_def_icons[type], NULL);
    }
    return icon_make_deficon_for_path("", type == WBDRAWER || type == WBDISK || type == WBGARBAGE, (int)type);
}

BOOL PutDefDiskObject(const struct DiskObject *diskobj) {
    if (!diskobj || diskobj->do_Type < 1 || diskobj->do_Type > 8) return FALSE;
    int t = (int)diskobj->do_Type;
    if (g_def_icons[t]) FreeDiskObject(g_def_icons[t]);
    g_def_icons[t] = DupDiskObjectA(diskobj, NULL);
    return g_def_icons[t] != NULL;
}

STRPTR FindToolType(STRPTR *toolTypeArray, const char *typeName) {
    if (!toolTypeArray || !typeName) return NULL;
    size_t tl = wb_strlen(typeName);
    for (int i = 0; toolTypeArray[i]; i++) {
        const char *tt = toolTypeArray[i];
        if (tt[0] == '(') continue; /* commented out */
        if (wb_strnicmp(tt, typeName, tl) == 0) {
            if (tt[tl] == '=') return (STRPTR)(tt + tl + 1);
            if (tt[tl] == '\0') return (STRPTR)(tt + tl);
        }
    }
    return NULL;
}

BOOL MatchToolValue(const char *typeString, const char *value) {
    if (!typeString || !value) return FALSE;
    size_t vl = wb_strlen(value);
    const char *p = typeString;
    while (*p) {
        const char *bar = wb_strchr(p, '|');
        size_t seg = bar ? (size_t)(bar - p) : wb_strlen(p);
        if (seg == vl && wb_strnicmp(p, value, vl) == 0) return TRUE;
        if (!bar) break;
        p = bar + 1;
    }
    return FALSE;
}

STRPTR BumpRevision(STRPTR newname, const char *oldname) {
    if (!newname || !oldname) return NULL;
    if (wb_strnicmp(oldname, "Copy_of_", 8) == 0) {
        wb_snprintf(newname, 64, "Copy_2_of_%s", oldname + 8);
    } else if (wb_strnicmp(oldname, "Copy_", 5) == 0) {
        const char *p = oldname + 5;
        int n = 0;
        while (*p >= '0' && *p <= '9') { n = n * 10 + (*p - '0'); p++; }
        if (n >= 2 && wb_strnicmp(p, "_of_", 4) == 0) {
            wb_snprintf(newname, 64, "Copy_%d_of_%s", n + 1, p + 4);
        } else {
            wb_snprintf(newname, 64, "Copy_of_%s", oldname);
        }
    } else {
        wb_snprintf(newname, 64, "Copy_of_%s", oldname);
    }
    return newname;
}

#define NDK_ICONA_DUMMY          (TAG_USER + 0x9000U)
#define IC_SetGlobalScreen       (NDK_ICONA_DUMMY + 2U)
#define IC_GetGlobalScreen       (NDK_ICONA_DUMMY + 3U)
#define IC_SetGlobalPrecision    (NDK_ICONA_DUMMY + 4U)
#define IC_GetGlobalPrecision    (NDK_ICONA_DUMMY + 5U)
#define IC_SetGlobalEmbossRect   (NDK_ICONA_DUMMY + 6U)
#define IC_GetGlobalEmbossRect   (NDK_ICONA_DUMMY + 7U)
#define IC_SetGlobalFrameless    (NDK_ICONA_DUMMY + 8U)
#define IC_GetGlobalFrameless    (NDK_ICONA_DUMMY + 9U)
#define IC_SetGlobalNewIcons     (NDK_ICONA_DUMMY + 10U)
#define IC_GetGlobalNewIcons     (NDK_ICONA_DUMMY + 11U)
#define IC_SetGlobalMaxNameLen   (NDK_ICONA_DUMMY + 67U)
#define IC_GetGlobalMaxNameLen   (NDK_ICONA_DUMMY + 68U)
#define IC_SetGlobalColorIcon    (NDK_ICONA_DUMMY + 77U)
#define IC_GetGlobalColorIcon    (NDK_ICONA_DUMMY + 78U)
#define IC_GetWidth              (NDK_ICONA_DUMMY + 39U)
#define IC_GetHeight             (NDK_ICONA_DUMMY + 41U)
#define IC_GetAspectRatio        (NDK_ICONA_DUMMY + 37U)
#define IC_IsPaletteMapped       (NDK_ICONA_DUMMY + 42U)
#define IC_GetScreen             (NDK_ICONA_DUMMY + 43U)
#define IC_HasRealImage2         (NDK_ICONA_DUMMY + 44U)
#define IC_IsNewIcon             (NDK_ICONA_DUMMY + 79U)
#define IC_IsNativeIcon          (NDK_ICONA_DUMMY + 80U)
#define IG_GetDefaultType        (NDK_ICONA_DUMMY + 45U)
#define IG_FailIfUnavailable     (NDK_ICONA_DUMMY + 47U)
#define IG_IsDefaultIcon         (NDK_ICONA_DUMMY + 49U)

static struct Screen *g_ic_global_scr = NULL;
static LONG g_ic_precision = 16;
static struct Rectangle g_ic_emboss = { 0, 0, 3, 3 };
static ULONG g_ic_frameless = 0U;
static ULONG g_ic_newicons = 1U;
static ULONG g_ic_coloricons = 1U;
static ULONG g_ic_max_namelen = 107U;

BOOL IconControlA(struct DiskObject *icon, const struct TagItem *tags) {
    if (!tags) return FALSE;
    struct TagItem *p = (struct TagItem *)tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        switch (ti->ti_Tag) {
            case IC_SetGlobalScreen:     g_ic_global_scr = (struct Screen *)(uintptr_t)ti->ti_Data; break;
            case IC_GetGlobalScreen:     if (ti->ti_Data) *(struct Screen **)(uintptr_t)ti->ti_Data = g_ic_global_scr; break;
            case IC_SetGlobalPrecision:  g_ic_precision = (LONG)ti->ti_Data; break;
            case IC_GetGlobalPrecision:  if (ti->ti_Data) *(LONG *)(uintptr_t)ti->ti_Data = g_ic_precision; break;
            case IC_SetGlobalEmbossRect: if (ti->ti_Data) g_ic_emboss = *(const struct Rectangle *)(uintptr_t)ti->ti_Data; break;
            case IC_GetGlobalEmbossRect: if (ti->ti_Data) *(struct Rectangle *)(uintptr_t)ti->ti_Data = g_ic_emboss; break;
            case IC_SetGlobalFrameless:  g_ic_frameless = (ULONG)ti->ti_Data; break;
            case IC_GetGlobalFrameless:  if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = g_ic_frameless; break;
            case IC_SetGlobalNewIcons:   g_ic_newicons = (ULONG)ti->ti_Data; break;
            case IC_GetGlobalNewIcons:   if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = g_ic_newicons; break;
            case IC_SetGlobalColorIcon:  g_ic_coloricons = (ULONG)ti->ti_Data; break;
            case IC_GetGlobalColorIcon:  if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = g_ic_coloricons; break;
            case IC_SetGlobalMaxNameLen: if (ti->ti_Data >= 30U && ti->ti_Data <= 255U) g_ic_max_namelen = (ULONG)ti->ti_Data; break;
            case IC_GetGlobalMaxNameLen: if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = g_ic_max_namelen; break;
            case IC_GetWidth:            if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && icon->do_ImgW) ? (ULONG)icon->do_ImgW : 40U; break;
            case IC_GetHeight:           if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && icon->do_ImgH) ? (ULONG)icon->do_ImgH : 36U; break;
            case IC_GetAspectRatio:      if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = 0x00010001U; break;
            case IC_IsPaletteMapped:     if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && icon->do_ARGBNormal) ? 1U : 0U; break;
            case IC_GetScreen:           if (ti->ti_Data) *(struct Screen **)(uintptr_t)ti->ti_Data = g_ic_global_scr; break;
            case IC_HasRealImage2:       if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = (icon && icon->do_ARGBSelected) ? 1U : 0U; break;
            case IC_IsNewIcon:           if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = 0U; break;
            case IC_IsNativeIcon:        if (ti->ti_Data) *(ULONG *)(uintptr_t)ti->ti_Data = 1U; break;
            default: break;
        }
    }
    return TRUE;
}

struct DiskObject *NewDiskObject(LONG type) {
    return GetDefDiskObject(type);
}

struct DiskObject *DupDiskObjectA(const struct DiskObject *diskObject, const struct TagItem *tags) {
    (void)tags;
    if (!diskObject) return NULL;
    UBYTE *buf = NULL; ULONG len = 0;
    if (!icon_write_info_buf(diskObject, &buf, &len)) return NULL;
    struct DiskObject *copy = icon_read_info_buf(buf, len);
    wb_free(buf);
    return copy;
}

void DrawIconStateA(struct RastPort *rp, const struct DiskObject *icon, const char *label,
                    LONG leftOffset, LONG topOffset, ULONG state, const struct TagItem *tags) {
    (void)tags;
    if (!rp || !icon) return;
    ULONG *px = (state != 0 && icon->do_ARGBSelected) ? icon->do_ARGBSelected : icon->do_ARGBNormal;
    int iw = icon->do_ImgW ? icon->do_ImgW : 40;
    int ih = icon->do_ImgH ? icon->do_ImgH : 36;
    if (px) gfx_blit_argb_alpha(rp, leftOffset, topOffset, iw, ih, px, iw);
    if (label && label[0]) {
        gfx_draw_text_argb(rp, leftOffset, topOffset + ih + 10, label, -1, 0xFF000000U, 0, FALSE);
    }
}

BOOL GetIconRectangleA(struct RastPort *rp, const struct DiskObject *icon, const char *label,
                       struct Rectangle *rect, const struct TagItem *tags) {
    (void)rp; (void)tags;
    if (!icon || !rect) return FALSE;
    int iw = icon->do_ImgW ? icon->do_ImgW : 40;
    int ih = icon->do_ImgH ? icon->do_ImgH : 36;
    int lw = label ? (int)wb_strlen(label) * 8 : 0;
    int w = lw > iw ? lw : iw;
    rect->MinX = 0;
    rect->MinY = 0;
    rect->MaxX = (WORD)(w - 1);
    rect->MaxY = (WORD)(ih + (label && label[0] ? 14 : 0) - 1);
    return TRUE;
}

struct DiskObject *GetIconTagList(const char *name, const struct TagItem *tags) {
    LONG def_type = 0;
    BOOL fail_unavail = FALSE;
    ULONG *is_def_out = NULL;
    if (tags) {
        struct TagItem *p = (struct TagItem *)tags, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == IG_GetDefaultType) def_type = (LONG)ti->ti_Data;
            else if (ti->ti_Tag == IG_FailIfUnavailable) fail_unavail = (ti->ti_Data != 0);
            else if (ti->ti_Tag == IG_IsDefaultIcon) is_def_out = (ULONG *)(uintptr_t)ti->ti_Data;
        }
    }
    struct DiskObject *dob = name ? GetDiskObject(name) : NULL;
    if (dob) {
        if (is_def_out) *is_def_out = 0U;
        return dob;
    }
    if (fail_unavail) return NULL;
    if (is_def_out) *is_def_out = 1U;
    return def_type > 0 ? GetDefDiskObject(def_type) : GetDiskObjectNew(name);
}

BOOL PutIconTagList(const char *name, const struct DiskObject *icon, const struct TagItem *tags) {
    (void)tags;
    return PutDiskObject(name, icon);
}

typedef struct icon_fl_rec {
    APTR fl_owner;
    APTR fl_mem;
    ULONG fl_size;
    struct icon_fl_rec *next;
} icon_fl_rec_t;
static icon_fl_rec_t *g_icon_fl_recs = NULL;

void FreeFreeList(APTR freelist) {
    if (!freelist) return;
    icon_fl_rec_t **pp = &g_icon_fl_recs;
    while (*pp) {
        if ((*pp)->fl_owner == freelist) {
            icon_fl_rec_t *r = *pp;
            *pp = r->next;
            if (r->fl_mem) wb_free(r->fl_mem);
            wb_free(r);
        } else {
            pp = &(*pp)->next;
        }
    }
}

BOOL AddFreeList(APTR freelist, APTR mem, ULONG size) {
    if (!freelist || !mem) return FALSE;
    icon_fl_rec_t *r = (icon_fl_rec_t *)wb_zalloc(sizeof(*r));
    if (!r) return FALSE;
    r->fl_owner = freelist;
    r->fl_mem = mem;
    r->fl_size = size;
    r->next = g_icon_fl_recs;
    g_icon_fl_recs = r;
    return TRUE;
}

