#include "wb_port.h"
#include "datatypes/datatypes.h"
#include "devices/midi_api.h"
#ifdef PFS3_FREESTANDING
#include "k68_kernel.h"
#else
#include <stdio.h>
#endif

/* Clean-room USB-MIDI 1.0, midi.device v40.1, CAMD v40.1 & SMF DataType/GM Synth (.text)
 * Zero <math.h>, zero floats, zero VLAs, zero GNU attributes, MSVC C11 clean. */

/* ==================== Static State ==================== */

static midi_prefs_t g_midi_prefs;
static BOOL g_midi_inited = FALSE;

#ifndef PFS3_FREESTANDING
#define HOST_MIDI_CAP 512U
static uint32_t g_host_rx[HOST_MIDI_CAP];
static uint32_t g_host_rx_h = 0, g_host_rx_t = 0;
static uint32_t g_host_tx[HOST_MIDI_CAP];
static uint32_t g_host_tx_h = 0, g_host_tx_t = 0;
static uint32_t g_host_tx_cnt = 0, g_host_rx_cnt = 0, g_host_thru_cnt = 0;
static BOOL     g_host_thru = TRUE;
static BOOL     g_host_loop = FALSE;

void midi_host_reset(void) {
    g_host_rx_h = g_host_rx_t = 0;
    g_host_tx_h = g_host_tx_t = 0;
    g_host_tx_cnt = g_host_rx_cnt = g_host_thru_cnt = 0;
    g_host_thru = TRUE;
    g_host_loop = FALSE;
}

static void host_rx_push(uint32_t pkt) {
    uint32_t nxt = (g_host_rx_h + 1U) & (HOST_MIDI_CAP - 1U);
    if (nxt != g_host_rx_t) {
        g_host_rx[g_host_rx_h] = pkt;
        g_host_rx_h = nxt;
        g_host_rx_cnt++;
    }
}

static void host_tx_push(uint32_t pkt) {
    uint32_t nxt = (g_host_tx_h + 1U) & (HOST_MIDI_CAP - 1U);
    if (nxt == g_host_tx_t) g_host_tx_t = (g_host_tx_t + 1U) & (HOST_MIDI_CAP - 1U);
    g_host_tx[g_host_tx_h] = pkt;
    g_host_tx_h = nxt;
    g_host_tx_cnt++;
}
#endif

/* ==================== USB-MIDI 1.0 Codec ==================== */

static uint8_t midi_status_expected_len(uint8_t st) {
    if (st >= 0xF8U) return 1U; /* Real-Time */
    if (st == 0xF0U || st == 0xF7U || st == 0xF6U) return 1U;
    if (st == 0xF1U || st == 0xF3U) return 2U;
    if (st == 0xF2U) return 3U;
    switch (st & 0xF0U) {
        case 0x80U: case 0x90U: case 0xA0U: case 0xB0U: case 0xE0U: return 3U;
        case 0xC0U: case 0xD0U: return 2U;
        default: return 0U;
    }
}

uint32_t usb_midi_pack_msg(uint8_t cable, uint8_t status, uint8_t d1, uint8_t d2) {
    uint8_t cin = 0;
    if (status >= 0xF8U) {
        cin = USB_MIDI_CIN_SINGLE_BYTE;
        return usb_midi_pack_pkt(cable, cin, status, 0U, 0U);
    }
    if (status == 0xF1U || status == 0xF3U) {
        return usb_midi_pack_pkt(cable, USB_MIDI_CIN_SYSCOM2, status, d1, 0U);
    }
    if (status == 0xF2U) {
        return usb_midi_pack_pkt(cable, USB_MIDI_CIN_SYSCOM3, status, d1, d2);
    }
    if (status == 0xF6U) {
        return usb_midi_pack_pkt(cable, USB_MIDI_CIN_SINGLE_BYTE, status, 0U, 0U);
    }
    switch (status & 0xF0U) {
        case 0x80U: return usb_midi_pack_pkt(cable, USB_MIDI_CIN_NOTE_OFF, status, d1, d2);
        case 0x90U: return usb_midi_pack_pkt(cable, USB_MIDI_CIN_NOTE_ON, status, d1, d2);
        case 0xA0U: return usb_midi_pack_pkt(cable, USB_MIDI_CIN_POLY_PRESS, status, d1, d2);
        case 0xB0U: return usb_midi_pack_pkt(cable, USB_MIDI_CIN_CTRL_CHANGE, status, d1, d2);
        case 0xC0U: return usb_midi_pack_pkt(cable, USB_MIDI_CIN_PROG_CHANGE, status, d1, 0U);
        case 0xD0U: return usb_midi_pack_pkt(cable, USB_MIDI_CIN_CHAN_PRESS, status, d1, 0U);
        case 0xE0U: return usb_midi_pack_pkt(cable, USB_MIDI_CIN_PITCH_BEND, status, d1, d2);
        default:    return usb_midi_pack_pkt(cable, USB_MIDI_CIN_MISC, status, d1, d2);
    }
}

uint8_t usb_midi_packet_len(uint32_t pkt) {
    uint8_t cin = (uint8_t)((pkt >> 24) & 0x0FU);
    switch (cin) {
        case USB_MIDI_CIN_SYSCOM2:
        case USB_MIDI_CIN_SYSEX_END2:
        case USB_MIDI_CIN_PROG_CHANGE:
        case USB_MIDI_CIN_CHAN_PRESS:
            return 2U;
        case USB_MIDI_CIN_SYSCOM3:
        case USB_MIDI_CIN_SYSEX_START:
        case USB_MIDI_CIN_SYSEX_END3:
        case USB_MIDI_CIN_NOTE_OFF:
        case USB_MIDI_CIN_NOTE_ON:
        case USB_MIDI_CIN_POLY_PRESS:
        case USB_MIDI_CIN_CTRL_CHANGE:
        case USB_MIDI_CIN_PITCH_BEND:
            return 3U;
        case USB_MIDI_CIN_SYSEX_END1:
        case USB_MIDI_CIN_SINGLE_BYTE:
            return 1U;
        default:
            return 0U;
    }
}

void midi_parser_init(midi_stream_parser_t *p, uint8_t cable) {
    if (!p) return;
    wb_memset(p, 0, sizeof(*p));
    p->cable = (uint8_t)(cable & 0x0FU);
}

/* Returns 1 when *out_pkt holds a completed 4-byte USB-MIDI Event Packet, 0 otherwise. */
int midi_parser_feed(midi_stream_parser_t *p, uint8_t byte, uint32_t *out_pkt) {
    if (!p || !out_pkt) return 0;

    /* Real-Time messages (0xF8..0xFF) may interrupt any message including SysEx */
    if (byte >= 0xF8U) {
        *out_pkt = usb_midi_pack_pkt(p->cable, USB_MIDI_CIN_SINGLE_BYTE, byte, 0U, 0U);
        return 1;
    }

    if (p->in_sysex) {
        if (byte == 0xF7U) {
            p->sysex_buf[p->sysex_len++] = 0xF7U;
            uint8_t cin = (p->sysex_len == 1U) ? USB_MIDI_CIN_SYSEX_END1 :
                          (p->sysex_len == 2U) ? USB_MIDI_CIN_SYSEX_END2 : USB_MIDI_CIN_SYSEX_END3;
            *out_pkt = usb_midi_pack_pkt(p->cable, cin, p->sysex_buf[0],
                                         p->sysex_len > 1U ? p->sysex_buf[1] : 0U,
                                         p->sysex_len > 2U ? p->sysex_buf[2] : 0U);
            p->sysex_len = 0;
            p->in_sysex = 0;
            return 1;
        }
        if (byte & 0x80U) {
            /* Aborted SysEx, fall through to new status */
            p->in_sysex = 0;
            p->sysex_len = 0;
        } else {
            p->sysex_buf[p->sysex_len++] = byte;
            if (p->sysex_len == 3U) {
                *out_pkt = usb_midi_pack_pkt(p->cable, USB_MIDI_CIN_SYSEX_START,
                                             p->sysex_buf[0], p->sysex_buf[1], p->sysex_buf[2]);
                p->sysex_len = 0;
                return 1;
            }
            return 0;
        }
    }

    if (byte & 0x80U) {
        if (byte == 0xF0U) {
            p->in_sysex = 1;
            p->sysex_buf[0] = 0xF0U;
            p->sysex_len = 1;
            p->running_status = 0;
            p->count = 0;
            p->expected = 0;
            return 0;
        }
        if (byte == 0xF6U) {
            p->running_status = 0;
            p->count = 0;
            p->expected = 0;
            *out_pkt = usb_midi_pack_pkt(p->cable, USB_MIDI_CIN_SINGLE_BYTE, byte, 0U, 0U);
            return 1;
        }
        if (byte < 0xF0U) p->running_status = byte;
        else p->running_status = 0;
        p->data[0] = byte;
        p->count = 1;
        p->expected = midi_status_expected_len(byte);
        return 0;
    }

    /* Data byte (0x00..0x7F) */
    if (p->count == 0) {
        if (!p->running_status) return 0;
        p->data[0] = p->running_status;
        p->count = 1;
        p->expected = midi_status_expected_len(p->running_status);
    }
    if (p->count < 3U) p->data[p->count++] = byte;
    if (p->expected > 0 && p->count >= p->expected) {
        *out_pkt = usb_midi_pack_msg(p->cable, p->data[0],
                                     p->expected > 1U ? p->data[1] : 0U,
                                     p->expected > 2U ? p->data[2] : 0U);
        p->count = 0;
        return 1;
    }
    return 0;
}

