#ifndef __glx_h_
#define __glx_h_

#include <GL/gl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void *GLXContext;
typedef unsigned long GLXDrawable;
typedef void *GLXDisplay;

#define GLX_RGBA         4
#define GLX_DOUBLEBUFFER 5
#define GLX_DEPTH_SIZE   12

GLXContext glXCreateContext(void *dpy, void *vis, GLXContext shareList, int direct);
void       glXDestroyContext(void *dpy, GLXContext ctx);
int        glXMakeCurrent(void *dpy, GLXDrawable drawable, GLXContext ctx);
void       glXSwapBuffers(void *dpy, GLXDrawable drawable);
const char *glXQueryExtensionsString(void *dpy, int screen);
void      *glXGetProcAddress(const GLubyte *procName);

#ifdef __cplusplus
}
#endif

#endif /* __glx_h_ */
