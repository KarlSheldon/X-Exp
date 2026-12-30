#ifndef AMIGAOS68K_MESA_BRIDGE_H
#define AMIGAOS68K_MESA_BRIDGE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Clean-room Mesa 3D / OpenGL / OpenGL ES / Vulkan / Warp3D x64 Host Bridge ABI.
 * Strictly C11 / MSVC-compatible (zero VLAs, zero GNU attributes, freestanding-safe).
 *
 * Exposed to the MC68060 dual-kernel & libraries at PV_MESA_BASE (0xFF011000).
 * Integrates with:
 *   - Detected PCIe GPU hardware registry (gpu_intel / gpu_amd / gpu_nvidia / gfx_rtg)
 *   - Supervised x86_64 host helper registry ('mesa3d.x64' / SYS.MESA3D)
 *   - Native x86_64 host rasterizer (fast edge-function/Z-buffer/Gouraud/texture offload)
 *   - Automatic software fallback when unauthorized, disabled, or hardware rings are locked
 */

#define PV_MESA_BASE            0xFF011000U
#define PV_MESA_MAGIC_VAL       0x4D455341U /* "MESA" */
#define PV_MESA_ABI_VERSION     0x00180300U /* Mesa 24.3 compatible API rev */

/* Paravirt register offsets from PV_MESA_BASE */
#define PV_MESA_MAGIC           0x00U /* RO: PV_MESA_MAGIC_VAL */
#define PV_MESA_VERSION         0x04U /* RO: PV_MESA_ABI_VERSION */
#define PV_MESA_CAPS            0x08U /* RO: MESA_CAP_* bitmask */
#define PV_MESA_GPU_VID_PID     0x0CU /* RO: (vendor_id << 16) | device_id */
#define PV_MESA_ACTIVE_DRV      0x10U /* RO: MESA_DRV_* actually active */
#define PV_MESA_MODE            0x14U /* RW: MESA_MODE_* (0=RTG,1=WB,2=SELECTED) */
#define PV_MESA_PREF_DRV        0x18U /* RW: preferred MESA_DRV_* (0=AUTO) */
#define PV_MESA_FLAGS           0x1CU /* RW: MESA_FLAG_* toggles */
#define PV_MESA_CMD             0x20U /* WO: MESA_CMD_* triggers synchronous dispatch */
#define PV_MESA_RES             0x24U /* RO: last command result (0=OK, -1=err, -2=denied/unauth) */
#define PV_MESA_BUF_PA          0x28U /* RW: guest phys addr of ARGB32 color buffer (0=active FB) */
#define PV_MESA_ZBUF_PA         0x2CU /* RW: guest phys addr of float/u32 Z buffer (0=none) */
#define PV_MESA_PKT_PA          0x30U /* RW: guest phys addr of command/vertex/info packet */
#define PV_MESA_PKT_LEN         0x34U /* RW: byte length of packet (or count for tris/lines) */
#define PV_MESA_ARG0            0x38U /* RW: generic arg0 (width / x / color / flags) */
#define PV_MESA_ARG1            0x3CU /* RW: generic arg1 (height / y / clear_depth) */
#define PV_MESA_ARG2            0x40U /* RW: generic arg2 (stride / w / state_flags) */
#define PV_MESA_ARG3            0x44U /* RW: generic arg3 (h / dx / etc.) */
#define PV_MESA_ARG4            0x48U /* RW: generic arg4 (dy / extra) */
#define PV_MESA_ARG5            0x4CU /* RW: generic arg5 (color / extra) */
#define PV_MESA_AUTH_STATE      0x50U /* RO: 1 if mesa3d.x64 authorized & screen+ipc caps active */
#define PV_MESA_FRAMES          0x54U /* RO: submitted frame/present counter */
#define PV_MESA_TRIS            0x58U /* RO: rasterized triangles counter */
#define PV_MESA_HW_OPS          0x5CU /* RO: vendor HW command-encoder dispatches */
#define PV_MESA_SW_OPS          0x60U /* RO: x64 host SW / fallback dispatches */
#define PV_MESA_WB_OPS          0x64U /* RO: Workbench/screen ops routed via Mesa bridge */
#define PV_MESA_W3D_OPS         0x68U /* RO: Warp3D ops routed via Mesa bridge */
#define PV_MESA_VK_OPS          0x6CU /* RO: Vulkan ops routed via Mesa bridge */
#define PV_MESA_LAST_BENCH_US   0x70U /* RO: last bench elapsed microseconds (or loop ticks) */
#define PV_MESA_LAST_TRIS_S     0x74U /* RO: last bench triangles/sec */
#define PV_MESA_X11WL_CFG       0x78U /* RW: MESA_X11WL_* config flags + default modes */
#define PV_MESA_X11WL_AUTH      0x7CU /* RO: 1 if x11wayland.x64 authorized with SCREEN|IPC */
#define PV_MESA_X11_OPS         0x80U /* RO: x64-accelerated X11 blit/fill/composite ops */
#define PV_MESA_WL_OPS          0x84U /* RO: x64-accelerated Wayland blit/alpha-composite ops */