/* ==================== Hardware / PV_MIDI Bridge ==================== */

static void midi_ensure_init(void) {
    if (g_midi_inited) return;
    g_midi_inited = TRUE;
    wb_memset(&g_midi_prefs, 0, sizeof(g_midi_prefs));
    g_midi_prefs.thru_enable = 1U;
    g_midi_prefs.loopback_enable = 0U;
    g_midi_prefs.sysex_thru = 1U;
    g_midi_prefs.in_cable = 0U;
    g_midi_prefs.out_cable = 0U;
    g_midi_prefs.auto_usb_out = 1U;
    g_midi_prefs.synth_volume = 85U;
    g_midi_prefs.chan_mask = 0xFFFFU;
}

void midi_set_thru(BOOL on) {
    midi_ensure_init();
    g_midi_prefs.thru_enable = on ? 1U : 0U;
#ifdef PFS3_FREESTANDING
    pv_w32(KPV_MIDI_BASE + 0x10, on ? 1U : 0U);
    pv_w32(KPV_MIDI_BASE + 0x0C, 3U);
#else
    g_host_thru = on;
#endif
}

void midi_set_loopback(BOOL on) {
    midi_ensure_init();
    g_midi_prefs.loopback_enable = on ? 1U : 0U;
#ifdef PFS3_FREESTANDING
    pv_w32(KPV_MIDI_BASE + 0x10, on ? 1U : 0U);
    pv_w32(KPV_MIDI_BASE + 0x0C, 6U);
#else
    g_host_loop = on;
#endif
}

void midi_reset_hw(void) {
    midi_ensure_init();
#ifdef PFS3_FREESTANDING
    pv_w32(KPV_MIDI_BASE + 0x0C, 1U);
    pv_w32(KPV_MIDI_BASE + 0x10, g_midi_prefs.thru_enable ? 1U : 0U);
    pv_w32(KPV_MIDI_BASE + 0x0C, 3U);
    pv_w32(KPV_MIDI_BASE + 0x10, g_midi_prefs.loopback_enable ? 1U : 0U);
    pv_w32(KPV_MIDI_BASE + 0x0C, 6U);
#else
    midi_host_reset();
    g_host_thru = g_midi_prefs.thru_enable != 0U;
    g_host_loop = g_midi_prefs.loopback_enable != 0U;
#endif
}

int midi_usb_send_packet(uint32_t pkt) {
    midi_ensure_init();
    if ((pkt & 0x0F000000U) == 0U) return 0;
#ifdef PFS3_FREESTANDING
    pv_w32(KPV_MIDI_BASE + 0x04, pkt);
    return (int)pv_r32(KPV_MIDI_BASE + 0x1C);
#else
    host_tx_push(pkt);
    if (g_host_loop) host_rx_push(pkt);
    return 0;
#endif
}

int midi_usb_recv_packet(uint32_t *out_pkt) {
    midi_ensure_init();
    if (!out_pkt) return -1;
#ifdef PFS3_FREESTANDING
    uint32_t p = pv_r32(KPV_MIDI_BASE + 0x08);
    if (p == 0U) return 0;
    *out_pkt = p;
    return 1;
#else
    if (g_host_rx_t == g_host_rx_h) return 0;
    *out_pkt = g_host_rx[g_host_rx_t];
    g_host_rx_t = (g_host_rx_t + 1U) & (HOST_MIDI_CAP - 1U);
    return 1;
#endif
}

int midi_usb_inject_rx(uint32_t pkt) {
    midi_ensure_init();
#ifdef PFS3_FREESTANDING
    pv_w32(KPV_MIDI_BASE + 0x10, pkt);
    pv_w32(KPV_MIDI_BASE + 0x0C, 5U);
    return (int)pv_r32(KPV_MIDI_BASE + 0x1C);
#else
    if ((pkt & 0x0F000000U) == 0U) return 0;
    host_rx_push(pkt);
    if (g_host_thru) {
        g_host_thru_cnt++;
        host_tx_push(pkt);
    }
    return 0;
#endif
}

uint32_t midi_usb_read_tx_capture(uint32_t *out, uint32_t max_pkts) {
    if (!out || max_pkts == 0) return 0;
    if (max_pkts > 256U) max_pkts = 256U;
#ifdef PFS3_FREESTANDING
    pv_w32(KPV_MIDI_BASE + 0x14, k68_pv_buf_to_pa(out));
    pv_w32(KPV_MIDI_BASE + 0x18, max_pkts * 4U);
    pv_w32(KPV_MIDI_BASE + 0x0C, 7U);
    return pv_r32(KPV_MIDI_BASE + 0x1C);
#else
    uint32_t n = 0;
    while (n < max_pkts && g_host_tx_t != g_host_tx_h) {
        out[n++] = g_host_tx[g_host_tx_t];
        g_host_tx_t = (g_host_tx_t + 1U) & (HOST_MIDI_CAP - 1U);
    }
    return n;
#endif
}

int midi_usb_send_bytes(uint8_t cable, const uint8_t *buf, uint32_t len) {
    if (!buf || len == 0) return 0;
    midi_stream_parser_t sp;
    midi_parser_init(&sp, cable);
    int sent = 0;
    for (uint32_t i = 0; i < len; i++) {
        uint32_t pkt = 0;
        if (midi_parser_feed(&sp, buf[i], &pkt) == 1) {
            (void)midi_usb_send_packet(pkt);
            sent++;
        }
    }
    return sent;
}

int midi_usb_recv_bytes(uint8_t *buf, uint32_t max_len) {
    if (!buf || max_len == 0) return 0;
    uint32_t got = 0;
    while (got + 3U <= max_len) {
        uint32_t pkt = 0;
        if (midi_usb_recv_packet(&pkt) != 1) break;
        uint8_t n = usb_midi_packet_len(pkt);
        if (n >= 1U) buf[got++] = (uint8_t)((pkt >> 16) & 0xFFU);
        if (n >= 2U) buf[got++] = (uint8_t)((pkt >> 8) & 0xFFU);
        if (n >= 3U) buf[got++] = (uint8_t)(pkt & 0xFFU);
    }
    return (int)got;
}

void midi_get_stats(midi_stats_t *out) {
    midi_ensure_init();
    if (!out) return;
    wb_memset(out, 0, sizeof(*out));
#ifdef PFS3_FREESTANDING
    uint32_t st = pv_r32(KPV_MIDI_BASE + 0x00);
    out->hw_present = (uint8_t)(st & 1U);
    out->usb_hw = (uint8_t)((st >> 1) & 1U);
    out->thru_on = (uint8_t)((st >> 3) & 1U);
    out->loopback_on = (uint8_t)((st >> 4) & 1U);
    out->tx_packets = pv_r32(KPV_MIDI_BASE + 0x20);
    out->rx_packets = pv_r32(KPV_MIDI_BASE + 0x24);
    out->thru_packets = pv_r32(KPV_MIDI_BASE + 0x28);
    pv_w32(KPV_MIDI_BASE + 0x14, k68_pv_buf_to_pa(out->dev_info));
    pv_w32(KPV_MIDI_BASE + 0x18, sizeof(out->dev_info) - 1U);
    pv_w32(KPV_MIDI_BASE + 0x0C, 4U);
    uint32_t n = pv_r32(KPV_MIDI_BASE + 0x1C);
    if (n >= sizeof(out->dev_info)) n = sizeof(out->dev_info) - 1U;
    out->dev_info[n] = '\0';
#else
    out->hw_present = 1U;
    out->usb_hw = 0U;
    out->thru_on = g_host_thru ? 1U : 0U;
    out->loopback_on = g_host_loop ? 1U : 0U;
    out->tx_packets = g_host_tx_cnt;
    out->rx_packets = g_host_rx_cnt;
    out->thru_packets = g_host_thru_cnt;
    wb_snprintf(out->dev_info, sizeof(out->dev_info),
                "host-test|thru=%u|loop=%u", out->thru_on, out->loopback_on);
#endif
}

void midi_send_test_note(uint8_t cable, uint8_t ch, uint8_t note, uint8_t vel) {
    ch &= 0x0FU; note &= 0x7FU; vel &= 0x7FU;
    (void)midi_usb_send_packet(usb_midi_pack_msg(cable, (uint8_t)(0x90U | ch), note, vel));
    (void)midi_usb_send_packet(usb_midi_pack_msg(cable, (uint8_t)(0x80U | ch), note, 0U));
}

void midi_send_test_sysex(uint8_t cable) {
    static const uint8_t sx[6] = { 0xF0U, 0x7DU, 0x41U, 0x4DU, 0x49U, 0xF7U };
    (void)midi_usb_send_bytes(cable, sx, 6U);
}

/* ==================== Prefs Persistence ==================== */

void midi_prefs_get(midi_prefs_t *out) {
    midi_ensure_init();
    if (out) *out = g_midi_prefs;
}

void midi_prefs_set(const midi_prefs_t *in) {
    midi_ensure_init();
    if (!in) return;
    g_midi_prefs = *in;
    g_midi_prefs.in_cable &= 0x0FU;
    g_midi_prefs.out_cable &= 0x0FU;
    if (g_midi_prefs.synth_volume > 100U) g_midi_prefs.synth_volume = 100U;
    midi_set_thru(g_midi_prefs.thru_enable != 0U);
    midi_set_loopback(g_midi_prefs.loopback_enable != 0U);
}

