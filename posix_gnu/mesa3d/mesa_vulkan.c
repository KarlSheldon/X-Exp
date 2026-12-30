#include <vulkan/vulkan.h>
#include <mesa/mesa_pv.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

struct VkInstance_T       { uint32_t api_ver; char app_name[64]; };
struct VkPhysicalDevice_T { VkPhysicalDeviceProperties props; };
struct VkDevice_T         { VkPhysicalDevice phys; uint32_t queue_magic; };
struct VkQueue_T          { VkDevice dev; };
struct VkDeviceMemory_T   { void *ptr; VkDeviceSize size; };
struct VkBuffer_T         { VkDeviceSize size; VkDeviceMemory mem; VkDeviceSize off; };
struct VkImage_T          { uint32_t w, h; VkFormat fmt; VkDeviceMemory mem; VkDeviceSize off; };
struct VkShaderModule_T   { size_t size; int valid_spirv; };
struct VkCommandPool_T    { uint32_t family; };
struct VkFence_T          { int signaled; };
struct VkSemaphore_T      { int signaled; };

#define MAX_VK_CMDS 64
typedef struct {
    int kind; /* 1=clear, 2=copy, 3=dispatch, 4=draw */
    VkImage img;
    uint32_t argb;
    VkBuffer src, dst;
    VkDeviceSize src_off, dst_off, size;
    uint32_t gx, gy, gz;
    AiXVkVertex *verts;
    uint32_t nverts;
} vk_cmd_rec_t;

struct VkCommandBuffer_T {
    int recording;
    vk_cmd_rec_t cmds[MAX_VK_CMDS];
    int count;
};

static struct VkPhysicalDevice_T g_phys;
static struct VkQueue_T g_queue;

VkResult vkEnumerateInstanceVersion(uint32_t *pApiVersion) {
    if (!pApiVersion) return VK_ERROR_INITIALIZATION_FAILED;
    *pApiVersion = VK_API_VERSION_1_3;
    return VK_SUCCESS;
}

VkResult vkCreateInstance(const VkInstanceCreateInfo *ci, const void *alloc, VkInstance *out) {
    (void)alloc;
    if (!out) return VK_ERROR_INITIALIZATION_FAILED;
    VkInstance inst = (VkInstance)calloc(1, sizeof(*inst));
    if (!inst) return VK_ERROR_OUT_OF_HOST_MEMORY;
    inst->api_ver = (ci && ci->pApplicationInfo) ? ci->pApplicationInfo->apiVersion : VK_API_VERSION_1_3;
    if (ci && ci->pApplicationInfo && ci->pApplicationInfo->pApplicationName) {
        snprintf(inst->app_name, sizeof(inst->app_name), "%s", ci->pApplicationInfo->pApplicationName);
    }
    memset(&g_phys, 0, sizeof(g_phys));
    g_phys.props.apiVersion = VK_API_VERSION_1_3;
    g_phys.props.driverVersion = PV_MESA_ABI_VERSION;
    g_phys.props.vendorID = 0x10005U;
    g_phys.props.deviceID = 0x0000U;
    g_phys.props.deviceType = VK_PHYSICAL_DEVICE_TYPE_CPU;
    snprintf(g_phys.props.deviceName, sizeof(g_phys.props.deviceName), "llvmpipe / lavapipe (MC68060 SW)");

    if (mesa_pv_available()) {
        uint32_t vp = mesa_pv_read(PV_MESA_GPU_VID_PID);
        uint32_t vid = (vp >> 16) & 0xFFFFU, did = vp & 0xFFFFU;
        uint32_t drv = mesa_pv_read(PV_MESA_ACTIVE_DRV);
        if (vid) { g_phys.props.vendorID = vid; g_phys.props.deviceID = did; }
        if (drv == MESA_DRV_INTEL)       g_phys.props.deviceType = VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
        else if (drv == MESA_DRV_AMD || drv == MESA_DRV_NVIDIA) g_phys.props.deviceType = VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
        char info[512];
        if (mesa_pv_query_info(info, sizeof(info)) > 0) {
            const char *p = strstr(info, "vk_device=");
            if (p) {
                p += 10;
                size_t i = 0;
                while (p[i] && p[i] != '\n' && p[i] != '\r' && i + 1 < sizeof(g_phys.props.deviceName)) {
                    g_phys.props.deviceName[i] = p[i]; i++;
                }
                g_phys.props.deviceName[i] = '\0';
            }
        }
    }
    *out = inst;
    return VK_SUCCESS;
}

