/* Native CPython 3.12 C extension bridge for AmI x64 (MC68060).
 *
 * Calls amiga_elf_bridge.c (SYS_AMIGA_LVO #499) directly in native m68k C,
 * avoiding ctypes / libffi completely on static MC68060 CPython 3.12.
 */

#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <amigaos68k/amiga_lvo.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct amiga_net_info {
    uint32_t ip_be;
    uint32_t mask_be;
    uint32_t gw_be;
    uint32_t dns_be;
    uint8_t  mac[6];
    uint8_t  link_up;
    uint8_t  pad;
    uint32_t mtu;
} amiga_net_info_t;

typedef struct amiga_printer_status {
    uint8_t  driver_mode;
    uint8_t  transport;
    uint8_t  paper_size;
    uint8_t  orientation;
    uint8_t  quality;
    uint8_t  color_mode;
    uint8_t  copies;
    uint8_t  online;
    uint16_t net_port;
    uint16_t pad;
} amiga_printer_status_t;

typedef struct amiga_scanner_status {
    uint8_t  driver_id;
    uint8_t  transport;
    uint8_t  color_mode;
    uint8_t  out_format;
    uint16_t dpi;
    uint16_t net_port;
} amiga_scanner_status_t;

typedef struct amiga_usb_desc {
    uint16_t vid;
    uint16_t pid;
    uint8_t  dev_class;
    uint8_t  port;
    uint8_t  online;
    uint8_t  pad;
    char     name[32];
} amiga_usb_desc_t;

static PyObject *py_cstr_dict(const char *s, size_t maxlen) {
    size_t n = strnlen(s, maxlen);
    return PyUnicode_DecodeUTF8(s, (Py_ssize_t)n, "replace");
}

static PyObject *make_event_dict(const amiga_wb_event_t *ev) {
    return Py_BuildValue(
        "{s:I,s:i,s:i,s:I,s:I,s:I,s:I}",
        "type", (unsigned int)ev->type,
        "x", (int)ev->x,
        "y", (int)ev->y,
        "code", (unsigned int)ev->code,
        "qual", (unsigned int)ev->qual,
        "w", (unsigned int)ev->w,
        "h", (unsigned int)ev->h
    );
}

static PyObject *make_dt_info_dict(const amiga_dt_info_t *info) {
    PyObject *bname = py_cstr_dict(info->base_name, sizeof(info->base_name));
    if (!bname) return NULL;
    PyObject *d = Py_BuildValue(
        "{s:I,s:I,s:I,s:I,s:I,s:I,s:I,s:N}",
        "group_id", (unsigned int)info->group_id,
        "w", (unsigned int)info->w,
        "h", (unsigned int)info->h,
        "frames", (unsigned int)info->frames,
        "pcm_rate", (unsigned int)info->pcm_rate,
        "pcm_len", (unsigned int)info->pcm_len,
        "arc_count", (unsigned int)info->arc_count,
        "base_name", bname
    );
    return d;
}

/* ---------- System / Exec / CPU / Memory / Tasks ---------- */

static PyObject *py_bridge_version(PyObject *self, PyObject *args) {
    (void)self; (void)args;
    return PyLong_FromUnsignedLong((unsigned long)amiga_bridge_version());
}

static PyObject *py_sysbase(PyObject *self, PyObject *args) {
    (void)self; (void)args;
    return PyLong_FromUnsignedLong((unsigned long)(uintptr_t)amiga_sysbase());
}

static PyObject *py_open_library(PyObject *self, PyObject *args) {
    (void)self;
    const char *name = NULL;
    unsigned long ver = 0;
    if (!PyArg_ParseTuple(args, "s|k", &name, &ver)) return NULL;
    void *base = amiga_open_library(name, ver);
    return PyLong_FromUnsignedLong((unsigned long)(uintptr_t)base);
}

static PyObject *py_close_library(PyObject *self, PyObject *args) {
    (void)self;
    unsigned long base = 0;
    if (!PyArg_ParseTuple(args, "k", &base)) return NULL;
    if (base) amiga_close_library((void *)(uintptr_t)base);
    Py_RETURN_NONE;
}

static PyObject *py_lvo_call(PyObject *self, PyObject *args) {
    (void)self;
    unsigned long base = 0;
    long neg_lvo = 0;
    PyObject *seq = NULL;
    if (!PyArg_ParseTuple(args, "kl|O", &base, &neg_lvo, &seq)) return NULL;
    if (!base) return PyLong_FromUnsignedLong(0);
    unsigned long regs[14];
    memset(regs, 0, sizeof(regs));
    if (seq && seq != Py_None) {
        PyObject *fast = PySequence_Fast(seq, "regs14 must be a sequence");
        if (!fast) return NULL;
        Py_ssize_t n = PySequence_Fast_GET_SIZE(fast);
        if (n > 14) n = 14;
        for (Py_ssize_t i = 0; i < n; i++) {
            PyObject *item = PySequence_Fast_GET_ITEM(fast, i);
            regs[i] = PyLong_AsUnsignedLongMask(item);
            if (PyErr_Occurred()) { Py_DECREF(fast); return NULL; }
        }
        Py_DECREF(fast);
    }
    unsigned long rc = __amiga_lvo_call((void *)(uintptr_t)base, neg_lvo, regs);
    return PyLong_FromUnsignedLong(rc);
}

static PyObject *py_cpu_query(PyObject *self, PyObject *args) {
    (void)self; (void)args;
    amiga_cpu_info_t info;
    memset(&info, 0, sizeof(info));
    int rc = amiga_cpu_query(&info);
    if (rc != 0) {
        PyErr_Format(PyExc_OSError, "amiga_cpu_query failed (%d)", rc);
        return NULL;
    }
    unsigned long long cycles = ((unsigned long long)info.cycles_hi << 32) | info.cycles_lo;
    unsigned long long insns  = ((unsigned long long)info.insns_hi  << 32) | info.insns_lo;
    return Py_BuildValue(
        "{s:I,s:I,s:I,s:I,s:I,s:K,s:K}",
        "profile", (unsigned int)info.profile,
        "fpu_mode", (unsigned int)info.fpu_mode,
        "mmu_flags", (unsigned int)info.mmu_flags,
        "compat_flags", (unsigned int)info.compat_flags,
        "cacr", (unsigned int)info.cacr,
        "cycles", cycles,
        "insns", insns
    );
}

static PyObject *py_mem_query(PyObject *self, PyObject *args) {
    (void)self; (void)args;
    amiga_mem_info_t info;
    memset(&info, 0, sizeof(info));
    int rc = amiga_mem_query(&info);
    if (rc != 0) {
        PyErr_Format(PyExc_OSError, "amiga_mem_query failed (%d)", rc);
        return NULL;
    }
    PyObject *rad = py_cstr_dict(info.rad_path, sizeof(info.rad_path));
    if (!rad) return NULL;
    return Py_BuildValue(
        "{s:I,s:I,s:I,s:I,s:I,s:I,s:N}",
        "exec_free_bytes", (unsigned int)info.exec_free_bytes,
        "exec_fast_bytes", (unsigned int)info.exec_fast_bytes,
        "hmem_total_mib", (unsigned int)info.hmem_total_mib,
        "hmem_free_mib", (unsigned int)info.hmem_free_mib,
        "hmem_bank_count", (unsigned int)info.hmem_bank_count,
        "rad_count", (unsigned int)info.rad_count,
        "rad_path", rad
    );
}

static PyObject *py_list_tasks(PyObject *self, PyObject *args) {
    (void)self;
    int max_count = 64;
    if (!PyArg_ParseTuple(args, "|i", &max_count)) return NULL;
    if (max_count < 1) max_count = 1;
    if (max_count > 256) max_count = 256;
    amiga_task_mem_info_t *arr = (amiga_task_mem_info_t *)calloc((size_t)max_count, sizeof(*arr));
    if (!arr) return PyErr_NoMemory();
    int n = amiga_mem_list_tasks(arr, (unsigned long)max_count);
    PyObject *lst = PyList_New(n > 0 ? n : 0);
    if (!lst) { free(arr); return NULL; }
    for (int i = 0; i < n; i++) {
        PyObject *nm = py_cstr_dict(arr[i].name, sizeof(arr[i].name));
        PyObject *d = nm ? Py_BuildValue(
            "{s:I,s:I,s:I,s:I,s:I,s:I,s:I,s:I,s:N}",
            "pid", (unsigned int)arr[i].pid,
            "state", (unsigned int)arr[i].state,
            "code_start", (unsigned int)arr[i].code_start,
            "code_size", (unsigned int)arr[i].code_size,
            "data_start", (unsigned int)arr[i].data_start,
            "data_size", (unsigned int)arr[i].data_size,
            "sp", (unsigned int)arr[i].sp,
            "pc", (unsigned int)arr[i].pc,
            "name", nm
        ) : NULL;
        if (!d) { Py_DECREF(lst); free(arr); return NULL; }
        PyList_SET_ITEM(lst, i, d);
    }
    free(arr);
    return lst;
}