static int midi_load_path(const char *path) {
    UBYTE *buf = NULL;
    ULONG len = 0;
    if (wb_file_read_all(path, &buf, &len) != 0 || !buf) return -1;
    if (len == sizeof(midi_prefs_t)) {
        midi_prefs_t p;
        wb_memcpy(&p, buf, sizeof(p));
        midi_prefs_set(&p);
        wb_free(buf);
        return 0;
    }
    wb_free(buf);
    return -1;
}

int midi_prefs_load(void) {
    midi_ensure_init();
    if (midi_load_path("ENV:Sys/midi.prefs") == 0) return 0;
    if (midi_load_path("ENVARC:Sys/midi.prefs") == 0) return 0;
    return -1;
}

int midi_prefs_save(BOOL save_envarc) {
    midi_ensure_init();
    int rc = wb_file_write_all("ENV:Sys/midi.prefs", (const UBYTE *)&g_midi_prefs, sizeof(g_midi_prefs));
    if (save_envarc) {
        (void)wb_file_write_all("ENVARC:Sys/midi.prefs", (const UBYTE *)&g_midi_prefs, sizeof(g_midi_prefs));
    }
    return rc;
}

/* ==================== midi.device v40.1 Exec Dispatcher ==================== */

LONG midi_dev_dispatch(struct IORequest *ior) {
    midi_ensure_init();
    if (!ior) return -1;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    io->io_Error = 0;
    io->io_Actual = 0;

    switch (ior->io_Command) {
        case CMD_RESET:
        case CMD_CLEAR:
        case CMD_FLUSH:
            midi_reset_hw();
            return 0;
        case CMD_WRITE:
            if (io->io_Data && io->io_Length > 0) {
                (void)midi_usb_send_bytes(g_midi_prefs.out_cable, (const uint8_t *)io->io_Data, io->io_Length);
                io->io_Actual = io->io_Length;
            }
            return 0;
        case CMD_READ:
            if (io->io_Data && io->io_Length > 0) {
                int got = midi_usb_recv_bytes((uint8_t *)io->io_Data, io->io_Length);
                io->io_Actual = (got > 0) ? (ULONG)got : 0U;
            }
            return 0;
        case MIDI_CMD_GETINFO:
            if (io->io_Data && io->io_Length > 0) {
                midi_stats_t st;
                midi_get_stats(&st);
                size_t n = wb_strlen(st.dev_info);
                if (n + 1U > io->io_Length) n = io->io_Length - 1U;
                wb_memcpy(io->io_Data, st.dev_info, n);
                ((char *)io->io_Data)[n] = '\0';
                io->io_Actual = (ULONG)n;
            }
            return 0;
        case MIDI_CMD_SETTHRU:
            midi_set_thru(io->io_Offset != 0U);
            return 0;
        case MIDI_CMD_SETLOOPBACK:
            midi_set_loopback(io->io_Offset != 0U);
            return 0;
        case MIDI_CMD_GETSTATS:
            if (io->io_Data && io->io_Length >= sizeof(midi_stats_t)) {
                midi_get_stats((midi_stats_t *)io->io_Data);
                io->io_Actual = sizeof(midi_stats_t);
            }
            return 0;
        case MIDI_CMD_INJECT:
            (void)midi_usb_inject_rx(io->io_Offset);
            io->io_Actual = 4U;
            return 0;
        case NSCMD_DEVICEQUERY:
            if (!io->io_Data || io->io_Length < 16U) {
                io->io_Error = (BYTE)IOERR_BADLENGTH;
                return IOERR_BADLENGTH;
            }
            {
                static const UWORD cmds[] = {
                    CMD_RESET, CMD_CLEAR, CMD_FLUSH, CMD_READ, CMD_WRITE,
                    MIDI_CMD_GETINFO, MIDI_CMD_SETTHRU, MIDI_CMD_SETLOOPBACK,
                    MIDI_CMD_GETSTATS, MIDI_CMD_INJECT, NSCMD_DEVICEQUERY, 0
                };
                UBYTE *q = (UBYTE *)io->io_Data;
                wb_memset(q, 0, 16);
#ifdef __m68k__
                q[4] = 0; q[5] = 0; q[6] = 0; q[7] = 16;
                q[8] = 0; q[9] = (UBYTE)NSDEVTYPE_UNKNOWN;
                ULONG cp = (ULONG)(uintptr_t)cmds;
                q[12] = (UBYTE)(cp >> 24); q[13] = (UBYTE)(cp >> 16);
                q[14] = (UBYTE)(cp >> 8);  q[15] = (UBYTE)cp;
#else
                ULONG sz = 16, cp = (ULONG)(uintptr_t)cmds;
                UWORD dt = (UWORD)NSDEVTYPE_UNKNOWN;
                wb_memcpy(q + 4, &sz, 4);
                wb_memcpy(q + 8, &dt, 2);
                wb_memcpy(q + 12, &cp, 4);
#endif
                io->io_Actual = 16U;
            }
            return 0;
        default:
            io->io_Error = (BYTE)IOERR_NOCMD;
            return IOERR_NOCMD;
    }
}

/* ==================== CAMD v40.1 Compatibility Layer (34 LVOs) ==================== */

#define CAMD_MAX_CLUSTERS 16
#define CAMD_MAX_NODES    16
#define CAMD_MAX_LINKS    32
#define CAMD_MSG_Q        128
#define CAMD_SX_Q         1024

typedef struct camd_cluster_slot {
    struct MidiCluster cl;
    char name[36];
    BOOL used;
} camd_cluster_slot_t;

typedef struct camd_node_slot {
    struct MidiNode mn;
    char name[36];
    MidiMsg msg_q[CAMD_MSG_Q];
    int msg_h, msg_t;
    UBYTE sx_q[CAMD_SX_Q];
    ULONG sx_h, sx_t;
    UBYTE err_flags;
    BOOL used;
} camd_node_slot_t;

typedef struct camd_link_slot {
    struct MidiLink ml;
    char comment[32];
    int type; /* MLTYPE_Receiver / MLTYPE_Sender */
    BOOL used;
} camd_link_slot_t;

static camd_cluster_slot_t g_camd_clusters[CAMD_MAX_CLUSTERS];
static camd_node_slot_t    g_camd_nodes[CAMD_MAX_NODES];
static camd_link_slot_t    g_camd_links[CAMD_MAX_LINKS];
static BOOL g_camd_inited = FALSE;
static int  g_camd_locks = 0;

static void camd_list_init(struct List *l) {
    l->lh_Head = (struct Node *)&l->lh_Tail;
    l->lh_Tail = NULL;
    l->lh_TailPred = (struct Node *)&l->lh_Head;
}

static void camd_ensure_init(void) {
    midi_ensure_init();
    if (g_camd_inited) return;
    g_camd_inited = TRUE;
    wb_memset(g_camd_clusters, 0, sizeof(g_camd_clusters));
    wb_memset(g_camd_nodes, 0, sizeof(g_camd_nodes));
    wb_memset(g_camd_links, 0, sizeof(g_camd_links));
    static const char *const defs[] = {
        "usbmidi.in.0", "usbmidi.out.0", "usbmidi.thru.0", "in.0", "out.0"
    };
    for (int i = 0; i < 5; i++) {
        camd_cluster_slot_t *cs = &g_camd_clusters[i];
        cs->used = TRUE;
        wb_strncpy(cs->name, defs[i], sizeof(cs->name) - 1);
        cs->cl.mcl_Node.ln_Name = cs->name;
        camd_list_init(&cs->cl.mcl_Receivers);
        camd_list_init(&cs->cl.mcl_Senders);
    }
}

static camd_cluster_slot_t *camd_get_or_create_cluster(const char *name) {
    camd_ensure_init();
    if (!name || !name[0]) name = "usbmidi.out.0";
    for (int i = 0; i < CAMD_MAX_CLUSTERS; i++) {
        if (g_camd_clusters[i].used && wb_stricmp(g_camd_clusters[i].name, name) == 0)
            return &g_camd_clusters[i];
    }
    for (int i = 0; i < CAMD_MAX_CLUSTERS; i++) {
        if (!g_camd_clusters[i].used) {
            camd_cluster_slot_t *cs = &g_camd_clusters[i];
            wb_memset(cs, 0, sizeof(*cs));
            cs->used = TRUE;
            wb_strncpy(cs->name, name, sizeof(cs->name) - 1);
            cs->cl.mcl_Node.ln_Name = cs->name;
            camd_list_init(&cs->cl.mcl_Receivers);
            camd_list_init(&cs->cl.mcl_Senders);
            return cs;
        }
    }
    return NULL;
}

static BOOL camd_cluster_is_usb_out(const char *nm) {
    return nm && (wb_stricmp(nm, "usbmidi.out.0") == 0 || wb_stricmp(nm, "out.0") == 0);
}

static BOOL camd_cluster_is_usb_in(const char *nm) {
    return nm && (wb_stricmp(nm, "usbmidi.in.0") == 0 || wb_stricmp(nm, "in.0") == 0);
}

