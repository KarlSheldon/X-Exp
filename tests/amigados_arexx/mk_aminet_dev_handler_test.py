#!/usr/bin/env python3
"""
Builds SYS:Tests/aminet_dev_handler_test (genuine Amiga Hunk executable) verifying:
  - All 59 new on-disk 68k Hunk .device drivers:
      * 18 SANA-II network drivers (a2065..enc28j60)
      * 5 virtual/RAM block devices (diskimage, fmsdisk, adf, statram, vdisk)
      * 16 SCSI/IDE/ATAPI/CF/Floppy proxy devices
      * 9 serial/modem devices (8n1..pciserial loopback, modem0/dialer Hayes AT)
      * 4 parallel/netprinter proxy devices
      * 7 specialized devices (i2c, eaudio, mpeg, tape, newmouse, ipc, poseidon)
  - All new Wave 2 Aminet DOS device handlers in .extrom:
      EMPTY:, NULL:, DBG:/SYSLOG:, HASH:SHA256/MD5/CRC32, B64:ENC/DEC,
      SORT:/REV/UNIQUE, CRYPT:, XFH:/GZ:, TAR:/ARC: (Lock+Examine+ExNext+read),
      TEE:, TAPE:, PROC: (Lock+Examine+ExNext+devices+meminfo),
      BLA:/CMD:, TIME:/DATE:, RAWDISK:, DBOX:, PLAY:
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
static int g_fails = 0;

static void puts_dos(const char *s) {
    if (!g_dos || !s) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    BPTR out = (BPTR)__amiga_lvo_call(g_dos, -60, &r);
    if (out) am_dos_Write(g_dos, out, s, (LONG)am_strlen(s));
}
static void fail(const char *m) {
    g_fails++;
    puts_dos("[AMINET-DH] FAIL: ");
    puts_dos(m);
    puts_dos("\n");
}
static void ok(const char *m) {
    puts_dos("[AMINET-DH] OK: ");
    puts_dos(m);
    puts_dos("\n");
}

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

static BPTR dos_lock(const char *path) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = (ULONG)(uintptr_t)path;
    r.d[2] = (ULONG)(-2L); /* ACCESS_READ */
    return (BPTR)__amiga_lvo_call(g_dos, -84, &r);
}
static void dos_unlock(BPTR lk) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = lk;
    (void)__amiga_lvo_call(g_dos, -90, &r);
}
static LONG dos_examine(BPTR lk, APTR fib) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = lk; r.d[2] = (ULONG)(uintptr_t)fib;
    return (LONG)__amiga_lvo_call(g_dos, -102, &r);
}
static LONG dos_exnext(BPTR lk, APTR fib) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[1] = lk; r.d[2] = (ULONG)(uintptr_t)fib;
    return (LONG)__amiga_lvo_call(g_dos, -108, &r);
}

static int str_contains(const char *hay, const char *ndl) {
    ULONG nl = am_strlen(ndl);
    if (!nl) return 1;
    for (const char *p = hay; *p; p++) {
        ULONG i = 0;
        while (i < nl && p[i] == ndl[i]) i++;
        if (i == nl) return 1;
    }
    return 0;
}

static int check_sana2(const char *name) {
    UBYTE req[88]; memset(req, 0, sizeof(req));
    struct IOStdReq *io = (struct IOStdReq *)req;
    if (open_dev(name, 0, io) != 0) { fail(name); return 0; }
    io->io_Req.io_Message.mn_Length = 88U;
    UBYTE nsd[24]; memset(nsd, 0, sizeof(nsd));
    io->io_Req.io_Command = 0x4000U;
    io->io_Data = nsd; io->io_Length = sizeof(nsd);
    LONG r1 = do_io(io);
    UWORD ntype = am_rd16be(nsd + 8);
    UBYTE dq[32]; memset(dq, 0, sizeof(dq));
    am_wr32be(dq, 32U);
    io->io_Req.io_Command = 9U; /* S2_DEVICEQUERY */
    am_wr32be(req + 80, (ULONG)(uintptr_t)dq);
    LONG r2 = do_io(io);
    ULONG mtu = am_rd32be(dq + 18);
    memset(req + 40, 0, 16);
    io->io_Req.io_Command = 10U; /* S2_GETSTATIONADDRESS */
    LONG r3 = do_io(io);
    ULONG mac_nz = am_rd32be(req + 40) | am_rd16be(req + 44);
    close_dev(io);
    if (r1 != 0 || ntype != 7U || r2 != 0 || mtu == 0U || r3 != 0 || mac_nz == 0U) {
        fail(name); return 0;
    }
    return 1;
}

static int check_nsd(const char *name, UWORD want_type, int check_geom) {
    struct IOStdReq io;
    if (open_dev(name, 0, &io) != 0) { fail(name); return 0; }
    UBYTE q[24]; memset(q, 0, sizeof(q));
    io.io_Req.io_Command = 0x4000U;
    io.io_Data = q; io.io_Length = sizeof(q);
    LONG rc = do_io(&io);
    UWORD gt = am_rd16be(q + 8);
    int gok = 1;
    if (check_geom) {
        UBYTE g[32]; memset(g, 0, sizeof(g));
        io.io_Req.io_Command = 22U; /* TD_GETGEOMETRY */
        io.io_Data = g; io.io_Length = sizeof(g);
        if (do_io(&io) != 0 || am_rd32be(g) == 0U) gok = 0;
    }
    close_dev(&io);
    if (rc != 0 || gt != want_type || !gok) { fail(name); return 0; }
    return 1;
}

static int check_serial_loop(const char *name) {
    struct IOStdReq io;
    if (open_dev(name, 0, &io) != 0) { fail(name); return 0; }
    UBYTE q[24]; memset(q, 0, sizeof(q));
    io.io_Req.io_Command = 0x4000U; io.io_Data = q; io.io_Length = sizeof(q);
    if (do_io(&io) != 0 || am_rd16be(q + 8) != 11U) { close_dev(&io); fail(name); return 0; }
    io.io_Req.io_Command = 0x8003U; io.io_Offset = 1U;
    if (do_io(&io) != 0) { close_dev(&io); fail(name); return 0; }
    io.io_Req.io_Command = 3U; io.io_Data = (APTR)"SER_OK"; io.io_Length = 6U;
    if (do_io(&io) != 0 || io.io_Actual != 6U) { close_dev(&io); fail(name); return 0; }
    io.io_Req.io_Command = 9U; /* SDCMD_QUERY */
    if (do_io(&io) != 0 || io.io_Actual < 6U) { close_dev(&io); fail(name); return 0; }
    char rb[16]; memset(rb, 0, sizeof(rb));
    io.io_Req.io_Command = 2U; io.io_Data = rb; io.io_Length = 6U;
    if (do_io(&io) != 0 || io.io_Actual != 6U || am_strcmp(rb, "SER_OK") != 0) {
        close_dev(&io); fail(name); return 0;
    }
    close_dev(&io);
    return 1;
}

static int check_modem(const char *name) {
    struct IOStdReq io;
    if (open_dev(name, 0, &io) != 0) { fail(name); return 0; }
    io.io_Req.io_Command = 3U; io.io_Data = (APTR)"ATI\r"; io.io_Length = 4U;
    do_io(&io);
    char rb[64]; memset(rb, 0, sizeof(rb));
    io.io_Req.io_Command = 2U; io.io_Data = rb; io.io_Length = 60U;
    do_io(&io);
    close_dev(&io);
    if (io.io_Actual < 4U) { fail(name); return 0; }
    return 1;
}

static int check_par(const char *name, UWORD want_type) {
    struct IOStdReq io;
    if (open_dev(name, 0, &io) != 0) { fail(name); return 0; }
    UBYTE q[24]; memset(q, 0, sizeof(q));
    io.io_Req.io_Command = 0x4000U; io.io_Data = q; io.io_Length = sizeof(q);
    LONG r1 = do_io(&io);
    UWORD gt = am_rd16be(q + 8);
    io.io_Req.io_Command = 9U; /* PDCMD_QUERY */
    LONG r2 = do_io(&io);
    close_dev(&io);
    if (r1 != 0 || gt != want_type || r2 != 0) { fail(name); return 0; }
    return 1;
}

static void write_oct(char *dst, int width, ULONG val) {
    for (int i = width - 2; i >= 0; i--) {
        dst[i] = (char)('0' + (val & 7U));
        val >>= 3;
    }
    dst[width - 1] = '\0';
}

static int make_test_tar(const char *path) {
    UBYTE tar[1536];
    memset(tar, 0, sizeof(tar));
    const char *fname = "hello.txt";
    const char *body = "TAR_HELLO_AMIGA\n";
    ULONG blen = am_strlen(body);
    memcpy(tar, fname, am_strlen(fname));
    memcpy(tar + 100, "0000644\0", 8);
    memcpy(tar + 108, "0000000\0", 8);
    memcpy(tar + 116, "0000000\0", 8);
    write_oct((char *)tar + 124, 12, blen);
    memcpy(tar + 136, "14000000000\0", 12);
    memset(tar + 148, ' ', 8);
    tar[156] = '0';
    memcpy(tar + 257, "ustar\0" "00", 8);
    ULONG sum = 0;
    for (int i = 0; i < 512; i++) sum += tar[i];
    write_oct((char *)tar + 148, 7, sum);
    tar[155] = ' ';
    memcpy(tar + 512, body, blen);

    BPTR fh = am_dos_Open(g_dos, path, 1006);
    if (!fh) return -1;
    LONG wn = am_dos_Write(g_dos, fh, tar, sizeof(tar));
    am_dos_Close(g_dos, fh);
    return (wn == (LONG)sizeof(tar)) ? 0 : -1;
}

static int read_all(const char *path, char *out, LONG max_sz) {
    memset(out, 0, (ULONG)max_sz);
    BPTR fh = am_dos_Open(g_dos, path, 1005);
    if (!fh) return -1;
    LONG n = am_dos_Read(g_dos, fh, out, max_sz - 1);
    am_dos_Close(g_dos, fh);
    if (n > 0) out[n] = '\0';
    return (int)n;
}

static int write_all(const char *path, const char *data, LONG len) {
    BPTR fh = am_dos_Open(g_dos, path, 1006);
    if (!fh) return -1;
    LONG n = am_dos_Write(g_dos, fh, data, len);
    am_dos_Close(g_dos, fh);
    return (int)n;
}

int test_main(void) {
    g_sysbase = *(struct Library *const *)(uintptr_t)4U;
    g_dos = am_OpenLibrary("dos.library", 36);
    if (!g_dos) return 20;

    /* 1. All 18 new SANA-II drivers */
    static const char *const k_s2[] = {
        "Networks/a2065.device", "Networks/ariadne.device", "Networks/ariadne_ii.device",
        "Networks/cnet.device", "Networks/3c589.device", "Networks/xircomce2.device",
        "Networks/hydra.device", "Networks/prism2.device", "Networks/atheros5000.device",
        "Networks/plip.device", "Networks/plipbox.device", "Networks/cslip.device",
        "Networks/rtl8029.device", "Networks/rtl8150eth.device", "Networks/daynaport.device",
        "Networks/parnet.device", "Networks/usbrndis.device", "Networks/enc28j60.device",
        NULL
    };
    int s2_ok = 0;
    for (int i = 0; k_s2[i]; i++) s2_ok += check_sana2(k_s2[i]);
    if (s2_ok == 18) ok("18 SANA-II drivers");

    /* 2. 5 Virtual/RAM block devices + statram persistence */
    static const char *const k_di[] = {
        "diskimage.device", "fmsdisk.device", "adf.device", "statram.device", "vdisk.device", NULL
    };
    int di_ok = 0;
    for (int i = 0; k_di[i]; i++) di_ok += check_nsd(k_di[i], 5U, 1);
    {
        struct IOStdReq io;
        UBYTE pat[512]; for (int i = 0; i < 512; i++) pat[i] = (UBYTE)((i * 7 + 3) & 0xFF);
        UBYTE chk[512]; memset(chk, 0, sizeof(chk));
        if (open_dev("statram.device", 0, &io) != 0) fail("statram open1");
        else {
            io.io_Req.io_Command = 3U; io.io_Data = pat; io.io_Length = 512U; io.io_Offset = 0U;
            if (do_io(&io) != 0 || io.io_Actual != 512U) fail("statram write");
            close_dev(&io);
            if (open_dev("statram.device", 0, &io) != 0) fail("statram open2");
            else {
                io.io_Req.io_Command = 2U; io.io_Data = chk; io.io_Length = 512U; io.io_Offset = 0U;
                if (do_io(&io) != 0 || io.io_Actual != 512U) fail("statram read");
                close_dev(&io);
                int eq = 1; for (int i = 0; i < 512; i++) if (pat[i] != chk[i]) eq = 0;
                if (eq && di_ok == 5) ok("5 diskimage/ramdisk + statram persist");
                else if (!eq) fail("statram mismatch");
            }
        }
    }

    /* 3. 16 SCSI/IDE/ATAPI/CF/Floppy proxy devices */
    static const char *const k_sc[] = {
        "atapi.device", "ide.device", "cybppc.device", "cyberscsi.device",
        "blizzppc.device", "z3scsi.device", "omniscsi.device", "oktagon.device",
        "cfd.device", "compactflash.device", "uaehf.device", "uaescsi.device",
        "aic78xx.device", "pcisata.device", "hackdisk.device", "catweasel.device",
        NULL
    };
    int sc_ok = 0;
    for (int i = 0; k_sc[i]; i++) sc_ok += check_nsd(k_sc[i], 5U, (i != 0));
    if (sc_ok == 16) ok("16 SCSI/IDE/ATAPI/CF/Floppy proxies");

    /* 4. 9 Serial/Modem devices */
    static const char *const k_sr[] = {
        "8n1.device", "artser.device", "baudbandit.device", "v34ser.device",
        "duart.device", "gvpser.device", "pciserial.device", NULL
    };
    int sr_ok = 0;
    for (int i = 0; k_sr[i]; i++) sr_ok += check_serial_loop(k_sr[i]);
    sr_ok += check_modem("modem0.device");
    sr_ok += check_modem("dialer.device");
    if (sr_ok == 9) ok("9 serial/modem devices");

    /* 5. 4 Parallel/NetPrinter devices */
    int pr_ok = 0;
    pr_ok += check_par("pciparallel.device", 12U);
    pr_ok += check_par("pit.device", 12U);
    pr_ok += check_par("fastpar.device", 12U);
    pr_ok += check_par("netprinter.device", 10U);
    if (pr_ok == 4) ok("4 parallel/netprinter devices");

    /* 6. i2c.device */
    {
        struct IOStdReq io;
        if (open_dev("i2c.device", 0, &io) != 0) fail("i2c open");
        else {
            UBYTE addrs[4]; memset(addrs, 0, sizeof(addrs));
            io.io_Req.io_Command = 0x8010U; io.io_Data = addrs; io.io_Length = 4U;
            LONG r0 = do_io(&io);
            UBYTE temp[2]; memset(temp, 0, 2);
            io.io_Req.io_Command = 2U; io.io_Offset = 0x48U; io.io_Data = temp; io.io_Length = 2U;
            LONG r1 = do_io(&io);
            UBYTE ewr[4] = { 0x10U, 0xABU, 0xCDU, 0xEFU };
            io.io_Req.io_Command = 3U; io.io_Offset = 0x50U; io.io_Data = ewr; io.io_Length = 4U;
            LONG r2 = do_io(&io);
            UBYTE eptr[1] = { 0x10U };
            io.io_Req.io_Command = 3U; io.io_Offset = 0x50U; io.io_Data = eptr; io.io_Length = 1U;
            do_io(&io);
            UBYTE erd[3]; memset(erd, 0, 3);
            io.io_Req.io_Command = 2U; io.io_Offset = 0x50U; io.io_Data = erd; io.io_Length = 3U;
            LONG r3 = do_io(&io);
            UBYTE rtc[7]; memset(rtc, 0, 7);
            io.io_Req.io_Command = 2U; io.io_Offset = 0x68U; io.io_Data = rtc; io.io_Length = 7U;
            LONG r4 = do_io(&io);
            close_dev(&io);
            if (r0 == 0 && addrs[0] == 0x48U && addrs[1] == 0x50U && addrs[2] == 0x68U &&
                r1 == 0 && temp[0] == 0x26U && temp[1] == 0x80U &&
                r2 == 0 && r3 == 0 && erd[0] == 0xABU && erd[1] == 0xCDU && erd[2] == 0xEFU &&
                r4 == 0) {
                ok("i2c.device scan/LM75/EEPROM/RTC");
            } else fail("i2c.device functional check");
        }
    }

    /* 7. Specialized devices: eaudio, mpeg, tape, newmouse, ipc, poseidon */
    if (check_nsd("eaudio.device", 1U, 0)) ok("eaudio.device");
    {
        struct IOStdReq io;
        if (open_dev("mpeg.device", 0, &io) != 0) fail("mpeg open");
        else {
            UBYTE mp3[8] = { 0xFF, 0xFB, 0x90, 0x00, 0, 0, 0, 0 };
            io.io_Req.io_Command = 3U; io.io_Data = mp3; io.io_Length = 8U;
            do_io(&io);
            UBYTE info[32]; memset(info, 0, sizeof(info));
            io.io_Req.io_Command = 14U; io.io_Data = info; io.io_Length = 32U;
            LONG rc = do_io(&io);
            close_dev(&io);
            if (rc == 0 && am_rd32be(info) == 0x4D504547U && am_rd32be(info + 8) >= 1U) ok("mpeg.device");
            else fail("mpeg.device frame parse");
        }
    }
    {
        struct IOStdReq io;
        if (open_dev("tape.device", 0, &io) != 0) fail("tape open");
        else {
            io.io_Req.io_Command = 3U; io.io_Data = (APTR)"TAPE_BLOCK_1"; io.io_Length = 12U;
            do_io(&io);
            io.io_Req.io_Command = 9U; /* TAPE_REWIND */
            do_io(&io);
            char tb[20]; memset(tb, 0, sizeof(tb));
            io.io_Req.io_Command = 2U; io.io_Data = tb; io.io_Length = 12U;
            do_io(&io);
            close_dev(&io);
            if (am_strcmp(tb, "TAPE_BLOCK_1") == 0) ok("tape.device");
            else fail("tape.device roundtrip");
        }
    }
    {
        struct IOStdReq io;
        if (open_dev("newmouse.device", 0, &io) != 0) fail("newmouse open");
        else {
            UBYTE caps[16]; memset(caps, 0, 16);
            io.io_Req.io_Command = 9U; io.io_Data = caps; io.io_Length = 16U;
            LONG rc = do_io(&io);
            close_dev(&io);
            if (rc == 0 && am_rd32be(caps) == 0x4E4D4F55U && am_rd32be(caps + 4) == 5U) ok("newmouse.device");
            else fail("newmouse.device caps");
        }
    }
    {
        struct IOStdReq io;
        if (open_dev("ipc.device", 0, &io) != 0) fail("ipc open");
        else {
            io.io_Req.io_Command = 3U; io.io_Data = (APTR)"IPC_MSG"; io.io_Length = 7U;
            do_io(&io);
            char ib[16]; memset(ib, 0, sizeof(ib));
            io.io_Req.io_Command = 2U; io.io_Data = ib; io.io_Length = 7U;
            do_io(&io);
            close_dev(&io);
            if (am_strcmp(ib, "IPC_MSG") == 0) ok("ipc.device");
            else fail("ipc.device roundtrip");
        }
    }
    {
        struct IOStdReq io;
        if (open_dev("poseidon.device", 0, &io) != 0) fail("poseidon open");
        else {
            UBYTE pi[20]; memset(pi, 0, 20);
            io.io_Req.io_Command = 9U; io.io_Data = pi; io.io_Length = 20U;
            LONG rc = do_io(&io);
            close_dev(&io);
            if (rc == 0 && am_rd32be(pi) == 0x5053444EU && am_rd32be(pi + 8) >= 1U) ok("poseidon.device");
            else fail("poseidon.device info");
        }
    }

    /* 8. DOS handlers */
    {
        char b[256];
        int n = read_all("EMPTY:foo", b, sizeof(b));
        if (n == 0) ok("EMPTY:"); else fail("EMPTY:");
        if (write_all("NULL:", "discard", 7) == 7) ok("NULL:"); else fail("NULL:");
    }
    {
        write_all("DBG:", "DBG_MARK ", 9);
        write_all("SYSLOG:", "SYS_MARK\n", 9);
        char sb[512];
        int n = read_all("SYSLOG:", sb, sizeof(sb));
        if (n > 0 && str_contains(sb, "DBG_MARK") && str_contains(sb, "SYS_MARK")) ok("DBG:/SYSLOG:");
        else fail("DBG:/SYSLOG:");
    }
    {
        char d[128];
        BPTR h;
        h = am_dos_Open(g_dos, "HASH:SHA256", 1004);
        if (h) {
            am_dos_Write(g_dos, h, "abc", 3);
            memset(d, 0, sizeof(d));
            am_dos_Read(g_dos, h, d, 64);
            am_dos_Close(g_dos, h);
            if (am_strcmp(d, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0) ok("HASH:SHA256");
            else fail("HASH:SHA256");
        } else fail("HASH:SHA256 open");

        h = am_dos_Open(g_dos, "HASH:MD5", 1004);
        if (h) {
            am_dos_Write(g_dos, h, "abc", 3);
            memset(d, 0, sizeof(d));
            am_dos_Read(g_dos, h, d, 32);
            am_dos_Close(g_dos, h);
            if (am_strcmp(d, "900150983cd24fb0d6963f7d28e17f72") == 0) ok("HASH:MD5");
            else fail("HASH:MD5");
        } else fail("HASH:MD5 open");

        h = am_dos_Open(g_dos, "HASH:CRC32", 1004);
        if (h) {
            am_dos_Write(g_dos, h, "123456789", 9);
            memset(d, 0, sizeof(d));
            am_dos_Read(g_dos, h, d, 8);
            am_dos_Close(g_dos, h);
            if (am_strcmp(d, "cbf43926") == 0) ok("HASH:CRC32");
            else fail("HASH:CRC32");
        } else fail("HASH:CRC32 open");
    }
    {
        char b[64];
        BPTR h = am_dos_Open(g_dos, "B64:ENC", 1004);
        if (h) {
            am_dos_Write(g_dos, h, "AmigaOS", 7);
            memset(b, 0, sizeof(b)); am_dos_Read(g_dos, h, b, 32);
            am_dos_Close(g_dos, h);
            if (am_strcmp(b, "QW1pZ2FPUw==") == 0) ok("B64:ENC"); else fail("B64:ENC");
        } else fail("B64:ENC open");
        h = am_dos_Open(g_dos, "B64:DEC", 1004);
        if (h) {
            am_dos_Write(g_dos, h, "QW1pZ2FPUw==", 12);
            memset(b, 0, sizeof(b)); am_dos_Read(g_dos, h, b, 32);
            am_dos_Close(g_dos, h);
            if (am_strcmp(b, "AmigaOS") == 0) ok("B64:DEC"); else fail("B64:DEC");
        } else fail("B64:DEC open");
    }
    {
        char b[64];
        BPTR h = am_dos_Open(g_dos, "SORT:", 1004);
        if (h) {
            am_dos_Write(g_dos, h, "zeta\nalpha\nmid\n", 15);
            memset(b, 0, sizeof(b)); am_dos_Read(g_dos, h, b, 32);
            am_dos_Close(g_dos, h);
            if (am_strcmp(b, "alpha\nmid\nzeta\n") == 0) ok("SORT:"); else fail("SORT:");
        } else fail("SORT: open");
    }
    {
        const char *pt = "SecretAmigaPayload";
        write_all("CRYPT:mykey/RAM:crypt_test.bin", pt, (LONG)am_strlen(pt));
        char raw[64], dec[64];
        read_all("RAM:crypt_test.bin", raw, sizeof(raw));
        read_all("CRYPT:mykey/RAM:crypt_test.bin", dec, sizeof(dec));
        if (am_strcmp(raw, pt) != 0 && am_strcmp(dec, pt) == 0) ok("CRYPT:");
        else fail("CRYPT:");
    }
    {
        const char *rep = "AAAAAAAAAABBBBBBBBBBAAAAAAAAAABBBBBBBBBBAAAAAAAAAABBBBBBBBBBAAAAAAAAAABBBBBBBBBB";
        LONG rlen = (LONG)am_strlen(rep);
        write_all("GZ:RAM:gz_test.gz", rep, rlen);
        write_all("XFH:RAM:xfh_test.dat", rep, rlen);
        char gz_raw[128], gz_dec[128], xfh_dec[128];
        int gz_sz = read_all("RAM:gz_test.gz", gz_raw, sizeof(gz_raw));
        read_all("GZ:RAM:gz_test.gz", gz_dec, sizeof(gz_dec));
        read_all("XFH:RAM:xfh_test.dat", xfh_dec, sizeof(xfh_dec));
        if (gz_sz > 2 && (UBYTE)gz_raw[0] == 0x1FU && (UBYTE)gz_raw[1] == 0x8BU &&
            gz_sz < rlen && am_strcmp(gz_dec, rep) == 0 && am_strcmp(xfh_dec, rep) == 0) {
            ok("GZ:/XFH:");
        } else fail("GZ:/XFH:");
    }
    {
        if (make_test_tar("RAM:test.tar") == 0) {
            BPTR lk = dos_lock("TAR:RAM:test.tar");
            int found = 0;
            if (lk) {
                UBYTE fib[260]; memset(fib, 0, sizeof(fib));
                if (dos_examine(lk, fib)) {
                    while (dos_exnext(lk, fib)) {
                        if (str_contains((const char *)(fib + 8), "hello.txt")) found = 1;
                    }
                }
                dos_unlock(lk);
            }
            char mb[64];
            read_all("TAR:RAM:test.tar/hello.txt", mb, sizeof(mb));
            if (found && am_strcmp(mb, "TAR_HELLO_AMIGA\n") == 0) ok("TAR:/ARC:");
            else fail("TAR:/ARC:");
        } else fail("make_test_tar");
    }
    {
        write_all("TEE:RAM:tee_out.txt", "TEE_WORKS\n", 10);
        char tb[32]; read_all("RAM:tee_out.txt", tb, sizeof(tb));
        if (am_strcmp(tb, "TEE_WORKS\n") == 0) ok("TEE:"); else fail("TEE:");
    }
    {
        write_all("TAPE:", "TAPE_DATA", 9);
        char tb[32]; read_all("TAPE:", tb, sizeof(tb));
        if (am_strcmp(tb, "TAPE_DATA") == 0) ok("TAPE:"); else fail("TAPE:");
    }
    {
        BPTR lk = dos_lock("PROC:");
        int f_dev = 0, f_mem = 0;
        if (lk) {
            UBYTE fib[260]; memset(fib, 0, sizeof(fib));
            if (dos_examine(lk, fib)) {
                while (dos_exnext(lk, fib)) {
                    if (am_strcmp((const char *)(fib + 8), "devices") == 0) f_dev = 1;
                    if (am_strcmp((const char *)(fib + 8), "meminfo") == 0) f_mem = 1;
                }
            }
            dos_unlock(lk);
        }
        char db[512], mb[256];
        read_all("PROC:devices", db, sizeof(db));
        read_all("PROC:meminfo", mb, sizeof(mb));
        if (f_dev && f_mem && str_contains(db, "timer.device") && str_contains(mb, "Fast")) ok("PROC:");
        else fail("PROC:");
    }
    {
        char cb[128];
        read_all("CMD:Echo HELLO_CMD", cb, sizeof(cb));
        if (str_contains(cb, "HELLO_CMD")) ok("CMD:/BLA:"); else fail("CMD:/BLA:");
    }
    {
        char tb[64];
        read_all("TIME:", tb, sizeof(tb));
        if (str_contains(tb, "UTC")) ok("TIME:/DATE:"); else fail("TIME:/DATE:");
    }
    {
        char rb[16];
        int n = read_all("RAWDISK:DH0", rb, sizeof(rb));
        if (n > 0) ok("RAWDISK:"); else fail("RAWDISK:");
    }
    {
        write_all("DBOX:note.txt", "CLOUD_OK", 8);
        char cb[32]; read_all("DBOX:note.txt", cb, sizeof(cb));
        if (am_strcmp(cb, "CLOUD_OK") == 0) ok("DBOX:"); else fail("DBOX:");
    }
    {
        UBYTE pcm[64]; memset(pcm, 0, sizeof(pcm));
        if (write_all("PLAY:", (const char *)pcm, sizeof(pcm)) == (int)sizeof(pcm)) ok("PLAY:");
        else fail("PLAY:");
    }

    if (g_fails == 0) {
        puts_dos("[AMINET-DEV-HANDLER] PASS\n");
        am_CloseLibrary(g_dos);
        return 0;
    }
    puts_dos("[AMINET-DEV-HANDLER] FAIL\n");
    am_CloseLibrary(g_dos);
    return 20;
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
    "    pea     .Ladh_ret(%pc)\n"
    "    move.l  %a0, -(%sp)\n"
    "    movem.l (%a1), %d0-%d7/%a0-%a5\n"
    "    rts\n"
    ".Ladh_ret:\n"
    "    movem.l (%sp)+, %d2-%d7/%a2-%a6\n"
    "    rts\n"
);
'''

def main():
    out, elf2hunk, repo = sys.argv[1], sys.argv[2], sys.argv[3]
    ld = os.path.join(repo, "ndk", "libamiga", "amiga_hunk.ld")
    inc = os.path.join(repo, "libs", "aminet")
    with tempfile.TemporaryDirectory() as td:
        c_path = os.path.join(td, "aminet_dev_handler_test.c")
        e_path = os.path.join(td, "aminet_dev_handler_test.elf")
        with open(c_path, "w") as f:
            f.write(C_SRC)
        cmd = [
            "m68k-linux-gnu-gcc", "-m68060", "-Os", "-ffreestanding",
            "-fno-pic", "-fno-pie", "-fno-common", "-fno-stack-protector",
            "-fno-jump-tables", "-nostdlib", "-Wl,-q", "-T", ld,
            f"-I{inc}", c_path, "-lgcc", "-o", e_path
        ]
        subprocess.check_call(cmd)
        subprocess.check_call([elf2hunk, e_path, out])

if __name__ == "__main__":
    main()
