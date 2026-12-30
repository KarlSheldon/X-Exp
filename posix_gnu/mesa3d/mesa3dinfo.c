#include <GL/gl.h>
#include <EGL/egl.h>
#include <vulkan/vulkan.h>
#include <mesa/mesa_pv.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    int do_bench = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--bench") == 0) do_bench = 1;
    }

    puts("=== AmI x64 Mesa 3D / OpenGL / GLES / Vulkan Stack ===");
    if (mesa_pv_available()) {
        char info[512], stats[256];
        if (mesa_pv_query_info(info, sizeof(info)) > 0) {
            fputs(info, stdout);
        }
        if (do_bench) {
            uint32_t us = 0, tris_s = 0;
            if (mesa_pv_bench(&us, &tris_s) == 0) {
                printf("x64_bench: 256 tris in %u us (%u tris/sec)\n", us, tris_s);
            } else {
                puts("x64_bench: unavailable (unauthorized & sw_fallback off)");
            }
        }
        if (mesa_pv_get_stats(stats, sizeof(stats)) > 0) {
            puts("--- Telemetry ---");
            fputs(stats, stdout);
        }
    } else {
        puts("PV_MESA bridge unavailable (pure MC68060 software fallback)");
    }

    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint maj = 0, min = 0;
    eglInitialize(dpy, &maj, &min);
    void *ctx = aiXGLCreateContext(64, 64, NULL);
    aiXGLMakeCurrent(ctx);
    printf("OpenGL  : %s | %s\n", (const char *)glGetString(GL_VERSION), (const char *)glGetString(GL_RENDERER));
    printf("EGL     : %d.%d (%s)\n", maj, min, eglQueryString(dpy, EGL_CLIENT_APIS));
    aiXGLDestroyContext(ctx);
    eglTerminate(dpy);

    VkInstance inst = NULL;
    VkInstanceCreateInfo ici;
    memset(&ici, 0, sizeof(ici));
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    if (vkCreateInstance(&ici, NULL, &inst) == VK_SUCCESS) {
        VkPhysicalDevice pd = NULL;
        uint32_t n = 1;
        vkEnumeratePhysicalDevices(inst, &n, &pd);
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(pd, &p);
        printf("Vulkan  : %u.%u.%u | %s (ven=%04x dev=%04x)\n",
               (p.apiVersion >> 22) & 0x7FU, (p.apiVersion >> 12) & 0x3FFU, p.apiVersion & 0xFFFU,
               p.deviceName, p.vendorID, p.deviceID);
        vkDestroyInstance(inst, NULL);
    }
    return 0;
}
