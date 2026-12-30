#include "ukernel.h"

/* Clean-room i8042 PS/2 Keyboard & Aux Mouse Driver (polled mode).
 * Enables seamless keyboard & mouse support on VirtualBox 6.x/7.x (default
 * PS/2 HID with zero Extension Pack required), QEMU, and legacy PC hardware. */

#define PS2_DATA 0x60
#define PS2_STAT 0x64
#define PS2_CMD  0x64

static bool g_ps2_online = false;
static uint8_t g_ps2_mod = 0;
static bool g_ps2_caps = false;
static bool g_ps2_e0 = false;
static uint8_t g_m_pkt[3];
static int g_m_idx = 0;

/* PS/2 Set 1 make scancode (0x00..0x58) -> Amiga rawkey */
static const uint8_t g_sc1_to_rawkey[128] = {
    /* 0x00..0x0F */ 0x00, 0x45, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x41, 0x42,
    /* 0x10..0x1F */ 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x44, 0x63, 0x20, 0x21,
    /* 0x20..0x2F */ 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x00, 0x60, 0x0D, 0x31, 0x32, 0x33, 0x34,
    /* 0x30..0x3F */ 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x61, 0x5D, 0x64, 0x40, 0x62, 0x50, 0x51, 0x52, 0x53, 0x54,
    /* 0x40..0x4F */ 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x5E, 0x3D, 0x3E, 0x3F, 0x4A, 0x2D, 0x2E, 0x2F, 0x5E, 0x1D,
    /* 0x50..0x5F */ 0x1E, 0x1F, 0x0F, 0x3C, 0x00, 0x00, 0x30, 0x5A, 0x5B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

/* PS/2 Set 1 make scancode -> US ASCII (unshifted) */
static const char g_sc1_ascii_lo[128] = {
    0, 0x1B, '1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
    'q','w','e','r','t','y','u','i','o','p','[',']','\n', 0, 'a','s',
    'd','f','g','h','j','k','l',';','\'','`', 0, '\\','z','x','c','v',
    'b','n','m',',','.','/', 0, '*', 0, ' ', 0, 0,0,0,0,0,
    0,0,0,0,0,0,0, '7','8','9','-','4','5','6','+','1',
    '2','3','0','.', 0,0,0,0,0
};

/* PS/2 Set 1 make scancode -> US ASCII (shifted) */
static const char g_sc1_ascii_hi[128] = {
    0, 0x1B, '!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
    'Q','W','E','R','T','Y','U','I','O','P','{','}','\n', 0, 'A','S',
    'D','F','G','H','J','K','L',':','"','~', 0, '|','Z','X','C','V',
    'B','N','M','<','>','?', 0, '*', 0, ' ', 0, 0,0,0,0,0,
    0,0,0,0,0,0,0, '7','8','9','-','4','5','6','+','1',
    '2','3','0','.', 0,0,0,0,0
};

static bool ps2_wait_write(void) {
    for (int t = 0; t < 100000; t++) {
        uint8_t s = inb(PS2_STAT);
        if (s == 0xFF) return false;
        if ((s & 0x02) == 0) return true;
        cpu_pause();
    }
    return false;
}

static bool ps2_wait_read(void) {
    for (int t = 0; t < 100000; t++) {
        uint8_t s = inb(PS2_STAT);
        if (s == 0xFF) return false;
        if (s & 0x01) return true;
        cpu_pause();
    }
    return false;
}

static void ps2_flush(void) {
    for (int i = 0; i < 64; i++) {
        uint8_t s = inb(PS2_STAT);
        if (s == 0xFF || !(s & 0x01)) break;
        (void)inb(PS2_DATA);
    }
}

static void ps2_mouse_cmd(uint8_t cmd) {
    if (!ps2_wait_write()) return;
    outb(PS2_CMD, 0xD4);
    if (!ps2_wait_write()) return;
    outb(PS2_DATA, cmd);
    if (ps2_wait_read()) (void)inb(PS2_DATA); /* drain 0xFA ACK */
}

static void ps2_handle_kbd(uint8_t data) {
    if (data == 0xE0) { g_ps2_e0 = true; return; }
    if (data == 0xE1 || data == 0xFA || data == 0xFE || data == 0x00) return;

    bool is_up = (data & 0x80) != 0;
    uint8_t sc = data & 0x7F;
    bool e0 = g_ps2_e0;
    g_ps2_e0 = false;

    /* Track modifier bitmask matching xhci_usb.c / intuition_lib.c */
    if (e0) {
        if (sc == 0x1D) { if (is_up) g_ps2_mod &= ~0x10; else g_ps2_mod |= 0x10; }      /* RCtrl */
        else if (sc == 0x38) { if (is_up) g_ps2_mod &= ~0x40; else g_ps2_mod |= 0x40; } /* RAlt */
        else if (sc == 0x5B) { if (is_up) g_ps2_mod &= ~0x08; else g_ps2_mod |= 0x08; } /* LGui / LAmiga */
        else if (sc == 0x5C) { if (is_up) g_ps2_mod &= ~0x80; else g_ps2_mod |= 0x80; } /* RGui / RAmiga */
    } else {
        if (sc == 0x1D) { if (is_up) g_ps2_mod &= ~0x01; else g_ps2_mod |= 0x01; }      /* LCtrl */
        else if (sc == 0x2A) { if (is_up) g_ps2_mod &= ~0x02; else g_ps2_mod |= 0x02; } /* LShift */
        else if (sc == 0x36) { if (is_up) g_ps2_mod &= ~0x20; else g_ps2_mod |= 0x20; } /* RShift */
        else if (sc == 0x38) { if (is_up) g_ps2_mod &= ~0x04; else g_ps2_mod |= 0x04; } /* LAlt */
        else if (sc == 0x3A && !is_up) { g_ps2_caps = !g_ps2_caps; }
    }

    uint8_t rawkey = 0;
    uint8_t ascii = 0;
    if (e0) {
        switch (sc) {
            case 0x48: rawkey = 0x4C; break; /* Up */
            case 0x50: rawkey = 0x4D; break; /* Down */
            case 0x4B: rawkey = 0x4F; break; /* Left */
            case 0x4D: rawkey = 0x4E; break; /* Right */
            case 0x53: rawkey = 0x46; ascii = 0x7F; break; /* Delete */
            case 0x52: rawkey = 0x5F; break; /* Insert -> Help */
            case 0x47: rawkey = 0x70; break; /* Home */
            case 0x4F: rawkey = 0x71; break; /* End */
            case 0x49: rawkey = 0x48; break; /* PgUp */
            case 0x51: rawkey = 0x49; break; /* PgDn */
            case 0x1C: rawkey = 0x43; ascii = '\n'; break; /* KP Enter */
            case 0x35: rawkey = 0x5C; ascii = '/';  break; /* KP / */
            case 0x1D: rawkey = 0x63; break; /* RCtrl */
            case 0x38: rawkey = 0x65; break; /* RAlt */
            case 0x5B: rawkey = 0x66; break; /* LAmiga */
            case 0x5C: rawkey = 0x67; break; /* RAmiga */
            default: break;
        }
    } else {
        rawkey = g_sc1_to_rawkey[sc];
        bool shift = (g_ps2_mod & 0x22) != 0;
        char lo = g_sc1_ascii_lo[sc];
        char hi = g_sc1_ascii_hi[sc];
        if (lo >= 'a' && lo <= 'z') {
            ascii = (uint8_t)((shift ^ g_ps2_caps) ? hi : lo);
        } else {
            ascii = (uint8_t)(shift ? hi : lo);
        }
        /* Handle Ctrl+letter control codes */
        if ((g_ps2_mod & 0x11) && lo >= 'a' && lo <= 'z') {
            ascii = (uint8_t)(lo - 'a' + 1);
        }
    }

    uk_hid_event_t ev;
    kmemset(&ev, 0, sizeof(ev));
    ev.type = is_up ? UK_HID_KEY_UP : UK_HID_KEY_DOWN;
    ev.amiga_rawkey = rawkey;
    ev.ascii = ascii;
    ev.modifiers = g_ps2_mod;
    hid_push_event(&ev);
}

static void ps2_hid_poll(void) {
    if (!g_ps2_online) return;
    for (int i = 0; i < 96; i++) {
        uint8_t st = inb(PS2_STAT);
        if (st == 0xFF || !(st & 0x01)) break;
        uint8_t data = inb(PS2_DATA);
        if (st & 0x20) {
            /* Aux PS/2 Mouse 3-byte packet */
            if (g_m_idx == 0 && !(data & 0x08)) continue; /* resync on bit 3 */
            g_m_pkt[g_m_idx++] = data;
            if (g_m_idx == 3) {
                g_m_idx = 0;
                if (!(g_m_pkt[0] & 0xC0)) { /* ignore X/Y overflow packets */
                    uk_hid_event_t ev;
                    kmemset(&ev, 0, sizeof(ev));
                    ev.type = UK_HID_MOUSE_MOVE;
                    ev.buttons = (uint16_t)(g_m_pkt[0] & 0x07);
                    int raw_dx = (g_m_pkt[0] & 0x10) ? ((int)g_m_pkt[1] - 256) : (int)g_m_pkt[1];
                    int raw_dy = (g_m_pkt[0] & 0x20) ? ((int)g_m_pkt[2] - 256) : (int)g_m_pkt[2];
                    ev.dx = (int16_t)raw_dx;
                    ev.dy = (int16_t)(-raw_dy);
                    hid_push_event(&ev);
                }
            }
        } else {
            ps2_handle_kbd(data);
        }
    }
}

int ps2_hid_init(void) {
    if (inb(PS2_STAT) == 0xFF) {
        kprintf("[PS2] No i8042 controller found\n");
        return 0;
    }
    ps2_flush();
    /* Enable auxiliary PS/2 mouse port */
    if (ps2_wait_write()) outb(PS2_CMD, 0xA8);
    /* Read controller configuration byte, run polled (clear IRQ1/IRQ12 + clock disables), keep Set 1 translation */
    uint8_t cfg = 0x40;
    if (ps2_wait_write()) {
        outb(PS2_CMD, 0x20);
        if (ps2_wait_read()) cfg = inb(PS2_DATA);
    }
    cfg &= (uint8_t)~((1U << 0) | (1U << 1) | (1U << 4) | (1U << 5));
    cfg |= (uint8_t)(1U << 6);
    if (ps2_wait_write()) {
        outb(PS2_CMD, 0x60);
        if (ps2_wait_write()) outb(PS2_DATA, cfg);
    }
    ps2_flush();
    /* Enable keyboard port explicitly and initialize PS/2 mouse reporting */
    if (ps2_wait_write()) outb(PS2_CMD, 0xAE);
    ps2_mouse_cmd(0xF6); /* Set Defaults */
    ps2_mouse_cmd(0xF4); /* Enable Data Reporting */
    ps2_flush();

    g_ps2_online = true;
    hid_register_poller(ps2_hid_poll);
    kprintf("[PS2-HID] i8042 Keyboard & Aux Mouse online (polled)\n");
    return 0;
}