void vkDestroyInstance(VkInstance inst, const void *alloc) { (void)alloc; free(inst); }

VkResult vkEnumeratePhysicalDevices(VkInstance inst, uint32_t *cnt, VkPhysicalDevice *devs) {
    (void)inst;
    if (!cnt) return VK_ERROR_INITIALIZATION_FAILED;
    if (!devs) { *cnt = 1; return VK_SUCCESS; }
    if (*cnt >= 1) devs[0] = &g_phys;
    *cnt = 1;
    return VK_SUCCESS;
}

void vkGetPhysicalDeviceProperties(VkPhysicalDevice pd, VkPhysicalDeviceProperties *out) {
    if (pd && out) *out = pd->props;
}
void vkGetPhysicalDeviceFeatures(VkPhysicalDevice pd, VkPhysicalDeviceFeatures *out) {
    (void)pd;
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->robustBufferAccess = VK_TRUE;
    out->fillModeNonSolid = VK_TRUE;
}
void vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice pd, VkPhysicalDeviceMemoryProperties *out) {
    (void)pd;
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->memoryTypeCount = 1;
    out->memoryTypes[0].propertyFlags = 0x0FU; /* DEVICE_LOCAL | HOST_VISIBLE | HOST_COHERENT | HOST_CACHED */
    out->memoryTypes[0].heapIndex = 0;
    out->memoryHeapCount = 1;
    out->memoryHeaps[0].size = 256ULL * 1024ULL * 1024ULL;
    out->memoryHeaps[0].flags = 1U;
}
void vkGetPhysicalDeviceQueueFamilyProperties(VkPhysicalDevice pd, uint32_t *cnt, VkQueueFamilyProperties *props) {
    (void)pd;
    if (!cnt) return;
    if (props && *cnt >= 1) {
        props[0].queueFlags = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT;
        props[0].queueCount = 1;
        props[0].timestampValidBits = 64;
        props[0].minImageTransferGranularity.width = 1;
        props[0].minImageTransferGranularity.height = 1;
        props[0].minImageTransferGranularity.depth = 1;
    }
    *cnt = 1;
}

VkResult vkCreateDevice(VkPhysicalDevice pd, const VkDeviceCreateInfo *ci, const void *alloc, VkDevice *out) {
    (void)ci; (void)alloc;
    if (!out) return VK_ERROR_INITIALIZATION_FAILED;
    VkDevice d = (VkDevice)calloc(1, sizeof(*d));
    if (!d) return VK_ERROR_OUT_OF_HOST_MEMORY;
    d->phys = pd;
    g_queue.dev = d;
    *out = d;
    return VK_SUCCESS;
}
void vkDestroyDevice(VkDevice d, const void *alloc) { (void)alloc; free(d); }
void vkGetDeviceQueue(VkDevice d, uint32_t qfi, uint32_t qi, VkQueue *out) {
    (void)qfi; (void)qi;
    g_queue.dev = d;
    if (out) *out = &g_queue;
}

