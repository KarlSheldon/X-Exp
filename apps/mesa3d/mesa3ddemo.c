#define _POSIX_C_SOURCE 200809L
#include <amigaos68k/amiga_lvo.h>
#include <GL/gl.h>
#include <EGL/egl.h>
#include <vulkan/vulkan.h>
#include <mesa/mesa_pv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <time.h>

#define DEMO_W 640
#define DEMO_H 460
#define VIEW_W 512
#define VIEW_H 340

static uint32_t g_fb[DEMO_W * DEMO_H];
static uint32_t g_view[VIEW_W * VIEW_H];
static int g_backend = 0; /* 0=OpenGL, 1=EGL/GLES3, 2=Vulkan 1.3 */
static int g_force_sw = 0;
static float g_angle = 28.0f;
static uint32_t g_last_ms = 0;
static int g_frame_no = 0;

static inline uint32_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000ULL));
}

static void draw_rect(int x, int y, int w, int h, uint32_t col) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > DEMO_W) w = DEMO_W - x;
    if (y + h > DEMO_H) h = DEMO_H - y;
    for (int j = 0; j < h; j++) {
        uint32_t *row = g_fb + (size_t)(y + j) * DEMO_W + x;
        for (int i = 0; i < w; i++) row[i] = col;
    }
}

#include "bp_font_cp437.h"

static void put_ch(int x, int y, char c, uint32_t col) {
    unsigned char uc = (unsigned char)c;
    if (uc < 0x20U || uc > 0x7EU) return;
    const uint8_t *glyph = g_bp_ascii_8x16[uc - 0x20U];
    for (int r = 0; r < 16; r++) {
        int py = y + r;
        if (py < 0 || py >= DEMO_H) continue;
        uint8_t bits = glyph[r];
        for (int b = 0; b < 8; b++) {
            if (bits & (0x80U >> b)) {
                int px = x + b;
                if (px >= 0 && px < DEMO_W) g_fb[(size_t)py * DEMO_W + px] = col;
            }
        }
    }
}
static void draw_hud_str(int x, int y, const char *s, uint32_t col) {
    for (; *s; s++, x += 8) put_ch(x, y, *s, col);
}

static void render_cube_gl(float angle) {
    glViewport(0, 0, VIEW_W, VIEW_H);
    glClearColor(0.05f, 0.08f, 0.14f, 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glShadeModel(GL_SMOOTH);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-1.1, 1.1, -0.73, 0.73, 1.8, 20.0);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslated(0.0, 0.0, -4.4);
    glRotated(angle * 0.7, 1.0, 0.0, 0.0);
    glRotated(angle, 0.0, 1.0, 0.0);
    glRotated(angle * 0.35, 0.0, 0.0, 1.0);

    static const float faces[6][4][3] = {
        { {-1,-1, 1}, { 1,-1, 1}, { 1, 1, 1}, {-1, 1, 1} },
        { { 1,-1,-1}, {-1,-1,-1}, {-1, 1,-1}, { 1, 1,-1} },
        { {-1, 1, 1}, { 1, 1, 1}, { 1, 1,-1}, {-1, 1,-1} },
        { {-1,-1,-1}, { 1,-1,-1}, { 1,-1, 1}, {-1,-1, 1} },
        { { 1,-1, 1}, { 1,-1,-1}, { 1, 1,-1}, { 1, 1, 1} },
        { {-1,-1,-1}, {-1,-1, 1}, {-1, 1, 1}, {-1, 1,-1} }
    };
    static const float norms[6][3] = {
        {0,0,1}, {0,0,-1}, {0,1,0}, {0,-1,0}, {1,0,0}, {-1,0,0}
    };
    static const float cols[6][3] = {
        {0.25f,0.65f,1.00f}, {0.95f,0.35f,0.35f}, {0.30f,0.90f,0.50f},
        {0.98f,0.78f,0.22f}, {0.72f,0.45f,1.00f}, {0.20f,0.90f,0.90f}
    };

    glBegin(GL_QUADS);
    for (int f = 0; f < 6; f++) {
        glNormal3f(norms[f][0], norms[f][1], norms[f][2]);
        for (int v = 0; v < 4; v++) {
            float k = (v & 1) ? 1.0f : 0.72f;
            glColor3f(cols[f][0] * k, cols[f][1] * k, cols[f][2] * k);
            glVertex3f(faces[f][v][0], faces[f][v][1], faces[f][v][2]);
        }
    }
    glEnd();
    glFinish();
}

