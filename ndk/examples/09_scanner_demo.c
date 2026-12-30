/* Example 09: Canon/HP/Epson USB+WiFi Scanner (scanner.device v40.1 LVOs -42..-84) Hunk demo. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/scanner.h>
#include <amigaos68k/scanner_vendors.h>
#include <amigaos68k/printer_vendors.h>
#include <exec/io.h>

struct Library *ScannerBase = NULL;

static void put_u32(ULONG v) {
    char buf[16];
    int i = 0;
    if (v == 0) { PutStr("0"); return; }
    while (v > 0 && i < 15) { buf[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) { char s[2] = { buf[--i], 0 }; PutStr(s); }
}

int main(void) {
    int fails = 0;
    struct MsgPort *mp = CreateMsgPort();
    struct IOStdReq *ior = mp ? (struct IOStdReq *)CreateIORequest(mp, sizeof(struct IOStdReq)) : NULL;
    if (!mp || !ior) {
        PutStr("[NDK-09] FAIL: CreateMsgPort/CreateIORequest\n");
        return 10;
    }
    if (OpenDevice((STRPTR)"scanner.device", 0, (struct IORequest *)ior, 0) != 0) {
        PutStr("[NDK-09] FAIL: OpenDevice scanner.device\n");
        DeleteIORequest((struct IORequest *)ior);
        DeleteMsgPort(mp);
        return 10;
    }
    ScannerBase = (struct Library *)ior->io_Device;

    scan_prefs_t orig_sp, sp;
    Scan_GetPrefs(&orig_sp);
    sp = orig_sp;
    PutStr("[NDK-09] Current scanner DPI=");
    put_u32((ULONG)sp.dpi);
    PutStr("\n");

    scan_discovered_t devs[4];
    LONG nd = Scan_Discover((CONST_STRPTR)"", devs, 4);
    PutStr("[NDK-09] Discovered scanners=");
    put_u32((ULONG)(nd > 0 ? nd : 0));
    PutStr("\n");

    sp.driver_id = SCAN_DRV_EPSON_ESCI;
    sp.transport = SCAN_TRANS_USB;
    sp.color_mode = SCAN_MODE_COLOR;
    sp.dpi = 150;
    sp.out_scale_w = 96;
    sp.out_scale_h = 72;
    sp.keep_aspect = 0;
    sp.preview_before_copy = 0;
    sp.copy_printer_drv = PRN_DRV_PDF;
    sp.copy_printer_trans = PRN_TRANS_FILE;
    Scan_SetPrefs(&sp);

    scan_image_t raw;
    if (Scan_Acquire(&sp, &raw) != 0 || !raw.argb) {
        PutStr("[NDK-09] FAIL: Scan_Acquire\n");
        fails++;
    } else {
        scan_crop_rect_t cr = { 16, 12, 120, 90 };
        scan_image_t out;
        if (Scan_CropScale(&raw, &cr, &sp, &out) != 0 || !out.argb || out.w != 96 || out.h != 72) {
            PutStr("[NDK-09] FAIL: Scan_CropScale\n");
            fails++;
        } else {
            if (Scan_SaveFormat(&out, (CONST_STRPTR)"RAM:ndk09.png", DT_PIC_FMT_PNG) != 0) {
                PutStr("[NDK-09] FAIL: Scan_SaveFormat PNG\n");
                fails++;
            }
            if (Scan_SavePDF(&out, (CONST_STRPTR)"RAM:ndk09.pdf") != 0) {
                PutStr("[NDK-09] FAIL: Scan_SavePDF\n");
                fails++;
            }
            if (Scan_CopyToPrinter(&out, &sp) != 0) {
                PutStr("[NDK-09] FAIL: Scan_CopyToPrinter\n");
                fails++;
            }
        }
    }

    Scan_SetPrefs(&orig_sp);
    CloseDevice((struct IORequest *)ior);
    DeleteIORequest((struct IORequest *)ior);
    DeleteMsgPort(mp);

    if (fails == 0) {
        PutStr("[NDK-09] SCANNER DEVICE + LVO PASS!\n");
        return 0;
    }
    return 10;
}
