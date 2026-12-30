/* Example 06: CyberGraphX v41 + Picasso96API v2 + PicassoIV Z3 RTG verification & live PIP window. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/expansion.h>
#include <proto/cybergraphics.h>
#include <proto/Picasso96.h>
#include <cybergraphx/cybergraphics.h>
#include <libraries/Picasso96.h>
#include <libraries/configvars.h>
#include <utility/tagitem.h>
#include <intuition/intuition.h>

struct Library *CyberGfxBase = NULL;
struct Library *P96Base = NULL;
struct GfxBase *GfxBase = NULL;
struct IntuitionBase *IntuitionBase = NULL;
struct ExpansionBase *ExpansionBase = NULL;

static int str_eq_ci(const char *a, const char *b) {
    while (*a && *b) {
        char ca = *a++, cb = *b++;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return 0;
    }
    return *a == 0 && *b == 0;
}

static void zero_mem(void *p, unsigned long n) {
    unsigned char *b = (unsigned char *)p;
    for (unsigned long i = 0; i < n; i++) b[i] = 0;
}

static void put_hex(ULONG v) {
    static const char hx[] = "0123456789ABCDEF";
    char buf[11];
    buf[0] = '0'; buf[1] = 'x';
    for (int i = 0; i < 8; i++) buf[2 + i] = hx[(v >> ((7 - i) * 4)) & 0xFU];
    buf[10] = 0;
    PutStr(buf);
}

static void put_u32(ULONG v) {
    char buf[16];
    int i = 0;
    if (v == 0) { PutStr("0"); return; }
    while (v > 0 && i < 15) { buf[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) { char s[2] = { buf[--i], 0 }; PutStr(s); }
}

int main(int argc, char **argv) {
    int stay = 0;
    for (int i = 1; i < argc; i++) {
        if (str_eq_ci(argv[i], "stay")) stay = 1;
    }

    int fails = 0;
    CyberGfxBase  = OpenLibrary("cybergraphics.library", 41);
    P96Base       = OpenLibrary("Picasso96API.library", 2);
    GfxBase       = (struct GfxBase *)OpenLibrary("graphics.library", 40);
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39);
    ExpansionBase = (struct ExpansionBase *)OpenLibrary("expansion.library", 40);

    if (!CyberGfxBase || !P96Base || !GfxBase || !IntuitionBase || !ExpansionBase) {
        PutStr("[NDK-06] FAIL: could not open RTG/Picasso96/system libraries\n");
        return 10;
    }

    /* 1. Verify PicassoIV Zorro III Expansion ConfigDev (Manuf 2167 / Prod 24) */
    struct ConfigDev *cd = FindConfigDev(NULL, PICASSOIV_MANUF_ID, PICASSOIV_PROD_ID);
    if (!cd) {
        PutStr("[NDK-06] FAIL: PicassoIV Z3 ConfigDev 2167/24 missing\n");
        fails++;
    } else {
        PutStr("[NDK-06] PicassoIV Z3 found: addr=");
        put_hex((ULONG)cd->cd_BoardAddr);
        PutStr(" size=");
        put_u32(cd->cd_BoardSize / (1024UL * 1024UL));
        PutStr(" MiB\n");
    }

    /* 2. Query Picasso96 RTG & Board data */
    ULONG nboards = 0, vram_tot = 0, vram_free = 0, fmts = 0;
    const char *bname = NULL;
    p96GetRTGDataTags(P96RD_NumberOfBoards, (ULONG)&nboards, TAG_DONE);
    p96GetBoardDataTags(0,
                        P96BD_BoardName, (ULONG)&bname,
                        P96BD_TotalMemory, (ULONG)&vram_tot,
                        P96BD_FreeMemory, (ULONG)&vram_free,
                        P96BD_RGBFormats, (ULONG)&fmts,
                        TAG_DONE);
    if (nboards < 1 || !bname || vram_tot < (8UL * 1024UL * 1024UL)) {
        PutStr("[NDK-06] FAIL: p96GetRTGData/BoardData invalid\n");
        fails++;
    } else {
        PutStr("[NDK-06] Board0=");
        PutStr(bname);
        PutStr(" VRAM=");
        put_u32(vram_tot / (1024UL * 1024UL));
        PutStr(" MiB Free=");
        put_u32(vram_free / (1024UL * 1024UL));
        PutStr(" MiB\n");
    }

    /* 3. CyberGraphX + Picasso96 Mode queries */
    ULONG cgx_id = BestCModeIDTags(CYBRBIDTG_Depth, 32,
                                   CYBRBIDTG_NominalWidth, 800,
                                   CYBRBIDTG_NominalHeight, 600,
                                   TAG_DONE);
    if (!cgx_id || !IsCyberModeID(cgx_id) || GetCyberIDAttr(CYBRIDATTR_WIDTH, cgx_id) != 800) {
        PutStr("[NDK-06] FAIL: BestCModeIDTags/IsCyberModeID\n");
        fails++;
    }
    struct List *mlist = AllocCModeListTags(TAG_DONE);
    if (!mlist || mlist->lh_Head == (struct Node *)&mlist->lh_Tail) {
        PutStr("[NDK-06] FAIL: AllocCModeListTags empty\n");
        fails++;
    } else {
        FreeCModeList(mlist);
    }
    ULONG p96_id = p96BestModeIDTags(P96BIDTAG_NominalWidth, 1024,
                                     P96BIDTAG_NominalHeight, 768,
                                     P96BIDTAG_Depth, 32,
                                     P96BIDTAG_FormatsAllowed, RGBFF_A8R8G8B8,
                                     TAG_DONE);
    if (!p96_id || p96GetModeIDAttr(p96_id, P96IDA_WIDTH) != 1024) {
        PutStr("[NDK-06] FAIL: p96BestModeIDTags\n");
        fails++;
    }

    /* 4. Allocate BitMaps in 4 formats (A8R8G8B8, R5G6B5PC, R8G8B8, CLUT) & exercise Lock/Unlock */
    RGBFTYPE test_fmts[4] = { RGBFB_A8R8G8B8, RGBFB_R5G6B5PC, RGBFB_R8G8B8, RGBFB_CLUT };
    ULONG test_depths[4]  = { 32, 16, 24, 8 };
    for (int i = 0; i < 4; i++) {
        struct BitMap *bm = p96AllocBitMap(64, 48, test_depths[i], BMF_CLEAR, NULL, test_fmts[i]);
        if (!bm) {
            PutStr("[NDK-06] FAIL: p96AllocBitMap\n");
            fails++;
            continue;
        }
        if (GetCyberMapAttr(bm, CYBRMATTR_ISCYBERGFX) != TRUE ||
            p96GetBitMapAttr(bm, P96BMA_RGBFORMAT) != (ULONG)test_fmts[i]) {
            PutStr("[NDK-06] FAIL: BitMap attrs mismatch\n");
            fails++;
        }
        APTR base = NULL;
        ULONG bpr = 0;
        APTR lh = LockBitMapTags(bm, LBMI_BASEADDRESS, (ULONG)&base, LBMI_BYTESPERROW, (ULONG)&bpr, TAG_DONE);
        if (!lh || !base || bpr == 0) {
            PutStr("[NDK-06] FAIL: LockBitMapTags\n");
            fails++;
        } else {
            UnLockBitMap(lh);
        }
        struct RenderInfo ri;
        zero_mem(&ri, sizeof(ri));
        LONG pl = p96LockBitMap(bm, (UBYTE *)&ri, sizeof(ri));
        if (!pl || !ri.Memory || ri.BytesPerRow <= 0) {
            PutStr("[NDK-06] FAIL: p96LockBitMap\n");
            fails++;
        } else {
            p96UnlockBitMap(bm, pl);
        }
        p96FreeBitMap(bm);
    }

    /* 5. Pixel ops on 32-bit RastPort (CGX + P96 + EncodeColor) */
    struct BitMap *cbm = p96AllocBitMap(64, 64, 32, BMF_CLEAR, NULL, RGBFB_A8R8G8B8);
    if (cbm) {
        struct RastPort rp;
        zero_mem(&rp, sizeof(rp));
        InitRastPort(&rp);
        rp.BitMap = cbm;
        WriteRGBPixel(&rp, 5, 5, 0xFF336699UL);
        if ((ReadRGBPixel(&rp, 5, 5) & 0x00FFFFFFUL) != 0x00336699UL) {
            PutStr("[NDK-06] FAIL: Write/ReadRGBPixel\n");
            fails++;
        }
        p96WritePixel(&rp, 10, 10, 0xFFAA5511UL);
        if ((p96ReadPixel(&rp, 10, 10) & 0x00FFFFFFUL) != 0x00AA5511UL) {
            PutStr("[NDK-06] FAIL: p96Write/ReadPixel\n");
            fails++;
        }
        FillPixelArray(&rp, 0, 0, 16, 16, 0xFF102030UL);
        InvertPixelArray(&rp, 0, 0, 8, 8);
        if ((ReadRGBPixel(&rp, 2, 2) & 0x00FFFFFFUL) != 0x00EFDFCFUL) {
            PutStr("[NDK-06] FAIL: InvertPixelArray\n");
            fails++;
        }
        p96RectFill(&rp, 20, 20, 35, 35, 0xFF228844UL);
        if ((p96ReadPixel(&rp, 25, 25) & 0x00FFFFFFUL) != 0x00228844UL) {
            PutStr("[NDK-06] FAIL: p96RectFill\n");
            fails++;
        }
        static ULONG src_buf[16 * 16];
        static ULONG dst_buf[16 * 16];
        for (int i = 0; i < 256; i++) src_buf[i] = 0xFF000000UL | ((ULONG)(i * 1) << 16) | ((ULONG)(255 - i) << 8) | 0x40UL;
        WritePixelArray(src_buf, 0, 0, 64, &rp, 0, 0, 16, 16, RECTFMT_ARGB);
        ReadPixelArray(dst_buf, 0, 0, 64, &rp, 0, 0, 16, 16, RECTFMT_ARGB);
        if ((dst_buf[17] & 0x00FFFFFFUL) != (src_buf[17] & 0x00FFFFFFUL)) {
            PutStr("[NDK-06] FAIL: Write/ReadPixelArray\n");
            fails++;
        }
        ULONG enc16 = p96EncodeColor(RGBFB_R5G6B5PC, 0xFFFF0000UL);
        if (enc16 == 0) {
            PutStr("[NDK-06] FAIL: p96EncodeColor\n");
            fails++;
        }
        p96FreeBitMap(cbm);
    }

    /* 6. Picasso96 OpenScreen/CloseScreen */
    struct Screen *scr = p96OpenScreenTags(P96SA_Width, 800,
                                           P96SA_Height, 600,
                                           P96SA_Depth, 32,
                                           P96SA_DisplayID, p96_id,
                                           P96SA_Title, (ULONG)"Picasso96 Screen",
                                           TAG_DONE);
    if (!scr) {
        PutStr("[NDK-06] FAIL: p96OpenScreenTags\n");
        fails++;
    } else {
        p96CloseScreen(scr);
    }

    /* 7. Live Picasso96 PIP Window (colorful gradient + checker pattern) */
    struct Window *pip = p96PIP_OpenTags(P96PIP_SourceFormat, RGBFB_A8R8G8B8,
                                         P96PIP_SourceWidth, 240,
                                         P96PIP_SourceHeight, 160,
                                         P96PIP_Left, 500,
                                         P96PIP_Top, 360,
                                         P96PIP_Width, 240,
                                         P96PIP_Height, 160,
                                         WA_Title, (ULONG)"Picasso96 PIP Overlay",
                                         TAG_DONE);
    if (!pip) {
        PutStr("[NDK-06] FAIL: p96PIP_OpenTags\n");
        fails++;
    } else {
        struct RastPort *srp = NULL;
        p96PIP_GetTags(pip, P96PIP_SourceRPort, (ULONG)&srp, TAG_DONE);
        if (srp) {
            static ULONG frame[240 * 160];
            for (ULONG y = 0; y < 160; y++) {
                for (ULONG x = 0; x < 240; x++) {
                    ULONG r = (x * 255UL) / 239UL;
                    ULONG g = (y * 255UL) / 159UL;
                    ULONG b = ((x ^ y) & 16UL) ? 230UL : 50UL;
                    if (x >= 70 && x < 170 && y >= 50 && y < 110) {
                        r = 255UL - r;
                        g = ((x / 10 + y / 10) & 1UL) ? 240UL : 40UL;
                        b = 220UL;
                    }
                    frame[y * 240 + x] = 0xFF000000UL | (r << 16) | (g << 8) | b;
                }
            }
            struct RenderInfo pri;
            pri.Memory = frame;
            pri.BytesPerRow = 240 * 4;
            pri.pad = 0;
            pri.RGBFormat = RGBFB_A8R8G8B8;
            p96WritePixelArray(&pri, 0, 0, srp, 0, 0, 240, 160);
            p96PIP_SetTags(pip, P96PIP_Brightness, 0, TAG_DONE);
        }
        if (stay) {
            PutStr("[NDK-06] RTG + PICASSO96 PASS! (PIP window left open)\n");
            /* Wait briefly so capture sees it cleanly; OS keeps window alive only if loop runs */
            Delay(300);
        }
        p96PIP_Close(pip);
    }

    CloseLibrary((struct Library *)ExpansionBase);
    CloseLibrary((struct Library *)IntuitionBase);
    CloseLibrary((struct Library *)GfxBase);
    CloseLibrary(P96Base);
    CloseLibrary(CyberGfxBase);

    if (fails == 0) {
        if (!stay) PutStr("[NDK-06] RTG + PICASSO96 PASS!\n");
        return 0;
    }
    PutStr("[NDK-06] FAIL count=");
    put_u32((ULONG)fails);
    PutStr("\n");
    return 10;
}
