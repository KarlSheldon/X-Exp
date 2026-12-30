/* Example 01: Minimal AmigaDOS Hunk executable built with upstream GCC 13.3.0. */
#include <proto/exec.h>
#include <proto/dos.h>

static void put_u32(ULONG v) {
    char buf[16];
    int i = 0;
    if (v == 0) { PutStr("0"); return; }
    while (v > 0 && i < 15) { buf[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) {
        char ch[2];
        ch[0] = buf[--i];
        ch[1] = '\0';
        PutStr(ch);
    }
}

int main(int argc, char **argv) {
    PutStr("[NDK-01] Hello from pure AmigaDOS Hunk (GCC 13.3.0 + __amiga_lvo_call)!\n");
    PutStr("[NDK-01] SysBase lib_Version=");
    put_u32((ULONG)(SysBase ? SysBase->LibNode.lib_Version : 0));
    PutStr(", argc=");
    put_u32((ULONG)argc);
    for (int i = 1; i < argc; i++) {
        PutStr(" arg=");
        PutStr(argv[i]);
    }
    PutStr("\n");
    return 0;
}