static void camd_node_push_msg(camd_node_slot_t *ns, ULONG msgdata) {
    int nxt = (ns->msg_h + 1) % CAMD_MSG_Q;
    if (nxt == ns->msg_t) {
        ns->err_flags |= (UBYTE)CMEF_BufferFull;
        return;
    }
    ns->msg_q[ns->msg_h].b[0] = (UBYTE)((msgdata >> 24) & 0xFFU);
    ns->msg_q[ns->msg_h].b[1] = (UBYTE)((msgdata >> 16) & 0xFFU);
    ns->msg_q[ns->msg_h].b[2] = (UBYTE)((msgdata >> 8) & 0xFFU);
    ns->msg_q[ns->msg_h].b[3] = (UBYTE)(msgdata & 0xFFU);
    ns->msg_q[ns->msg_h].l[1] = wb_millis();
    ns->msg_h = nxt;
}

static void camd_node_push_sysex(camd_node_slot_t *ns, const UBYTE *buf, ULONG len) {
    if (len > CAMD_SX_Q - 1U) {
        ns->err_flags |= (UBYTE)CMEF_SysExTooBig;
        return;
    }
    for (ULONG i = 0; i < len; i++) {
        ULONG nxt = (ns->sx_h + 1U) % CAMD_SX_Q;
        if (nxt == ns->sx_t) { ns->err_flags |= (UBYTE)CMEF_SysExFull; break; }
        ns->sx_q[ns->sx_h] = buf[i];
        ns->sx_h = nxt;
    }
}

static void camd_deliver_msg_to_cluster(struct MidiCluster *mc, ULONG msgdata, uint8_t cable) {
    if (!mc) return;
    UBYTE status = (UBYTE)((msgdata >> 24) & 0xFFU);
    UBYTE ch = (UBYTE)(status & 0x0FU);
    BOOL is_chan = (status >= 0x80U && status < 0xF0U);
    for (int i = 0; i < CAMD_MAX_LINKS; i++) {
        camd_link_slot_t *ls = &g_camd_links[i];
        if (!ls->used || ls->type != MLTYPE_Receiver || ls->ml.ml_Location != mc) continue;
        if (is_chan && ls->ml.ml_ChannelMask && !(ls->ml.ml_ChannelMask & (UWORD)(1U << ch))) continue;
        camd_node_slot_t *ns = (camd_node_slot_t *)ls->ml.ml_MidiNode;
        if (ns && ns->used) camd_node_push_msg(ns, msgdata);
    }
    if (camd_cluster_is_usb_out(mc->mcl_Node.ln_Name)) {
        UBYTE d1 = (UBYTE)((msgdata >> 16) & 0xFFU);
        UBYTE d2 = (UBYTE)((msgdata >> 8) & 0xFFU);
        (void)midi_usb_send_packet(usb_midi_pack_msg(cable, status, d1, d2));
    }
}

static void camd_poll_usb_in_to_clusters(void) {
    uint32_t pkt = 0;
    int budget = 32;
    while (budget-- > 0 && midi_usb_recv_packet(&pkt) == 1) {
        uint8_t n = usb_midi_packet_len(pkt);
        uint8_t b0 = (uint8_t)((pkt >> 16) & 0xFFU);
        uint8_t b1 = (uint8_t)((pkt >> 8) & 0xFFU);
        uint8_t b2 = (uint8_t)(pkt & 0xFFU);
        ULONG msg = ((ULONG)b0 << 24) | ((ULONG)(n >= 2U ? b1 : 0U) << 16) |
                    ((ULONG)(n >= 3U ? b2 : 0U) << 8) | (ULONG)((pkt >> 28) & 0x0FU);
        for (int i = 0; i < CAMD_MAX_LINKS; i++) {
            camd_link_slot_t *ls = &g_camd_links[i];
            if (!ls->used || ls->type != MLTYPE_Receiver || !ls->ml.ml_Location) continue;
            if (camd_cluster_is_usb_in(ls->ml.ml_Location->mcl_Node.ln_Name)) {
                camd_node_slot_t *ns = (camd_node_slot_t *)ls->ml.ml_MidiNode;
                if (ns && ns->used) camd_node_push_msg(ns, msg);
            }
        }
    }
}

APTR LockCAMD(ULONG locknum) {
    (void)locknum;
    camd_ensure_init();
    g_camd_locks++;
    return (APTR)(uintptr_t)g_camd_locks;
}

void UnlockCAMD(APTR lock) {
    (void)lock;
    if (g_camd_locks > 0) g_camd_locks--;
}

static IPTR camd_tag_val(const struct TagItem *tags, ULONG id, IPTR def) {
    const struct TagItem *t = FindTagItem(id, tags);
    return t ? t->ti_Data : def;
}

struct MidiNode *CreateMidiA(const struct TagItem *tags) {
    camd_ensure_init();
    for (int i = 0; i < CAMD_MAX_NODES; i++) {
        if (!g_camd_nodes[i].used) {
            camd_node_slot_t *ns = &g_camd_nodes[i];
            wb_memset(ns, 0, sizeof(*ns));
            ns->used = TRUE;
            const char *nm = (const char *)(uintptr_t)camd_tag_val(tags, MIDI_Name, (IPTR)"midi_client");
            wb_strncpy(ns->name, nm ? nm : "midi_client", sizeof(ns->name) - 1);
            ns->mn.mi_Node.ln_Name = ns->name;
            ns->mn.mi_ClientType = (UWORD)camd_tag_val(tags, MIDI_ClientType, 1U);
            ns->mn.mi_ErrFilter = (UBYTE)camd_tag_val(tags, MIDI_ErrFilter, 0U);
            ns->mn.mi_MsgQueueSize = (ULONG)camd_tag_val(tags, MIDI_MsgQueue, CAMD_MSG_Q);
            ns->mn.mi_SysExQueueSize = (ULONG)camd_tag_val(tags, MIDI_SysExSize, CAMD_SX_Q);
            ns->mn.mi_ReceiveSigBit = (BYTE)camd_tag_val(tags, MIDI_RecvSignal, (IPTR)-1);
            ns->mn.mi_ParticipantSigBit = (BYTE)camd_tag_val(tags, MIDI_PartSignal, (IPTR)-1);
            return &ns->mn;
        }
    }
    return NULL;
}

void DeleteMidi(struct MidiNode *mn) {
    if (!mn) return;
    for (int i = 0; i < CAMD_MAX_LINKS; i++) {
        if (g_camd_links[i].used && g_camd_links[i].ml.ml_MidiNode == mn) {
            RemoveMidiLink(&g_camd_links[i].ml);
        }
    }
    for (int i = 0; i < CAMD_MAX_NODES; i++) {
        if (g_camd_nodes[i].used && &g_camd_nodes[i].mn == mn) {
            g_camd_nodes[i].used = FALSE;
            break;
        }
    }
}

BOOL SetMidiAttrsA(struct MidiNode *mn, const struct TagItem *tags) {
    if (!mn) return FALSE;
    const struct TagItem *t;
    if ((t = FindTagItem(MIDI_ErrFilter, tags)) != NULL) mn->mi_ErrFilter = (UBYTE)t->ti_Data;
    if ((t = FindTagItem(MIDI_ClientType, tags)) != NULL) mn->mi_ClientType = (UWORD)t->ti_Data;
    if ((t = FindTagItem(MIDI_MsgQueue, tags)) != NULL) mn->mi_MsgQueueSize = t->ti_Data;
    if ((t = FindTagItem(MIDI_SysExSize, tags)) != NULL) mn->mi_SysExQueueSize = t->ti_Data;
    return TRUE;
}

ULONG GetMidiAttrsA(struct MidiNode *mn, const struct TagItem *tags) {
    if (!mn || !tags) return 0;
    ULONG cnt = 0;
    const struct TagItem *p = tags;
    struct TagItem *ti;
    while ((ti = NextTagItem((struct TagItem **)&p)) != NULL) {
        if (!ti->ti_Data) continue;
        if (ti->ti_Tag == MIDI_Name) { *(const char **)(uintptr_t)ti->ti_Data = mn->mi_Node.ln_Name; cnt++; }
        else if (ti->ti_Tag == MIDI_MsgQueue) { *(ULONG *)(uintptr_t)ti->ti_Data = mn->mi_MsgQueueSize; cnt++; }
        else if (ti->ti_Tag == MIDI_SysExSize) { *(ULONG *)(uintptr_t)ti->ti_Data = mn->mi_SysExQueueSize; cnt++; }
        else if (ti->ti_Tag == MIDI_ClientType) { *(ULONG *)(uintptr_t)ti->ti_Data = mn->mi_ClientType; cnt++; }
    }
    return cnt;
}

struct MidiNode *NextMidi(struct MidiNode *mn) {
    camd_ensure_init();
    int start = 0;
    if (mn) {
        for (int i = 0; i < CAMD_MAX_NODES; i++) {
            if (g_camd_nodes[i].used && &g_camd_nodes[i].mn == mn) { start = i + 1; break; }
        }
    }
    for (int i = start; i < CAMD_MAX_NODES; i++) if (g_camd_nodes[i].used) return &g_camd_nodes[i].mn;
    return NULL;
}

struct MidiNode *FindMidi(CONST_STRPTR name) {
    camd_ensure_init();
    if (!name) return NULL;
    for (int i = 0; i < CAMD_MAX_NODES; i++) {
        if (g_camd_nodes[i].used && wb_stricmp(g_camd_nodes[i].name, name) == 0) return &g_camd_nodes[i].mn;
    }
    return NULL;
}