/* X11 / Wayland optional x64 bridge config bits (PV_MESA_X11WL_CFG) */
#define MESA_X11WL_X11_X64      (1U << 0) /* Enable x64 offload for XaiX */
#define MESA_X11WL_WL_X64       (1U << 1) /* Enable x64 offload for aixwayland */
#define MESA_X11WL_X11_MODE_SH  2U        /* bits 2..3: 0=scaled, 1=fixed, 2=fullscreen */
#define MESA_X11WL_WL_MODE_SH   4U        /* bits 4..5: 0=scaled, 1=fixed, 2=fullscreen */
#define MESA_X11WL_MODE_MASK    3U
#define MESA_X11WL_GLX_X64      (1U << 6) /* Prefer x64 bridge for GLX / Wayland-EGL */

/* Display / Rendering modes */
#define MESA_MODE_NORMAL_RTG    0U
#define MESA_MODE_WORKBENCH     1U
#define MESA_MODE_SELECTED      2U

/* Driver IDs */
#define MESA_DRV_AUTO           0U
#define MESA_DRV_INTEL          1U /* Intel Iris (GL) / ANV (Vulkan) */
#define MESA_DRV_AMD            2U /* AMD RadeonSI (GL) / RADV (Vulkan) */
#define MESA_DRV_NVIDIA         3U /* NVIDIA Nouveau/NVK (GL/Vulkan) */
#define MESA_DRV_SW             4U /* Mesa llvmpipe (GL) / lavapipe (Vulkan) */

/* Capability flags */
#define MESA_CAP_OPENGL         (1U << 0) /* OpenGL 3.3 compat / 1.1..3.3 */
#define MESA_CAP_GLES2          (1U << 1) /* OpenGL ES 2.0 */
#define MESA_CAP_GLES3          (1U << 2) /* OpenGL ES 3.0 */
#define MESA_CAP_VULKAN         (1U << 3) /* Vulkan 1.3 */
#define MESA_CAP_EGL            (1U << 4) /* EGL 1.5 */
#define MESA_CAP_WEBGL          (1U << 5) /* WebGL 1.0/2.0 backing */
#define MESA_CAP_WARP3D         (1U << 6) /* Warp3D v4.2 accel hook */
#define MESA_CAP_X64_BRIDGE     (1U << 7) /* Native x86_64 host offload */
#define MESA_CAP_HW_ENCODER     (1U << 8) /* Intel/AMD/NVIDIA packet encoder active */
#define MESA_CAP_SW_FALLBACK    (1U << 9) /* Always-available software rasterizer */
#define MESA_CAP_WB_COMPOSITE   (1U << 10) /* Workbench/screen fill/copy accel */