/* ---------- Clipboard ---------- */

static PyObject *py_clip_write(PyObject *self, PyObject *args) {
    (void)self;
    const char *text = NULL;
    Py_ssize_t len = 0;
    int unit = 0;
    const char *source = "Python";
    if (!PyArg_ParseTuple(args, "s#|is", &text, &len, &unit, &source)) return NULL;
    int rc = amiga_clip_write_ex(unit, text, (unsigned long)len, 0, source);
    return PyLong_FromLong(rc);
}

static PyObject *py_clip_read(PyObject *self, PyObject *args) {
    (void)self;
    int unit = 0;
    int max_bytes = 65536;
    if (!PyArg_ParseTuple(args, "|ii", &unit, &max_bytes)) return NULL;
    if (max_bytes < 16) max_bytes = 16;
    if (max_bytes > 1048576) max_bytes = 1048576;
    char *buf = (char *)calloc(1, (size_t)max_bytes);
    if (!buf) return PyErr_NoMemory();
    int n = amiga_clip_read(unit, buf, (unsigned long)max_bytes);
    if (n <= 0) {
        free(buf);
        return PyUnicode_FromString("");
    }
    if (n > max_bytes) n = max_bytes;
    while (n > 0 && buf[n - 1] == '\0') n--;
    PyObject *res = PyUnicode_DecodeUTF8(buf, (Py_ssize_t)n, "replace");
    free(buf);
    return res;
}

static PyObject *py_clip_clear(PyObject *self, PyObject *args) {
    (void)self;
    int unit = 0;
    if (!PyArg_ParseTuple(args, "|i", &unit)) return NULL;
    return PyLong_FromLong(amiga_clip_clear(unit));
}

static PyObject *py_clip_hist_count(PyObject *self, PyObject *args) {
    (void)self; (void)args;
    return PyLong_FromLong(amiga_clip_hist_count());
}

/* ---------- DataTypes ---------- */

static PyObject *py_dt_probe(PyObject *self, PyObject *args) {
    (void)self;
    const char *path = NULL;
    if (!PyArg_ParseTuple(args, "s", &path)) return NULL;
    amiga_dt_info_t info;
    memset(&info, 0, sizeof(info));
    if (amiga_dt_probe(path, &info) != 0) Py_RETURN_NONE;
    return make_dt_info_dict(&info);
}

static PyObject *py_dt_decode_text(PyObject *self, PyObject *args) {
    (void)self;
    const char *path = NULL;
    int max_bytes = 65536;
    if (!PyArg_ParseTuple(args, "s|i", &path, &max_bytes)) return NULL;
    if (max_bytes < 64) max_bytes = 64;
    if (max_bytes > 4194304) max_bytes = 4194304;
    char *buf = (char *)malloc((size_t)max_bytes);
    if (!buf) return PyErr_NoMemory();
    amiga_dt_info_t info;
    memset(&info, 0, sizeof(info));
    int n = amiga_dt_decode_text(path, &info, buf, (unsigned long)max_bytes);
    if (n < 0) { free(buf); Py_RETURN_NONE; }
    if (n > max_bytes) n = max_bytes;
    PyObject *res = PyUnicode_DecodeUTF8(buf, (Py_ssize_t)n, "replace");
    free(buf);
    return res;
}

static PyObject *py_dt_decode_argb(PyObject *self, PyObject *args) {
    (void)self;
    const char *path = NULL;
    int max_bytes = 4194304;
    if (!PyArg_ParseTuple(args, "s|i", &path, &max_bytes)) return NULL;
    if (max_bytes < 16) max_bytes = 16;
    uint32_t *buf = (uint32_t *)malloc((size_t)max_bytes);
    if (!buf) return PyErr_NoMemory();
    amiga_dt_info_t info;
    memset(&info, 0, sizeof(info));
    int n = amiga_dt_decode_argb(path, &info, buf, (unsigned long)max_bytes);
    if (n < 0) { free(buf); Py_RETURN_NONE; }
    size_t used = (size_t)info.w * (size_t)info.h * 4U;
    if (used > (size_t)max_bytes) used = (size_t)max_bytes;
    PyObject *d = make_dt_info_dict(&info);
    PyObject *b = PyBytes_FromStringAndSize((const char *)buf, (Py_ssize_t)used);
    free(buf);
    if (!d || !b) { Py_XDECREF(d); Py_XDECREF(b); return NULL; }
    return Py_BuildValue("(NN)", d, b);
}

/* ---------- Dialogs / Workbench / Printing ---------- */

static PyObject *py_file_dialog(PyObject *self, PyObject *args) {
    (void)self;
    int mode = 0;
    const char *title = "", *init_dir = "", *init_file = "", *pattern = "#?";
    if (!PyArg_ParseTuple(args, "issss", &mode, &title, &init_dir, &init_file, &pattern)) return NULL;
    char out[512];
    memset(out, 0, sizeof(out));
    int rc = 0;
    if (mode == AMIGA_FREQ_MODE_SAVE) {
        rc = amiga_wb_save_file_dialog(title, init_dir, init_file, pattern, out, sizeof(out));
    } else if (mode == AMIGA_FREQ_MODE_FOLDER) {
        rc = amiga_wb_select_folder_dialog(title, init_dir, out, sizeof(out));
    } else {
        rc = amiga_wb_open_file_dialog(title, init_dir, pattern, out, sizeof(out));
    }
    if (rc <= 0) Py_RETURN_NONE;
    return py_cstr_dict(out, sizeof(out));
}

static PyObject *py_wb_open_file(PyObject *self, PyObject *args) {
    (void)self;
    const char *path = NULL;
    if (!PyArg_ParseTuple(args, "s", &path)) return NULL;
    return PyLong_FromLong(amiga_wb_open_file(path));
}

static PyObject *py_wb_open_drawer(PyObject *self, PyObject *args) {
    (void)self;
    const char *path = NULL;
    if (!PyArg_ParseTuple(args, "s", &path)) return NULL;
    return PyLong_FromLong(amiga_wb_open_drawer(path));
}

static PyObject *py_wb_print_file(PyObject *self, PyObject *args) {
    (void)self;
    const char *path = NULL;
    if (!PyArg_ParseTuple(args, "s", &path)) return NULL;
    return PyLong_FromLong(amiga_wb_print_file(path));
}

static PyObject *py_downloads_get_dir(PyObject *self, PyObject *args) {
    (void)self;
    int posix_mode = 1;
    if (!PyArg_ParseTuple(args, "|i", &posix_mode)) return NULL;
    char out[256];
    memset(out, 0, sizeof(out));
    int rc = amiga_downloads_get_dir(out, sizeof(out), posix_mode ? 1 : 0);
    if (rc < 0) return PyUnicode_FromString(posix_mode ? "/sys/Downloads" : "SYS:Downloads");
    return py_cstr_dict(out, sizeof(out));
}

/* ---------- Network / USB / Printer / Scanner / Mount ---------- */

static PyObject *py_net_info(PyObject *self, PyObject *args) {
    (void)self; (void)args;
    amiga_net_info_t ni;
    memset(&ni, 0, sizeof(ni));
    int rc = amiga_net_ctl(0, &ni, NULL);
    if (rc != 0) {
        PyErr_Format(PyExc_OSError, "amiga_net_ctl failed (%d)", rc);
        return NULL;
    }
    return Py_BuildValue(
        "{s:I,s:I,s:I,s:I,s:y#,s:O,s:I}",
        "ip_be", (unsigned int)ni.ip_be,
        "mask_be", (unsigned int)ni.mask_be,
        "gw_be", (unsigned int)ni.gw_be,
        "dns_be", (unsigned int)ni.dns_be,
        "mac", (const char *)ni.mac, (Py_ssize_t)6,
        "link_up", ni.link_up ? Py_True : Py_False,
        "mtu", (unsigned int)ni.mtu
    );
}

