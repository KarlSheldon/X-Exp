#!/usr/bin/env python3
"""
Builds SYS:Tests/port_redir_test (genuine Amiga Hunk executable) verifying:
  1. usbparallel.device Unit 0 (engine) & Unit 1 (raw) + parallel.device + PAR:/USBPAR:
  2. usbserial.device Unit 0 (USB serial loopback + baud=0 reject + SDCMD_BREAK + GETINFO)
  3. usbserial.device Unit 1 (serial-to-USB printer redirect) + SER:USBPRN/USBSER:PRN
  4. netserial.device Unit 0 + usbserial.device Unit 2 (TCP echo via bsdsocket.library)
  5. SER:TCP/<host>/<port> & NETSER:<host>/<port> DOS handlers
Usage: Tests/port_redir_test [host:port]
"""
import os, subprocess, sys, tempfile

C_SRC = r'''
#include "amiga_dev_common.h"

typedef struct {
    struct IOStdReq io;
    UBYTE ext[40]; /* total 88 bytes >= IOExtSer (82) and IOExtPar (62) */
} full_io_t;

static struct Library *g_sys = NULL;
static struct Library *g_dos = NULL;

static void puts_dos(const char *s) {
    if (!g_dos || !s) return;
    dev_regs_t r; memset(&r, 0, sizeof(r));
    BPTR out = (BPTR)__amiga_lvo_call(g_dos, -60 /* Output */, &r);
    if (!out) return;
    memset(&r, 0, sizeof(r));
    r.d[1] = out;
    r.d[2] = (ULONG)(uintptr_t)s;
    r.d[3] = (ULONG)dev_strlen(s);
    (void)__amiga_lvo_call(g_dos, -48 /* Write */, &r);
}

static void put_u32(ULONG v) {
    char buf[16];
    buf[0] = '\0';
    (void)dev_append_u32(buf, buf + sizeof(buf), v);
    puts_dos(buf);
}

static int g_pass = 0, g_fail = 0;
static void check(int ok, const char *label) {
    if (ok) {
        g_pass++;
        puts_dos("[PORT-REDIR] PASS: ");
    } else {
        g_fail++;
        puts_dos("[PORT-REDIR] FAIL: ");
    }
    puts_dos(label);
    puts_dos("\n");
}

static LONG open_dev(const char *name, ULONG unit, full_io_t *io) {
    memset(io, 0, sizeof(*io));
    io->io.io_Message.mn_Length = sizeof(*io);
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    r.d[0] = unit;
    r.a[1] = (ULONG)(uintptr_t)io;
    return (LONG)__amiga_lvo_call(g_sys, -444 /* OpenDevice */, &r);
}
static void close_dev(full_io_t *io) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)io;
    (void)__amiga_lvo_call(g_sys, -450 /* CloseDevice */, &r);
}
static LONG do_io(full_io_t *io) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)io;
    return (LONG)__amiga_lvo_call(g_sys, -456 /* DoIO */, &r);
}

static BPTR dos_open_rw(const char *name, LONG mode) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)name;
    r.d[2] = (ULONG)mode;
    return (BPTR)__amiga_lvo_call(g_dos, -30, &r);
}
static LONG dos_write_fh(BPTR fh, const void *buf, LONG len) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = fh; r.d[2] = (ULONG)(uintptr_t)buf; r.d[3] = (ULONG)len;
    return (LONG)__amiga_lvo_call(g_dos, -48, &r);
}
static LONG dos_read_fh(BPTR fh, void *buf, LONG len) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = fh; r.d[2] = (ULONG)(uintptr_t)buf; r.d[3] = (ULONG)len;
    return (LONG)__amiga_lvo_call(g_dos, -42, &r);
}
static void dos_close_fh(BPTR fh) {
    dev_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = fh;
    (void)__amiga_lvo_call(g_dos, -36, &r);
}

static int streq_n(const char *a, const char *b, ULONG n) {
    for (ULONG i = 0; i < n; i++) if (a[i] != b[i]) return 0;
    return 1;
}

LONG test_main(const char *arg_ptr, ULONG arg_len) {
    g_sys = *(struct Library *volatile *)(uintptr_t)4UL;
    g_dos = dev_exec_OpenLibrary(g_sys, "dos.library", 0);
    if (!g_dos) return 20;

    char target[96];
    memset(target, 0, sizeof(target));
    if (arg_ptr && arg_len > 0) {
        ULONG n = (arg_len < sizeof(target) - 1U) ? arg_len : (sizeof(target) - 1U);
        memcpy(target, arg_ptr, n);
        while (n > 0 && (target[n - 1] == '\r' || target[n - 1] == '\n' || target[n - 1] == ' ')) {
            target[--n] = '\0';
        }
    }
    if (!target[0]) {
        (void)dev_read_env_str(g_sys, "ENV:Sys/port_redir_target", target, sizeof(target));
    }

    puts_dos("[PORT-REDIR] Starting Printer & Serial Redirection test suite\n");

    full_io_t io;
    char buf[256];

    /* 1. usbparallel.device Unit 0 (Engine) */
    ULONG prn_b0 = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES);
    ULONG prn_j0 = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_JOBS);
    if (open_dev("usbparallel.device", 0, &io) == 0) {
        struct NSDeviceQueryResult q;
        memset(&q, 0, sizeof(q));
        io.io.io_Command = NSCMD_DEVICEQUERY;
        io.io.io_Data = &q;
        io.io.io_Length = sizeof(q);
        LONG qrc = do_io(&io);
        check(qrc == 0 && q.DeviceType == NSDEVTYPE_PARALLEL, "usbparallel.device NSD NSDEVTYPE_PARALLEL");

        io.io.io_Command = PDCMD_QUERY;
        LONG pq = do_io(&io);
        check(pq == 0 && ((UBYTE *)&io)[52] == 0U, "usbparallel.device PDCMD_QUERY online");

        io.io.io_Command = REDIRCMD_GETINFO;
        io.io.io_Data = buf;
        io.io.io_Length = sizeof(buf) - 1U;
        LONG girc = do_io(&io);
        buf[io.io.io_Actual] = '\0';
        check(girc == 0 && dev_strnicmp(buf, "usbparallel|mode=engine|", 24) == 0, "usbparallel.device GETINFO");

        const char *msg = "PAR-TO-USB-ENGINE\n";
        ULONG mlen = (ULONG)dev_strlen(msg);
        io.io.io_Command = CMD_WRITE;
        io.io.io_Data = (APTR)msg;
        io.io.io_Length = mlen;
        LONG wrc = do_io(&io);
        io.io.io_Command = CMD_FLUSH;
        LONG frc = do_io(&io);
        ULONG prn_b1 = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES);
        ULONG prn_j1 = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_JOBS);
        /* CRLF expansion adds 1 byte */
        check(wrc == 0 && frc == 0 && prn_b1 >= prn_b0 + mlen + 1U && prn_j1 > prn_j0,
              "usbparallel.device Unit 0 write+CRLF+flush -> PV_PRN");

        /* Read back from virtual USB print engine spool */
        io.io.io_Command = CMD_READ;
        io.io.io_Data = buf;
        io.io.io_Length = 64U;
        LONG rrc = do_io(&io);
        check(rrc == 0 && io.io.io_Actual >= 17U, "usbparallel.device CMD_READ backchannel");
        close_dev(&io);
    } else {
        check(0, "usbparallel.device OpenDevice(0)");
    }

    /* 2. usbparallel.device Unit 1 (Raw) + PAR: / USBPAR:RAW */
    prn_b0 = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES);
    prn_j0 = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_JOBS);
    BPTR pfh = dos_open_rw("PAR:", 1006L);
    if (pfh) {
        const char *pm = "DOS-PAR-JOB\x0C";
        LONG wr = dos_write_fh(pfh, pm, (LONG)dev_strlen(pm));
        dos_close_fh(pfh);
        check(wr == 12 && dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES) >= prn_b0 + 12U &&
              dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_JOBS) > prn_j0,
              "PAR: DOS handler -> usbparallel.device -> PV_PRN");
    } else check(0, "PAR: DOS Open");

    prn_b0 = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES);
    BPTR upfh = dos_open_rw("USBPAR:RAW", 1006L);
    if (upfh) {
        const char *um = "\x1B@RAWUSB";
        LONG wr = dos_write_fh(upfh, um, 8);
        dos_close_fh(upfh);
        check(wr == 8 && dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES) == prn_b0 + 8U,
              "USBPAR:RAW DOS handler -> raw USB bulk");
    } else check(0, "USBPAR:RAW DOS Open");

    /* 3. parallel.device direct */
    prn_b0 = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES);
    if (open_dev("parallel.device", 0, &io) == 0) {
        const char *pdm = "PARDEV-USB";
        io.io.io_Command = CMD_WRITE;
        io.io.io_Data = (APTR)pdm;
        io.io.io_Length = 10U;
        LONG wrc = do_io(&io);
        check(wrc == 0 && dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES) >= prn_b0 + 10U,
              "parallel.device CMD_WRITE -> PV_PRN");
        close_dev(&io);
    } else check(0, "parallel.device OpenDevice(0)");

    /* 4. usbserial.device Unit 0 (Host USB Serial + Loopback) */
    if (open_dev("usbserial.device", 0, &io) == 0) {
        struct NSDeviceQueryResult q;
        memset(&q, 0, sizeof(q));
        io.io.io_Command = NSCMD_DEVICEQUERY;
        io.io.io_Data = &q;
        io.io.io_Length = sizeof(q);
        check(do_io(&io) == 0 && q.DeviceType == NSDEVTYPE_SERIAL,
              "usbserial.device NSD NSDEVTYPE_SERIAL");

        /* Reject baud == 0 */
        UBYTE *raw = (UBYTE *)&io;
        dev_wr32be(raw + 60, 0U);
        io.io.io_Command = SDCMD_SETPARAMS;
        check(do_io(&io) != 0, "usbserial.device rejects baud=0");

        /* Set 115200 8N1 */
        dev_wr32be(raw + 60, 115200U);
        raw[76] = 8U; raw[77] = 8U; raw[78] = 1U; raw[79] = 0U;
        io.io.io_Command = SDCMD_SETPARAMS;
        check(do_io(&io) == 0, "usbserial.device SETPARAMS 115200 8N1");

        /* Enable loopback */
        io.io.io_Command = REDIRCMD_SETLOOP;
        io.io.io_Offset = 1U;
        check(do_io(&io) == 0, "usbserial.device SETLOOP=1");

        /* Write + Query + Read */
        const char *sm = "HELLO-USB-SERIAL";
        io.io.io_Command = CMD_WRITE;
        io.io.io_Data = (APTR)sm;
        io.io.io_Length = 16U;
        LONG wrc = do_io(&io);
        io.io.io_Command = SDCMD_QUERY;
        LONG qrc = do_io(&io);
        ULONG avail = io.io.io_Actual;
        memset(buf, 0, 32);
        io.io.io_Command = CMD_READ;
        io.io.io_Data = buf;
        io.io.io_Length = 16U;
        LONG rrc = do_io(&io);
        check(wrc == 0 && qrc == 0 && avail >= 16U && rrc == 0 &&
              io.io.io_Actual == 16U && streq_n(buf, sm, 16U),
              "usbserial.device Unit 0 loopback round-trip");

        io.io.io_Command = SDCMD_BREAK;
        check(do_io(&io) == 0, "usbserial.device SDCMD_BREAK");

        io.io.io_Command = REDIRCMD_GETINFO;
        io.io.io_Data = buf;
        io.io.io_Length = sizeof(buf) - 1U;
        LONG gi = do_io(&io);
        buf[io.io.io_Actual] = '\0';
        check(gi == 0 && dev_strnicmp(buf, "usbserial|mode=usb|", 19) == 0,
              "usbserial.device GETINFO");
        close_dev(&io);
    } else check(0, "usbserial.device OpenDevice(0)");

    /* 5. usbserial.device Unit 1 (Serial -> USB Printer) */
    prn_b0 = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES);
    prn_j0 = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_JOBS);
    if (open_dev("usbserial.device", 1, &io) == 0) {
        const char *sp = "SER-TO-USB-PRN\x0C";
        io.io.io_Command = CMD_WRITE;
        io.io.io_Data = (APTR)sp;
        io.io.io_Length = 15U;
        LONG wrc = do_io(&io);
        check(wrc == 0 && dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES) >= prn_b0 + 15U &&
              dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_JOBS) > prn_j0,
              "usbserial.device Unit 1 -> USB print engine");
        close_dev(&io);
    } else check(0, "usbserial.device OpenDevice(1)");

    /* 6. DOS handlers: USBSER:, SER:USB, SER:USBPRN, USBSER:PRN */
    BPTR sfh = dos_open_rw("USBSER:", 1004L);
    if (sfh) {
        const char *dm = "USBSER-DOS-ECHO";
        LONG wr = dos_write_fh(sfh, dm, 15);
        memset(buf, 0, 32);
        LONG rd = dos_read_fh(sfh, buf, 15);
        dos_close_fh(sfh);
        check(wr == 15 && rd == 15 && streq_n(buf, dm, 15U),
              "USBSER: DOS handler loopback round-trip");
    } else check(0, "USBSER: DOS Open");

    sfh = dos_open_rw("SER:USB", 1004L);
    if (sfh) {
        const char *dm = "SERUSB-OK";
        LONG wr = dos_write_fh(sfh, dm, 9);
        memset(buf, 0, 16);
        LONG rd = dos_read_fh(sfh, buf, 9);
        dos_close_fh(sfh);
        check(wr == 9 && rd == 9 && streq_n(buf, dm, 9U),
              "SER:USB DOS handler loopback round-trip");
    } else check(0, "SER:USB DOS Open");

    prn_b0 = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES);
    sfh = dos_open_rw("SER:USBPRN", 1006L);
    if (sfh) {
        const char *dm = "SER-PRN-JOB\x0C";
        LONG wr = dos_write_fh(sfh, dm, 12);
        dos_close_fh(sfh);
        check(wr == 12 && dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES) >= prn_b0 + 12U,
              "SER:USBPRN DOS handler -> USB print engine");
    } else check(0, "SER:USBPRN DOS Open");

    prn_b0 = dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES);
    sfh = dos_open_rw("USBSER:PRN", 1006L);
    if (sfh) {
        const char *dm = "USBSER-PRN!\x0C";
        LONG wr = dos_write_fh(sfh, dm, 12);
        dos_close_fh(sfh);
        check(wr == 12 && dev_mmio_r32(DEV_PV_PRN_BASE + DEV_PV_PRN_TOTAL_BYTES) >= prn_b0 + 12U,
              "USBSER:PRN DOS handler -> USB print engine");
    } else check(0, "USBSER:PRN DOS Open");

    /* 7. Network TCP redirect (when target host:port supplied) */
    if (target[0]) {
        char host[64];
        ULONG port = 0U;
        if (dev_parse_host_port(target, host, sizeof(host), &port) == 0) {
            /* 7a. netserial.device */
            if (open_dev("netserial.device", 0, &io) == 0) {
                io.io.io_Command = REDIRCMD_SETTARGET;
                io.io.io_Data = target;
                io.io.io_Length = (ULONG)dev_strlen(target);
                LONG st = do_io(&io);
                const char *nm = "NETSER-DEV-ECHO\n";
                io.io.io_Command = CMD_WRITE;
                io.io.io_Data = (APTR)nm;
                io.io.io_Length = 16U;
                LONG wrc = (st == 0) ? do_io(&io) : -1;
                memset(buf, 0, 32);
                io.io.io_Command = CMD_READ;
                io.io.io_Data = buf;
                io.io.io_Length = 16U;
                LONG rrc = (wrc == 0) ? do_io(&io) : -1;
                check(st == 0 && wrc == 0 && rrc == 0 && io.io.io_Actual == 16U && streq_n(buf, nm, 16U),
                      "netserial.device TCP echo round-trip");
                close_dev(&io);
            } else check(0, "netserial.device OpenDevice(0)");

            /* 7b. usbserial.device Unit 2 (TCP mode) */
            if (open_dev("usbserial.device", 2, &io) == 0) {
                io.io.io_Command = REDIRCMD_SETTARGET;
                io.io.io_Data = target;
                io.io.io_Length = (ULONG)dev_strlen(target);
                LONG st = do_io(&io);
                const char *nm = "USBSER-U2-TCP!\n";
                io.io.io_Command = CMD_WRITE;
                io.io.io_Data = (APTR)nm;
                io.io.io_Length = 15U;
                LONG wrc = (st == 0) ? do_io(&io) : -1;
                memset(buf, 0, 32);
                io.io.io_Command = CMD_READ;
                io.io.io_Data = buf;
                io.io.io_Length = 15U;
                LONG rrc = (wrc == 0) ? do_io(&io) : -1;
                check(st == 0 && wrc == 0 && rrc == 0 && io.io.io_Actual == 15U && streq_n(buf, nm, 15U),
                      "usbserial.device Unit 2 TCP echo round-trip");
                close_dev(&io);
            } else check(0, "usbserial.device OpenDevice(2)");

            /* 7c. SER:TCP/<host>/<port> DOS handler */
            char path[128];
            char *p = path, *e = path + sizeof(path);
            p = dev_append_str(p, e, "SER:TCP/");
            p = dev_append_str(p, e, host);
            p = dev_append_str(p, e, "/");
            (void)dev_append_u32(p, e, port);
            sfh = dos_open_rw(path, 1004L);
            if (sfh) {
                const char *nm = "SER-TCP-DOS\n";
                LONG wr = dos_write_fh(sfh, nm, 12);
                memset(buf, 0, 32);
                LONG rd = dos_read_fh(sfh, buf, 12);
                dos_close_fh(sfh);
                check(wr == 12 && rd == 12 && streq_n(buf, nm, 12U),
                      "SER:TCP/host/port DOS handler echo");
            } else check(0, "SER:TCP DOS Open");

            /* 7d. NETSER:<host>/<port> DOS handler */
            p = path;
            p = dev_append_str(p, e, "NETSER:");
            p = dev_append_str(p, e, host);
            p = dev_append_str(p, e, "/");
            (void)dev_append_u32(p, e, port);
            sfh = dos_open_rw(path, 1004L);
            if (sfh) {
                const char *nm = "NETSER-DOS!\n";
                LONG wr = dos_write_fh(sfh, nm, 12);
                memset(buf, 0, 32);
                LONG rd = dos_read_fh(sfh, buf, 12);
                dos_close_fh(sfh);
                check(wr == 12 && rd == 12 && streq_n(buf, nm, 12U),
                      "NETSER:host/port DOS handler echo");
            } else check(0, "NETSER: DOS Open");
        }
    }

    puts_dos("[PORT-REDIR] SUMMARY pass=");
    put_u32((ULONG)g_pass);
    puts_dos(" fail=");
    put_u32((ULONG)g_fail);
    puts_dos("\n");
    dev_exec_CloseLibrary(g_sys, g_dos);
    return g_fail ? 10 : 0;
}

__asm__(
    ".section .text._start, \"ax\", @progbits\n"
    ".global _start\n"
    "_start:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  %d0, -(%sp)\n"
    "    move.l  %a0, -(%sp)\n"
    "    jsr     test_main\n"
    "    addq.l  #8, %sp\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
    ".section .text, \"ax\", @progbits\n"
    ".global __amiga_lvo_call\n"
    "__amiga_lvo_call:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    move.l  48(%sp), %a6\n"
    "    move.l  %a6, %a0\n"
    "    add.l   52(%sp), %a0\n"
    "    move.l  56(%sp), %a1\n"
    "    pea     .Lret_prt(%pc)\n"
    "    move.l  %a0, -(%sp)\n"
    "    movem.l (%a1), %d0-%d7/%a0-%a5\n"
    "    rts\n"
    ".Lret_prt:\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
);
'''

def main():
    out_path, elf2hunk, src_root = sys.argv[1], sys.argv[2], sys.argv[3]
    with tempfile.TemporaryDirectory() as td:
        c_path = os.path.join(td, "port_redir_test.c")
        e_path = os.path.join(td, "port_redir_test.elf")
        with open(c_path, "w") as f:
            f.write(C_SRC)
        ld_path = os.path.join(src_root, "ndk", "libamiga", "amiga_hunk.ld")
        inc_path = os.path.join(src_root, "devs")
        subprocess.check_call([
            "m68k-linux-gnu-gcc", "-m68060", "-Os", "-ffreestanding",
            "-fno-pic", "-fno-pie", "-fno-common", "-fno-stack-protector",
            "-fno-jump-tables", "-nostdlib", "-Wl,-q", "-T", ld_path,
            f"-I{inc_path}", c_path, "-lgcc", "-o", e_path
        ])
        subprocess.check_call([elf2hunk, e_path, out_path])

if __name__ == "__main__":
    main()
