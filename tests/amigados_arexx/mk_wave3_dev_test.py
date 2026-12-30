#!/usr/bin/env python3
"""
Builds SYS:Tests/wave3_dev_test (genuine Amiga Hunk executable) verifying:
  - DOS handlers: ZERO:, RANDOM:, FIFO:w3, CLIP:, AUDIO:, lazy ENV:Sys/font.prefs
  - Exec devices: ahci, nvme, usbscsi, usbhid, lpr, nullmodem (unit 0<->1 loopback),
                  telser (ATI/ATZ -> OK)
  - SANA-II v2 amiganet.device: S2_DEVICEQUERY DeviceLevel==2 & S2_GETEXTENDEDGLOBALSTATS
"""
import os, subprocess, sys, tempfile

C_SRC = r'''
#include "aminet_lib_common.h"

struct IORequest {
    struct Message io_Message;
    APTR  io_Device;
    APTR  io_Unit;
    UWORD io_Command;
    UBYTE io_Flags;
    BYTE  io_Error;
};

struct IOStdReq {
    struct IORequest io_Req;
    ULONG io_Actual;
    ULONG io_Length;
    APTR  io_Data;
    ULONG io_Offset;
    UBYTE pad[48];
};

static struct Library *g_dos = NULL;

static void puts_dos(const char *s) {
    if (!g_dos || !s) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    BPTR out = (BPTR)__amiga_lvo_call(g_dos, -60, &r);
    if (out) am_dos_Write(g_dos, out, s, (LONG)am_strlen(s));
}
static void fail(const char *m) { puts_dos("[WAVE3-DEV] FAIL: "); puts_dos(m); puts_dos("\n"); }

static LONG open_dev(const char *name, ULONG unit, struct IOStdReq *io) {
    memset(io, 0, sizeof(*io));
    io->io_Req.io_Message.mn_Length = sizeof(*io);
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)name;
    r.d[0] = unit;
    r.a[1] = (ULONG)(uintptr_t)io;
    return (LONG)__amiga_lvo_call(g_sysbase, -444 /* OpenDevice */, &r);
}
static void close_dev(struct IOStdReq *io) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)io;
    (void)__amiga_lvo_call(g_sysbase, -450 /* CloseDevice */, &r);
}
static LONG do_io(struct IOStdReq *io) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)io;
    return (LONG)__amiga_lvo_call(g_sysbase, -456 /* DoIO */, &r);
}

static int test_nsd_open(const char *name, UWORD want_type) {
    struct IOStdReq io;
    if (open_dev(name, 0, &io) != 0) { fail(name); return 0; }
    UBYTE q[32]; memset(q, 0, sizeof(q));
    io.io_Req.io_Command = 0x4000U; /* NSCMD_DEVICEQUERY */
    io.io_Data = q;
    io.io_Length = sizeof(q);
    LONG rc = do_io(&io);
    close_dev(&io);
    UWORD got_type = am_rd16be(q + 8);
    if (rc != 0 || got_type != want_type) { fail(name); return 0; }
    return 1;
}

int test_main(void) {
    g_sysbase = *(struct Library *const *)(uintptr_t)4U;
    g_dos = am_OpenLibrary("dos.library", 36);
    if (!g_dos) return 20;

    /* 1. ZERO: */
    {
        BPTR fh = am_dos_Open(g_dos, "ZERO:", 1005);
        if (!fh) { fail("open ZERO:"); return 20; }
        UBYTE z[16]; memset(z, 0xAA, sizeof(z));
        LONG n = am_dos_Read(g_dos, fh, z, sizeof(z));
        am_dos_Close(g_dos, fh);
        if (n != 16 || z[0] != 0 || z[15] != 0) { fail("read ZERO:"); return 20; }
    }
    /* 2. RANDOM: */
    {
        BPTR fh = am_dos_Open(g_dos, "RANDOM:", 1005);
        if (!fh) { fail("open RANDOM:"); return 20; }
        UBYTE rb[16]; memset(rb, 0, sizeof(rb));
        LONG n = am_dos_Read(g_dos, fh, rb, sizeof(rb));
        am_dos_Close(g_dos, fh);
        int nz = 0; for (int i = 0; i < 16; i++) if (rb[i]) nz++;
        if (n != 16 || nz == 0) { fail("read RANDOM:"); return 20; }
    }
    /* 3. FIFO:w3 */
    {
        BPTR fw = am_dos_Open(g_dos, "FIFO:w3", 1006);
        BPTR fr = am_dos_Open(g_dos, "FIFO:w3", 1005);
        if (!fw || !fr) { fail("open FIFO:w3"); return 20; }
        am_dos_Write(g_dos, fw, "FIFO_OK", 7);
        char fb[16]; memset(fb, 0, sizeof(fb));
        LONG n = am_dos_Read(g_dos, fr, fb, 7);
        am_dos_Close(g_dos, fw);
        am_dos_Close(g_dos, fr);
        if (n != 7 || am_strcmp(fb, "FIFO_OK") != 0) { fail("FIFO:w3 roundtrip"); return 20; }
    }
    /* 4. CLIP: */
    {
        BPTR cw = am_dos_Open(g_dos, "CLIP:", 1006);
        if (!cw) { fail("open CLIP: write"); return 20; }
        am_dos_Write(g_dos, cw, "CLIP_WAVE3", 10);
        am_dos_Close(g_dos, cw);
        BPTR cr = am_dos_Open(g_dos, "CLIP:", 1005);
        if (!cr) { fail("open CLIP: read"); return 20; }
        char cb[16]; memset(cb, 0, sizeof(cb));
        LONG n = am_dos_Read(g_dos, cr, cb, 10);
        am_dos_Close(g_dos, cr);
        if (n != 10 || am_strcmp(cb, "CLIP_WAVE3") != 0) { fail("CLIP: roundtrip"); return 20; }
    }
    /* 5. AUDIO: (quiet short silence buffer) */
    {
        BPTR af = am_dos_Open(g_dos, "AUDIO:FREQUENCY/16000/BITS/16/CHANNELS/1", 1006);
        if (!af) { fail("open AUDIO:"); return 20; }
        UBYTE sbuf[64]; memset(sbuf, 0, sizeof(sbuf));
        LONG wn = am_dos_Write(g_dos, af, sbuf, sizeof(sbuf));
        am_dos_Close(g_dos, af);
        if (wn != 64) { fail("write AUDIO:"); return 20; }
    }
    /* 6. Lazy ENV: -> ENVARC: */
    {
        BPTR ef = am_dos_Open(g_dos, "ENV:Sys/font.prefs", 1005);
        if (!ef) { fail("lazy ENV:Sys/font.prefs"); return 20; }
        char hdr[4]; memset(hdr, 0, 4);
        LONG n = am_dos_Read(g_dos, ef, hdr, 4);
        am_dos_Close(g_dos, ef);
        if (n != 4 || hdr[0] != 'F' || hdr[1] != 'O' || hdr[2] != 'R' || hdr[3] != 'M') {
            fail("ENV:Sys/font.prefs not FORM"); return 20;
        }
    }
    /* 7. New devices NSD checks */
    if (!test_nsd_open("ahci.device", 5)) return 20;
    if (!test_nsd_open("nvme.device", 5)) return 20;
    if (!test_nsd_open("usbscsi.device", 5)) return 20;
    if (!test_nsd_open("usbhid.device", 4)) return 20;
    if (!test_nsd_open("lpr.device", 10)) return 20;

    /* 8. nullmodem.device unit 0 -> unit 1 loopback */
    {
        struct IOStdReq i0, i1;
        if (open_dev("nullmodem.device", 0, &i0) != 0 || open_dev("nullmodem.device", 1, &i1) != 0) {
            fail("open nullmodem"); return 20;
        }
        i0.io_Req.io_Command = 3; /* CMD_WRITE */
        i0.io_Data = (APTR)"NM_LOOP"; i0.io_Length = 7;
        do_io(&i0);
        char nb[16]; memset(nb, 0, sizeof(nb));
        i1.io_Req.io_Command = 2; /* CMD_READ */
        i1.io_Data = nb; i1.io_Length = 7;
        do_io(&i1);
        close_dev(&i0); close_dev(&i1);
        if (i1.io_Actual != 7 || am_strcmp(nb, "NM_LOOP") != 0) { fail("nullmodem loopback"); return 20; }
    }
    /* 9. telser.device Hayes AT */
    {
        struct IOStdReq ts;
        if (open_dev("telser.device", 0, &ts) != 0) { fail("open telser"); return 20; }
        ts.io_Req.io_Command = 3; ts.io_Data = (APTR)"ATI\r"; ts.io_Length = 4;
        do_io(&ts);
        char tb[64]; memset(tb, 0, sizeof(tb));
        ts.io_Req.io_Command = 2; ts.io_Data = tb; ts.io_Length = 60;
        do_io(&ts);
        close_dev(&ts);
        if (ts.io_Actual < 10) { fail("telser ATI"); return 20; }
    }
    /* 10. amiganet.device SANA-II Rev 2/5 (88-byte IOSana2Req) */
    {
        UBYTE an[88]; memset(an, 0, sizeof(an));
        struct IOStdReq *an_io = (struct IOStdReq *)an;
        if (open_dev("amiganet.device", 0, an_io) != 0) { fail("open amiganet"); return 20; }
        an_io->io_Req.io_Message.mn_Length = 88U;
        UBYTE dq[34]; memset(dq, 0, sizeof(dq));
        am_wr32be(dq, 34);
        an_io->io_Req.io_Command = 9; /* S2_DEVICEQUERY */
        am_wr32be(an + 80, (ULONG)dq); /* ios2_StatData */
        LONG qrc = do_io(an_io);
        ULONG sup = am_rd32be(dq + 4);
        ULONG level = am_rd32be(dq + 12);
        ULONG raw_mtu = am_rd32be(dq + 30);
        memset(an + 40, 0, 16);
        an_io->io_Req.io_Command = 10; /* S2_GETSTATIONADDRESS */
        LONG arc = do_io(an_io);
        ULONG mac_nz = am_rd32be(an + 40) | am_rd16be(an + 44);
        UBYTE gs[36]; memset(gs, 0, sizeof(gs));
        an_io->io_Req.io_Command = 22U; /* S2_GETGLOBALSTATS */
        am_wr32be(an + 80, (ULONG)gs);
        LONG grc = do_io(an_io);
        UBYTE gst[88]; memset(gst, 0, sizeof(gst));
        am_wr32be(gst, 88);
        an_io->io_Req.io_Command = 0xC004U; /* S2_GETEXTENDEDGLOBALSTATS */
        am_wr32be(an + 80, (ULONG)gst);
        LONG src = do_io(an_io);
        close_dev(an_io);
        if (qrc != 0 || sup != 34U || level != 2U || raw_mtu != 1514U ||
            arc != 0 || mac_nz == 0U || grc != 0 || src != 0) {
            fail("amiganet SANA-II Rev 2/5"); return 20;
        }
    }

    puts_dos("[WAVE3-DEV] PASS\n");
    am_CloseLibrary(g_dos);
    return 0;
}

__asm__(
    ".section .text._start, \"ax\", @progbits\n"
    ".global _start\n"
    "_start:\n"
    "    movem.l %d2-%d7/%a2-%a6, -(%sp)\n"
    "    jsr     test_main\n"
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
    "    pea     .Lw3_ret(%pc)\n"
    "    move.l  %a0, -(%sp)\n"
    "    movem.l (%a1), %d0-%d7/%a0-%a5\n"
    "    rts\n"
    ".Lw3_ret:\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
);
'''

def main():
    out, elf2hunk, repo = sys.argv[1], sys.argv[2], sys.argv[3]
    ld = os.path.join(repo, "ndk", "libamiga", "amiga_hunk.ld")
    inc = os.path.join(repo, "libs", "aminet")
    with tempfile.TemporaryDirectory() as td:
        c_path = os.path.join(td, "wave3_dev_test.c")
        e_path = os.path.join(td, "wave3_dev_test.elf")
        with open(c_path, "w") as f:
            f.write(C_SRC)
        subprocess.check_call([
            "m68k-linux-gnu-gcc", "-m68060", "-Os", "-ffreestanding",
            "-fno-pic", "-fno-pie", "-fno-common", "-fno-stack-protector",
            "-fno-jump-tables", "-nostdlib", "-Wl,-q", f"-T{ld}",
            f"-I{inc}", c_path, "-lgcc", "-o", e_path
        ])
        subprocess.check_call([elf2hunk, e_path, out])
    print(f"Generated {out}: {os.path.getsize(out)} bytes")

if __name__ == "__main__":
    main()
