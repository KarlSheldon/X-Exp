/* Clean-room libnix_amiga.a — AmigaOS <-> POSIX path & break/delay compatibility helpers. */
#include <stddef.h>
#include <stdint.h>

int __amiga_to_posix_path(const char *amiga_path, char *out, size_t cap) {
    if (!amiga_path || !out || cap < 2) return -1;
    size_t i = 0;
    if ((amiga_path[0] == 'S' || amiga_path[0] == 's') &&
        (amiga_path[1] == 'Y' || amiga_path[1] == 'y') &&
        (amiga_path[2] == 'S' || amiga_path[2] == 's') && amiga_path[3] == ':') {
        const char *p = "/sys/";
        while (*p && i + 1 < cap) out[i++] = *p++;
        amiga_path += 4;
    } else if ((amiga_path[0] == 'R' || amiga_path[0] == 'r') &&
               (amiga_path[1] == 'A' || amiga_path[1] == 'a') &&
               (amiga_path[2] == 'M' || amiga_path[2] == 'm') && amiga_path[3] == ':') {
        const char *p = "/ram/";
        while (*p && i + 1 < cap) out[i++] = *p++;
        amiga_path += 4;
    } else if ((amiga_path[0] == 'T' || amiga_path[0] == 't') && amiga_path[1] == ':') {
        const char *p = "/tmp/";
        while (*p && i + 1 < cap) out[i++] = *p++;
        amiga_path += 2;
    }
    while (*amiga_path && i + 1 < cap) {
        out[i++] = *amiga_path++;
    }
    out[i] = '\0';
    return 0;
}

int __posix_to_amiga_path(const char *posix_path, char *out, size_t cap) {
    if (!posix_path || !out || cap < 2) return -1;
    size_t i = 0;
    if (posix_path[0] == '/' && posix_path[1] == 's' && posix_path[2] == 'y' &&
        posix_path[3] == 's' && (posix_path[4] == '/' || posix_path[4] == '\0')) {
        const char *p = "SYS:";
        while (*p && i + 1 < cap) out[i++] = *p++;
        posix_path += posix_path[4] ? 5 : 4;
    } else if (posix_path[0] == '/' && posix_path[1] == 't' && posix_path[2] == 'm' &&
               posix_path[3] == 'p' && (posix_path[4] == '/' || posix_path[4] == '\0')) {
        const char *p = "T:";
        while (*p && i + 1 < cap) out[i++] = *p++;
        posix_path += posix_path[4] ? 5 : 4;
    } else if (posix_path[0] == '/' && posix_path[1] == 'r' && posix_path[2] == 'a' &&
               posix_path[3] == 'm' && (posix_path[4] == '/' || posix_path[4] == '\0')) {
        const char *p = "RAM:";
        while (*p && i + 1 < cap) out[i++] = *p++;
        posix_path += posix_path[4] ? 5 : 4;
    }
    while (*posix_path && i + 1 < cap) {
        out[i++] = *posix_path++;
    }
    out[i] = '\0';
    return 0;
}

extern unsigned long __amiga_lvo_call(void *base, long neg_lvo, const unsigned long *regs14);
extern void *SysBase;

int __amiga_chkabort(void) {
    if (!SysBase) return 0;
    unsigned long r[14] = {0};
    unsigned long sig = __amiga_lvo_call(SysBase, -306 /* SetSignal */, r);
    return (sig & (1UL << 12) /* SIGBREAKF_CTRL_C */) ? 1 : 0;
}
int chkabort(void) { return __amiga_chkabort(); }
void __amiga_chkbkpt(void) { }
