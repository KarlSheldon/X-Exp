#include "ukernel.h"
#include "mesa_bridge.h"

/* Supervised Native x86_64 App Host & Inter-CPU 2-Way Message Port Bridge.
 * Strictly C11 / MSVC-compatible.
 *
 * Security / Supervision model:
 * - Every x64 helper starts UNAUTHORIZED (authorized=false) until explicitly
 *   approved by the user via x86Apps Prefs / Control (ENVARC:Sys/x86apps.ini).
 * - Fine-grained capability flags gate System, Network, Screen, Sound,
 *   Inter-CPU IPC Message Ports, and cross-CPU ARexx dispatch.
 * - Unauthorized or capability-missing calls return -2 (X64_ERR_DENIED) and
 *   increment denied_count without running the helper payload.
 * - Note: Built-in helpers execute natively on the host x86_64 CPU under
 *   microkernel supervision. Arbitrary untrusted Ring-3 ELF64 user binaries
 *   are not sandboxed in this freestanding kernel yet.
 */

#define X64_MAX_APPS 8

typedef struct {
    char     name[32];
    char     port[24];
    char     role[40];
    bool     authorized;
    bool     suspended;
    uint32_t caps;
    uint32_t default_caps;
    uint32_t msg_count;
    uint32_t denied_count;
    uint32_t arx_count;
} x64_app_entry_t;

static x64_app_entry_t g_x64_apps[X64_MAX_APPS];
static int g_x64_cnt = 0;

static void x64_sync_mesa_auth(int idx) {
    if ((idx == 4 || idx == 5) && idx < g_x64_cnt) {
        const x64_app_entry_t *a = &g_x64_apps[idx];
        bool ok = a->authorized && !a->suspended &&
                  ((a->caps & (X64_CAP_SCREEN | X64_CAP_IPC)) == (X64_CAP_SCREEN | X64_CAP_IPC));
        if (idx == 4) mesa_bridge_refresh_auth(ok);
        else mesa_bridge_refresh_x11wl_auth(ok);
    }
}

static uint32_t x64_crc32(const char *s, size_t len) {
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint8_t)s[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1U));
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

static size_t x64_cstrnlen(const char *s, size_t maxn) {
    size_t n = 0;
    while (n < maxn && s[n]) n++;
    return n;
}

static bool x64_starts_ci(const char *s, const char *pfx) {
    while (*pfx) {
        char a = *s++, b = *pfx++;
        if (a >= 'a' && a <= 'z') a = (char)(a - 32);
        if (b >= 'a' && b <= 'z') b = (char)(b - 32);
        if (a != b) return false;
    }
    return true;
}

static int x64_get_count(void) { return g_x64_cnt; }

static int x64_get_info(int idx, char *out_buf, uint32_t max_len) {
    if (idx < 0 || idx >= g_x64_cnt || !out_buf || max_len < 16) return -1;
    const x64_app_entry_t *a = &g_x64_apps[idx];
    ksnprintf(out_buf, max_len,
              "name=%s\nport=%s\nrole=%s\nauth=%d\nsusp=%d\ncaps=%u\nmsgs=%u\ndenied=%u\narx=%u\n",
              a->name, a->port, a->role,
              a->authorized ? 1 : 0, a->suspended ? 1 : 0,
              a->caps, a->msg_count, a->denied_count, a->arx_count);
    return (int)x64_cstrnlen(out_buf, max_len);
}

static int x64_set_auth(int idx, bool auth) {
    if (idx < 0 || idx >= g_x64_cnt) return -1;
    g_x64_apps[idx].authorized = auth;
    if (auth && g_x64_apps[idx].caps == 0U) {
        g_x64_apps[idx].caps = g_x64_apps[idx].default_caps;
    }
    x64_sync_mesa_auth(idx);
    kprintf("[X64] App '%s' %s (caps=0x%x)\n",
            g_x64_apps[idx].name, auth ? "AUTHORIZED" : "REVOKED", g_x64_apps[idx].caps);
    return 0;
}

static int x64_set_caps(int idx, uint32_t caps) {
    if (idx < 0 || idx >= g_x64_cnt) return -1;
    g_x64_apps[idx].caps = caps & 0x3FU;
    x64_sync_mesa_auth(idx);
    return 0;
}

static int x64_set_suspend(int idx, bool susp) {
    if (idx < 0 || idx >= g_x64_cnt) return -1;
    g_x64_apps[idx].suspended = susp;
    x64_sync_mesa_auth(idx);
    kprintf("[X64] App '%s' %s\n", g_x64_apps[idx].name, susp ? "SUSPENDED" : "RESUMED");
    return 0;
}