VkResult vkAllocateMemory(VkDevice d, const VkMemoryAllocateInfo *info, const void *alloc, VkDeviceMemory *out) {
    (void)d; (void)alloc;
    if (!info || !out) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    VkDeviceMemory m = (VkDeviceMemory)calloc(1, sizeof(*m));
    if (!m) return VK_ERROR_OUT_OF_HOST_MEMORY;
    m->ptr = calloc(1, (size_t)info->allocationSize);
    m->size = info->allocationSize;
    if (!m->ptr) { free(m); return VK_ERROR_OUT_OF_DEVICE_MEMORY; }
    *out = m;
    return VK_SUCCESS;
}
void vkFreeMemory(VkDevice d, VkDeviceMemory m, const void *alloc) { (void)d; (void)alloc; if (m) { free(m->ptr); free(m); } }
VkResult vkMapMemory(VkDevice d, VkDeviceMemory m, VkDeviceSize off, VkDeviceSize sz, VkFlags fl, void **pp) {
    (void)d; (void)sz; (void)fl;
    if (!m || !pp || off >= m->size) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    *pp = (uint8_t *)m->ptr + off;
    return VK_SUCCESS;
}
void vkUnmapMemory(VkDevice d, VkDeviceMemory m) { (void)d; (void)m; }

VkResult vkCreateBuffer(VkDevice d, const VkBufferCreateInfo *info, const void *alloc, VkBuffer *out) {
    (void)d; (void)alloc;
    VkBuffer b = (VkBuffer)calloc(1, sizeof(*b));
    if (!b) return VK_ERROR_OUT_OF_HOST_MEMORY;
    b->size = info->size;
    *out = b;
    return VK_SUCCESS;
}
void vkDestroyBuffer(VkDevice d, VkBuffer b, const void *alloc) { (void)d; (void)alloc; free(b); }
VkResult vkBindBufferMemory(VkDevice d, VkBuffer b, VkDeviceMemory m, VkDeviceSize off) {
    (void)d; if (!b || !m) return VK_ERROR_INITIALIZATION_FAILED;
    b->mem = m; b->off = off; return VK_SUCCESS;
}

VkResult vkCreateImage(VkDevice d, const VkImageCreateInfo *info, const void *alloc, VkImage *out) {
    (void)d; (void)alloc;
    VkImage im = (VkImage)calloc(1, sizeof(*im));
    if (!im) return VK_ERROR_OUT_OF_HOST_MEMORY;
    im->w = info->extent.width; im->h = info->extent.height; im->fmt = info->format;
    *out = im;
    return VK_SUCCESS;
}
void vkDestroyImage(VkDevice d, VkImage im, const void *alloc) { (void)d; (void)alloc; free(im); }
VkResult vkBindImageMemory(VkDevice d, VkImage im, VkDeviceMemory m, VkDeviceSize off) {
    (void)d; if (!im || !m) return VK_ERROR_INITIALIZATION_FAILED;
    im->mem = m; im->off = off; return VK_SUCCESS;
}

VkResult vkCreateShaderModule(VkDevice d, const VkShaderModuleCreateInfo *info, const void *alloc, VkShaderModule *out) {
    (void)d; (void)alloc;
    if (!info || !info->pCode || info->codeSize < 4 || !out) return VK_ERROR_INVALID_SHADER_NV;
    if (info->pCode[0] != 0x07230203U) return VK_ERROR_INVALID_SHADER_NV; /* SPIR-V magic */
    VkShaderModule sm = (VkShaderModule)calloc(1, sizeof(*sm));
    if (!sm) return VK_ERROR_OUT_OF_HOST_MEMORY;
    sm->size = info->codeSize;
    sm->valid_spirv = 1;
    *out = sm;
    return VK_SUCCESS;
}
void vkDestroyShaderModule(VkDevice d, VkShaderModule sm, const void *alloc) { (void)d; (void)alloc; free(sm); }

