#include <GL/gl.h>
#include <GL/glx.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <vulkan/vulkan.h>
#include <mesa/mesa_pv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0, g_fail = 0;
static void check(int cond, const char *name) {
    if (cond) { g_pass++; printf("  [PASS] %s\n", name); }
    else      { g_fail++; printf("  [FAIL] %s\n", name); }
}

int main(void) {
    puts("[MESA3D-TEST] Starting full Mesa 3D / OpenGL / EGL / GLES / Vulkan compliance suite");

    /* 1. PV_MESA Bridge & Fail-Closed Auth */
    int pv_ok = mesa_pv_available();
    check(pv_ok, "PV_MESA bridge magic responds ('MESA')");
    if (pv_ok) {
        mesa_pv_set_auth(0, 0);
        check(mesa_pv_read(PV_MESA_AUTH_STATE) == 0U, "mesa3d.x64 defaults/revokes to unauthorized");
        char info[512];
        check(mesa_pv_query_info(info, sizeof(info)) > 16 && strstr(info, "mesa_ver=24.3") != NULL,
              "MESA_CMD_QUERY_INFO reports Mesa 24.3");
        /* Authorize mesa3d.x64 (SYS|SCR|IPC|ARX = 0x35) */
        mesa_pv_set_auth(1, 0x35U);
        check(mesa_pv_read(PV_MESA_AUTH_STATE) == 1U, "mesa3d.x64 authorizes cleanly with SCR|IPC caps");
        uint32_t us = 0, tps = 0;
        check(mesa_pv_bench(&us, &tps) == 0 && tps > 0, "x64 host triangle benchmark executes");
        printf("    (x64 bench: 256 tris in %u us = %u tris/sec)\n", us, tps);
        /* Test Workbench mode toggle */
        mesa_pv_write(PV_MESA_MODE, MESA_MODE_WORKBENCH);
        check(mesa_pv_read(PV_MESA_MODE) == MESA_MODE_WORKBENCH, "PV_MESA_MODE switches to Workbench");
        mesa_pv_write(PV_MESA_MODE, MESA_MODE_NORMAL_RTG);
        check(mesa_pv_read(PV_MESA_MODE) == MESA_MODE_NORMAL_RTG, "PV_MESA_MODE restores Normal RTG");
    }

    /* 2. OpenGL 3.3 Compatibility + Software Fallback + x64 Bridge */
    uint32_t fb[128 * 128];
    void *ctx = aiXGLCreateContext(128, 128, fb);
    check(ctx != NULL, "aiXGLCreateContext(128x128)");
    aiXGLMakeCurrent(ctx);
    check(strstr((const char *)glGetString(GL_VERSION), "3.3") != NULL, "glGetString(GL_VERSION) reports 3.3");

    /* Draw centered red triangle via x64 bridge */
    glViewport(0, 0, 128, 128);
    glClearColor(0.0f, 0.0f, 0.5f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glBegin(GL_TRIANGLES);
    glColor3f(1.0f, 0.0f, 0.0f);
    glVertex3f( 0.0f,  0.6f, 0.0f);
    glVertex3f(-0.6f, -0.6f, 0.0f);
    glVertex3f( 0.6f, -0.6f, 0.0f);
    glEnd();
    glFinish();
    uint8_t px[4] = { 0 };
    glReadPixels(64, 64, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    check(px[0] > 200 && px[1] < 20 && px[2] < 20, "OpenGL x64-bridge triangle rasterizes red center pixel");
    glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    check(px[2] > 100 && px[0] < 20, "OpenGL clear color fills blue corner pixel");

    /* Software fallback path verification */
    aiXGLSetForceSW(1);
    glClearColor(0.0f, 0.5f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glReadPixels(10, 10, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    check(px[1] > 100 && px[0] < 20 && px[2] < 20, "OpenGL software fallback renders green clear pixel");
    aiXGLSetForceSW(0);

    /* VBO + Shaders */
    GLuint vbo = 0; glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    float verts[9] = { 0.0f, 0.5f, 0.0f, -0.5f, -0.5f, 0.0f, 0.5f, -0.5f, 0.0f };
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, NULL);
    glColor3f(1.0f, 1.0f, 0.0f);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glFinish();
    glReadPixels(64, 64, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    check(px[0] > 200 && px[1] > 200 && px[2] < 20, "VBO glDrawArrays renders yellow center pixel");

    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glCompileShader(vs);
    GLint ok = 0; glGetShaderiv(vs, GL_COMPILE_STATUS, &ok);
    GLuint pg = glCreateProgram(); glAttachShader(pg, vs); glLinkProgram(pg);
    GLint lok = 0; glGetProgramiv(pg, GL_LINK_STATUS, &lok);
    check(ok == 1 && lok == 1, "GLSL shader compile + program link succeed");
    glDeleteProgram(pg); glDeleteShader(vs); glDeleteBuffers(1, &vbo);
    aiXGLDestroyContext(ctx);

    /* 3. EGL 1.5 + OpenGL ES 3.0 */
    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint maj = 0, min = 0, ncfg = 0;
    EGLConfig cfg = NULL;
    check(eglInitialize(dpy, &maj, &min) == EGL_TRUE && maj == 1 && min == 5, "EGL 1.5 initializes");
    check(eglChooseConfig(dpy, NULL, &cfg, 1, &ncfg) == EGL_TRUE && ncfg == 1, "eglChooseConfig returns config");
    EGLint sa[] = { EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE };
    EGLSurface surf = eglCreatePbufferSurface(dpy, cfg, sa);
    EGLContext ectx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, NULL);
    check(surf && ectx && eglMakeCurrent(dpy, surf, surf, ectx) == EGL_TRUE, "EGL surface/context MakeCurrent");
    check(eglSwapBuffers(dpy, surf) == EGL_TRUE, "eglSwapBuffers succeeds");
    eglDestroyContext(dpy, ectx); eglDestroySurface(dpy, surf); eglTerminate(dpy);

    /* 4. Vulkan 1.3 */
    uint32_t vver = 0;
    check(vkEnumerateInstanceVersion(&vver) == VK_SUCCESS && (vver >> 22) == 1 && ((vver >> 12) & 0x3FFU) == 3,
          "vkEnumerateInstanceVersion reports 1.3");
    VkInstance inst = NULL;
    VkInstanceCreateInfo ici; memset(&ici, 0, sizeof(ici)); ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    check(vkCreateInstance(&ici, NULL, &inst) == VK_SUCCESS && inst != NULL, "vkCreateInstance succeeds");
    VkPhysicalDevice pd = NULL; uint32_t npd = 1;
    check(vkEnumeratePhysicalDevices(inst, &npd, &pd) == VK_SUCCESS && npd == 1 && pd != NULL,
          "vkEnumeratePhysicalDevices returns device");
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(pd, &props);
    printf("    (Vulkan device: %s ven=%04x dev=%04x)\n", props.deviceName, props.vendorID, props.deviceID);

    VkDevice dev = NULL; VkQueue q = NULL;
    check(vkCreateDevice(pd, NULL, NULL, &dev) == VK_SUCCESS && dev != NULL, "vkCreateDevice succeeds");
    vkGetDeviceQueue(dev, 0, 0, &q);

    /* Reject bad SPIR-V, accept valid SPIR-V magic */
    uint32_t bad_spv[1] = { 0xDEADBEEFU }, good_spv[1] = { 0x07230203U };
    VkShaderModule sm = NULL;
    VkShaderModuleCreateInfo smci; memset(&smci, 0, sizeof(smci));
    smci.codeSize = 4; smci.pCode = bad_spv;
    check(vkCreateShaderModule(dev, &smci, NULL, &sm) == VK_ERROR_INVALID_SHADER_NV,
          "vkCreateShaderModule rejects bad SPIR-V magic");
    smci.pCode = good_spv;
    check(vkCreateShaderModule(dev, &smci, NULL, &sm) == VK_SUCCESS && sm != NULL,
          "vkCreateShaderModule accepts valid SPIR-V magic");
    vkDestroyShaderModule(dev, sm, NULL);

    /* Image clear + draw triangle + fence */
    VkImageCreateInfo imci; memset(&imci, 0, sizeof(imci));
    imci.extent.width = 64; imci.extent.height = 64; imci.extent.depth = 1;
    VkImage img = NULL; vkCreateImage(dev, &imci, NULL, &img);
    VkMemoryAllocateInfo mai; memset(&mai, 0, sizeof(mai)); mai.allocationSize = 64 * 64 * 4;
    VkDeviceMemory mem = NULL; vkAllocateMemory(dev, &mai, NULL, &mem);
    vkBindImageMemory(dev, img, mem, 0);
    VkCommandPool cp = NULL; vkCreateCommandPool(dev, NULL, NULL, &cp);
    VkCommandBufferAllocateInfo cbai; memset(&cbai, 0, sizeof(cbai)); cbai.commandPool = cp; cbai.commandBufferCount = 1;
    VkCommandBuffer cb = NULL; vkAllocateCommandBuffers(dev, &cbai, &cb);
    VkFence fn = NULL; vkCreateFence(dev, NULL, NULL, &fn);

    vkBeginCommandBuffer(cb, NULL);
    VkClearColorValue cc; cc.float32[0]=0.0f; cc.float32[1]=0.0f; cc.float32[2]=1.0f; cc.float32[3]=1.0f;
    vkCmdClearColorImage(cb, img, 0, &cc, 0, NULL);
    AiXVkVertex tv[3] = { {32, 8, 100, 0xFF00FF00U}, {8, 56, 100, 0xFF00FF00U}, {56, 56, 100, 0xFF00FF00U} };
    vkCmdDrawAiX(cb, img, tv, 3);
    vkEndCommandBuffer(cb);

    VkSubmitInfo si; memset(&si, 0, sizeof(si)); si.commandBufferCount = 1; si.pCommandBuffers = &cb;
    check(vkQueueSubmit(q, 1, &si, fn) == VK_SUCCESS && vkWaitForFences(dev, 1, &fn, VK_TRUE, 0) == VK_SUCCESS,
          "vkQueueSubmit + vkWaitForFences succeed");
    uint32_t *mp = NULL; vkMapMemory(dev, mem, 0, mai.allocationSize, 0, (void **)&mp);
    check(mp && mp[32 * 64 + 32] == 0xFF00FF00U && mp[2 * 64 + 2] == 0xFF0000FFU,
          "Vulkan clear+draw renders green center and blue corner");
    vkUnmapMemory(dev, mem);

    vkDestroyFence(dev, fn, NULL);
    vkDestroyCommandPool(dev, cp, NULL);
    vkDestroyImage(dev, img, NULL);
    vkFreeMemory(dev, mem, NULL);
    vkDestroyDevice(dev, NULL);
    vkDestroyInstance(inst, NULL);

    printf("[MESA3D-TEST] SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