static void render_vulkan_scene(float angle) {
    VkInstance inst = NULL;
    VkInstanceCreateInfo ici; memset(&ici, 0, sizeof(ici));
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    if (vkCreateInstance(&ici, NULL, &inst) != VK_SUCCESS) return;
    VkPhysicalDevice pd = NULL; uint32_t cnt = 1;
    vkEnumeratePhysicalDevices(inst, &cnt, &pd);
    VkDevice dev = NULL;
    vkCreateDevice(pd, NULL, NULL, &dev);
    VkQueue q = NULL;
    vkGetDeviceQueue(dev, 0, 0, &q);

    VkImageCreateInfo imci; memset(&imci, 0, sizeof(imci));
    imci.extent.width = VIEW_W; imci.extent.height = VIEW_H; imci.extent.depth = 1;
    VkImage img = NULL;
    vkCreateImage(dev, &imci, NULL, &img);
    VkMemoryAllocateInfo mai; memset(&mai, 0, sizeof(mai));
    mai.allocationSize = (VkDeviceSize)VIEW_W * VIEW_H * 4U;
    VkDeviceMemory mem = NULL;
    vkAllocateMemory(dev, &mai, NULL, &mem);
    vkBindImageMemory(dev, img, mem, 0);

    VkCommandPool cp = NULL; vkCreateCommandPool(dev, NULL, NULL, &cp);
    VkCommandBufferAllocateInfo cbai; memset(&cbai, 0, sizeof(cbai));
    cbai.commandPool = cp; cbai.commandBufferCount = 1;
    VkCommandBuffer cb = NULL; vkAllocateCommandBuffers(dev, &cbai, &cb);
    vkBeginCommandBuffer(cb, NULL);

    VkClearColorValue cc;
    cc.float32[0] = 0.09f; cc.float32[1] = 0.05f; cc.float32[2] = 0.14f; cc.float32[3] = 1.0f;
    vkCmdClearColorImage(cb, img, 0, &cc, 0, NULL);

    float rad = angle * 3.14159265f / 180.0f;
    int cx = VIEW_W / 2, cy = VIEW_H / 2, r = 128;
    int px = cx + (int)(sinf(rad) * 110.0f);
    int py = cy - 115 + (int)(cosf(rad * 1.3f) * 18.0f);
    int ax = cx + (int)(cosf(rad) * r),          ay = cy + 88 + (int)(sinf(rad) * 28.0f);
    int bx = cx + (int)(cosf(rad + 2.094f) * r), by = cy + 88 + (int)(sinf(rad + 2.094f) * 28.0f);
    int dx = cx + (int)(cosf(rad + 4.188f) * r), dy = cy + 88 + (int)(sinf(rad + 4.188f) * 28.0f);
    AiXVkVertex verts[9] = {
        { px, py, 1000, 0xFFFFD84AU }, { ax, ay, 2000, 0xFFFF3855U }, { bx, by, 2000, 0xFF38A5FFU },
        { px, py, 1000, 0xFFFFD84AU }, { bx, by, 2000, 0xFF38A5FFU }, { dx, dy, 2000, 0xFF38E890U },
        { px, py, 1000, 0xFFFFD84AU }, { dx, dy, 2000, 0xFF38E890U }, { ax, ay, 2000, 0xFFFF3855U }
    };
    vkCmdDrawAiX(cb, img, verts, 9);
    vkEndCommandBuffer(cb);

    VkSubmitInfo si; memset(&si, 0, sizeof(si));
    si.commandBufferCount = 1; si.pCommandBuffers = &cb;
    vkQueueSubmit(q, 1, &si, NULL);

    void *mapped = NULL;
    vkMapMemory(dev, mem, 0, mai.allocationSize, 0, &mapped);
    if (mapped) memcpy(g_view, mapped, (size_t)mai.allocationSize);
    vkUnmapMemory(dev, mem);

    vkDestroyCommandPool(dev, cp, NULL);
    vkDestroyImage(dev, img, NULL);
    vkFreeMemory(dev, mem, NULL);
    vkDestroyDevice(dev, NULL);
    vkDestroyInstance(inst, NULL);
}