static PyObject *py_dns_resolve(PyObject *self, PyObject *args) {
    (void)self;
    const char *host = NULL;
    if (!PyArg_ParseTuple(args, "s", &host)) return NULL;
    uint32_t ip_be = 0;
    int rc = amiga_net_ctl(1, (void *)host, &ip_be);
    if (rc != 0) Py_RETURN_NONE;
    return PyLong_FromUnsignedLong((unsigned long)ip_be);
}

static PyObject *py_usb_enum(PyObject *self, PyObject *args) {
    (void)self;
    int max_devs = 32;
    if (!PyArg_ParseTuple(args, "|i", &max_devs)) return NULL;
    if (max_devs < 1) max_devs = 1;
    if (max_devs > 128) max_devs = 128;
    amiga_usb_desc_t *arr = (amiga_usb_desc_t *)calloc((size_t)max_devs, sizeof(*arr));
    if (!arr) return PyErr_NoMemory();
    int n = amiga_usb_enum(arr, (unsigned long)max_devs);
    PyObject *lst = PyList_New(n > 0 ? n : 0);
    if (!lst) { free(arr); return NULL; }
    for (int i = 0; i < n; i++) {
        PyObject *nm = py_cstr_dict(arr[i].name, sizeof(arr[i].name));
        PyObject *d = nm ? Py_BuildValue(
            "{s:I,s:I,s:I,s:I,s:O,s:N}",
            "vid", (unsigned int)arr[i].vid,
            "pid", (unsigned int)arr[i].pid,
            "dev_class", (unsigned int)arr[i].dev_class,
            "port", (unsigned int)arr[i].port,
            "online", arr[i].online ? Py_True : Py_False,
            "name", nm
        ) : NULL;
        if (!d) { Py_DECREF(lst); free(arr); return NULL; }
        PyList_SET_ITEM(lst, i, d);
    }
    free(arr);
    return lst;
}

static PyObject *py_printer_status(PyObject *self, PyObject *args) {
    (void)self; (void)args;
    amiga_printer_status_t st;
    memset(&st, 0, sizeof(st));
    int rc = amiga_printer_ctl(0, &st);
    if (rc != 0) {
        return Py_BuildValue("{s:O,s:O}", "online", Py_False, "native", Py_True);
    }
    return Py_BuildValue(
        "{s:I,s:I,s:I,s:I,s:I,s:I,s:I,s:O,s:I,s:O}",
        "driver_mode", (unsigned int)st.driver_mode,
        "transport", (unsigned int)st.transport,
        "paper_size", (unsigned int)st.paper_size,
        "orientation", (unsigned int)st.orientation,
        "quality", (unsigned int)st.quality,
        "color_mode", (unsigned int)st.color_mode,
        "copies", (unsigned int)st.copies,
        "online", st.online ? Py_True : Py_False,
        "net_port", (unsigned int)st.net_port,
        "native", Py_True
    );
}

static PyObject *py_scanner_status(PyObject *self, PyObject *args) {
    (void)self; (void)args;
    amiga_scanner_status_t st;
    memset(&st, 0, sizeof(st));
    int rc = amiga_scanner_ctl(0, &st);
    if (rc != 0) {
        return Py_BuildValue("{s:I,s:O}", "dpi", 0U, "native", Py_True);
    }
    return Py_BuildValue(
        "{s:I,s:I,s:I,s:I,s:I,s:I,s:O}",
        "driver_id", (unsigned int)st.driver_id,
        "transport", (unsigned int)st.transport,
        "color_mode", (unsigned int)st.color_mode,
        "out_format", (unsigned int)st.out_format,
        "dpi", (unsigned int)st.dpi,
        "net_port", (unsigned int)st.net_port,
        "native", Py_True
    );
}

static PyObject *py_mount_container(PyObject *self, PyObject *args) {
    (void)self;
    const char *img = NULL, *hint = "";
    if (!PyArg_ParseTuple(args, "s|s", &img, &hint)) return NULL;
    char out[32];
    memset(out, 0, sizeof(out));
    if (amiga_mount_container(img, hint, out) != 0) Py_RETURN_NONE;
    return py_cstr_dict(out, sizeof(out));
}

static PyObject *py_unmount_container(PyObject *self, PyObject *args) {
    (void)self;
    const char *dev = NULL;
    if (!PyArg_ParseTuple(args, "s", &dev)) return NULL;
    return PyLong_FromLong(amiga_unmount_container(dev));
}

/* ---------- ARexx ---------- */

static PyObject *py_rexx_send(PyObject *self, PyObject *args) {
    (void)self;
    const char *port = NULL, *cmd = NULL;
    int cap = 2048;
    if (!PyArg_ParseTuple(args, "ss|i", &port, &cmd, &cap)) return NULL;
    if (cap < 64) cap = 64;
    if (cap > 65536) cap = 65536;
    char *buf = (char *)calloc(1, (size_t)cap);
    if (!buf) return PyErr_NoMemory();
    int rc = amiga_rexx_send(port, cmd, buf, (unsigned long)cap);
    PyObject *res = py_cstr_dict(buf, (size_t)cap);
    free(buf);
    if (!res) return NULL;
    return Py_BuildValue("(iN)", rc, res);
}

static PyObject *py_rexx_exec(PyObject *self, PyObject *args) {
    (void)self;
    const char *script = NULL, *argstr = "";
    int is_file = 0, cap = 2048;
    if (!PyArg_ParseTuple(args, "s|isi", &script, &is_file, &argstr, &cap)) return NULL;
    if (cap < 64) cap = 64;
    if (cap > 65536) cap = 65536;
    char *buf = (char *)calloc(1, (size_t)cap);
    if (!buf) return PyErr_NoMemory();
    int rc = amiga_rexx_exec(script, is_file ? 1 : 0, argstr, buf, (unsigned long)cap);
    PyObject *res = py_cstr_dict(buf, (size_t)cap);
    free(buf);
    if (!res) return NULL;
    return Py_BuildValue("(iN)", rc, res);
}

static PyObject *py_rexx_port_open(PyObject *self, PyObject *args) {
    (void)self;
    const char *base_name = NULL;
    if (!PyArg_ParseTuple(args, "s", &base_name)) return NULL;
    char out[64];
    memset(out, 0, sizeof(out));
    int h = amiga_rexx_port_open(base_name, out, sizeof(out));
    return Py_BuildValue("(iN)", h, py_cstr_dict(out, sizeof(out)));
}

static PyObject *py_rexx_port_close(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    if (!PyArg_ParseTuple(args, "i", &handle)) return NULL;
    return PyLong_FromLong(amiga_rexx_port_close(handle));
}

static PyObject *py_rexx_port_poll(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1, cap = 512;
    if (!PyArg_ParseTuple(args, "i|i", &handle, &cap)) return NULL;
    if (cap < 64) cap = 64;
    if (cap > 65536) cap = 65536;
    char *buf = (char *)calloc(1, (size_t)cap);
    if (!buf) return PyErr_NoMemory();
    int mid = amiga_rexx_port_poll(handle, buf, (unsigned long)cap);
    if (mid <= 0) {
        free(buf);
        return Py_BuildValue("(is)", 0, "");
    }
    PyObject *res = py_cstr_dict(buf, (size_t)cap);
    free(buf);
    if (!res) return NULL;
    return Py_BuildValue("(iN)", mid, res);
}

static PyObject *py_rexx_port_reply(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1, msg_id = 0, rc = 0;
    const char *res_str = "";
    if (!PyArg_ParseTuple(args, "iiis", &handle, &msg_id, &rc, &res_str)) return NULL;
    return PyLong_FromLong(amiga_rexx_port_reply(handle, msg_id, rc, res_str));
}

/* ---------- Graphics: Windows, Screens, Sprites, BOBs, GPU, Mesa ---------- */

static PyObject *py_wb_win_open(PyObject *self, PyObject *args) {
    (void)self;
    const char *title = NULL;
    unsigned long w = 0, h = 0, flags = 0;
    if (!PyArg_ParseTuple(args, "skk|k", &title, &w, &h, &flags)) return NULL;
    return PyLong_FromLong(amiga_wb_win_open(title, w, h, flags));
}

