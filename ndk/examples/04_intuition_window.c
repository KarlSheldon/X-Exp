/* Example 04: Opening an Intuition window and rendering text via graphics.library. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <intuition/intuition.h>

struct IntuitionBase *IntuitionBase = NULL;
struct GfxBase *GfxBase = NULL;

int main(void) {
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37);
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 37);
    if (!IntuitionBase || !GfxBase) {
        PutStr("[NDK-04] Failed to open intuition/graphics libraries\n");
        if (GfxBase) CloseLibrary((struct Library *)GfxBase);
        if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
        return 10;
    }

    struct NewWindow nw;
    for (unsigned long i = 0; i < sizeof(nw); i++) ((unsigned char *)&nw)[i] = 0;
    nw.LeftEdge = 120;
    nw.TopEdge = 80;
    nw.Width = 340;
    nw.Height = 96;
    nw.DetailPen = 0;
    nw.BlockPen = 1;
    nw.IDCMPFlags = IDCMP_CLOSEWINDOW;
    nw.Flags = WFLG_CLOSEGADGET | WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_ACTIVATE;
    nw.Title = (UBYTE *)"AmigaOS68k NDK Demo Window";
    nw.Type = WBENCHSCREEN;

    struct Window *win = OpenWindow(&nw);
    if (win) {
        Move(win->RPort, 20, 44);
        Text(win->RPort, (CONST_STRPTR)"Hello Workbench from GCC 13.3.0!", 32);
        Delay(50);
        CloseWindow(win);
        PutStr("[NDK-04] Opened, rendered, and closed Intuition window cleanly.\n");
    } else {
        PutStr("[NDK-04] OpenWindow returned NULL (Workbench not open?)\n");
    }

    CloseLibrary((struct Library *)GfxBase);
    CloseLibrary((struct Library *)IntuitionBase);
    return 0;
}