static void render_frame(void *gl_ctx) {
    uint32_t t0 = now_ms();
    if (g_backend == 2) {
        render_vulkan_scene(g_angle);
    } else {
        aiXGLMakeCurrent(gl_ctx);
        aiXGLSetForceSW(g_force_sw);
        render_cube_gl(g_angle);
    }
    g_last_ms = now_ms() - t0;
    if (g_last_ms == 0) g_last_ms = 1;
    g_frame_no++;

    draw_rect(0, 0, DEMO_W, DEMO_H, 0xFF10151E);
    draw_rect(0, 0, DEMO_W, 28, 0xFF1C2636);
    draw_rect(60, 38, VIEW_W + 8, VIEW_H + 8, 0xFF2B3A52);
    for (int y = 0; y < VIEW_H; y++) {
        memcpy(g_fb + (size_t)(42 + y) * DEMO_W + 64,
               g_view + (size_t)y * VIEW_W,
               VIEW_W * sizeof(uint32_t));
    }
    uint32_t accent = (g_backend == 0) ? 0xFF58A6FFU : (g_backend == 1) ? 0xFF3FB950U : 0xFFFF6B6BU;
    char hdr[80], ftr[96];
    snprintf(hdr, sizeof(hdr), "API: %s   Frame: %d (%u ms)",
             g_backend == 0 ? "OpenGL 3.3 (Mesa 24.3)" : g_backend == 1 ? "EGL 1.5 / GLES 3.0" : "Vulkan 1.3 (lavapipe/x64)",
             g_frame_no, g_last_ms);
    draw_hud_str(12, 6, hdr, 0xFFE6EDF3);

    draw_rect(0, DEMO_H - 36, DEMO_W, 36, 0xFF18202C);
    draw_rect(0, DEMO_H - 36, DEMO_W, 3, accent);
    snprintf(ftr, sizeof(ftr), "%s   [%s]",
             (const char *)glGetString(GL_RENDERER),
             g_force_sw ? "SW Fallback" : "x64 Bridge/Auto");
    draw_hud_str(12, DEMO_H - 25, ftr, accent);
}

static void setup_chrome(int win) {
    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.attach_to_win = 1;
    ms.menu_count = 3;
    strcpy(ms.menu_titles[0], "Demo");
    strcpy(ms.menu_titles[1], "API");
    strcpy(ms.menu_titles[2], "Backend");
    int k = 0;
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Reset Angle");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Quit");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "OpenGL 3.3 (Mesa)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "EGL + OpenGL ES 3.0");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Vulkan 1.3 (ANV/RADV/NVK/SW)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Auto / x64 Bridge");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Force Software Fallback");
    ms.item_count = (uint32_t)k;
    (void)amiga_wb_win_chrome(win, 0, &ms, 1);

    amiga_wb_tb_strip_spec_t tb;
    memset(&tb, 0, sizeof(tb));
    tb.dock_edge = 0; tb.tile_w = 88; tb.tile_h = 26; tb.pad = 4; tb.gap = 4; tb.count = 4;
    const struct { uint16_t id, icon; const char *lbl; const char *tip; } btns[4] = {
        { 1, 24, "OpenGL", "OpenGL 3.3 (Mesa 24.3)" },
        { 2, 14, "GLES3",  "EGL 1.5 / OpenGL ES 3.0" },
        { 3, 15, "Vulkan", "Vulkan 1.3" },
        { 4, 22, "SW/HW",  "Toggle SW Fallback / x64 Bridge" }
    };
    for (int i = 0; i < 4; i++) {
        tb.tiles[i].tile_id = btns[i].id;
        tb.tiles[i].menu_code = 0xFFFF;
        tb.tiles[i].flags = 0x0010;
        tb.tiles[i].gfx_type = 3;
        tb.tiles[i].gfx_ptr = btns[i].icon;
        strcpy(tb.tiles[i].label, btns[i].lbl);
        strcpy(tb.tiles[i].tooltip, btns[i].tip);
    }
    (void)amiga_wb_win_chrome(win, 1, &tb, 0);
}