/* Runtime preference flags (PV_MESA_FLAGS) */
#define MESA_FLAG_WARP3D_ACCEL  (1U << 0)
#define MESA_FLAG_SW_FALLBACK   (1U << 1)
#define MESA_FLAG_WEBGL_ENABLE  (1U << 2)
#define MESA_FLAG_TASK_SELECTED (1U << 3) /* Hint set by guest for selected-app mode */
#define MESA_FLAG_FORCE_SW      (1U << 4) /* Debug/compat force software path */

/* Commands (PV_MESA_CMD) */
#define MESA_CMD_QUERY_INFO     1U /* Writes key=value text into PKT_PA (PKT_LEN cap) */
#define MESA_CMD_CLEAR          2U /* Clear BUF_PA (ARG0=w, ARG1=h, ARG2=stride, ARG5=argb) + ZBUF_PA */
#define MESA_CMD_FILL_RECT      3U /* Fill rect on BUF_PA or ShadowFB (ARG0=x, ARG1=y, ARG2=w, ARG3=h, ARG4=buf_w, ARG5=argb) */
#define MESA_CMD_COPY_RECT      4U /* Copy rect on ShadowFB (ARG0=sx, ARG1=sy, ARG2=w, ARG3=h, ARG4=dx, ARG5=dy) */
#define MESA_CMD_DRAW_TRIS      5U /* Rasterize PKT_LEN triangles (mesa_tri_pkt_t array at PKT_PA) */
#define MESA_CMD_DRAW_LINES     6U /* Rasterize PKT_LEN lines (mesa_line_pkt_t array at PKT_PA) */
#define MESA_CMD_PRESENT_FB     7U /* Present BUF_PA (ARG0=src_w, ARG1=src_h, ARG2=dst_x, ARG3=dst_y, ARG4=src_stride) */
#define MESA_CMD_BENCH          8U /* Run real x64 raster benchmark, write stats */
#define MESA_CMD_GET_STATS      9U /* Writes key=value telemetry into PKT_PA */
#define MESA_CMD_VK_CLEAR       10U /* Vulkan-tagged clear into BUF_PA (increments vk_ops) */
#define MESA_CMD_VK_DRAW_TRIS   11U /* Vulkan-tagged triangle draw batch (increments vk_ops) */
#define MESA_CMD_X11WL_BLIT     12U /* X11/Wayland ARGB32 fill/copy/SRC_OVER/scale blit */

/* Flags for MESA_CMD_X11WL_BLIT (ARG5) */
#define MESA_BLIT_ALPHA         (1U << 0) /* Porter-Duff SRC_OVER alpha blend */
#define MESA_BLIT_SCALE         (1U << 1) /* Nearest-neighbor scale src->blit_w*blit_h */
#define MESA_BLIT_WL_TAG        (1U << 2) /* Increment wl_ops (else x11_ops) */
#define MESA_BLIT_SOLID         (1U << 3) /* Solid ARGB32 fill using PKT_LEN as color */

/* Triangle state flags */
#define MESA_TRI_ZTEST          (1U << 0)
#define MESA_TRI_ZWRITE         (1U << 1)
#define MESA_TRI_GOURAUD        (1U << 2)
#define MESA_TRI_BLEND          (1U << 3)
#define MESA_TRI_CULL_BACK      (1U << 4)
#define MESA_TRI_TEXTURE        (1U << 5)

/* Big-endian guest <-> host packet layout (all 32-bit fields for clean BE swap) */
typedef struct mesa_vtx_pkt {
    int32_t  sx;     /* 16.16 or integer screen X (integer pixels in PV v1) */
    int32_t  sy;     /* integer screen Y */
    uint32_t sz;     /* 24-bit unsigned depth (0=near, 0x00FFFFFF=far) */
    uint32_t argb;   /* 0xAARRGGBB */
    int32_t  u;      /* 16.16 texcoord U */
    int32_t  v;      /* 16.16 texcoord V */
} mesa_vtx_pkt_t;

