/* Clean-room Aminet I2C_Installer / Sensei compatible i2c.device driver.
 * SYS:Devs/i2c.device (0 B ROM cost).
 * Emulates 3 I2C slave devices:
 *   0x48 (8-bit 0x90/0x91): LM75 temperature sensor (38.5 C = 0x2680)
 *   0x50 (8-bit 0xA0/0xA1): 256-byte AT24C02 EEPROM
 *   0x68 (8-bit 0xD0/0xD1): DS1307 RTC + 56-byte NVRAM
 */
#include "amiga_dev_common.h"

#define I2C_SCAN 0x8010U

typedef struct {
    struct Device   dd;
    struct Library *sysbase;
    struct Unit     unit0;
    /* LM75 @ 0x48 */
    UBYTE lm75_reg;
    UBYTE lm75_cfg;
    UBYTE lm75_thyst[2];
    UBYTE lm75_tos[2];
    /* AT24C02 @ 0x50 */
    UBYTE eeprom_ptr;
    UBYTE eeprom[256];
    /* DS1307 @ 0x68 */
    UBYTE rtc_ptr;
    UBYTE rtc_ram[64];
} i2c_base_t;

static const UWORD g_i2c_cmds[] __attribute__((section(".rodata"))) = {
    CMD_RESET, CMD_READ, CMD_WRITE, I2C_SCAN, NSCMD_DEVICEQUERY, 0
};

static UBYTE to_bcd(ULONG v) {
    ULONG t = v / 10U;
    ULONG o = v - t * 10U;
    return (UBYTE)(((t & 0x0FU) << 4) | (o & 0x0FU));
}

static ULONG i2c_norm_addr(ULONG raw) {
    /* Accept either 7-bit address (0x48, 0x50, 0x68) or 8-bit R/W address (0x90..0xD1). */
    if (raw > 0x7FU) return (raw >> 1) & 0x7FU;
    return raw & 0x7FU;
}

static void i2c_refresh_rtc(i2c_base_t *b) {
    ULONG secs = 0U;
    UBYTE tio[48];
    memset(tio, 0, sizeof(tio));
    ((struct IORequest *)tio)->io_Message.mn_Length = sizeof(tio);
    if (dev_exec_OpenDevice(b->sysbase, "timer.device", 0U, (struct IORequest *)tio, 0U) == 0) {
        ((struct IORequest *)tio)->io_Command = 10U; /* TR_GETSYSTIME */
        ((struct IORequest *)tio)->io_Flags = IOF_QUICK;
        if (dev_exec_DoIO(b->sysbase, (struct IORequest *)tio) == 0) {
            secs = dev_rd32be(tio + 32); /* tv_secs */
        }
        dev_exec_CloseDevice(b->sysbase, (struct IORequest *)tio);
    }
    ULONG tod = secs % 86400U;
    ULONG hh = tod / 3600U;
    ULONG mm = (tod % 3600U) / 60U;
    ULONG ss = tod % 60U;
    ULONG days = secs / 86400U;
    b->rtc_ram[0] = to_bcd(ss);
    b->rtc_ram[1] = to_bcd(mm);
    b->rtc_ram[2] = to_bcd(hh);
    b->rtc_ram[3] = to_bcd(((days + 0U) % 7U) + 1U);
    b->rtc_ram[4] = to_bcd((days % 28U) + 1U);
    b->rtc_ram[5] = to_bcd(((days / 30U) % 12U) + 1U);
    b->rtc_ram[6] = to_bcd((78U + (days / 365U)) % 100U);
    b->rtc_ram[7] = 0x10U;
}

struct Device *i2c_init(struct Device *dev, BPTR seglist, struct Library *sysbase) {
    (void)seglist;
    i2c_base_t *b = (i2c_base_t *)dev;
    b->sysbase = sysbase;
    dev_init_unit(&b->unit0, dev->dd_Library.lib_Node.ln_Name);
    b->lm75_reg = 0U;
    b->lm75_cfg = 0U;
    b->lm75_thyst[0] = 0x4BU; b->lm75_thyst[1] = 0x00U; /* 75 C */
    b->lm75_tos[0]   = 0x50U; b->lm75_tos[1]   = 0x00U; /* 80 C */
    b->eeprom_ptr = 0U;
    memset(b->eeprom, 0, sizeof(b->eeprom));
    b->rtc_ptr = 0U;
    memset(b->rtc_ram, 0, sizeof(b->rtc_ram));
    dev->dd_Library.lib_Version = 45;
    dev->dd_Library.lib_Revision = 1;
    return dev;
}

LONG i2c_open(struct Device *dev, struct IORequest *ior, ULONG unit, ULONG flags) {
    (void)unit; (void)flags;
    i2c_base_t *b = (i2c_base_t *)dev;
    b->unit0.unit_OpenCnt++;
    dev->dd_Library.lib_OpenCnt++;
    ior->io_Device = dev;
    ior->io_Unit = &b->unit0;
    ior->io_Error = 0;
    return 0;
}

LONG i2c_close(struct Device *dev, struct IORequest *ior) {
    (void)ior;
    i2c_base_t *b = (i2c_base_t *)dev;
    if (b->unit0.unit_OpenCnt > 0U) b->unit0.unit_OpenCnt--;
    if (dev->dd_Library.lib_OpenCnt > 0U) dev->dd_Library.lib_OpenCnt--;
    return 0;
}

