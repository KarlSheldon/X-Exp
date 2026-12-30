#include "ukernel.h"

#define COM1 0x3F8
static bool g_serial_present = false;

void serial_init(void) {
    if (inb(COM1 + 5) == 0xFF) { g_serial_present = false; return; }
    outb(COM1 + 7, 0xA5);
    if (inb(COM1 + 7) != 0xA5) { g_serial_present = false; return; }
    outb(COM1 + 7, 0x5A);
    if (inb(COM1 + 7) != 0x5A) { g_serial_present = false; return; }
    outb(COM1 + 1, 0x00); /* disable interrupts */
    outb(COM1 + 3, 0x80); /* DLAB on */
    outb(COM1 + 0, 0x01); /* 115200 baud */
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03); /* 8N1 */
    outb(COM1 + 2, 0xC7); /* enable FIFO */
    outb(COM1 + 4, 0x0B); /* RTS/DSR/OUT2 */
    g_serial_present = true;
}

void serial_putc(char c) {
    if (!g_serial_present) return;
    int timeout = 100000;
    while (((inb(COM1 + 5) & 0x20) == 0) && timeout-- > 0) cpu_pause();
    outb(COM1, (uint8_t)c);
}

void serial_puts(const char *s) {
    while (s && *s) {
        if (*s == '\n') serial_putc('\r');
        serial_putc(*s++);
    }
}

int serial_try_getc(void) {
    if (!g_serial_present) return -1;
    uint8_t lsr = inb(COM1 + 5);
    if (lsr == 0xFF || !(lsr & 0x01)) return -1;
    return (int)(uint8_t)inb(COM1);
}

static uint8_t cmos_read(uint8_t reg) {
    outb(0x70, reg);
    io_wait();
    return inb(0x71);
}

static uint8_t bcd_to_bin(uint8_t b) {
    return (uint8_t)((b & 0x0F) + ((b >> 4) * 10));
}

void rtc_read_time(uk_rtc_time_t *out) {
    while (cmos_read(0x0A) & 0x80) cpu_pause();
    uint8_t sec  = cmos_read(0x00);
    uint8_t min  = cmos_read(0x02);
    uint8_t hr   = cmos_read(0x04);
    uint8_t day  = cmos_read(0x07);
    uint8_t mon  = cmos_read(0x08);
    uint8_t yr   = cmos_read(0x09);
    uint8_t regb = cmos_read(0x0B);

    if (!(regb & 0x04)) {
        sec = bcd_to_bin(sec);
        min = bcd_to_bin(min);
        hr  = bcd_to_bin((uint8_t)(hr & 0x7F)) | (hr & 0x80);
        day = bcd_to_bin(day);
        mon = bcd_to_bin(mon);
        yr  = bcd_to_bin(yr);
    }
    if (!(regb & 0x02) && (hr & 0x80)) {
        hr = (uint8_t)(((hr & 0x7F) + 12) % 24);
    }
    out->year   = (uint16_t)(2000 + yr);
    out->month  = mon;
    out->day    = day;
    out->hour   = hr;
    out->minute = min;
    out->second = sec;
}

static int is_leap(int y) {
    return ((y % 4 == 0) && (y % 100 != 0)) || (y % 400 == 0);
}

uint64_t rtc_to_unix_epoch(const uk_rtc_time_t *t) {
    static const int mdays[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    uint64_t days = 0;
    for (int y = 1970; y < (int)t->year; y++) days += is_leap(y) ? 366 : 365;
    for (int m = 1; m < (int)t->month && m <= 12; m++) {
        days += (uint64_t)mdays[m - 1];
        if (m == 2 && is_leap(t->year)) days++;
    }
    if (t->day > 0) days += (uint64_t)(t->day - 1);
    return days * 86400ULL + (uint64_t)t->hour * 3600ULL +
           (uint64_t)t->minute * 60ULL + (uint64_t)t->second;
}