typedef struct mesa_tri_pkt {
    mesa_vtx_pkt_t v[3];
} mesa_tri_pkt_t;

typedef struct mesa_line_pkt {
    int32_t  x0, y0, x1, y1;
    uint32_t argb;
} mesa_line_pkt_t;

typedef struct mesa_bridge_state {
    uint32_t mode;
    uint32_t pref_drv;
    uint32_t active_drv;
    uint32_t flags;
    uint32_t caps;
    uint32_t gpu_vid;
    uint32_t gpu_did;
    char     gl_renderer[64];
    char     vk_device[64];
    char     drv_short[24];
    bool     hw_encoder_ready;
    bool     authorized;
    bool     x11wl_authorized;
    uint32_t x11wl_cfg;
    /* Telemetry */
    uint64_t frames;
    uint64_t tris;
    uint64_t pixels;
    uint64_t hw_ops;
    uint64_t sw_ops;
    uint64_t wb_ops;
    uint64_t w3d_ops;
    uint64_t vk_ops;
    uint64_t x11_ops;
    uint64_t wl_ops;
    uint32_t last_bench_us;
    uint32_t last_tris_s;
    /* Internal ring buffers for real vendor encoder packet emission */
    uint32_t cmd_ring[64];
} mesa_bridge_state_t;

/* Host-side API (implemented in host_ukernel/drivers/mesa_x64_bridge.c) */
void mesa_bridge_init(void);
void mesa_bridge_refresh_auth(bool authorized);
void mesa_bridge_refresh_x11wl_auth(bool authorized);
void mesa_bridge_set_config(uint32_t mode, uint32_t pref_drv, uint32_t flags);
void mesa_bridge_set_x11wl_cfg(uint32_t cfg);
const mesa_bridge_state_t *mesa_bridge_get_state(void);
bool mesa_bridge_wb_should_route(void);

int  mesa_bridge_query_info(char *out_buf, uint32_t max_len);
int  mesa_bridge_get_stats(char *out_buf, uint32_t max_len);
int  mesa_bridge_clear_argb_be(uint8_t *color_be, uint8_t *zbuf_be,
                               uint32_t w, uint32_t h, uint32_t stride_px,
                               uint32_t argb, uint32_t clear_z, bool is_vk);
int  mesa_bridge_fill_rect_be(uint8_t *color_be, uint32_t buf_w, uint32_t buf_h,
                              int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t argb);
int  mesa_bridge_x11wl_blit_be(uint8_t *dst_be, uint32_t dst_w, uint32_t dst_h,
                               const uint8_t *src_be, uint32_t src_w, uint32_t src_h,
                               int32_t dst_x, int32_t dst_y,
                               uint32_t blit_w, uint32_t blit_h,
                               int32_t src_x, int32_t src_y,
                               uint32_t flags, uint32_t solid_argb);
int  mesa_bridge_draw_tris_be(uint8_t *color_be, uint8_t *zbuf_be,
                              uint32_t w, uint32_t h, uint32_t stride_px,
                              const uint8_t *pkt_be, uint32_t n_tris,
                              uint32_t state_flags, bool is_vk, bool is_w3d);
int  mesa_bridge_draw_lines_be(uint8_t *color_be, uint32_t w, uint32_t h,
                               uint32_t stride_px, const uint8_t *pkt_be, uint32_t n_lines);
int  mesa_bridge_fb_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb);
int  mesa_bridge_fb_copy(uint32_t sx, uint32_t sy, uint32_t w, uint32_t h, uint32_t dx, uint32_t dy);
int  mesa_bridge_present_be(const uint8_t *src_be, uint32_t src_w, uint32_t src_h,
                            uint32_t src_stride_px, int32_t dst_x, int32_t dst_y);
int  mesa_bridge_run_bench(uint32_t *out_us, uint32_t *out_tris_per_s);

#endif /* AMIGAOS68K_MESA_BRIDGE_H */