void i2c_beginio(struct Device *dev, struct IORequest *ior) {
    i2c_base_t *b = (i2c_base_t *)dev;
    struct IOStdReq *io = (struct IOStdReq *)ior;
    ULONG addr = i2c_norm_addr(io->io_Offset);
    ior->io_Error = 0;

    switch (ior->io_Command) {
        case NSCMD_DEVICEQUERY:
            dev_fill_nsd_query(io, NSDEVTYPE_UNKNOWN, g_i2c_cmds);
            break;
        case CMD_RESET:
            b->lm75_reg = 0U;
            b->eeprom_ptr = 0U;
            b->rtc_ptr = 0U;
            io->io_Actual = 0U;
            break;
        case I2C_SCAN: {
            if (!io->io_Data || io->io_Length < 3U) {
                ior->io_Error = (BYTE)IOERR_BADLENGTH;
                break;
            }
            UBYTE *dst = (UBYTE *)io->io_Data;
            dst[0] = 0x48U;
            dst[1] = 0x50U;
            dst[2] = 0x68U;
            io->io_Actual = 3U;
            break;
        }
        case CMD_WRITE: {
            const UBYTE *src = (const UBYTE *)io->io_Data;
            ULONG len = io->io_Length;
            if (!src && len > 0U) { ior->io_Error = (BYTE)IOERR_BADADDRESS; break; }
            if (addr == 0x48U) {
                if (len >= 1U) b->lm75_reg = src[0] & 0x03U;
                if (b->lm75_reg == 1U && len >= 2U) b->lm75_cfg = src[1];
                else if (b->lm75_reg == 2U && len >= 3U) { b->lm75_thyst[0] = src[1]; b->lm75_thyst[1] = src[2]; }
                else if (b->lm75_reg == 3U && len >= 3U) { b->lm75_tos[0] = src[1]; b->lm75_tos[1] = src[2]; }
                io->io_Actual = len;
            } else if (addr == 0x50U) {
                if (len >= 1U) {
                    b->eeprom_ptr = src[0];
                    for (ULONG i = 1U; i < len; i++) {
                        b->eeprom[b->eeprom_ptr++] = src[i];
                    }
                }
                io->io_Actual = len;
            } else if (addr == 0x68U) {
                if (len >= 1U) {
                    b->rtc_ptr = src[0] & 0x3FU;
                    for (ULONG i = 1U; i < len; i++) {
                        if (b->rtc_ptr >= 8U) b->rtc_ram[b->rtc_ptr] = src[i];
                        b->rtc_ptr = (UBYTE)((b->rtc_ptr + 1U) & 0x3FU);
                    }
                }
                io->io_Actual = len;
            } else {
                ior->io_Error = (BYTE)IOERR_OPENFAIL;
                io->io_Actual = 0U;
            }
            break;
        }
        case CMD_READ: {
            UBYTE *dst = (UBYTE *)io->io_Data;
            ULONG len = io->io_Length;
            if (!dst && len > 0U) { ior->io_Error = (BYTE)IOERR_BADADDRESS; break; }
            if (addr == 0x48U) {
                UBYTE val[2] = { 0x26U, 0x80U }; /* 38.5 C */
                if (b->lm75_reg == 1U) { val[0] = b->lm75_cfg; val[1] = b->lm75_cfg; }
                else if (b->lm75_reg == 2U) { val[0] = b->lm75_thyst[0]; val[1] = b->lm75_thyst[1]; }
                else if (b->lm75_reg == 3U) { val[0] = b->lm75_tos[0]; val[1] = b->lm75_tos[1]; }
                for (ULONG i = 0U; i < len; i++) dst[i] = val[i & 1U];
                io->io_Actual = len;
            } else if (addr == 0x50U) {
                for (ULONG i = 0U; i < len; i++) dst[i] = b->eeprom[b->eeprom_ptr++];
                io->io_Actual = len;
            } else if (addr == 0x68U) {
                i2c_refresh_rtc(b);
                for (ULONG i = 0U; i < len; i++) {
                    dst[i] = b->rtc_ram[b->rtc_ptr];
                    b->rtc_ptr = (UBYTE)((b->rtc_ptr + 1U) & 0x3FU);
                }
                io->io_Actual = len;
            } else {
                ior->io_Error = (BYTE)IOERR_OPENFAIL;
                io->io_Actual = 0U;
            }
            break;
        }
        default:
            ior->io_Error = (BYTE)IOERR_NOCMD;
            break;
    }
    dev_reply_if_async(b->sysbase, ior);
}

LONG i2c_abortio(struct Device *dev, struct IORequest *ior) {
    (void)dev;
    if (ior) ior->io_Error = (BYTE)IOERR_ABORTED;
    return 0;
}

AMIGA_DEV_BASE_STUBS(i2c, i2c_init, i2c_open, i2c_close, i2c_beginio, i2c_abortio)
AMIGA_DEV_ROMTAG(i2c, "i2c.device", "i2c 45.1 (AmI x64 LM75/AT24C02/DS1307)", 45, sizeof(i2c_base_t))