VkResult vkCreateCommandPool(VkDevice d, const VkCommandPoolCreateInfo *info, const void *alloc, VkCommandPool *out) {
    (void)d; (void)alloc;
    VkCommandPool cp = (VkCommandPool)calloc(1, sizeof(*cp));
    if (!cp) return VK_ERROR_OUT_OF_HOST_MEMORY;
    cp->family = info ? info->queueFamilyIndex : 0;
    *out = cp;
    return VK_SUCCESS;
}
void vkDestroyCommandPool(VkDevice d, VkCommandPool cp, const void *alloc) { (void)d; (void)alloc; free(cp); }
VkResult vkAllocateCommandBuffers(VkDevice d, const VkCommandBufferAllocateInfo *info, VkCommandBuffer *out) {
    (void)d;
    for (uint32_t i = 0; i < info->commandBufferCount; i++) {
        out[i] = (VkCommandBuffer)calloc(1, sizeof(struct VkCommandBuffer_T));
    }
    return VK_SUCCESS;
}
VkResult vkBeginCommandBuffer(VkCommandBuffer cmd, const VkCommandBufferBeginInfo *info) {
    (void)info;
    if (!cmd) return VK_ERROR_INITIALIZATION_FAILED;
    for (int i = 0; i < cmd->count; i++) free(cmd->cmds[i].verts);
    cmd->count = 0; cmd->recording = 1;
    return VK_SUCCESS;
}
VkResult vkEndCommandBuffer(VkCommandBuffer cmd) {
    if (!cmd) return VK_ERROR_INITIALIZATION_FAILED;
    cmd->recording = 0; return VK_SUCCESS;
}

void vkCmdClearColorImage(VkCommandBuffer cmd, VkImage img, uint32_t layout, const VkClearColorValue *col, uint32_t rc, const void *ranges) {
    (void)layout; (void)rc; (void)ranges;
    if (!cmd || !cmd->recording || !img || !col || cmd->count >= MAX_VK_CMDS) return;
    vk_cmd_rec_t *r = &cmd->cmds[cmd->count++];
    memset(r, 0, sizeof(*r));
    r->kind = 1; r->img = img;
    uint32_t cr = (uint32_t)(col->float32[0] * 255.0f);
    uint32_t cg = (uint32_t)(col->float32[1] * 255.0f);
    uint32_t cb = (uint32_t)(col->float32[2] * 255.0f);
    uint32_t ca = (uint32_t)(col->float32[3] * 255.0f);
    if (cr > 255) cr = 255; if (cg > 255) cg = 255; if (cb > 255) cb = 255; if (ca > 255) ca = 255;
    r->argb = (ca << 24) | (cr << 16) | (cg << 8) | cb;
}

void vkCmdCopyBuffer(VkCommandBuffer cmd, VkBuffer src, VkBuffer dst, uint32_t n, const VkBufferCopy *reg) {
    if (!cmd || !cmd->recording || !src || !dst || !reg) return;
    for (uint32_t i = 0; i < n && cmd->count < MAX_VK_CMDS; i++) {
        vk_cmd_rec_t *r = &cmd->cmds[cmd->count++];
        memset(r, 0, sizeof(*r));
        r->kind = 2; r->src = src; r->dst = dst;
        r->src_off = reg[i].srcOffset; r->dst_off = reg[i].dstOffset; r->size = reg[i].size;
    }
}

void vkCmdDispatch(VkCommandBuffer cmd, uint32_t gx, uint32_t gy, uint32_t gz) {
    if (!cmd || !cmd->recording || cmd->count >= MAX_VK_CMDS) return;
    vk_cmd_rec_t *r = &cmd->cmds[cmd->count++];
    memset(r, 0, sizeof(*r));
    r->kind = 3; r->gx = gx; r->gy = gy; r->gz = gz;
}

void vkCmdDrawAiX(VkCommandBuffer cmd, VkImage target, const AiXVkVertex *verts, uint32_t nv) {
    if (!cmd || !cmd->recording || !target || !verts || nv < 3 || cmd->count >= MAX_VK_CMDS) return;
    vk_cmd_rec_t *r = &cmd->cmds[cmd->count++];
    memset(r, 0, sizeof(*r));
    r->kind = 4; r->img = target; r->nverts = nv;
    r->verts = (AiXVkVertex *)malloc(nv * sizeof(AiXVkVertex));
    if (r->verts) memcpy(r->verts, verts, nv * sizeof(AiXVkVertex));
}

