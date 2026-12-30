/* Clean-room amiga_compiler.h adapted for upstream GNU GCC 13.3.0 (m68k-linux-gnu-gcc). */
#ifndef AMIGA_COMPILER_H
#define AMIGA_COMPILER_H

#ifndef REG
#define REG(reg, arg) arg
#endif
#ifndef ASM
#define ASM
#endif
#ifndef SAVEDS
#define SAVEDS
#endif
#ifndef INLINE
#define INLINE static inline
#endif
#ifndef STDARGS
#define STDARGS
#endif
#ifndef VARARGS68K
#define VARARGS68K
#endif
#ifndef ALIGNED
#define ALIGNED __attribute__((aligned(4)))
#endif
#ifndef PACKED
#define PACKED __attribute__((packed))
#endif
#ifndef UNUSED
#define UNUSED __attribute__((unused))
#endif
#ifndef CHIP
#define CHIP
#endif
#ifndef FAR
#define FAR
#endif
#ifndef INTERRUPT
#define INTERRUPT
#endif
#ifndef __stdargs
#define __stdargs
#endif
#ifndef __saveds
#define __saveds
#endif
#ifndef __asm
#define __asm(x)
#endif
#ifndef __reg
#define __reg(x)
#endif

#endif /* AMIGA_COMPILER_H */
