#ifndef MESA_PV_H
#define MESA_PV_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Shared guest-side constants mirroring host_ukernel/include/mesa_bridge.h */
#define PV_MESA_MAGIC_VAL       0x4D455341U /* "MESA" */
#define PV_MESA_ABI_VERSION     0x00180300U /* Mesa 24.3 */

#define PV_MESA_MAGIC           0x00U
#define PV_MESA_VERSION         0x04U
#define PV_MESA_CAPS            0x08U
#define PV_MESA_GPU_VID_PID     0x0CU
#define PV_MESA_ACTIVE_DRV      0x10U
#define PV_MESA_MODE            0x14U
#define PV_MESA_PREF_DRV        0x18U
#define PV_MESA_FLAGS           0x1CU
#define PV_MESA_CMD             0x20U
#define PV_MESA_RES             0x24U
#define PV_MESA_BUF_PA          0x28U
#define PV_MESA_ZBUF_PA         0x2CU
#define PV_MESA_PKT_PA          0x30U
#define PV_MESA_PKT_LEN         0x34U
#define PV_MESA_ARG0            0x38U
#define PV_MESA_ARG1            0x3CU
#define PV_MESA_ARG2            0x40U
#define PV_MESA_ARG3            0x44U
#define PV_MESA_ARG4            0x48U
#define PV_MESA_ARG5            0x4CU
#define PV_MESA_AUTH_STATE      0x50U
#define PV_MESA_FRAMES          0x54U
#define PV_MESA_TRIS            0x58U
#define PV_MESA_HW_OPS          0x5CU
#define PV_MESA_SW_OPS          0x60U
#define PV_MESA_WB_OPS          0x64U
#define PV_MESA_W3D_OPS         0x68U
#define PV_MESA_VK_OPS          0x6CU
#define PV_MESA_LAST_BENCH_US   0x70U
#define PV_MESA_LAST_TRIS_S     0x74U
#define PV_MESA_X11WL_CFG       0x78U
#define PV_MESA_X11WL_AUTH      0x7CU
#define PV_MESA_X11_OPS         0x80U
#define PV_MESA_WL_OPS          0x84U

#define MESA_X11WL_X11_X64      (1U << 0)
#define MESA_X11WL_WL_X64       (1U << 1)
#define MESA_X11WL_X11_MODE_SH  2U
#define MESA_X11WL_WL_MODE_SH   4U
#define MESA_X11WL_MODE_MASK    3U
#define MESA_X11WL_GLX_X64      (1U << 6)

#define MESA_MODE_NORMAL_RTG    0U
#define MESA_MODE_WORKBENCH     1U
#define MESA_MODE_SELECTED      2U

#define MESA_DRV_AUTO           0U
#define MESA_DRV_INTEL          1U
#define MESA_DRV_AMD            2U
#define MESA_DRV_NVIDIA         3U
#define MESA_DRV_SW             4U

#define MESA_FLAG_WARP3D_ACCEL  (1U << 0)
#define MESA_FLAG_SW_FALLBACK   (1U << 1)
#define MESA_FLAG_WEBGL_ENABLE  (1U << 2)
#define MESA_FLAG_TASK_SELECTED (1U << 3)
#define MESA_FLAG_FORCE_SW      (1U << 4)

#define MESA_CMD_QUERY_INFO     1U
#define MESA_CMD_CLEAR          2U
#define MESA_CMD_FILL_RECT      3U
#define MESA_CMD_COPY_RECT      4U
#define MESA_CMD_DRAW_TRIS      5U
#define MESA_CMD_DRAW_LINES     6U
#define MESA_CMD_PRESENT_FB     7U
#define MESA_CMD_BENCH          8U
#define MESA_CMD_GET_STATS      9U
#define MESA_CMD_VK_CLEAR       10U
#define MESA_CMD_VK_DRAW_TRIS   11U
#define MESA_CMD_X11WL_BLIT     12U

#define MESA_BLIT_ALPHA         (1U << 0)
#define MESA_BLIT_SCALE         (1U << 1)
#define MESA_BLIT_WL_TAG        (1U << 2)
#define MESA_BLIT_SOLID         (1U << 3)

