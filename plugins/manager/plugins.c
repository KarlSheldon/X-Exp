#include "k68_kernel.h"

/* Clean-room OS Plugin Framework (AMPL Binary Manifest + Dynamic Command/Hook Registry)
 * Plugins live in SYS:Plugins/ and expand AmigaDOS, DataTypes, ARexx, and Stage 2 Workbench.
 * Format: "AMPL" magic header (key=value lines) optionally followed by MC68060 payload. */

#define MAX_PLUGINS 16
static ampl_plugin_t g_plugins[MAX_PLUGINS];
static int g_plugin_count = 0;

void plugins_init(void) {
    k68_memset(g_plugins, 0, sizeof(g_plugins));
    g_plugin_count = 0;
    /* Auto-load any .plugin files present in SYS:Plugins */
    fs_dirent_t ents[16];
    int n = vfs_readdir("SYS:Plugins", ents, 16);
    for (int i = 0; i < n; i++) {
        if (!ents[i].is_dir && k68_strstr(ents[i].name, ".plugin")) {
            char p[128];
            k68_snprintf(p, sizeof(p), "SYS:Plugins/%s", ents[i].name);
            plugins_load(p);
        }
    }
}

int plugins_load(const char *path) {
    if (g_plugin_count >= MAX_PLUGINS) return -1;
    char *buf = (char *)k68_malloc(1024);
    if (!buf) return -1;
    uint32_t sz = 0;
    if (vfs_read_all(path, buf, 1023, &sz) != 0 || sz < 8) { k68_free(buf); return -1; }
    buf[sz] = '\0';
    if (k68_strncmp(buf, "AMPL", 4) != 0) { k68_free(buf); return -1; }

    ampl_plugin_t *pl = &g_plugins[g_plugin_count];
    k68_memset(pl, 0, sizeof(*pl));
    k68_strcpy(pl->kind, "DOS");
    k68_strcpy(pl->version, "1.0");

    /* Parse manifest lines */
    const char *p = buf;
    while (*p) {
        char line[128]; int l = 0;
        while (*p && *p != '\n' && l < 127) line[l++] = *p++;
        line[l] = '\0'; if (*p == '\n') p++;
        if (k68_strnicmp(line, "NAME=", 5) == 0) k68_strncpy(pl->name, line + 5, 31);
        else if (k68_strnicmp(line, "VERSION=", 8) == 0) k68_strncpy(pl->version, line + 8, 15);
        else if (k68_strnicmp(line, "KIND=", 5) == 0) k68_strncpy(pl->kind, line + 5, 15);
        else if (k68_strnicmp(line, "CMD=", 4) == 0) k68_strncpy(pl->cmd_name, line + 4, 23);
        else if (k68_strnicmp(line, "EXEC=", 5) == 0) {
            size_t elen = k68_strlen(line + 5);
            if (elen > 255) elen = 255;
            if (pl->code_buf) { k68_free(pl->code_buf); pl->code_buf = NULL; }
            pl->code_buf = (uint8_t *)k68_malloc(elen + 1);
            if (pl->code_buf) {
                k68_memcpy(pl->code_buf, line + 5, elen);
                pl->code_buf[elen] = '\0';
            }
        }
    }
    k68_free(buf);
    if (!pl->name[0]) {
        if (pl->code_buf) { k68_free(pl->code_buf); pl->code_buf = NULL; }
        return -1;
    }
    /* Check if already loaded */
    for (int i = 0; i < g_plugin_count; i++) {
        if (k68_stricmp(g_plugins[i].name, pl->name) == 0) {
            if (pl->code_buf) { k68_free(pl->code_buf); pl->code_buf = NULL; }
            g_plugins[i].loaded = true;
            return 0;
        }
    }
    pl->loaded = true;
    g_plugin_count++;
    return 0;
}

int plugins_unload(const char *name) {
    for (int i = 0; i < g_plugin_count; i++) {
        if (g_plugins[i].loaded && k68_stricmp(g_plugins[i].name, name) == 0) {
            g_plugins[i].loaded = false;
            return 0;
        }
    }
    return -1;
}

int plugins_count(void) { return g_plugin_count; }
const ampl_plugin_t *plugins_get(int idx) { return (idx >= 0 && idx < g_plugin_count) ? &g_plugins[idx] : NULL; }

int plugins_try_run_cmd(const char *cmd, const char *args) {
    for (int i = 0; i < g_plugin_count; i++) {
        ampl_plugin_t *pl = &g_plugins[i];
        if (pl->loaded && pl->cmd_name[0] && k68_stricmp(pl->cmd_name, cmd) == 0) {
            if (pl->code_buf) {
                if (k68_stricmp(pl->kind, "AREXX") == 0) {
                    char r[64]; return arexx_exec_string((const char *)pl->code_buf, args, r, sizeof(r));
                }
                return dos_run_command_line((const char *)pl->code_buf);
            }
            kcon_printf("[Plugin %s v%s] Executed '%s' (%s)\n", pl->name, pl->version, cmd, args);
            return 0;
        }
    }
    return -999; /* not matched */
}