static PyObject *py_wb_win_open_at(PyObject *self, PyObject *args) {
    (void)self;
    const char *title = NULL;
    long x = 0, y = 0;
    unsigned long w = 0, h = 0, flags = 0;
    if (!PyArg_ParseTuple(args, "sllkk|k", &title, &x, &y, &w, &h, &flags)) return NULL;
    return PyLong_FromLong(amiga_wb_win_open_at(title, x, y, w, h, flags));
}

static PyObject *py_wb_win_blit(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    Py_buffer view;
    unsigned long w = 0, h = 0;
    if (!PyArg_ParseTuple(args, "iy*kk", &handle, &view, &w, &h)) return NULL;
    int rc = -1;
    if ((size_t)view.len >= (size_t)w * (size_t)h * 4U) {
        rc = amiga_wb_win_blit(handle, (const uint32_t *)view.buf, w, h);
    }
    PyBuffer_Release(&view);
    return PyLong_FromLong(rc);
}

static PyObject *py_wb_win_poll_event(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    unsigned long wait_ms = 0;
    if (!PyArg_ParseTuple(args, "i|k", &handle, &wait_ms)) return NULL;
    amiga_wb_event_t ev;
    memset(&ev, 0, sizeof(ev));
    int rc = amiga_wb_win_poll_event(handle, &ev, wait_ms);
    if (rc <= 0 || ev.type == AMIGA_WB_EV_NONE) Py_RETURN_NONE;
    return make_event_dict(&ev);
}

static PyObject *py_wb_win_set_title(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    const char *title = NULL;
    if (!PyArg_ParseTuple(args, "is", &handle, &title)) return NULL;
    return PyLong_FromLong(amiga_wb_win_set_title(handle, title));
}

static PyObject *py_wb_win_set_size(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    unsigned long w = 0, h = 0;
    if (!PyArg_ParseTuple(args, "ikk", &handle, &w, &h)) return NULL;
    return PyLong_FromLong(amiga_wb_win_set_size(handle, w, h));
}

static PyObject *py_wb_win_close(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    if (!PyArg_ParseTuple(args, "i", &handle)) return NULL;
    return PyLong_FromLong(amiga_wb_win_close(handle));
}

static PyObject *py_wb_print_window(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    const char *job = "";
    unsigned long y_off = 0, crop_h = 0;
    if (!PyArg_ParseTuple(args, "is|kk", &handle, &job, &y_off, &crop_h)) return NULL;
    return PyLong_FromLong(amiga_wb_print_window(handle, job, y_off, crop_h));
}

static PyObject *py_gfx_scr_open(PyObject *self, PyObject *args) {
    (void)self;
    const char *title = "";
    int w = 0, h = 0, depth = 32, left = 0, top = 0, flags = 0;
    unsigned int display_id = 0;
    if (!PyArg_ParseTuple(args, "siiiiiiI", &title, &w, &h, &depth, &left, &top, &flags, &display_id)) {
        return NULL;
    }
    amiga_gfx_scr_open_t req;
    memset(&req, 0, sizeof(req));
    req.left = (int16_t)left;
    req.top = (int16_t)top;
    req.w = (uint16_t)w;
    req.h = (uint16_t)h;
    req.depth = (uint16_t)depth;
    req.flags = (uint16_t)flags;
    req.display_id = (uint32_t)display_id;
    strncpy(req.title, title, sizeof(req.title) - 1);
    return PyLong_FromLong(amiga_gfx_scr_open(&req));
}

static PyObject *py_gfx_scr_close(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    if (!PyArg_ParseTuple(args, "i", &handle)) return NULL;
    return PyLong_FromLong(amiga_gfx_scr_close(handle));
}

static PyObject *py_gfx_scr_depth(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    unsigned long op = 0;
    if (!PyArg_ParseTuple(args, "ik", &handle, &op)) return NULL;
    return PyLong_FromLong(amiga_gfx_scr_depth(handle, op));
}

static PyObject *py_gfx_scr_move(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1, x = 0, y = 0;
    unsigned long spos_flags = 0;
    if (!PyArg_ParseTuple(args, "iii|k", &handle, &x, &y, &spos_flags)) return NULL;
    return PyLong_FromLong(amiga_gfx_scr_move(handle, x, y, spos_flags));
}

static PyObject *py_gfx_scr_blit(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1, x = 0, y = 0, fmt = 0;
    unsigned long w = 0, h = 0;
    Py_buffer view;
    if (!PyArg_ParseTuple(args, "iy*iikk|i", &handle, &view, &x, &y, &w, &h, &fmt)) return NULL;
    int rc = amiga_gfx_scr_blit(handle, x, y, w, h, fmt, view.buf);
    PyBuffer_Release(&view);
    return PyLong_FromLong(rc);
}

static PyObject *py_gfx_scr_set_palette(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    unsigned long start_pen = 0, count = 0;
    Py_buffer view;
    if (!PyArg_ParseTuple(args, "iky*k", &handle, &start_pen, &view, &count)) return NULL;
    int rc = -1;
    if ((size_t)view.len >= (size_t)count * 4U) {
        rc = amiga_gfx_scr_set_palette(handle, start_pen, count, (const uint32_t *)view.buf);
    }
    PyBuffer_Release(&view);
    return PyLong_FromLong(rc);
}

static PyObject *py_gfx_scr_query_stack(PyObject *self, PyObject *args) {
    (void)self;
    int max_count = 16;
    if (!PyArg_ParseTuple(args, "|i", &max_count)) return NULL;
    if (max_count < 1) max_count = 1;
    if (max_count > 64) max_count = 64;
    amiga_gfx_scr_info_t *arr = (amiga_gfx_scr_info_t *)calloc((size_t)max_count, sizeof(*arr));
    if (!arr) return PyErr_NoMemory();
    int n = amiga_gfx_scr_query_stack(arr, (unsigned long)max_count);
    PyObject *lst = PyList_New(n > 0 ? n : 0);
    if (!lst) { free(arr); return NULL; }
    for (int i = 0; i < n; i++) {
        PyObject *t = py_cstr_dict(arr[i].title, sizeof(arr[i].title));
        PyObject *d = t ? Py_BuildValue(
            "{s:i,s:i,s:i,s:I,s:I,s:I,s:i,s:I,s:N}",
            "handle", (int)arr[i].handle,
            "left", (int)arr[i].left,
            "top", (int)arr[i].top,
            "w", (unsigned int)arr[i].w,
            "h", (unsigned int)arr[i].h,
            "depth", (unsigned int)arr[i].depth,
            "z_order", (int)arr[i].z_order,
            "display_id", (unsigned int)arr[i].display_id,
            "title", t
        ) : NULL;
        if (!d) { Py_DECREF(lst); free(arr); return NULL; }
        PyList_SET_ITEM(lst, i, d);
    }
    free(arr);
    return lst;
}

static PyObject *py_gfx_scr_poll_event(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    unsigned long wait_ms = 0;
    if (!PyArg_ParseTuple(args, "i|k", &handle, &wait_ms)) return NULL;
    amiga_wb_event_t ev;
    memset(&ev, 0, sizeof(ev));
    int rc = amiga_gfx_scr_poll_event(handle, &ev, wait_ms);
    if (rc <= 0 || ev.type == AMIGA_WB_EV_NONE) Py_RETURN_NONE;
    return make_event_dict(&ev);
}

static PyObject *py_gfx_scr_is_front(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    if (!PyArg_ParseTuple(args, "i", &handle)) return NULL;
    return PyLong_FromLong(amiga_gfx_scr_is_front(handle));
}

static PyObject *py_gfx_spr_alloc(PyObject *self, PyObject *args) {
    (void)self;
    int w = 16, h = 16, depth = 32, req_num = -1, screen_handle = 0;
    unsigned int flags = 0;
    if (!PyArg_ParseTuple(args, "iiiiIi", &w, &h, &depth, &req_num, &flags, &screen_handle)) return NULL;
    amiga_gfx_spr_alloc_t req;
    memset(&req, 0, sizeof(req));
    req.req_num = (int16_t)req_num;
    req.w = (uint16_t)w;
    req.h = (uint16_t)h;
    req.depth = (uint16_t)depth;
    req.flags = (uint32_t)flags;
    req.screen_handle = (int32_t)screen_handle;
    return PyLong_FromLong(amiga_gfx_spr_alloc(&req));
}

