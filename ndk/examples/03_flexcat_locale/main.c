/* Example 03: FlexCat + locale.library IFF FORM CTLG localization demo. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/locale.h>
#include <libraries/locale.h>

#define MSG_GREETING 1
#define MSG_STATUS   2

struct LocaleBase *LocaleBase = NULL;

int main(void) {
    LocaleBase = (struct LocaleBase *)OpenLibrary("locale.library", 38);
    if (!LocaleBase) {
        PutStr("[NDK-03] locale.library unavailable, using built-in strings.\n");
        PutStr("[NDK-03] Hello from AmigaOS68k FlexCat Localization!\n");
        return 0;
    }
    struct Catalog *cat = OpenCatalogA(NULL, "demo.catalog", NULL);
    CONST_STRPTR s1 = GetCatalogStr(cat, MSG_GREETING, "Hello from AmigaOS68k FlexCat Localization!");
    CONST_STRPTR s2 = GetCatalogStr(cat, MSG_STATUS,   "Catalog ready (IFF FORM CTLG).");
    PutStr("[NDK-03] ");
    PutStr((const char *)s1);
    PutStr("\n[NDK-03] ");
    PutStr((const char *)s2);
    PutStr("\n");
    if (cat) CloseCatalog(cat);
    CloseLibrary((struct Library *)LocaleBase);
    return 0;
}