static int x64_send_msg(int idx, uint32_t op, char *buf, uint32_t req_len, uint32_t max_len) {
    if (idx < 0 || idx >= g_x64_cnt || !buf || max_len < 32) return -1;
    x64_app_entry_t *a = &g_x64_apps[idx];
    if (!a->authorized || a->suspended || !(a->caps & X64_CAP_IPC)) {
        a->denied_count++;
        kprintf("[X64] DENIED port msg to '%s' (auth=%d susp=%d caps=0x%x)\n",
                a->name, a->authorized ? 1 : 0, a->suspended ? 1 : 0, a->caps);
        return -2;
    }
    if (req_len >= max_len) req_len = max_len - 1;
    buf[req_len] = '\0';
    size_t slen = x64_cstrnlen(buf, req_len);
    char reply[224];
    a->msg_count++;

    if (idx == 0) { /* datatype_fast.x64 */
        uint32_t crc = x64_crc32(buf, slen);
        (void)op;
        ksnprintf(reply, sizeof(reply),
                  "X64-OK [%s] host=x86_64 crc32=0x%08x bytes=%u",
                  a->port, crc, (unsigned)slen);
    } else if (idx == 1) { /* webhelper.x64 */
        if (!(a->caps & X64_CAP_NETWORK)) { a->denied_count++; return -2; }
        uint32_t tags = 0, links = 0, scripts = 0, ents = 0;
        for (size_t i = 0; i < slen; i++) {
            if (buf[i] == '<') {
                tags++;
                if (i + 2 < slen && (buf[i + 1] == 'a' || buf[i + 1] == 'A') && buf[i + 2] == ' ') links++;
                else if (i + 7 < slen && x64_starts_ci(buf + i, "<script")) scripts++;
            } else if (buf[i] == '&') {
                ents++;
            }
        }
        ksnprintf(reply, sizeof(reply),
                  "X64-OK [%s] bytes=%u tags=%u links=%u scripts=%u ents=%u host=x86_64",
                  a->port, (unsigned)slen, tags, links, scripts, ents);
    } else if (idx == 2) { /* arexx_bridge.x64 */
        ksnprintf(reply, sizeof(reply),
                  "X64-OK [%s] IPC echo='%s' msgs=%u",
                  a->port, buf[0] ? buf : "PING", a->msg_count);
    } else if (idx == 3) { /* audio_dsp.x64 */
        if (!(a->caps & X64_CAP_SOUND)) { a->denied_count++; return -2; }
        ksnprintf(reply, sizeof(reply),
                  "X64-OK [%s] dsp_frames=%u gain=0dB host=x86_64",
                  a->port, (unsigned)(slen ? slen : 256U));
    } else if (idx == 4) { /* mesa3d.x64 */
        if (!(a->caps & X64_CAP_SCREEN)) { a->denied_count++; return -2; }
        const mesa_bridge_state_t *ms = mesa_bridge_get_state();
        ksnprintf(reply, sizeof(reply),
                  "X64-OK [%s] drv=%s mode=%u hw_ops=%lu sw_ops=%lu vk_ops=%lu",
                  a->port, ms->drv_short, ms->mode,
                  (unsigned long)ms->hw_ops, (unsigned long)ms->sw_ops,
                  (unsigned long)ms->vk_ops);
    } else { /* x11wayland.x64 */
        if (!(a->caps & X64_CAP_SCREEN)) { a->denied_count++; return -2; }
        const mesa_bridge_state_t *ms = mesa_bridge_get_state();
        ksnprintf(reply, sizeof(reply),
                  "X64-OK [%s] drv=%s x11_ops=%lu wl_ops=%lu",
                  a->port, ms->drv_short,
                  (unsigned long)ms->x11_ops, (unsigned long)ms->wl_ops);
    }

    size_t rlen = x64_cstrnlen(reply, sizeof(reply) - 1);
    if (rlen >= max_len) rlen = max_len - 1;
    kmemcpy(buf, reply, rlen);
    buf[rlen] = '\0';
    return (int)rlen;
}