VkResult vkQueueSubmit(VkQueue q, uint32_t sc, const VkSubmitInfo *subs, VkFence fence) {
    (void)q;
    for (uint32_t s = 0; s < sc; s++) {
        for (uint32_t ci = 0; ci < subs[s].commandBufferCount; ci++) {
            VkCommandBuffer cb = subs[s].pCommandBuffers[ci];
            if (!cb) continue;
            for (int k = 0; k < cb->count; k++) {
                vk_cmd_rec_t *r = &cb->cmds[k];
                if (r->kind == 1 && r->img && r->img->mem && r->img->mem->ptr) {
                    uint32_t *px = (uint32_t *)((uint8_t *)r->img->mem->ptr + r->img->off);
                    size_t n = (size_t)r->img->w * (size_t)r->img->h;
                    for (size_t i = 0; i < n; i++) px[i] = r->argb;
                } else if (r->kind == 2 && r->src->mem && r->dst->mem) {
                    memcpy((uint8_t *)r->dst->mem->ptr + r->dst->off + r->dst_off,
                           (uint8_t *)r->src->mem->ptr + r->src->off + r->src_off,
                           (size_t)r->size);
                } else if (r->kind == 4 && r->img && r->img->mem && r->img->mem->ptr && r->verts) {
                    uint32_t *px = (uint32_t *)((uint8_t *)r->img->mem->ptr + r->img->off);
                    mesa_sw_ctx_t *tmp = mesa_ctx_create((int)r->img->w, (int)r->img->h, px);
                    if (tmp) {
                        tmp->is_vk = 1;
                        tmp->depth_test = 0;
                        tmp->smooth_on = 1;
                        for (uint32_t vi = 0; vi + 2 < r->nverts; vi += 3) {
                            mesa_vtx_pkt_t tv[3];
                            for (int t = 0; t < 3; t++) {
                                tv[t].sx = r->verts[vi + t].sx;
                                tv[t].sy = r->verts[vi + t].sy;
                                tv[t].sz = r->verts[vi + t].sz;
                                tv[t].argb = r->verts[vi + t].argb;
                                tv[t].u = 0; tv[t].v = 0;
                            }
                            mesa_ctx_submit_tri(tmp, tv);
                        }
                        mesa_ctx_flush(tmp);
                        mesa_ctx_destroy(tmp);
                    }
                }
            }
        }
    }
    if (fence) fence->signaled = 1;
    return VK_SUCCESS;
}

VkResult vkQueueWaitIdle(VkQueue q) { (void)q; return VK_SUCCESS; }
VkResult vkDeviceWaitIdle(VkDevice d) { (void)d; return VK_SUCCESS; }

VkResult vkCreateFence(VkDevice d, const VkFenceCreateInfo *info, const void *alloc, VkFence *out) {
    (void)d; (void)alloc;
    VkFence f = (VkFence)calloc(1, sizeof(*f));
    if (!f) return VK_ERROR_OUT_OF_HOST_MEMORY;
    f->signaled = (info && (info->flags & 1U)) ? 1 : 0;
    *out = f;
    return VK_SUCCESS;
}
void vkDestroyFence(VkDevice d, VkFence f, const void *alloc) { (void)d; (void)alloc; free(f); }
VkResult vkWaitForFences(VkDevice d, uint32_t n, const VkFence *fs, VkBool32 all, uint64_t to) {
    (void)d; (void)all; (void)to;
    for (uint32_t i = 0; i < n; i++) if (fs[i] && !fs[i]->signaled) return VK_TIMEOUT;
    return VK_SUCCESS;
}
VkResult vkResetFences(VkDevice d, uint32_t n, const VkFence *fs) {
    (void)d;
    for (uint32_t i = 0; i < n; i++) if (fs[i]) fs[i]->signaled = 0;
    return VK_SUCCESS;
}
VkResult vkCreateSemaphore(VkDevice d, const VkSemaphoreCreateInfo *info, const void *alloc, VkSemaphore *out) {
    (void)d; (void)info; (void)alloc;
    VkSemaphore s = (VkSemaphore)calloc(1, sizeof(*s));
    if (!s) return VK_ERROR_OUT_OF_HOST_MEMORY;
    *out = s;
    return VK_SUCCESS;
}
void vkDestroySemaphore(VkDevice d, VkSemaphore s, const void *alloc) { (void)d; (void)alloc; free(s); }