static PyObject *py_gfx_spr_free(PyObject *self, PyObject *args) {
    (void)self;
    int slot = -1;
    if (!PyArg_ParseTuple(args, "i", &slot)) return NULL;
    return PyLong_FromLong(amiga_gfx_spr_free(slot));
}

static PyObject *py_gfx_spr_set_pixels(PyObject *self, PyObject *args) {
    (void)self;
    int slot = -1, fmt = 0;
    Py_buffer view;
    if (!PyArg_ParseTuple(args, "iy*|i", &slot, &view, &fmt)) return NULL;
    int rc = amiga_gfx_spr_set_pixels(slot, fmt, view.buf, NULL);
    PyBuffer_Release(&view);
    return PyLong_FromLong(rc);
}

static PyObject *py_gfx_spr_move(PyObject *self, PyObject *args) {
    (void)self;
    int slot = -1, x = 0, y = 0, z_prio = 0, x_rep = 1, y_rep = 1, scr = -1;
    if (!PyArg_ParseTuple(args, "iiiiiii", &slot, &x, &y, &z_prio, &x_rep, &y_rep, &scr)) return NULL;
    amiga_gfx_spr_move_t req;
    memset(&req, 0, sizeof(req));
    req.slot = (int32_t)slot;
    req.x = (int16_t)x;
    req.y = (int16_t)y;
    req.z_priority = (int16_t)z_prio;
    req.x_rep = (uint8_t)x_rep;
    req.y_rep = (uint8_t)y_rep;
    req.screen_handle = (int32_t)scr;
    return PyLong_FromLong(amiga_gfx_spr_move(&req));
}

static PyObject *py_gfx_spr_show(PyObject *self, PyObject *args) {
    (void)self;
    int slot = -1, visible = 1;
    if (!PyArg_ParseTuple(args, "ii", &slot, &visible)) return NULL;
    return PyLong_FromLong(amiga_gfx_spr_show(slot, visible ? 1 : 0));
}

static PyObject *py_gfx_spr_collisions(PyObject *self, PyObject *args) {
    (void)self;
    int clr = 0;
    if (!PyArg_ParseTuple(args, "|i", &clr)) return NULL;
    return PyLong_FromUnsignedLong(amiga_gfx_spr_collisions(clr ? 1 : 0));
}

static PyObject *py_gfx_bob_create(PyObject *self, PyObject *args) {
    (void)self;
    int w = 16, h = 16, depth = 32, scr = 0, me_mask = 0xFFFF, hit_mask = 0xFFFF, z_order = 0;
    unsigned int flags = 0;
    if (!PyArg_ParseTuple(args, "iiiiiiiI", &w, &h, &depth, &scr, &me_mask, &hit_mask, &z_order, &flags)) {
        return NULL;
    }
    amiga_gfx_bob_create_t req;
    memset(&req, 0, sizeof(req));
    req.screen_handle = (int32_t)scr;
    req.w = (uint16_t)w;
    req.h = (uint16_t)h;
    req.depth = (uint16_t)depth;
    req.me_mask = (uint16_t)me_mask;
    req.hit_mask = (uint16_t)hit_mask;
    req.z_order = (int16_t)z_order;
    req.flags = (uint32_t)flags;
    return PyLong_FromLong(amiga_gfx_bob_create(&req));
}

static PyObject *py_gfx_bob_destroy(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    if (!PyArg_ParseTuple(args, "i", &handle)) return NULL;
    return PyLong_FromLong(amiga_gfx_bob_destroy(handle));
}

static PyObject *py_gfx_bob_set_pixels(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1;
    Py_buffer view;
    if (!PyArg_ParseTuple(args, "iy*", &handle, &view)) return NULL;
    int rc = amiga_gfx_bob_set_pixels(handle, view.buf);
    PyBuffer_Release(&view);
    return PyLong_FromLong(rc);
}

static PyObject *py_gfx_bob_update(PyObject *self, PyObject *args) {
    (void)self;
    int handle = -1, x = 0, y = 0, z_order = 0, me_mask = 0xFFFF, hit_mask = 0xFFFF, visible = 1;
    if (!PyArg_ParseTuple(args, "iiiiiii", &handle, &x, &y, &z_order, &me_mask, &hit_mask, &visible)) {
        return NULL;
    }
    amiga_gfx_bob_update_t req;
    memset(&req, 0, sizeof(req));
    req.handle = (int32_t)handle;
    req.x = (int16_t)x;
    req.y = (int16_t)y;
    req.z_order = (int16_t)z_order;
    req.me_mask = (uint16_t)me_mask;
    req.hit_mask = (uint16_t)hit_mask;
    req.visible = (uint16_t)(visible ? 1 : 0);
    return PyLong_FromLong(amiga_gfx_bob_update(&req));
}

static PyObject *py_gfx_bob_draw_all(PyObject *self, PyObject *args) {
    (void)self;
    int scr = 0;
    if (!PyArg_ParseTuple(args, "|i", &scr)) return NULL;
    return PyLong_FromLong(amiga_gfx_bob_draw_all(scr));
}

static PyObject *py_gfx_bob_collisions(PyObject *self, PyObject *args) {
    (void)self; (void)args;
    return PyLong_FromUnsignedLong(amiga_gfx_bob_collisions());
}

static PyObject *py_gpu_info(PyObject *self, PyObject *args) {
    (void)self; (void)args;
    amiga_gpu_info_t info;
    memset(&info, 0, sizeof(info));
    int rc = amiga_gpu_ctl(0, &info, sizeof(info));
    if (rc != 0) {
        return Py_BuildValue(
            "{s:I,s:I,s:I,s:I,s:s}",
            "vendor_id", 0U, "device_id", 0U, "caps", 0U, "vram_mb", 0U, "name", "Unknown"
        );
    }
    PyObject *nm = py_cstr_dict(info.name, sizeof(info.name));
    if (!nm) return NULL;
    return Py_BuildValue(
        "{s:I,s:I,s:I,s:I,s:N}",
        "vendor_id", (unsigned int)info.vendor_id,
        "device_id", (unsigned int)info.device_id,
        "caps", (unsigned int)info.caps,
        "vram_mb", (unsigned int)info.vram_mb,
        "name", nm
    );
}

static PyObject *py_mesa_read_reg(PyObject *self, PyObject *args) {
    (void)self;
    unsigned int off = 0;
    if (!PyArg_ParseTuple(args, "I", &off)) return NULL;
    return PyLong_FromUnsignedLong((unsigned long)amiga_mesa_read_reg(off));
}

static PyObject *py_mesa_write_reg(PyObject *self, PyObject *args) {
    (void)self;
    unsigned int off = 0, val = 0;
    if (!PyArg_ParseTuple(args, "II", &off, &val)) return NULL;
    return PyLong_FromLong(amiga_mesa_write_reg(off, val));
}

/* ---------- Sound / AHI / USB MIDI ---------- */

static PyObject *py_audio_play(PyObject *self, PyObject *args) {
    (void)self;
    Py_buffer view;
    unsigned long rate = 22050;
    if (!PyArg_ParseTuple(args, "y*|k", &view, &rate)) return NULL;
    const uint8_t *ptr = (const uint8_t *)view.buf;
    size_t rem = (size_t)view.len;
    long total = 0;
    while (rem >= 4) {
        size_t chunk = rem > 65536U ? 65536U : rem;
        chunk &= ~3U;
        if (chunk < 4) break;
        int rc = amiga_audio_ctl(0, (void *)ptr, (unsigned long)chunk, rate);
        if (rc < 0) {
            PyBuffer_Release(&view);
            return PyLong_FromLong(rc);
        }
        total += rc;
        ptr += chunk;
        rem -= chunk;
    }
    PyBuffer_Release(&view);
    return PyLong_FromLong(total);
}

static PyObject *py_audio_capture(PyObject *self, PyObject *args) {
    (void)self;
    int nbytes = 4096;
    unsigned long rate = 22050;
    if (!PyArg_ParseTuple(args, "i|k", &nbytes, &rate)) return NULL;
    if (nbytes < 4) nbytes = 4;
    if (nbytes > 65536) nbytes = 65536;
    nbytes &= ~3;
    uint8_t *buf = (uint8_t *)calloc(1, (size_t)nbytes);
    if (!buf) return PyErr_NoMemory();
    int got = amiga_audio_ctl(1, buf, (unsigned long)nbytes, rate);
    if (got < 0) got = 0;
    if (got > nbytes) got = nbytes;
    PyObject *res = PyBytes_FromStringAndSize((const char *)buf, (Py_ssize_t)got);
    free(buf);
    return res;
}