int main(int argc, char **argv) {
    int hold_ms = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            const char *m = argv[++i];
            if (strcmp(m, "vk") == 0 || strcmp(m, "vulkan") == 0) g_backend = 2;
            else if (strcmp(m, "gles") == 0 || strcmp(m, "es") == 0) g_backend = 1;
            else g_backend = 0;
        } else if (strcmp(argv[i], "--sw") == 0) {
            g_force_sw = 1;
        } else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) {
            hold_ms = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--version") == 0) {
            puts("Mesa3DDemo 1.0 (OpenGL 3.3 / EGL 1.5 / GLES 3.0 / Vulkan 1.3)");
            return 0;
        }
    }

    void *gl_ctx = aiXGLCreateContext(VIEW_W, VIEW_H, g_view);
    if (!gl_ctx) { fprintf(stderr, "mesa3ddemo: failed to create GL context\n"); return 1; }
    aiXGLMakeCurrent(gl_ctx);

    const char *title = (g_backend == 2) ? "Mesa3D Showcase - Vulkan 1.3 (lavapipe/x64)"
                      : (g_backend == 1) ? "Mesa3D Showcase - EGL 1.5 / OpenGL ES 3.0"
                                         : "Mesa3D Showcase - OpenGL 3.3 (Mesa 24.3)";
    int win = amiga_wb_win_open_at(title, 180, 68, DEMO_W + 24, DEMO_H + 88, AMIGA_WB_WIN_MENU | AMIGA_WB_WIN_POS);
    if (win < 0) {
        render_frame(gl_ctx);
        printf("[MESA3DDEMO-HEADLESS] backend=%d ms=%u renderer=\"%s\"\n",
               g_backend, g_last_ms, (const char *)glGetString(GL_RENDERER));
        aiXGLDestroyContext(gl_ctx);
        return 0;
    }
    setup_chrome(win);

    render_frame(gl_ctx);
    amiga_wb_win_blit(win, g_fb, DEMO_W, DEMO_H);
    printf("[MESA3DDEMO-READY] backend=%d force_sw=%d ms=%u renderer=\"%s\"\n",
           g_backend, g_force_sw, g_last_ms, (const char *)glGetString(GL_RENDERER));
    fflush(stdout);

    uint32_t t_start = now_ms();
    int running = 1;
    while (running) {
        amiga_wb_event_t ev;
        while (amiga_wb_win_poll_event(win, &ev, 0) > 0) {
            if (ev.type == 1) running = 0; /* close */
            else if (ev.type == 6) {       /* menu pick */
                int m = ev.code & 0x1F, it = (ev.code >> 5) & 0x3F;
                if (m == 0 && it == 0) g_angle = 28.0f;
                else if (m == 0 && it == 1) running = 0;
                else if (m == 1 && it >= 0 && it <= 2) g_backend = it;
                else if (m == 2) g_force_sw = (it == 1);
            } else if (ev.type == 8) {     /* toolbar click */
                if (ev.code == 1) g_backend = 0;
                else if (ev.code == 2) g_backend = 1;
                else if (ev.code == 3) g_backend = 2;
                else if (ev.code == 4) g_force_sw = !g_force_sw;
            }
        }
        g_angle += 4.0f;
        if (g_angle >= 360.0f) g_angle -= 360.0f;
        render_frame(gl_ctx);
        amiga_wb_win_blit(win, g_fb, DEMO_W, DEMO_H);
        if (hold_ms > 0 && (int)(now_ms() - t_start) >= hold_ms) running = 0;
        struct timespec slp = { 0, 30000000L };
        nanosleep(&slp, NULL);
    }

    amiga_wb_win_close(win);
    aiXGLDestroyContext(gl_ctx);
    return 0;
}
