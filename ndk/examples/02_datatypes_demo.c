/* Example 02: AmigaDOS Hunk querying datatypes.library v47.2 (incl. GID_DISKIMAGE). */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/datatypes.h>
#include <datatypes/datatypes.h>
#include <amigaos68k/datatypes_ext.h>

struct Library *DataTypesBase = NULL;

int main(int argc, char **argv) {
    const char *path = (argc > 1) ? argv[1] : "SYS:Samples/cdrom_demo.iso";
    DataTypesBase = OpenLibrary("datatypes.library", 39);
    if (!DataTypesBase) {
        PutStr("[NDK-02] Failed to open datatypes.library\n");
        return 10;
    }
    PutStr("[NDK-02] Probing DataType for: ");
    PutStr(path);
    PutStr("\n");

    struct DataType *dt = ObtainDataTypeA(DTST_FILE, (APTR)path, NULL);
    if (dt) {
        PutStr("[NDK-02] BaseName: ");
        PutStr(dt->dtn_Header ? (const char *)dt->dtn_Header->dth_BaseName : "?");
        PutStr("\n");
        ReleaseDataType(dt);
    } else {
        PutStr("[NDK-02] ObtainDataTypeA returned NULL\n");
    }

    Object *obj = NewDTObjectA((CONST_STRPTR)path, NULL);
    if (obj) {
        PutStr("[NDK-02] NewDTObjectA succeeded!\n");
        DisposeDTObject(obj);
    }
    CloseLibrary(DataTypesBase);
    return 0;
}