static PyObject *py_midi_note(PyObject *self, PyObject *args) {
    (void)self;
    int note = 60, velocity = 100, channel = 0;
    if (!PyArg_ParseTuple(args, "iii", &note, &velocity, &channel)) return NULL;
    unsigned long packed = (unsigned long)((note & 0x7F) | ((velocity & 0x7F) << 8));
    unsigned long ch = (unsigned long)(channel & 0x0F);
    return PyLong_FromLong(amiga_audio_ctl(2, NULL, packed, ch));
}

static PyObject *py_midi_online(PyObject *self, PyObject *args) {
    (void)self; (void)args;
    if (amiga_audio_ctl(3, NULL, 0, 0) > 0) Py_RETURN_TRUE;
    Py_RETURN_FALSE;
}

/* ---------- Fast native MC68060 audio synth & 2D Canvas helpers ---------- */

static double fast_sin_turn(double p) {
    /* Wrap phase to [0, 1) and use Bhaskara-style parabolic sine (no FSIN trap). */
    double t = p - (double)(long)p;
    if (t < 0.0) t += 1.0;
    double sign = 1.0;
    if (t >= 0.5) { t -= 0.5; sign = -1.0; }
    double u = 2.0 * t;          /* [0, 1] */
    double y = 4.0 * u * (1.0 - u);
    /* Refine slightly for low harmonic distortion */
    y = 0.225 * (y * y - y) + y;
    return sign * y;
}

static double fast_exp_neg(double x) {
    if (x <= 0.0) return 1.0;
    if (x > 20.0) return 0.0;
    double x2 = x * x;
    return 1.0 / (1.0 + x + 0.5 * x2 + (1.0 / 6.0) * x2 * x);
}

static double fast_sqrt_d(double x) {
    if (x <= 0.0) return 0.0;
    double g = x > 1.0 ? x * 0.5 : 1.0;
    for (int i = 0; i < 6; i++) g = 0.5 * (g + x / g);
    return g;
}

static int16_t clamp_i16(double v) {
    if (v > 32767.0) return 32767;
    if (v < -32767.0) return -32767;
    return (int16_t)v;
}

static PyObject *py_synth_wave(PyObject *self, PyObject *args) {
    (void)self;
    double freq = 440.0, dur_ms = 100.0, volume = 0.5, pan = 0.0;
    int waveform = 0, rate = 22050;
    if (!PyArg_ParseTuple(args, "ddidid", &freq, &dur_ms, &waveform, &volume, &rate, &pan)) {
        return NULL;
    }
    if (rate < 4000) rate = 4000;
    if (rate > 48000) rate = 48000;
    long frames = (long)((double)rate * (dur_ms / 1000.0));
    if (frames < 1) frames = 1;
    if (frames > rate * 10) frames = rate * 10;
    if (volume < 0.0) volume = 0.0;
    if (volume > 1.0) volume = 1.0;
    if (pan < -1.0) pan = -1.0;
    if (pan > 1.0) pan = 1.0;
    double gain_l = volume * fast_sqrt_d(0.5 * (1.0 - pan));
    double gain_r = volume * fast_sqrt_d(0.5 * (1.0 + pan));
    long attack = (long)((double)rate * 0.008);
    if (attack < 1) attack = 1;
    if (attack > frames / 4 && frames >= 4) attack = frames / 4;
    long release = (long)((double)rate * 0.02);
    if (release < 1) release = 1;
    if (release > frames / 3 && frames >= 3) release = frames / 3;

    Py_ssize_t nbytes = (Py_ssize_t)frames * 4;
    PyObject *out = PyBytes_FromStringAndSize(NULL, nbytes);
    if (!out) return NULL;
    uint8_t *buf = (uint8_t *)PyBytes_AS_STRING(out);
    double inc = freq / (double)rate;
    double phase = 0.0;
    uint32_t rng = 0x12345678U;
    for (long i = 0; i < frames; i++) {
        double env = 1.0;
        if (i < attack) env = (double)i / (double)attack;
        else if (i > frames - release) env = (double)(frames - i) / (double)release;
        double p = phase - (double)(long)phase;
        if (p < 0.0) p += 1.0;
        double s;
        if (waveform == 1)      s = (p < 0.5) ? 1.0 : -1.0;
        else if (waveform == 2) s = (p < 0.5) ? (4.0 * p - 1.0) : (3.0 - 4.0 * p);
        else if (waveform == 3) s = 2.0 * p - 1.0;
        else if (waveform == 4) {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            s = ((double)(rng & 0xFFFFU) / 32767.5) - 1.0;
        } else                  s = fast_sin_turn(p);
        s *= env * 32760.0;
        phase += inc;
        int16_t lv = clamp_i16(s * gain_l);
        int16_t rv = clamp_i16(s * gain_r);
        buf[i * 4 + 0] = (uint8_t)(lv & 0xFF);
        buf[i * 4 + 1] = (uint8_t)((lv >> 8) & 0xFF);
        buf[i * 4 + 2] = (uint8_t)(rv & 0xFF);
        buf[i * 4 + 3] = (uint8_t)((rv >> 8) & 0xFF);
    }
    return out;
}

static PyObject *py_synth_boing(PyObject *self, PyObject *args) {
    (void)self;
    double dur_ms = 220.0;
    int rate = 22050;
    if (!PyArg_ParseTuple(args, "|di", &dur_ms, &rate)) return NULL;
    if (rate < 4000) rate = 4000;
    if (rate > 48000) rate = 48000;
    long frames = (long)((double)rate * (dur_ms / 1000.0));
    if (frames < 1) frames = 1;
    if (frames > rate * 5) frames = rate * 5;
    PyObject *out = PyBytes_FromStringAndSize(NULL, (Py_ssize_t)frames * 4);
    if (!out) return NULL;
    uint8_t *buf = (uint8_t *)PyBytes_AS_STRING(out);
    double inv_rate = 1.0 / (double)rate;
    for (long i = 0; i < frames; i++) {
        double t = (double)i * inv_rate;
        double env = fast_exp_neg(t * 14.0);
        double freq = 110.0 + 55.0 * fast_exp_neg(t * 28.0);
        double s = 0.7 * fast_sin_turn(freq * t) + 0.3 * fast_sin_turn(2.0 * freq * t);
        int16_t v = clamp_i16(s * env * 22000.0);
        buf[i * 4 + 0] = (uint8_t)(v & 0xFF);
        buf[i * 4 + 1] = (uint8_t)((v >> 8) & 0xFF);
        buf[i * 4 + 2] = (uint8_t)(v & 0xFF);
        buf[i * 4 + 3] = (uint8_t)((v >> 8) & 0xFF);
    }
    return out;
}