void FlushMidi(struct MidiNode *mn) {
    if (!mn) return;
    camd_node_slot_t *ns = (camd_node_slot_t *)mn;
    ns->msg_h = ns->msg_t = 0;
    ns->sx_h = ns->sx_t = 0;
    ns->err_flags = 0;
}

struct MidiLink *AddMidiLinkA(struct MidiNode *mn, LONG type, const struct TagItem *tags) {
    camd_ensure_init();
    if (!mn || (type != MLTYPE_Receiver && type != MLTYPE_Sender)) return NULL;
    const char *loc = (const char *)(uintptr_t)camd_tag_val(tags, MLINK_Location, (IPTR)"usbmidi.out.0");
    camd_cluster_slot_t *cs = camd_get_or_create_cluster(loc);
    if (!cs) return NULL;
    for (int i = 0; i < CAMD_MAX_LINKS; i++) {
        if (!g_camd_links[i].used) {
            camd_link_slot_t *ls = &g_camd_links[i];
            wb_memset(ls, 0, sizeof(*ls));
            ls->used = TRUE;
            ls->type = (int)type;
            ls->ml.ml_MidiNode = mn;
            ls->ml.ml_Location = &cs->cl;
            ls->ml.ml_Flags = (type == MLTYPE_Sender) ? (UBYTE)MLF_Sender : 0U;
            ls->ml.ml_PortID = (UBYTE)camd_tag_val(tags, MLINK_PortID, 0U);
            ls->ml.ml_ChannelMask = (UWORD)camd_tag_val(tags, MLINK_ChannelMask, 0xFFFFU);
            ls->ml.ml_EventTypeMask = camd_tag_val(tags, MLINK_EventMask, CMF_All);
            ls->ml.ml_UserData = (APTR)(uintptr_t)camd_tag_val(tags, MLINK_UserData, 0U);
            const char *cmt = (const char *)(uintptr_t)camd_tag_val(tags, MLINK_Comment, 0U);
            if (cmt) wb_strncpy(ls->comment, cmt, sizeof(ls->comment) - 1);
            ls->ml.ml_ClusterComment = ls->comment;
            cs->cl.mcl_Participants++;
            cs->cl.mcl_PublicParticipants++;
            return &ls->ml;
        }
    }
    return NULL;
}

void RemoveMidiLink(struct MidiLink *ml) {
    if (!ml) return;
    for (int i = 0; i < CAMD_MAX_LINKS; i++) {
        if (g_camd_links[i].used && &g_camd_links[i].ml == ml) {
            if (ml->ml_Location && ml->ml_Location->mcl_Participants > 0) {
                ml->ml_Location->mcl_Participants--;
                ml->ml_Location->mcl_PublicParticipants--;
            }
            g_camd_links[i].used = FALSE;
            return;
        }
    }
}

BOOL SetMidiLinkAttrsA(struct MidiLink *ml, const struct TagItem *tags) {
    if (!ml) return FALSE;
    const struct TagItem *t;
    if ((t = FindTagItem(MLINK_ChannelMask, tags)) != NULL) ml->ml_ChannelMask = (UWORD)t->ti_Data;
    if ((t = FindTagItem(MLINK_EventMask, tags)) != NULL) ml->ml_EventTypeMask = t->ti_Data;
    if ((t = FindTagItem(MLINK_PortID, tags)) != NULL) ml->ml_PortID = (UBYTE)t->ti_Data;
    if ((t = FindTagItem(MLINK_UserData, tags)) != NULL) ml->ml_UserData = (APTR)(uintptr_t)t->ti_Data;
    return TRUE;
}

ULONG GetMidiLinkAttrsA(struct MidiLink *ml, const struct TagItem *tags) {
    if (!ml || !tags) return 0;
    ULONG cnt = 0;
    const struct TagItem *p = tags;
    struct TagItem *ti;
    while ((ti = NextTagItem((struct TagItem **)&p)) != NULL) {
        if (!ti->ti_Data) continue;
        if (ti->ti_Tag == MLINK_ChannelMask) { *(ULONG *)(uintptr_t)ti->ti_Data = ml->ml_ChannelMask; cnt++; }
        else if (ti->ti_Tag == MLINK_EventMask) { *(ULONG *)(uintptr_t)ti->ti_Data = ml->ml_EventTypeMask; cnt++; }
        else if (ti->ti_Tag == MLINK_PortID) { *(ULONG *)(uintptr_t)ti->ti_Data = ml->ml_PortID; cnt++; }
        else if (ti->ti_Tag == MLINK_Location && ml->ml_Location) {
            *(const char **)(uintptr_t)ti->ti_Data = ml->ml_Location->mcl_Node.ln_Name; cnt++;
        }
    }
    return cnt;
}

struct MidiLink *NextClusterLink(struct MidiCluster *mc, struct MidiLink *ml, LONG type) {
    if (!mc) return NULL;
    int start = 0;
    if (ml) {
        for (int i = 0; i < CAMD_MAX_LINKS; i++) {
            if (g_camd_links[i].used && &g_camd_links[i].ml == ml) { start = i + 1; break; }
        }
    }
    for (int i = start; i < CAMD_MAX_LINKS; i++) {
        if (g_camd_links[i].used && g_camd_links[i].type == (int)type && g_camd_links[i].ml.ml_Location == mc)
            return &g_camd_links[i].ml;
    }
    return NULL;
}

struct MidiLink *NextMidiLink(struct MidiNode *mn, struct MidiLink *ml, LONG type) {
    if (!mn) return NULL;
    int start = 0;
    if (ml) {
        for (int i = 0; i < CAMD_MAX_LINKS; i++) {
            if (g_camd_links[i].used && &g_camd_links[i].ml == ml) { start = i + 1; break; }
        }
    }
    for (int i = start; i < CAMD_MAX_LINKS; i++) {
        if (g_camd_links[i].used && g_camd_links[i].type == (int)type && g_camd_links[i].ml.ml_MidiNode == mn)
            return &g_camd_links[i].ml;
    }
    return NULL;
}

BOOL MidiLinkConnected(struct MidiLink *ml) {
    if (!ml || !ml->ml_Location) return FALSE;
    return (ml->ml_Location->mcl_Participants >= 2 ||
            camd_cluster_is_usb_out(ml->ml_Location->mcl_Node.ln_Name) ||
            camd_cluster_is_usb_in(ml->ml_Location->mcl_Node.ln_Name)) ? TRUE : FALSE;
}

struct MidiCluster *NextCluster(struct MidiCluster *mc) {
    camd_ensure_init();
    int start = 0;
    if (mc) {
        for (int i = 0; i < CAMD_MAX_CLUSTERS; i++) {
            if (g_camd_clusters[i].used && &g_camd_clusters[i].cl == mc) { start = i + 1; break; }
        }
    }
    for (int i = start; i < CAMD_MAX_CLUSTERS; i++) if (g_camd_clusters[i].used) return &g_camd_clusters[i].cl;
    return NULL;
}

struct MidiCluster *FindCluster(CONST_STRPTR name) {
    camd_ensure_init();
    if (!name) return NULL;
    for (int i = 0; i < CAMD_MAX_CLUSTERS; i++) {
        if (g_camd_clusters[i].used && wb_stricmp(g_camd_clusters[i].name, name) == 0)
            return &g_camd_clusters[i].cl;
    }
    return NULL;
}

void PutMidi(struct MidiLink *ml, LONG msgdata) {
    if (!ml || !ml->ml_Location) return;
    camd_deliver_msg_to_cluster(ml->ml_Location, (ULONG)msgdata, ml->ml_PortID);
}

BOOL GetMidi(struct MidiNode *mn, MidiMsg *msg) {
    if (!mn || !msg) return FALSE;
    camd_poll_usb_in_to_clusters();
    camd_node_slot_t *ns = (camd_node_slot_t *)mn;
    if (ns->msg_t == ns->msg_h) return FALSE;
    *msg = ns->msg_q[ns->msg_t];
    ns->msg_t = (ns->msg_t + 1) % CAMD_MSG_Q;
    return TRUE;
}

BOOL WaitMidi(struct MidiNode *mn, MidiMsg *msg) {
    return GetMidi(mn, msg);
}

void PutSysEx(struct MidiLink *ml, UBYTE *buffer) {
    if (!ml || !ml->ml_Location || !buffer || buffer[0] != 0xF0U) return;
    ULONG len = 1U;
    while (len < 1024U && buffer[len - 1U] != 0xF7U) len++;
    for (int i = 0; i < CAMD_MAX_LINKS; i++) {
        camd_link_slot_t *ls = &g_camd_links[i];
        if (ls->used && ls->type == MLTYPE_Receiver && ls->ml.ml_Location == ml->ml_Location) {
            camd_node_slot_t *ns = (camd_node_slot_t *)ls->ml.ml_MidiNode;
            if (ns && ns->used) camd_node_push_sysex(ns, buffer, len);
        }
    }
    if (camd_cluster_is_usb_out(ml->ml_Location->mcl_Node.ln_Name)) {
        (void)midi_usb_send_bytes(ml->ml_PortID, buffer, len);
    }
}

ULONG GetSysEx(struct MidiNode *mn, UBYTE *buffer, ULONG length) {
    if (!mn || !buffer || length == 0) return 0;
    camd_node_slot_t *ns = (camd_node_slot_t *)mn;
    ULONG n = 0;
    while (n < length && ns->sx_t != ns->sx_h) {
        UBYTE b = ns->sx_q[ns->sx_t];
        ns->sx_t = (ns->sx_t + 1U) % CAMD_SX_Q;
        buffer[n++] = b;
        if (b == 0xF7U) break;
    }
    return n;
}

