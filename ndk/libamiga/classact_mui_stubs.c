/* Clean-room helper wrappers for libclassact.a and libmui.a. */
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

extern void *MUIMasterBase;
extern void *ClassActBase;
extern unsigned long __amiga_lvo_call(void *base, long neg_lvo, const unsigned long *regs14);

void *MUI_NewObjectA(const char *cls_name, const unsigned long *taglist) {
    if (!MUIMasterBase || !cls_name) return NULL;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[8] = (unsigned long)(uintptr_t)cls_name; /* A0 */
    r[9] = (unsigned long)(uintptr_t)taglist;  /* A1 */
    return (void *)(uintptr_t)__amiga_lvo_call(MUIMasterBase, -30, r);
}

void *MUI_NewObject(const char *cls_name, unsigned long tag1, ...) {
    unsigned long tv[66];
    unsigned long ti = 0;
    va_list ap;
    va_start(ap, tag1);
    unsigned long t = tag1;
    while (ti < 64UL) {
        tv[ti++] = t;
        if (t == 0UL) break;
        tv[ti++] = va_arg(ap, unsigned long);
        t = va_arg(ap, unsigned long);
    }
    tv[ti] = 0;
    va_end(ap);
    return MUI_NewObjectA(cls_name, tv);
}

void *MUI_MakeObjectA(long type, const unsigned long *params) {
    if (!MUIMasterBase) return NULL;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[0] = (unsigned long)type;
    r[8] = (unsigned long)(uintptr_t)params;
    return (void *)(uintptr_t)__amiga_lvo_call(MUIMasterBase, -120, r);
}

void *CA_NewObjectA(const char *cls_name, const unsigned long *taglist) {
    if (!ClassActBase || !cls_name) return NULL;
    unsigned long r[14];
    for (int i = 0; i < 14; i++) r[i] = 0;
    r[8] = (unsigned long)(uintptr_t)cls_name;
    r[9] = (unsigned long)(uintptr_t)taglist;
    return (void *)(uintptr_t)__amiga_lvo_call(ClassActBase, -30, r);
}

void *CA_NewObject(const char *cls_name, unsigned long tag1, ...) {
    unsigned long tv[66];
    unsigned long ti = 0;
    va_list ap;
    va_start(ap, tag1);
    unsigned long t = tag1;
    while (ti < 64UL) {
        tv[ti++] = t;
        if (t == 0UL) break;
        tv[ti++] = va_arg(ap, unsigned long);
        t = va_arg(ap, unsigned long);
    }
    tv[ti] = 0;
    va_end(ap);
    return CA_NewObjectA(cls_name, tv);
}