static PyObject *py_paula_mix(PyObject *self, PyObject *args) {
    (void)self;
    PyObject *seq = NULL;
    if (!PyArg_ParseTuple(args, "O", &seq)) return NULL;
    PyObject *fast = PySequence_Fast(seq, "channels must be a sequence");
    if (!fast) return NULL;
    Py_ssize_t nch = PySequence_Fast_GET_SIZE(fast);
    if (nch > 4) nch = 4;

    Py_buffer views[4];
    int has[4] = {0, 0, 0, 0};
    double gains[4] = {1.0, 1.0, 1.0, 1.0};
    double pans[4] = {0.0, 0.0, 0.0, 0.0};
    Py_ssize_t max_frames = 0;

    for (Py_ssize_t c = 0; c < nch; c++) {
        PyObject *item = PySequence_Fast_GET_ITEM(fast, c);
        if (item == Py_None) continue;
        PyObject *bobj = NULL;
        double g = 1.0, p = 0.0;
        if (!PyArg_ParseTuple(item, "Odd", &bobj, &g, &p)) {
            for (int k = 0; k < 4; k++) if (has[k]) PyBuffer_Release(&views[k]);
            Py_DECREF(fast);
            return NULL;
        }
        if (PyObject_GetBuffer(bobj, &views[c], PyBUF_SIMPLE) != 0) {
            for (int k = 0; k < 4; k++) if (has[k]) PyBuffer_Release(&views[k]);
            Py_DECREF(fast);
            return NULL;
        }
        has[c] = 1;
        gains[c] = g;
        pans[c] = p;
        Py_ssize_t f = views[c].len / 4;
        if (f > max_frames) max_frames = f;
    }
    Py_DECREF(fast);

    if (max_frames <= 0) {
        for (int k = 0; k < 4; k++) if (has[k]) PyBuffer_Release(&views[k]);
        return PyBytes_FromStringAndSize("", 0);
    }

    PyObject *out = PyBytes_FromStringAndSize(NULL, max_frames * 4);
    if (!out) {
        for (int k = 0; k < 4; k++) if (has[k]) PyBuffer_Release(&views[k]);
        return NULL;
    }
    uint8_t *dst = (uint8_t *)PyBytes_AS_STRING(out);
    for (Py_ssize_t i = 0; i < max_frames; i++) {
        double al = 0.0, ar = 0.0;
        for (int c = 0; c < 4; c++) {
            if (!has[c] || i >= views[c].len / 4) continue;
            const uint8_t *s = (const uint8_t *)views[c].buf + i * 4;
            int16_t sl = (int16_t)((uint16_t)s[0] | ((uint16_t)s[1] << 8));
            int16_t sr = (int16_t)((uint16_t)s[2] | ((uint16_t)s[3] << 8));
            double gl = gains[c] * 0.5 * (1.0 - pans[c] + 0.5);
            double gr = gains[c] * 0.5 * (1.0 + pans[c] + 0.5);
            al += (double)sl * gl;
            ar += (double)sr * gr;
        }
        int16_t lv = clamp_i16(al);
        int16_t rv = clamp_i16(ar);
        dst[i * 4 + 0] = (uint8_t)(lv & 0xFF);
        dst[i * 4 + 1] = (uint8_t)((lv >> 8) & 0xFF);
        dst[i * 4 + 2] = (uint8_t)(rv & 0xFF);
        dst[i * 4 + 3] = (uint8_t)((rv >> 8) & 0xFF);
    }
    for (int k = 0; k < 4; k++) if (has[k]) PyBuffer_Release(&views[k]);
    return out;
}

static inline void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFU);
    p[1] = (uint8_t)((v >> 16) & 0xFFU);
    p[2] = (uint8_t)((v >> 8) & 0xFFU);
    p[3] = (uint8_t)(v & 0xFFU);
}

static PyObject *py_canvas_gradient(PyObject *self, PyObject *args) {
    (void)self;
    PyObject *bobj = NULL;
    int w = 0, h = 0;
    unsigned int top_c = 0, bot_c = 0;
    if (!PyArg_ParseTuple(args, "OiiII", &bobj, &w, &h, &top_c, &bot_c)) return NULL;
    Py_buffer view;
    if (PyObject_GetBuffer(bobj, &view, PyBUF_WRITABLE) != 0) return NULL;
    if (w > 0 && h > 0 && (size_t)view.len >= (size_t)w * (size_t)h * 4U) {
        uint8_t *buf = (uint8_t *)view.buf;
        int tr = (int)((top_c >> 16) & 0xFFU), tg = (int)((top_c >> 8) & 0xFFU), tb = (int)(top_c & 0xFFU);
        int br = (int)((bot_c >> 16) & 0xFFU), bg = (int)((bot_c >> 8) & 0xFFU), bb = (int)(bot_c & 0xFFU);
        int den = (h > 1) ? (h - 1) : 1;
        for (int y = 0; y < h; y++) {
            uint32_t r = (uint32_t)(tr + ((br - tr) * y) / den);
            uint32_t g = (uint32_t)(tg + ((bg - tg) * y) / den);
            uint32_t b = (uint32_t)(tb + ((bb - tb) * y) / den);
            uint32_t px = 0xFF000000U | (r << 16) | (g << 8) | b;
            uint8_t *row = buf + (size_t)y * (size_t)w * 4U;
            for (int x = 0; x < w; x++) put_be32(row + x * 4, px);
        }
    }
    PyBuffer_Release(&view);
    Py_RETURN_NONE;
}

static PyObject *py_canvas_fill_rect(PyObject *self, PyObject *args) {
    (void)self;
    PyObject *bobj = NULL;
    int cw = 0, ch = 0, x = 0, y = 0, w = 0, h = 0;
    unsigned int color = 0;
    if (!PyArg_ParseTuple(args, "OiiiiiiI", &bobj, &cw, &ch, &x, &y, &w, &h, &color)) return NULL;
    Py_buffer view;
    if (PyObject_GetBuffer(bobj, &view, PyBUF_WRITABLE) != 0) return NULL;
    if (cw > 0 && ch > 0 && (size_t)view.len >= (size_t)cw * (size_t)ch * 4U) {
        int x0 = x < 0 ? 0 : x;
        int y0 = y < 0 ? 0 : y;
        int x1 = (x + w) > cw ? cw : (x + w);
        int y1 = (y + h) > ch ? ch : (y + h);
        uint8_t *buf = (uint8_t *)view.buf;
        for (int yy = y0; yy < y1; yy++) {
            uint8_t *row = buf + (size_t)yy * (size_t)cw * 4U;
            for (int xx = x0; xx < x1; xx++) put_be32(row + xx * 4, color);
        }
    }
    PyBuffer_Release(&view);
    Py_RETURN_NONE;
}

static PyObject *py_canvas_fill_circle(PyObject *self, PyObject *args) {
    (void)self;
    PyObject *bobj = NULL;
    int cw = 0, ch = 0, cx = 0, cy = 0, r = 0;
    unsigned int color = 0;
    if (!PyArg_ParseTuple(args, "OiiiiiI", &bobj, &cw, &ch, &cx, &cy, &r, &color)) return NULL;
    Py_buffer view;
    if (PyObject_GetBuffer(bobj, &view, PyBUF_WRITABLE) != 0) return NULL;
    if (cw > 0 && ch > 0 && r >= 0 && (size_t)view.len >= (size_t)cw * (size_t)ch * 4U) {
        uint8_t *buf = (uint8_t *)view.buf;
        int r2 = r * r;
        int span = r;
        for (int dy = 0; dy <= r; dy++) {
            while (span > 0 && (span * span + dy * dy) > r2) span--;
            int x0 = (cx - span) < 0 ? 0 : (cx - span);
            int x1 = (cx + span) >= cw ? (cw - 1) : (cx + span);
            int y_pos = cy + dy;
            if (y_pos >= 0 && y_pos < ch) {
                uint8_t *row = buf + (size_t)y_pos * (size_t)cw * 4U;
                for (int xx = x0; xx <= x1; xx++) put_be32(row + xx * 4, color);
            }
            if (dy != 0) {
                int y_neg = cy - dy;
                if (y_neg >= 0 && y_neg < ch) {
                    uint8_t *row = buf + (size_t)y_neg * (size_t)cw * 4U;
                    for (int xx = x0; xx <= x1; xx++) put_be32(row + xx * 4, color);
                }
            }
        }
    }
    PyBuffer_Release(&view);
    Py_RETURN_NONE;
}