ULONG QuerySysEx(struct MidiNode *mn) {
    if (!mn) return 0;
    camd_node_slot_t *ns = (camd_node_slot_t *)mn;
    return (ns->sx_h >= ns->sx_t) ? (ns->sx_h - ns->sx_t) : (CAMD_SX_Q - ns->sx_t + ns->sx_h);
}

void SkipSysEx(struct MidiNode *mn) {
    if (!mn) return;
    camd_node_slot_t *ns = (camd_node_slot_t *)mn;
    ns->sx_t = ns->sx_h;
}

UBYTE GetMidiErr(struct MidiNode *mn) {
    if (!mn) return 0;
    camd_node_slot_t *ns = (camd_node_slot_t *)mn;
    UBYTE e = ns->err_flags;
    ns->err_flags = 0;
    return e;
}

WORD MidiMsgType(MidiMsg *msg) {
    if (!msg) return -1;
    UBYTE st = msg->b[0];
    if (st >= 0xF8U) return 12;
    if (st == 0xF0U) return 14;
    if (st >= 0xF1U) return 13;
    switch (st & 0xF0U) {
        case 0x80U: case 0x90U: return 0;
        case 0xA0U: return 11;
        case 0xB0U: return 3;
        case 0xC0U: return 1;
        case 0xD0U: return 10;
        case 0xE0U: return 2;
        default: return -1;
    }
}

WORD MidiMsgLen(ULONG status) {
    return (WORD)midi_status_expected_len((uint8_t)(status & 0xFFU));
}

void ParseMidi(struct MidiLink *ml, UBYTE *buffer, ULONG length) {
    if (!ml || !buffer || length == 0) return;
    midi_stream_parser_t sp;
    midi_parser_init(&sp, ml->ml_PortID);
    for (ULONG i = 0; i < length; i++) {
        uint32_t pkt = 0;
        if (midi_parser_feed(&sp, buffer[i], &pkt) == 1) {
            uint8_t n = usb_midi_packet_len(pkt);
            if (n >= 1U && n <= 3U && ((pkt >> 24) & 0x0FU) != USB_MIDI_CIN_SYSEX_START) {
                ULONG b0 = (pkt >> 16) & 0xFFU;
                ULONG b1 = (n >= 2U) ? ((pkt >> 8) & 0xFFU) : 0U;
                ULONG b2 = (n >= 3U) ? (pkt & 0xFFU) : 0U;
                ULONG msg = (b0 << 24) | (b1 << 16) | (b2 << 8) | ml->ml_PortID;
                PutMidi(ml, (LONG)msg);
            }
        }
    }
}

struct MidiDeviceData *OpenMidiDevice(UBYTE *name) {
    (void)name;
    camd_ensure_init();
    return (struct MidiDeviceData *)(uintptr_t)1U;
}
void CloseMidiDevice(struct MidiDeviceData *mdd) { (void)mdd; }
int  RethinkCAMD(void) { return 0; }
void StartClusterNotify(struct ClusterNotifyNode *node) { (void)node; }
void EndClusterNotify(struct ClusterNotifyNode *node) { (void)node; }

/* ==================== Standard MIDI File (SMF / RMID) Parser & Integer GM Synth ==================== */

/* Integer note-to-Hz*16 table for MIDI notes 0..127 (A4=69 -> 440.0 Hz = 7040) */
static const uint32_t g_midi_hz16[128] = {
    131,139,147,156,165,175,185,196,208,220,233,247,
    262,277,294,311,330,349,370,392,415,440,466,494,
    523,554,587,622,659,698,740,784,831,880,932,988,
    1047,1109,1175,1245,1319,1397,1480,1568,1661,1760,1865,1976,
    2093,2217,2349,2489,2637,2794,2960,3136,3322,3520,3729,3951,
    4186,4435,4699,4978,5274,5588,5920,6272,6645,7040,7459,7902,
    8372,8870,9397,9956,10548,11175,11840,12544,13290,14080,14917,15804,
    16744,17740,18795,19912,21096,22351,23680,25088,26580,28160,29834,31609,
    33488,35479,37589,39824,42192,44701,47359,50175,53159,56320,59669,63217,
    66976,70959,75178,79649,84385,89402,94719,100351,106318,112640,119338,126434,
    133952,141918,150356,159297,168770,178805,189438,200702
};

typedef struct smf_event {
    uint32_t tick;
    uint8_t  status;
    uint8_t  d1;
    uint8_t  d2;
    uint8_t  pad;
} smf_event_t;

#define SMF_MAX_EVENTS 1024U
#define SMF_SYNTH_RATE 22050U
#define SMF_MAX_FRAMES (SMF_SYNTH_RATE * 6U)
#define SMF_MAX_VOICES 12

static uint16_t smf_be16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint32_t smf_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint32_t smf_vlq(const uint8_t *d, uint32_t end, uint32_t *pos) {
    uint32_t v = 0;
    for (int i = 0; i < 4 && *pos < end; i++) {
        uint8_t b = d[(*pos)++];
        v = (v << 7) | (uint32_t)(b & 0x7FU);
        if (!(b & 0x80U)) break;
    }
    return v;
}

static const uint8_t *smf_unwrap(const uint8_t *data, uint32_t len, uint32_t *out_len) {
    if (len >= 20U && wb_memcmp(data, "RIFF", 4) == 0 && wb_memcmp(data + 8, "RMID", 4) == 0) {
        uint32_t p = 12U;
        while (p + 8U <= len) {
            uint32_t csz = (uint32_t)data[p + 4] | ((uint32_t)data[p + 5] << 8) |
                           ((uint32_t)data[p + 6] << 16) | ((uint32_t)data[p + 7] << 24);
            if (wb_memcmp(data + p, "data", 4) == 0 && p + 8U + csz <= len) {
                *out_len = csz;
                return data + p + 8U;
            }
            p += 8U + csz + (csz & 1U);
        }
    }
    *out_len = len;
    return data;
}

static int smf_parse(const uint8_t *raw, uint32_t raw_len,
                     uint16_t *fmt_out, uint16_t *ntrks_out, uint16_t *div_out,
                     uint32_t *tempo_us_out, char *title_out, size_t title_sz,
                     smf_event_t *evs, uint32_t max_evs, uint32_t *ev_cnt_out,
                     uint32_t *total_events_out) {
    uint32_t len = 0;
    const uint8_t *d = smf_unwrap(raw, raw_len, &len);
    if (!d || len < 14U || wb_memcmp(d, "MThd", 4) != 0) return -1;
    uint32_t hlen = smf_be32(d + 4);
    if (hlen < 6U || 8U + hlen > len) return -1;
    uint16_t fmt = smf_be16(d + 8);
    uint16_t ntrks = smf_be16(d + 10);
    uint16_t div = smf_be16(d + 12);
    if (div == 0U) div = 480U;
    uint32_t tempo_us = 500000U; /* 120 BPM */
    uint32_t ev_cnt = 0, total_evs = 0;
    if (title_out && title_sz) title_out[0] = '\0';

    uint32_t pos = 8U + hlen;
    for (uint16_t t = 0; t < ntrks && pos + 8U <= len; t++) {
        if (wb_memcmp(d + pos, "MTrk", 4) != 0) break;
        uint32_t tlen = smf_be32(d + pos + 4);
        pos += 8U;
        uint32_t tend = (pos + tlen <= len) ? (pos + tlen) : len;
        uint32_t tick = 0;
        uint8_t running = 0;

        while (pos < tend) {
            tick += smf_vlq(d, tend, &pos);
            if (pos >= tend) break;
            uint8_t b = d[pos++];
            if (b == 0xFFU) {
                if (pos >= tend) break;
                uint8_t mtype = d[pos++];
                uint32_t mlen = smf_vlq(d, tend, &pos);
                if (pos + mlen > tend) break;
                if (mtype == 0x51U && mlen == 3U) {
                    tempo_us = ((uint32_t)d[pos] << 16) | ((uint32_t)d[pos + 1] << 8) | d[pos + 2];
                    if (tempo_us == 0U) tempo_us = 500000U;
                } else if (mtype == 0x03U && title_out && title_sz && !title_out[0]) {
                    size_t cp = (mlen < title_sz - 1U) ? mlen : (title_sz - 1U);
                    wb_memcpy(title_out, d + pos, cp);
                    title_out[cp] = '\0';
                }
                pos += mlen;
                continue;
            }
            if (b == 0xF0U || b == 0xF7U) {
                uint32_t slen = smf_vlq(d, tend, &pos);
                if (pos + slen > tend) break;
                pos += slen;
                continue;
            }
            uint8_t status, d1, d2 = 0;
            if (b & 0x80U) {
                status = b;
                running = b;
                if (pos >= tend) break;
                d1 = d[pos++];
            } else {
                if (!running) break;
                status = running;
                d1 = b;
            }
            uint8_t elen = midi_status_expected_len(status);
            if (elen >= 3U) {
                if (pos >= tend) break;
                d2 = d[pos++];
            }
            total_evs++;
            if (evs && ev_cnt < max_evs) {
                evs[ev_cnt].tick = tick;
                evs[ev_cnt].status = status;
                evs[ev_cnt].d1 = d1;
                evs[ev_cnt].d2 = d2;
                evs[ev_cnt].pad = 0;
                ev_cnt++;
            }
        }
        pos = tend;
    }

    /* Insertion sort events by tick (small <=1024 array, zero recursion/stack) */
    if (evs && ev_cnt > 1U) {
        for (uint32_t i = 1; i < ev_cnt; i++) {
            smf_event_t key = evs[i];
            int j = (int)i - 1;
            while (j >= 0 && evs[j].tick > key.tick) {
                evs[j + 1] = evs[j];
                j--;
            }
            evs[j + 1] = key;
        }
    }

    if (fmt_out) *fmt_out = fmt;
    if (ntrks_out) *ntrks_out = ntrks;
    if (div_out) *div_out = div;
    if (tempo_us_out) *tempo_us_out = tempo_us;
    if (ev_cnt_out) *ev_cnt_out = ev_cnt;
    if (total_events_out) *total_events_out = total_evs;
    return 0;
}