static int x64_arexx_cmd(int idx, char *buf, uint32_t req_len, uint32_t max_len) {
    if (idx < 0 || idx >= g_x64_cnt || !buf || max_len < 32) return -1;
    x64_app_entry_t *a = &g_x64_apps[idx];
    if (!a->authorized || a->suspended || !(a->caps & X64_CAP_AREXX)) {
        a->denied_count++;
        kprintf("[X64] DENIED ARexx cmd to '%s' (auth=%d susp=%d caps=0x%x)\n",
                a->name, a->authorized ? 1 : 0, a->suspended ? 1 : 0, a->caps);
        return -2;
    }
    if (req_len >= max_len) req_len = max_len - 1;
    buf[req_len] = '\0';
    a->arx_count++;
    char reply[224];
    if (x64_starts_ci(buf, "PING")) {
        ksnprintf(reply, sizeof(reply), "RC=0 PONG from %s (x86_64 host CPU, arx#%u)", a->name, a->arx_count);
    } else if (x64_starts_ci(buf, "STATUS")) {
        ksnprintf(reply, sizeof(reply), "RC=0 port=%s caps=0x%x msgs=%u arx=%u denied=%u",
                  a->port, a->caps, a->msg_count, a->arx_count, a->denied_count);
    } else if (x64_starts_ci(buf, "CAPS")) {
        ksnprintf(reply, sizeof(reply), "RC=0 SYS=%d NET=%d SCR=%d SND=%d IPC=%d ARX=%d",
                  (a->caps & X64_CAP_SYSTEM) ? 1 : 0, (a->caps & X64_CAP_NETWORK) ? 1 : 0,
                  (a->caps & X64_CAP_SCREEN) ? 1 : 0, (a->caps & X64_CAP_SOUND) ? 1 : 0,
                  (a->caps & X64_CAP_IPC) ? 1 : 0, (a->caps & X64_CAP_AREXX) ? 1 : 0);
    } else if (x64_starts_ci(buf, "ECHO ")) {
        ksnprintf(reply, sizeof(reply), "RC=0 %s", buf + 5);
    } else {
        ksnprintf(reply, sizeof(reply), "RC=0 OK commands: PING | STATUS | CAPS | ECHO <msg>");
    }
    size_t rlen = x64_cstrnlen(reply, sizeof(reply) - 1);
    if (rlen >= max_len) rlen = max_len - 1;
    kmemcpy(buf, reply, rlen);
    buf[rlen] = '\0';
    return (int)rlen;
}

static const uk_x64_ops_t g_x64_ops = {
    x64_get_count,
    x64_get_info,
    x64_set_auth,
    x64_set_caps,
    x64_set_suspend,
    x64_send_msg,
    x64_arexx_cmd
};

static void x64_reg(const char *name, const char *port, const char *role, uint32_t def_caps) {
    if (g_x64_cnt >= X64_MAX_APPS) return;
    x64_app_entry_t *a = &g_x64_apps[g_x64_cnt++];
    kmemset(a, 0, sizeof(*a));
    ksnprintf(a->name, sizeof(a->name), "%s", name);
    ksnprintf(a->port, sizeof(a->port), "%s", port);
    ksnprintf(a->role, sizeof(a->role), "%s", role);
    a->default_caps = def_caps;
    a->caps = 0U;          /* must be authorized by user first */
    a->authorized = false; /* fail-closed by default */
}

void x64_host_init(void) {
    g_x64_cnt = 0;
    x64_reg("datatype_fast.x64", "SYS.DATATYPE",   "Fast native x64 DataType/CRC helper",
            X64_CAP_SYSTEM | X64_CAP_SCREEN | X64_CAP_IPC | X64_CAP_AREXX);
    x64_reg("webhelper.x64",     "SYS.WEBHELPER",  "Fast x64 HTML/URL/web helper",
            X64_CAP_NETWORK | X64_CAP_SCREEN | X64_CAP_IPC | X64_CAP_AREXX);
    x64_reg("arexx_bridge.x64",  "SYS.AREXX",      "Cross-CPU ARexx & 2-way port bridge",
            X64_CAP_SYSTEM | X64_CAP_IPC | X64_CAP_AREXX);
    x64_reg("audio_dsp.x64",     "SYS.AUDIO",      "Native x64 PCM/DSP audio helper",
            X64_CAP_SOUND | X64_CAP_IPC | X64_CAP_AREXX);
    x64_reg("mesa3d.x64",        "SYS.MESA3D",     "Mesa 3D/OpenGL/GLES/Vulkan/Warp3D bridge",
            X64_CAP_SYSTEM | X64_CAP_SCREEN | X64_CAP_IPC | X64_CAP_AREXX);
    x64_reg("x11wayland.x64",    "SYS.X11WAYLAND", "X11 & Wayland x64 compositor/blit bridge",
            X64_CAP_SYSTEM | X64_CAP_SCREEN | X64_CAP_IPC | X64_CAP_AREXX);
    uk_x64_register(&g_x64_ops);
    kprintf("[X64] Supervised host bridge ready: %d native helpers (default UNAUTHORIZED until approved in x86Apps).\n",
            g_x64_cnt);
}