static PyMethodDef k_amiga_native_methods[] = {
    {"bridge_version",      py_bridge_version,      METH_NOARGS,  "Return libamiga_bridge version uint32."},
    {"sysbase",             py_sysbase,             METH_NOARGS,  "Return Exec SysBase pointer."},
    {"open_library",        py_open_library,        METH_VARARGS, "Open an AmigaOS shared .library."},
    {"close_library",       py_close_library,       METH_VARARGS, "Close an AmigaOS shared .library."},
    {"lvo_call",            py_lvo_call,            METH_VARARGS, "Invoke a raw MC68060 library LVO."},
    {"cpu_query",           py_cpu_query,           METH_NOARGS,  "Query MC68060 CPU/FPU/MMU state."},
    {"mem_query",           py_mem_query,           METH_NOARGS,  "Query Exec/HighMem/RAD memory info."},
    {"list_tasks",          py_list_tasks,          METH_VARARGS, "List Exec tasks and POSIX processes."},
    {"clip_write",          py_clip_write,          METH_VARARGS, "Write text to system clipboard."},
    {"clip_read",           py_clip_read,           METH_VARARGS, "Read text from system clipboard."},
    {"clip_clear",          py_clip_clear,          METH_VARARGS, "Clear system clipboard unit."},
    {"clip_hist_count",     py_clip_hist_count,     METH_NOARGS,  "Get clipboard history entry count."},
    {"dt_probe",            py_dt_probe,            METH_VARARGS, "Probe a file via DataTypes v47.4."},
    {"dt_decode_text",      py_dt_decode_text,      METH_VARARGS, "Decode a document DataType to UTF-8 text."},
    {"dt_decode_argb",      py_dt_decode_argb,      METH_VARARGS, "Decode an image DataType to ARGB32 bytes."},
    {"file_dialog",         py_file_dialog,         METH_VARARGS, "Show unified ASL file/folder requester."},
    {"wb_open_file",        py_wb_open_file,        METH_VARARGS, "Open a file via Workbench."},
    {"wb_open_drawer",      py_wb_open_drawer,      METH_VARARGS, "Open a drawer via Workbench."},
    {"wb_print_file",       py_wb_print_file,       METH_VARARGS, "Print a file (PDF default)."},
    {"downloads_get_dir",   py_downloads_get_dir,   METH_VARARGS, "Get Workbench downloads directory."},
    {"net_info",            py_net_info,            METH_NOARGS,  "Query TCP/IP interface info."},
    {"dns_resolve",         py_dns_resolve,         METH_VARARGS, "Resolve hostname to IPv4 big-endian uint32."},
    {"usb_enum",            py_usb_enum,            METH_VARARGS, "Enumerate attached USB devices."},
    {"printer_status",      py_printer_status,      METH_NOARGS,  "Query printer status."},
    {"scanner_status",      py_scanner_status,      METH_NOARGS,  "Query scanner status."},
    {"mount_container",     py_mount_container,     METH_VARARGS, "Mount an image container."},
    {"unmount_container",   py_unmount_container,   METH_VARARGS, "Unmount a container."},
    {"rexx_send",           py_rexx_send,           METH_VARARGS, "Send command to ARexx port."},
    {"rexx_exec",           py_rexx_exec,           METH_VARARGS, "Execute inline or file ARexx script."},
    {"rexx_port_open",      py_rexx_port_open,      METH_VARARGS, "Open a native ARexx port."},
    {"rexx_port_close",     py_rexx_port_close,     METH_VARARGS, "Close an ARexx port."},
    {"rexx_port_poll",      py_rexx_port_poll,      METH_VARARGS, "Poll an ARexx port for commands."},
    {"rexx_port_reply",     py_rexx_port_reply,     METH_VARARGS, "Reply to an ARexx command message."},
    {"wb_win_open",         py_wb_win_open,         METH_VARARGS, "Open a Workbench window."},
    {"wb_win_open_at",      py_wb_win_open_at,      METH_VARARGS, "Open a Workbench window at (x, y)."},
    {"wb_win_blit",         py_wb_win_blit,         METH_VARARGS, "Blit ARGB32 pixels to a window."},
    {"wb_win_poll_event",   py_wb_win_poll_event,   METH_VARARGS, "Poll event from a window."},
    {"wb_win_set_title",    py_wb_win_set_title,    METH_VARARGS, "Set window title."},
    {"wb_win_set_size",     py_wb_win_set_size,     METH_VARARGS, "Set window size."},
    {"wb_win_close",        py_wb_win_close,        METH_VARARGS, "Close a Workbench window."},
    {"wb_print_window",     py_wb_print_window,     METH_VARARGS, "Print window contents."},
    {"gfx_scr_open",        py_gfx_scr_open,        METH_VARARGS, "Open a Z-ordered custom screen."},
    {"gfx_scr_close",       py_gfx_scr_close,       METH_VARARGS, "Close a custom screen."},
    {"gfx_scr_depth",       py_gfx_scr_depth,       METH_VARARGS, "Change screen Z-depth."},
    {"gfx_scr_move",        py_gfx_scr_move,        METH_VARARGS, "Move a custom screen."},
    {"gfx_scr_blit",        py_gfx_scr_blit,        METH_VARARGS, "Blit pixels to a custom screen."},
    {"gfx_scr_set_palette", py_gfx_scr_set_palette, METH_VARARGS, "Set screen ARGB palette entries."},
    {"gfx_scr_query_stack", py_gfx_scr_query_stack, METH_VARARGS, "Query Z-ordered screen stack."},
    {"gfx_scr_poll_event",  py_gfx_scr_poll_event,  METH_VARARGS, "Poll event from a custom screen."},
    {"gfx_scr_is_front",    py_gfx_scr_is_front,    METH_VARARGS, "Check if custom screen is in front."},
    {"gfx_spr_alloc",       py_gfx_spr_alloc,       METH_VARARGS, "Allocate a hardware/soft sprite."},
    {"gfx_spr_free",        py_gfx_spr_free,        METH_VARARGS, "Free a sprite slot."},
    {"gfx_spr_set_pixels",  py_gfx_spr_set_pixels,  METH_VARARGS, "Upload sprite pixel data."},
    {"gfx_spr_move",        py_gfx_spr_move,        METH_VARARGS, "Move and prioritize a sprite."},
    {"gfx_spr_show",        py_gfx_spr_show,        METH_VARARGS, "Show or hide a sprite."},
    {"gfx_spr_collisions",  py_gfx_spr_collisions,  METH_VARARGS, "Read/clear sprite collision mask."},
    {"gfx_bob_create",      py_gfx_bob_create,      METH_VARARGS, "Create a Blitter Object (BOB)."},
    {"gfx_bob_destroy",     py_gfx_bob_destroy,     METH_VARARGS, "Destroy a BOB."},
    {"gfx_bob_set_pixels",  py_gfx_bob_set_pixels,  METH_VARARGS, "Upload BOB ARGB32 pixels."},
    {"gfx_bob_update",      py_gfx_bob_update,      METH_VARARGS, "Update BOB position/z/visibility."},
    {"gfx_bob_draw_all",    py_gfx_bob_draw_all,    METH_VARARGS, "Draw all BOBs for a screen."},
    {"gfx_bob_collisions",  py_gfx_bob_collisions,  METH_NOARGS,  "Read BOB collision mask."},
    {"gpu_info",            py_gpu_info,            METH_NOARGS,  "Query RTG/GPU adapter info."},
    {"mesa_read_reg",       py_mesa_read_reg,       METH_VARARGS, "Read Mesa3D/GL/Vulkan bridge register."},
    {"mesa_write_reg",      py_mesa_write_reg,      METH_VARARGS, "Write Mesa3D/GL/Vulkan bridge register."},
    {"audio_play",          py_audio_play,          METH_VARARGS, "Play interleaved stereo S16LE PCM via AHI."},
    {"audio_capture",       py_audio_capture,       METH_VARARGS, "Capture stereo S16LE PCM via AHI."},
    {"midi_note",           py_midi_note,           METH_VARARGS, "Send MIDI Note-On via USB-MIDI."},
    {"midi_online",         py_midi_online,         METH_NOARGS,  "Return True if USB-MIDI is online."},
    {"synth_wave",          py_synth_wave,          METH_VARARGS, "Fast native stereo S16LE waveform synthesizer."},
    {"synth_boing",         py_synth_boing,         METH_VARARGS, "Fast native damped Amiga Boing Ball synth."},
    {"paula_mix",           py_paula_mix,           METH_VARARGS, "Fast native 4-channel Paula stereo mixer."},
    {"canvas_gradient",     py_canvas_gradient,     METH_VARARGS, "Fast native ARGB32 vertical gradient fill."},
    {"canvas_fill_rect",    py_canvas_fill_rect,    METH_VARARGS, "Fast native ARGB32 rectangle fill."},
    {"canvas_fill_circle",  py_canvas_fill_circle,  METH_VARARGS, "Fast native ARGB32 midpoint filled circle."},
    {NULL, NULL, 0, NULL}
};

static struct PyModuleDef k_amiga_native_mod = {
    PyModuleDef_HEAD_INIT,
    "_amiga_native",
    "Native MC68060 CPython 3.12 bridge to AmI x64 SYS_AMIGA_LVO (#499).",
    -1,
    k_amiga_native_methods,
    NULL, NULL, NULL, NULL
};

PyMODINIT_FUNC PyInit__amiga_native(void) {
    return PyModule_Create(&k_amiga_native_mod);
}