typedef struct gm_voice {
    BOOL     active;
    uint8_t  ch;
    uint8_t  note;
    uint8_t  prog;
    uint8_t  vel;
    uint32_t phase;
    uint32_t inc;
    uint32_t age;
    BOOL     releasing;
    uint32_t rel_age;
} gm_voice_t;

static int32_t gm_wave(gm_voice_t *v, uint32_t *lfsr) {
    uint32_t p = v->phase & 0xFFFFU;
    if (v->ch == 9U) { /* Ch 10 percussion noise burst */
        uint32_t l = *lfsr;
        l = (l >> 1) ^ (-(int32_t)(l & 1U) & 0xD0000001U);
        *lfsr = l;
        return ((int32_t)(l & 0x7FFFU) - 16384) / 2;
    }
    uint8_t fam = (uint8_t)(v->prog / 16U);
    if (fam == 1U || fam == 3U) { /* Organ / Strings: warm saw+tri blend */
        int32_t tri = (p < 0x8000U) ? ((int32_t)p - 16384) : (49152 - (int32_t)p);
        int32_t saw = (int32_t)p - 32768;
        return (tri * 2 + saw) / 6;
    }
    if (fam == 5U) { /* Lead: bright square/tri */
        return (p < 0x8000U) ? 8192 : -8192;
    }
    /* Piano/Bass/default: triangle + harmonic */
    int32_t tri = (p < 0x8000U) ? ((int32_t)p - 16384) : (49152 - (int32_t)p);
    return tri / 2;
}

int dt_decode_midi(const UBYTE *data, ULONG len, struct dt_object *out) {
    if (!data || len < 14U || !out) return -1;
    smf_event_t *evs = (smf_event_t *)wb_zalloc(sizeof(smf_event_t) * SMF_MAX_EVENTS);
    if (!evs) return -1;

    uint16_t fmt = 0, ntrks = 0, div = 480;
    uint32_t tempo_us = 500000U, ev_cnt = 0, total_evs = 0;
    char title[64];
    title[0] = '\0';

    if (smf_parse(data, len, &fmt, &ntrks, &div, &tempo_us, title, sizeof(title),
                  evs, SMF_MAX_EVENTS, &ev_cnt, &total_evs) != 0) {
        wb_free(evs);
        return -1;
    }

    uint32_t bpm = (tempo_us > 0U) ? (60000000U / tempo_us) : 120U;
    uint32_t max_tick = ev_cnt ? evs[ev_cnt - 1U].tick : 0U;
    uint32_t ticks_per_sec = (uint32_t)(((uint64_t)div * 1000000ULL) / (uint64_t)(tempo_us ? tempo_us : 500000U));
    if (ticks_per_sec == 0U) ticks_per_sec = 960U;
    uint32_t dur_ms = (uint32_t)(((uint64_t)max_tick * 1000ULL) / (uint64_t)ticks_per_sec) + 350U;
    uint32_t frames = (uint32_t)(((uint64_t)dur_ms * (uint64_t)SMF_SYNTH_RATE) / 1000ULL);
    if (frames < SMF_SYNTH_RATE / 4U) frames = SMF_SYNTH_RATE / 4U;
    if (frames > SMF_MAX_FRAMES) frames = SMF_MAX_FRAMES;

    int16_t *pcm = (int16_t *)wb_zalloc((size_t)frames * 4U);
    if (pcm) {
        gm_voice_t voices[SMF_MAX_VOICES];
        uint8_t ch_prog[16];
        wb_memset(voices, 0, sizeof(voices));
        wb_memset(ch_prog, 0, sizeof(ch_prog));
        uint32_t ei = 0;
        uint32_t lfsr = 0xACE1U;
        uint32_t vol_pct = g_midi_prefs.synth_volume ? g_midi_prefs.synth_volume : 85U;

        for (uint32_t f = 0; f < frames; f++) {
            uint32_t cur_tick = (uint32_t)(((uint64_t)f * (uint64_t)ticks_per_sec) / (uint64_t)SMF_SYNTH_RATE);
            while (ei < ev_cnt && evs[ei].tick <= cur_tick) {
                uint8_t st = evs[ei].status;
                uint8_t tp = (uint8_t)(st & 0xF0U);
                uint8_t ch = (uint8_t)(st & 0x0FU);
                uint8_t d1 = evs[ei].d1;
                uint8_t d2 = evs[ei].d2;
                ei++;
                if (tp == 0xC0U) {
                    ch_prog[ch] = d1;
                } else if (tp == 0x90U && d2 > 0U) {
                    int slot = 0;
                    uint32_t oldest = 0;
                    for (int v = 0; v < SMF_MAX_VOICES; v++) {
                        if (!voices[v].active) { slot = v; break; }
                        if (voices[v].age >= oldest) { oldest = voices[v].age; slot = v; }
                    }
                    voices[slot].active = TRUE;
                    voices[slot].ch = ch;
                    voices[slot].note = (uint8_t)(d1 & 0x7FU);
                    voices[slot].prog = ch_prog[ch];
                    voices[slot].vel = d2;
                    voices[slot].phase = 0;
                    voices[slot].age = 0;
                    voices[slot].releasing = FALSE;
                    voices[slot].rel_age = 0;
                    voices[slot].inc = (uint32_t)(((uint64_t)g_midi_hz16[d1 & 0x7FU] * 4096ULL) / (uint64_t)SMF_SYNTH_RATE);
                } else if (tp == 0x80U || (tp == 0x90U && d2 == 0U)) {
                    for (int v = 0; v < SMF_MAX_VOICES; v++) {
                        if (voices[v].active && voices[v].ch == ch && voices[v].note == (d1 & 0x7FU)) {
                            voices[v].releasing = TRUE;
                            voices[v].rel_age = 0;
                        }
                    }
                }
            }
            int32_t acc_l = 0, acc_r = 0;
            for (int v = 0; v < SMF_MAX_VOICES; v++) {
                if (!voices[v].active) continue;
                gm_voice_t *vc = &voices[v];
                int32_t w = gm_wave(vc, &lfsr);
                vc->phase += vc->inc;
                vc->age++;
                int32_t env = 255;
                if (vc->age < 120U) env = (int32_t)((vc->age * 255U) / 120U);
                else if (vc->ch == 9U) env = (vc->age < 1800U) ? (int32_t)(255U - (vc->age * 255U) / 1800U) : 0;
                else if (vc->age > 22000U) env = 0;
                if (vc->releasing) {
                    vc->rel_age++;
                    int32_t r_env = (vc->rel_age < 900U) ? (int32_t)(255U - (vc->rel_age * 255U) / 900U) : 0;
                    if (r_env < env) env = r_env;
                }
                if (env <= 0) { vc->active = FALSE; continue; }
                int32_t s = (w * (int32_t)vc->vel * env) / (127 * 255);
                int32_t pan_l = (vc->ch & 1U) ? 180 : 255;
                int32_t pan_r = (vc->ch & 1U) ? 255 : 180;
                acc_l += (s * pan_l) / 255;
                acc_r += (s * pan_r) / 255;
            }
            acc_l = (acc_l * (int32_t)vol_pct) / 200;
            acc_r = (acc_r * (int32_t)vol_pct) / 200;
            if (acc_l < -32768) acc_l = -32768;
            if (acc_l > 32767) acc_l = 32767;
            if (acc_r < -32768) acc_r = -32768;
            if (acc_r > 32767) acc_r = 32767;
            pcm[f * 2U] = (int16_t)acc_l;
            pcm[f * 2U + 1U] = (int16_t)acc_r;
        }
        dt_pcm16_set(out, pcm, frames, SMF_SYNTH_RATE, 2U, TRUE);
        wb_free(pcm);
    }

    out->dt_GroupID = GID_SOUND;
    out->duration_ms = dur_ms;
    out->midi_format = fmt;
    out->midi_tracks = ntrks;
    out->midi_bpm = (UWORD)bpm;
    out->midi_events = total_evs;
    if (title[0]) wb_strncpy(out->meta_title, title, sizeof(out->meta_title) - 1);
    else wb_strcpy(out->meta_title, "MIDI Sequence");
    wb_snprintf(out->meta_artist, sizeof(out->meta_artist), "SMF%u %utrk %uBPM",
                (unsigned)fmt, (unsigned)ntrks, (unsigned)bpm);
    wb_strcpy(out->audio_codec, "SMF-MIDI");
    out->midi_raw = (UBYTE *)wb_malloc(len);
    if (out->midi_raw) {
        wb_memcpy(out->midi_raw, data, len);
        out->midi_raw_len = len;
    }
    wb_free(evs);
    return 0;
}