#define MESA_TRI_ZTEST          (1U << 0)
#define MESA_TRI_ZWRITE         (1U << 1)
#define MESA_TRI_GOURAUD        (1U << 2)
#define MESA_TRI_BLEND          (1U << 3)
#define MESA_TRI_CULL_BACK      (1U << 4)
#define MESA_TRI_TEXTURE        (1U << 5)

typedef struct mesa_vtx_pkt {
    int32_t  sx, sy;
    uint32_t sz;
    uint32_t argb;
    int32_t  u, v;
} mesa_vtx_pkt_t;

typedef struct mesa_tri_pkt {
    mesa_vtx_pkt_t v[3];
} mesa_tri_pkt_t;

typedef struct mesa_line_pkt {
    int32_t  x0, y0, x1, y1;
    uint32_t argb;
} mesa_line_pkt_t;

/* Unified internal Mesa 3D software + x64-bridge rendering context */
typedef struct mesa_sw_ctx {
    uint32_t *color;     /* ARGB32 */
    uint32_t *zbuf;      /* 24-bit unsigned depth (0=near, 0x00FFFFFF=far) */
    int       w, h, stride;
    int       owns_buf;
    int       vp_x, vp_y, vp_w, vp_h;
    int       sc_x, sc_y, sc_w, sc_h;
    int       scissor_on;
    int       depth_test;
    int       depth_write;
    int       blend_on;
    int       cull_on;
    int       smooth_on;
    int       lighting_on;
    int       force_sw;
    uint32_t  clear_argb;
    uint32_t  clear_z;
    /* Matrices */
    int       mat_mode; /* 0=modelview, 1=projection */
    float     mv[16];
    float     proj[16];
    float     mv_stack[16][16];
    float     proj_stack[8][16];
    int       mv_sp, proj_sp;
    /* Immediate mode state */
    int       in_begin;
    int       prim_mode;
    float     cur_r, cur_g, cur_b, cur_a;
    float     cur_nx, cur_ny, cur_nz;
    float     cur_u, cur_v;
    float     light_dir[3];
    float     light_diff[3];
    float     light_amb[3];
    mesa_vtx_pkt_t prim_v[4];
    int       prim_cnt;
    /* Batch queue for fast x64 bridge submission */
    mesa_tri_pkt_t *tri_batch;
    int       tri_cap;
    int       tri_cnt;
    int       use_x64_bridge;
    int       is_vk;
    /* Telemetry */
    uint32_t  frames_rendered;
    uint32_t  tris_rendered;
    uint32_t  last_err;
    char      renderer_str[96];
    char      vk_dev_str[96];
} mesa_sw_ctx_t;

mesa_sw_ctx_t *mesa_ctx_create(int w, int h, uint32_t *ext_argb);
void           mesa_ctx_destroy(mesa_sw_ctx_t *c);
int            mesa_ctx_resize(mesa_sw_ctx_t *c, int w, int h, uint32_t *ext_argb);
void           mesa_ctx_clear(mesa_sw_ctx_t *c, uint32_t mask);
void           mesa_ctx_flush(mesa_sw_ctx_t *c);
void           mesa_ctx_submit_tri(mesa_sw_ctx_t *c, const mesa_vtx_pkt_t v[3]);
void           mesa_ctx_draw_line(mesa_sw_ctx_t *c, int x0, int y0, int x1, int y1, uint32_t argb);
void           mesa_ctx_present(mesa_sw_ctx_t *c, int dst_x, int dst_y);

void           mesa_mat_identity(float m[16]);
void           mesa_mat_mul(float out[16], const float a[16], const float b[16]);
void           mesa_mat_transform_pt(const float m[16], float x, float y, float z, float out[4]);

/* Paravirt / syscall wrappers */
int            mesa_pv_available(void);
uint32_t       mesa_pv_read(uint32_t off);
int            mesa_pv_write(uint32_t off, uint32_t val);
int            mesa_pv_query_info(char *buf, uint32_t cap);
int            mesa_pv_get_stats(char *buf, uint32_t cap);
int            mesa_pv_set_auth(int auth, uint32_t caps);
int            mesa_pv_bench(uint32_t *out_us, uint32_t *out_tris_s);
int            mesa_pv_is_app_selected(const char *app_name);

#ifdef __cplusplus
}
#endif

#endif /* MESA_PV_H */