int midi_play_smf_to_usb(const UBYTE *data, ULONG len, uint8_t cable, uint32_t *out_events) {
    if (out_events) *out_events = 0U;
    if (!data || len < 14U) return -1;
    smf_event_t *evs = (smf_event_t *)wb_zalloc(sizeof(smf_event_t) * SMF_MAX_EVENTS);
    if (!evs) return -1;
    uint16_t fmt = 0, ntrks = 0, div = 480;
    uint32_t tempo_us = 500000U, ev_cnt = 0, total_evs = 0;
    if (smf_parse(data, len, &fmt, &ntrks, &div, &tempo_us, NULL, 0,
                  evs, SMF_MAX_EVENTS, &ev_cnt, &total_evs) != 0) {
        wb_free(evs);
        return -1;
    }
    for (uint32_t i = 0; i < ev_cnt; i++) {
        uint32_t pkt = usb_midi_pack_msg(cable, evs[i].status, evs[i].d1, evs[i].d2);
        (void)midi_usb_send_packet(pkt);
    }
    if (out_events) *out_events = ev_cnt;
    wb_free(evs);
    return 0;
}

/* ==================== AmigaDOS CLI Handlers ==================== */

#ifdef PFS3_FREESTANDING
#include "workbench_apps.h"

static void midi_tok(const char **p, char *out, size_t cap) {
    while (**p == ' ' || **p == '\t') (*p)++;
    size_t i = 0;
    if (**p == '"') {
        (*p)++;
        while (**p && **p != '"' && i + 1U < cap) out[i++] = *(*p)++;
        if (**p == '"') (*p)++;
    } else {
        while (**p && **p != ' ' && **p != '\t' && i + 1U < cap) out[i++] = *(*p)++;
    }
    out[i] = '\0';
}

int cmd_midictl(const char *args) {
    midi_ensure_init();
    const char *p = args ? args : "";
    char tok[64];
    midi_tok(&p, tok, sizeof(tok));
    if (!tok[0] || k68_stricmp(tok, "STATUS") == 0) {
        midi_stats_t st;
        midi_get_stats(&st);
        kcon_printf("USB-MIDI Status: present=%u usb_hw=%u thru=%u loopback=%u\n",
                    (unsigned)st.hw_present, (unsigned)st.usb_hw,
                    (unsigned)st.thru_on, (unsigned)st.loopback_on);
        kcon_printf("  Counters: TX=%u RX=%u THRU=%u\n",
                    (unsigned)st.tx_packets, (unsigned)st.rx_packets, (unsigned)st.thru_packets);
        kcon_printf("  Device:   %s\n", st.dev_info);
        return 0;
    }
    if (k68_stricmp(tok, "RESET") == 0) {
        midi_reset_hw();
        kcon_puts("MidiCtl: hardware/FIFOs reset.\n");
        return 0;
    }
    if (k68_stricmp(tok, "THRU") == 0) {
        char arg[16]; midi_tok(&p, arg, sizeof(arg));
        BOOL on = (k68_stricmp(arg, "OFF") != 0 && k68_stricmp(arg, "0") != 0);
        midi_set_thru(on);
        kcon_printf("MidiCtl: THRU=%s\n", on ? "ON" : "OFF");
        return 0;
    }
    if (k68_stricmp(tok, "LOOPBACK") == 0) {
        char arg[16]; midi_tok(&p, arg, sizeof(arg));
        BOOL on = (k68_stricmp(arg, "OFF") != 0 && k68_stricmp(arg, "0") != 0);
        midi_set_loopback(on);
        kcon_printf("MidiCtl: LOOPBACK=%s\n", on ? "ON" : "OFF");
        return 0;
    }
    if (k68_stricmp(tok, "NOTE") == 0) {
        char a1[16], a2[16];
        midi_tok(&p, a1, sizeof(a1));
        midi_tok(&p, a2, sizeof(a2));
        uint8_t note = (uint8_t)(a1[0] ? k68_atoi(a1) : 60);
        uint8_t vel = (uint8_t)(a2[0] ? k68_atoi(a2) : 100);
        midi_send_test_note(g_midi_prefs.out_cable, 0U, note, vel);
        kcon_printf("MidiCtl: sent NoteOn/Off note=%u vel=%u cable=%u\n",
                    (unsigned)note, (unsigned)vel, (unsigned)g_midi_prefs.out_cable);
        return 0;
    }
    if (k68_stricmp(tok, "SYSEX") == 0) {
        midi_send_test_sysex(g_midi_prefs.out_cable);
        kcon_puts("MidiCtl: sent 6-byte Universal Test SysEx.\n");
        return 0;
    }
    if (k68_stricmp(tok, "INJECT") == 0) {
        char a1[16], a2[16], a3[16];
        midi_tok(&p, a1, sizeof(a1));
        midi_tok(&p, a2, sizeof(a2));
        midi_tok(&p, a3, sizeof(a3));
        uint8_t st = a1[0] ? (uint8_t)k68_strtol(a1, NULL, 0) : 0x90U;
        uint8_t d1 = a2[0] ? (uint8_t)k68_strtol(a2, NULL, 0) : 60U;
        uint8_t d2 = a3[0] ? (uint8_t)k68_strtol(a3, NULL, 0) : 100U;
        uint32_t pkt = usb_midi_pack_msg(g_midi_prefs.in_cable, st, d1, d2);
        (void)midi_usb_inject_rx(pkt);
        kcon_printf("MidiCtl: injected RX pkt=0x%08x (st=0x%02x d1=%u d2=%u)\n",
                    (unsigned)pkt, (unsigned)st, (unsigned)d1, (unsigned)d2);
        return 0;
    }
    if (k68_stricmp(tok, "CAPTURE") == 0) {
        uint32_t pkts[32];
        uint32_t n = midi_usb_read_tx_capture(pkts, 32U);
        kcon_printf("MidiCtl: captured %u TX packet(s):\n", (unsigned)n);
        for (uint32_t i = 0; i < n; i++) {
            kcon_printf("  [%u] 0x%08x\n", (unsigned)i, (unsigned)pkts[i]);
        }
        return 0;
    }
    kcon_puts("Usage: MidiCtl STATUS|RESET|THRU ON|OFF|LOOPBACK ON|OFF|NOTE <n> <v>|SYSEX|INJECT <st> <d1> <d2>|CAPTURE\n");
    return 0;
}

int cmd_midiplay(const char *args) {
    midi_ensure_init();
    const char *p = args ? args : "";
    char path[160], mode[24];
    midi_tok(&p, path, sizeof(path));
    midi_tok(&p, mode, sizeof(mode));
    if (!path[0]) {
        kcon_puts("Usage: MidiPlay <file.mid> [SYNTH|USB|BOTH]\n");
        return 5;
    }
    UBYTE *buf = NULL;
    ULONG len = 0;
    if (wb_file_read_all(path, &buf, &len) != 0 || !buf) {
        kcon_printf("MidiPlay: cannot open '%s'\n", path);
        return 10;
    }
    BOOL do_usb = (!mode[0] || k68_stricmp(mode, "USB") == 0 || k68_stricmp(mode, "BOTH") == 0);
    BOOL do_syn = (!mode[0] || k68_stricmp(mode, "SYNTH") == 0 || k68_stricmp(mode, "BOTH") == 0);
    uint32_t sent = 0;
    if (do_usb) {
        if (midi_play_smf_to_usb(buf, len, g_midi_prefs.out_cable, &sent) != 0) {
            wb_free(buf);
            kcon_puts("MidiPlay: invalid SMF MIDI file.\n");
            return 10;
        }
    }
    if (do_syn) {
        dt_object_t *dto = dt_open_memory(path, buf, len);
        if (dto) {
            kcon_printf("MidiPlay: %s (%s, %u BPM, %u events, %u ms, usb_pkts=%u)\n",
                        dto->meta_title, dto->meta_artist, (unsigned)dto->midi_bpm,
                        (unsigned)dto->midi_events, (unsigned)dto->duration_ms, (unsigned)sent);
            dt_play_sound(dto);
            DisposeDTObject(dto);
        }
    } else {
        kcon_printf("MidiPlay: streamed %u USB-MIDI event(s) from %s\n", (unsigned)sent, path);
    }
    wb_free(buf);
    return 0;
}

int cmd_midiprefs(const char *args) {
    midi_ensure_init();
    if (wb_desktop_is_running() && (!args || !args[0])) {
        wb_app_prefs_midi();
        return 0;
    }
    midi_stats_t st;
    midi_get_stats(&st);
    kcon_printf("MIDI Prefs: THRU=%s LOOP=%s SYSEX_THRU=%s IN_CABLE=%u OUT_CABLE=%u TX=%u RX=%u THRU_CNT=%u\n",
                g_midi_prefs.thru_enable ? "ON" : "OFF",
                g_midi_prefs.loopback_enable ? "ON" : "OFF",
                g_midi_prefs.sysex_thru ? "ON" : "OFF",
                (unsigned)g_midi_prefs.in_cable, (unsigned)g_midi_prefs.out_cable,
                (unsigned)st.tx_packets, (unsigned)st.rx_packets, (unsigned)st.thru_packets);
    return 0;
}
#endif /* PFS3_FREESTANDING */
