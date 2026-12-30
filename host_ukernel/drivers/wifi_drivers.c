#include "wifi_drivers.h"
#ifndef WIFI_HOST_TEST
#include "ukernel.h"
#define WIFI_LOG(...) kprintf(__VA_ARGS__)
#define WIFI_MEMSET   kmemset
#define WIFI_MEMCPY   kmemcpy
#define WIFI_STRLEN   kstrlen
#define WIFI_STRCPY_SAFE(dst, src, cap) kstrncpy((dst), (src), (cap) - 1U)
#define WIFI_SNPRINTF ksnprintf
#else
#include <stdio.h>
#include <string.h>
#define WIFI_LOG(...) do { printf(__VA_ARGS__); } while (0)
#define WIFI_MEMSET   memset
#define WIFI_MEMCPY   memcpy
#define WIFI_STRLEN   strlen
#define WIFI_STRCPY_SAFE(dst, src, cap) do { strncpy((dst), (src), (cap) - 1U); (dst)[(cap) - 1U] = '\0'; } while (0)
#define WIFI_SNPRINTF snprintf
#endif

/* Clean-room PCIe/CNVi & USB Wi-Fi Driver Layer.
 * Strictly C11 / MSVC-compatible (zero VLAs, zero GNU attributes). */

static wifi_dev_t g_wifi_devs[WIFI_MAX_DEVS];
static int        g_wifi_count = 0;

static char w_upper(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - ('a' - 'A')) : c;
}

static bool w_strieq(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (w_upper(*a) != w_upper(*b)) return false;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

static uint32_t w_fnv1a_32(const uint8_t *data, size_t len) {
    uint32_t h = 2166136261U;
    for (size_t i = 0; i < len; i++) {
        h ^= data[i];
        h *= 16777619U;
    }
    return h;
}

static uint32_t w_rd32le(const uint8_t *p) {
    return  (uint32_t)p[0]        | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* ==================== PCI Wi-Fi Hardware Database ==================== */
typedef struct {
    uint16_t          vid;
    uint16_t          did;      /* 0x0000 = vendor wildcard */
    uint16_t          sub_vid;  /* 0x0000 = subsystem wildcard */
    uint16_t          sub_did;  /* 0x0000 = subsystem wildcard */
    wifi_drv_family_t family;
    uint32_t          caps;
    const char       *name;
    const char       *fw_name;
} pci_wifi_entry_t;

#define CAP_WPA12 (WIFI_CAP_WPA1_TKIP | WIFI_CAP_WPA2_CCMP)
#define CAP_AX_CNVI (CAP_WPA12 | WIFI_CAP_80211AC | WIFI_CAP_80211AX | WIFI_CAP_160MHZ | WIFI_CAP_CNVI)
#define CAP_AX      (CAP_WPA12 | WIFI_CAP_80211AC | WIFI_CAP_80211AX | WIFI_CAP_160MHZ)
#define CAP_AC      (CAP_WPA12 | WIFI_CAP_80211AC)

static const pci_wifi_entry_t g_pci_wifi_db[] = {
    /* Exact subsystem matches first */
    { 0x8086U, 0x06F0U, 0x8086U, 0x0074U, WIFI_DRV_IWLWIFI_GEN2, CAP_AX_CNVI,
      "Intel(R) Wi-Fi 6 AX201 160MHz", "iwlwifi-QuZ-a0-hr-b0-77.ucode" },

    /* Intel AX201 CNVi variants */
    { 0x8086U, 0x06F0U, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX_CNVI,
      "Intel(R) Wi-Fi 6 AX201 160MHz", "iwlwifi-QuZ-a0-hr-b0-77.ucode" },
    { 0x8086U, 0x02F0U, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX_CNVI,
      "Intel(R) Wi-Fi 6 AX201 160MHz", "iwlwifi-QuZ-a0-hr-b0-77.ucode" },
    { 0x8086U, 0xA0F0U, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX_CNVI,
      "Intel(R) Wi-Fi 6 AX201 160MHz", "iwlwifi-QuZ-a0-hr-b0-77.ucode" },
    { 0x8086U, 0x43F0U, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX_CNVI,
      "Intel(R) Wi-Fi 6 AX201 160MHz", "iwlwifi-QuZ-a0-hr-b0-77.ucode" },
    { 0x8086U, 0x34F0U, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX_CNVI,
      "Intel(R) Wi-Fi 6 AX201 160MHz", "iwlwifi-Qu-c0-hr-b0-77.ucode" },

    /* Intel AX200 / AX210 / AX211 / BE200 */
    { 0x8086U, 0x2723U, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX,
      "Intel Wi-Fi 6 AX200", "iwlwifi-cc-a0-77.ucode" },
    { 0x8086U, 0x2725U, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX,
      "Intel Wi-Fi 6E AX210", "iwlwifi-ty-a0-gf-a0-89.ucode" },
    { 0x8086U, 0x51F0U, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX_CNVI,
      "Intel Wi-Fi 6E AX211", "iwlwifi-so-a0-gf-a0-89.ucode" },
    { 0x8086U, 0x51F1U, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX_CNVI,
      "Intel Wi-Fi 6E AX211", "iwlwifi-so-a0-gf-a0-89.ucode" },
    { 0x8086U, 0x7A70U, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX_CNVI,
      "Intel Wi-Fi 6E AX211", "iwlwifi-so-a0-gf-a0-89.ucode" },
    { 0x8086U, 0x7AF0U, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX_CNVI,
      "Intel Wi-Fi 6E AX211", "iwlwifi-so-a0-gf-a0-89.ucode" },
    { 0x8086U, 0x54F0U, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX_CNVI,
      "Intel Wi-Fi 6E AX211", "iwlwifi-so-a0-gf-a0-89.ucode" },
    { 0x8086U, 0x272BU, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_AX,
      "Intel Wi-Fi 7 BE200", "iwlwifi-gl-c0-fm-c0-94.ucode" },

    /* Intel AC-8265 / AC-9260 / AC-9560 */
    { 0x8086U, 0x24FDU, 0, 0, WIFI_DRV_IWLWIFI_GEN1, CAP_AC,
      "Intel Dual Band Wireless-AC 8265", "iwlwifi-8265-36.ucode" },
    { 0x8086U, 0x9DF0U, 0, 0, WIFI_DRV_IWLWIFI_GEN1, CAP_AC | WIFI_CAP_CNVI,
      "Intel Wireless-AC 9560", "iwlwifi-9000-pu-b0-jf-b0-46.ucode" },
    { 0x8086U, 0xA370U, 0, 0, WIFI_DRV_IWLWIFI_GEN1, CAP_AC | WIFI_CAP_CNVI,
      "Intel Wireless-AC 9560", "iwlwifi-9000-pu-b0-jf-b0-46.ucode" },
    { 0x8086U, 0x31DCU, 0, 0, WIFI_DRV_IWLWIFI_GEN1, CAP_AC | WIFI_CAP_CNVI,
      "Intel Wireless-AC 9560", "iwlwifi-9000-pu-b0-jf-b0-46.ucode" },
    { 0x8086U, 0x2526U, 0, 0, WIFI_DRV_IWLWIFI_GEN1, CAP_AC,
      "Intel Wireless-AC 9260", "iwlwifi-9260-th-b0-jf-b0-46.ucode" },

    /* Qualcomm Atheros (VEN_168C) */
    { 0x168CU, 0x0042U, 0, 0, WIFI_DRV_ATH10K, CAP_AC,
      "Qualcomm Atheros QCA9377", "ath10k/QCA9377/hw1.0/firmware-6.bin" },

    /* Realtek PCIe (VEN_10EC) */
    { 0x10ECU, 0xB822U, 0, 0, WIFI_DRV_RTW88, CAP_AC,
      "Realtek RTL8822BE", "rtw88/rtw8822b_fw.bin" },
    { 0x10ECU, 0xC821U, 0, 0, WIFI_DRV_RTW88, CAP_AC,
      "Realtek RTL8821CE", "rtw88/rtw8821c_fw.bin" },
    { 0x10ECU, 0xC822U, 0, 0, WIFI_DRV_RTW88, CAP_AC,
      "Realtek RTL8822CE", "rtw88/rtw8822c_fw.bin" },
    { 0x10ECU, 0x8852U, 0, 0, WIFI_DRV_RTW88, CAP_AX,
      "Realtek RTL8852AE Wi-Fi 6", "rtw89/rtw8852a_fw.bin" },
    { 0x10ECU, 0xB852U, 0, 0, WIFI_DRV_RTW88, CAP_AX,
      "Realtek RTL8852BE Wi-Fi 6", "rtw89/rtw8852b_fw.bin" },
    { 0x10ECU, 0xC852U, 0, 0, WIFI_DRV_RTW88, CAP_AX,
      "Realtek RTL8852CE Wi-Fi 6E", "rtw89/rtw8852c_fw.bin" },
    { 0x10ECU, 0xA85AU, 0, 0, WIFI_DRV_RTW88, CAP_AX,
      "Realtek RTL8852 Wi-Fi 6/6E", "rtw89/rtw8852a_fw.bin" },
    { 0x10ECU, 0x8922U, 0, 0, WIFI_DRV_RTW88, CAP_AX,
      "Realtek RTL8922AE Wi-Fi 7", "rtw89/rtw8922a_fw.bin" },

    /* MediaTek / AMD RZ (VEN_14C3) */
    { 0x14C3U, 0x0608U, 0, 0, WIFI_DRV_MT76, CAP_AX,
      "AMD RZ608 / MediaTek MT7921 Wi-Fi 6", "mediatek/WIFI_RAM_CODE_MT7961_1.bin" },
    { 0x14C3U, 0x7961U, 0, 0, WIFI_DRV_MT76, CAP_AX,
      "MediaTek MT7921 Wi-Fi 6", "mediatek/WIFI_RAM_CODE_MT7961_1.bin" },
    { 0x14C3U, 0x0616U, 0, 0, WIFI_DRV_MT76, CAP_AX,
      "AMD RZ616 / MediaTek MT7922 Wi-Fi 6E", "mediatek/WIFI_RAM_CODE_MT7922_1.bin" },
    { 0x14C3U, 0x7922U, 0, 0, WIFI_DRV_MT76, CAP_AX,
      "MediaTek MT7922 Wi-Fi 6E", "mediatek/WIFI_RAM_CODE_MT7922_1.bin" },
    { 0x14C3U, 0x7925U, 0, 0, WIFI_DRV_MT76, CAP_AX,
      "AMD RZ717 / MediaTek MT7925 Wi-Fi 7", "mediatek/mt7925/WIFI_RAM_CODE_MT7925_1_1.bin" },
    { 0x14C3U, 0x6639U, 0, 0, WIFI_DRV_MT76, CAP_AX,
      "AMD RZ738 / MediaTek MT7927 Wi-Fi 7", "mediatek/mt7927/WIFI_RAM_CODE_MT6639_2_1.bin" },
    { 0x14C3U, 0x7927U, 0, 0, WIFI_DRV_MT76, CAP_AX,
      "AMD RZ738 / MediaTek MT7927 Wi-Fi 7", "mediatek/mt7927/WIFI_RAM_CODE_MT6639_2_1.bin" },

    /* Qualcomm PCIe (VEN_17CB) */
    { 0x17CBU, 0x1103U, 0, 0, WIFI_DRV_ATH10K, CAP_AX,
      "Qualcomm WCN6855 / AMD Wi-Fi 6E", "ath11k/WCN6855/hw2.0/amss.bin" },
    { 0x17CBU, 0x1107U, 0, 0, WIFI_DRV_ATH10K, CAP_AX,
      "Qualcomm FastConnect 7800 / NCM865 Wi-Fi 7", "ath12k/WCN7850/hw2.0/amss.bin" },

    /* Vendor wildcards (fallback for any CC_0280 / CC_028000 controller) */
    { 0x8086U, 0, 0, 0, WIFI_DRV_IWLWIFI_GEN2, CAP_WPA12, "Intel Wireless 802.11", "iwlwifi-generic.ucode" },
    { 0x168CU, 0, 0, 0, WIFI_DRV_ATH10K,       CAP_WPA12, "Qualcomm Atheros Wi-Fi 802.11", "ath10k/generic.bin" },
    { 0x10ECU, 0, 0, 0, WIFI_DRV_RTW88,        CAP_WPA12, "Realtek Wireless 802.11", "rtw88/generic_fw.bin" },
    { 0x14E4U, 0, 0, 0, WIFI_DRV_BRCMFMAC,     CAP_WPA12, "Broadcom Wireless 802.11", "brcm/brcmfmac-pcie.bin" },
    { 0x1814U, 0, 0, 0, WIFI_DRV_RT2X00_PCI,   CAP_WPA12, "Ralink PCIe Wireless 802.11", "rt2860.bin" },
    { 0x14C3U, 0, 0, 0, WIFI_DRV_MT76,         CAP_WPA12, "MediaTek/AMD RZ Wireless 802.11", "mediatek/generic.bin" },
    { 0x17CBU, 0, 0, 0, WIFI_DRV_ATH10K,       CAP_WPA12, "Qualcomm Wireless 802.11", "ath11k/generic.bin" }
};

/* ==================== USB Wi-Fi Hardware Database ==================== */
typedef struct {
    uint16_t          vid;
    uint16_t          pid;      /* 0x0000 = vendor wildcard */
    wifi_drv_family_t family;
    uint32_t          caps;
    const char       *name;
    const char       *fw_name;
} usb_wifi_entry_t;

static const usb_wifi_entry_t g_usb_wifi_db[] = {
    /* Exact USB adapters */
    { 0x0BDAU, 0x8812U, WIFI_DRV_RTL_USB, CAP_AC,
      "Realtek USB RTL8812AU", "rtlwifi/rtl8812au_fw.bin" },
    { 0x148FU, 0x5370U, WIFI_DRV_RT2800_USB, CAP_WPA12,
      "MediaTek/Ralink RT5370", "rt2870.bin" },

    /* Vendor wildcards */
    { 0x0BDAU, 0, WIFI_DRV_RTL_USB,     CAP_WPA12, "Realtek USB Wireless 802.11", "rtlwifi/generic_usb_fw.bin" },
    { 0x148FU, 0, WIFI_DRV_RT2800_USB,  CAP_WPA12, "Ralink/MediaTek USB Wireless 802.11", "rt2870.bin" },
    { 0x0CF3U, 0, WIFI_DRV_ATH_USB,     CAP_WPA12, "Atheros USB Wireless 802.11", "htc_9271.fw" },
    { 0x04E8U, 0, WIFI_DRV_SAMSUNG_USB, CAP_WPA12, "Samsung USB Wireless 802.11", "samsung_wifi_fw.bin" },
    { 0x04B4U, 0, WIFI_DRV_CYPRESS_USB, CAP_WPA12, "Cypress USB Wireless 802.11", "cyfmac-usb.bin" }
};

bool wifi_lookup_pci(uint16_t vid, uint16_t did,
                     uint16_t sub_vid, uint16_t sub_did,
                     uint8_t rev, uint8_t cls, uint8_t sub, uint8_t prog_if,
                     wifi_chip_desc_t *out) {
    if (!out) return false;
    bool is_wireless_class = (cls == 0x02U && sub == 0x80U);
    if (!is_wireless_class) return false;

    const pci_wifi_entry_t *best = NULL;
    size_t n = sizeof(g_pci_wifi_db) / sizeof(g_pci_wifi_db[0]);
    for (size_t i = 0; i < n; i++) {
        const pci_wifi_entry_t *e = &g_pci_wifi_db[i];
        if (e->vid != vid) continue;
        if (e->did != 0 && e->did != did) continue;
        if (e->sub_vid != 0 && e->sub_vid != sub_vid) continue;
        if (e->sub_did != 0 && e->sub_did != sub_did) continue;
        best = e;
        break; /* Table ordered most-specific first */
    }

    WIFI_MEMSET(out, 0, sizeof(*out));
    out->bus              = WIFI_BUS_PCI;
    out->vendor_id        = vid;
    out->device_id        = did;
    out->subsys_vendor_id = sub_vid;
    out->subsys_id        = sub_did;
    out->rev_id           = rev;
    out->class_code       = cls;
    out->subclass         = sub;
    out->prog_if          = prog_if;
    if (best) {
        out->family  = best->family;
        out->caps    = best->caps;
        out->name    = best->name;
        out->fw_name = best->fw_name;
    } else {
        out->family  = WIFI_DRV_GENERIC;
        out->caps    = CAP_WPA12;
        out->name    = "Generic PCIe Wi-Fi 802.11";
        out->fw_name = "generic-wifi.bin";
    }
    return true;
}

bool wifi_lookup_usb(uint16_t vid, uint16_t pid,
                     uint8_t iface_class, uint8_t iface_sub, uint8_t iface_proto,
                     wifi_chip_desc_t *out) {
    if (!out) return false;
    /* Only consider vendor-specific (0xFF) or wireless (0xE0, excluding BT 0xE0/01/01) interfaces */
    bool is_bt = (iface_class == 0xE0U && iface_sub == 0x01U && iface_proto == 0x01U);
    if (is_bt) return false;
    if (iface_class != 0xFFU && iface_class != 0xE0U && iface_class != 0x00U) return false;

    const usb_wifi_entry_t *best = NULL;
    size_t n = sizeof(g_usb_wifi_db) / sizeof(g_usb_wifi_db[0]);
    for (size_t i = 0; i < n; i++) {
        const usb_wifi_entry_t *e = &g_usb_wifi_db[i];
        if (e->vid != vid) continue;
        if (e->pid != 0 && e->pid != pid) continue;
        best = e;
        break;
    }
    if (!best) return false;

    WIFI_MEMSET(out, 0, sizeof(*out));
    out->bus         = WIFI_BUS_USB;
    out->vendor_id   = vid;
    out->device_id   = pid;
    out->class_code  = iface_class;
    out->subclass    = iface_sub;
    out->prog_if     = iface_proto;
    out->family      = best->family;
    out->caps        = best->caps;
    out->name        = best->name;
    out->fw_name     = best->fw_name;
    return true;
}

void wifi_format_pci_hwid(const wifi_dev_t *d, char *out, size_t cap) {
    if (!d || !out || cap == 0) return;
    if (d->subsys_vendor_id || d->subsys_id) {
        WIFI_SNPRINTF(out, cap, "PCI\\VEN_%04X&DEV_%04X&SUBSYS_%04X%04X&REV_%02X",
                      d->vendor_id, d->device_id,
                      d->subsys_id, d->subsys_vendor_id, d->rev_id);
    } else {
        WIFI_SNPRINTF(out, cap, "PCI\\VEN_%04X&DEV_%04X&REV_%02X",
                      d->vendor_id, d->device_id, d->rev_id);
    }
}

void wifi_format_usb_hwid(const wifi_dev_t *d, char *out, size_t cap) {
    if (!d || !out || cap == 0) return;
    WIFI_SNPRINTF(out, cap, "USB\\VID_%04X&PID_%04X", d->vendor_id, d->device_id);
}

bool wifi_match_compat_id(const wifi_dev_t *d, const char *compat_id) {
    if (!d || !compat_id) return false;
    char buf[64];
    if (d->bus == WIFI_BUS_PCI) {
        WIFI_SNPRINTF(buf, sizeof(buf), "PCI\\VEN_%04X&DEV_%04X&SUBSYS_%04X%04X&REV_%02X",
                      d->vendor_id, d->device_id, d->subsys_id, d->subsys_vendor_id, d->rev_id);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "PCI\\VEN_%04X&DEV_%04X&SUBSYS_%04X%04X&REV_%X",
                      d->vendor_id, d->device_id, d->subsys_id, d->subsys_vendor_id, d->rev_id);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "PCI\\VEN_%04X&DEV_%04X&SUBSYS_%04X%04X",
                      d->vendor_id, d->device_id, d->subsys_id, d->subsys_vendor_id);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "PCI\\VEN_%04X&DEV_%04X&REV_%02X",
                      d->vendor_id, d->device_id, d->rev_id);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "PCI\\VEN_%04X&DEV_%04X",
                      d->vendor_id, d->device_id);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "PCI\\VEN_%04X&DEV_%04X&CC_%02X%02X%02X",
                      d->vendor_id, d->device_id, d->class_code, d->subclass, d->prog_if);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "PCI\\VEN_%04X&DEV_%04X&CC_%02X%02X",
                      d->vendor_id, d->device_id, d->class_code, d->subclass);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "PCI\\VEN_%04X", d->vendor_id);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "VEN_%04X", d->vendor_id);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "PCI\\CC_%02X%02X%02X", d->class_code, d->subclass, d->prog_if);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "PCI\\CC_%02X%02X%02X&DT_9", d->class_code, d->subclass, d->prog_if);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "PCI\\CC_%02X%02X", d->class_code, d->subclass);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "PCI\\CC_%02X%02X&DT_9", d->class_code, d->subclass);
        if (w_strieq(compat_id, buf)) return true;
    } else {
        WIFI_SNPRINTF(buf, sizeof(buf), "USB\\VID_%04X&PID_%04X", d->vendor_id, d->device_id);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "USB\\VID_%04X", d->vendor_id);
        if (w_strieq(compat_id, buf)) return true;
        WIFI_SNPRINTF(buf, sizeof(buf), "VID_%04X", d->vendor_id);
        if (w_strieq(compat_id, buf)) return true;
    }
    return false;
}

/* ==================== Intel iwlwifi MMIO Hardware Probe ==================== */
int wifi_iwl_probe_mmio(wifi_dev_t *dev, wifi_mmio_rd32_fn rd32, wifi_mmio_wr32_fn wr32, void *ctx) {
    if (!dev || !rd32 || !wr32) return -1;
    if (dev->family != WIFI_DRV_IWLWIFI_GEN2 && dev->family != WIFI_DRV_IWLWIFI_GEN1) return -1;

    /* Mask device interrupts before poking HW */
    wr32(ctx, IWL_CSR_INT_MASK, 0x00000000U);

    uint32_t hw_rev = rd32(ctx, IWL_CSR_HW_REV);
    if (hw_rev == 0xFFFFFFFFU || hw_rev == 0x00000000U) {
        return -2; /* BAR0 unresponsive / powered down */
    }
    uint32_t if_cfg = rd32(ctx, IWL_CSR_HW_IF_CONFIG_REG);
    uint32_t rf_id  = rd32(ctx, IWL_CSR_HW_RF_ID);

    /* Request MAC clock ownership */
    uint32_t gp = rd32(ctx, IWL_CSR_GP_CNTRL);
    wr32(ctx, IWL_CSR_GP_CNTRL, gp | IWL_CSR_GP_CNTRL_MAC_ACCESS_REQ);
    gp = rd32(ctx, IWL_CSR_GP_CNTRL);

    dev->hw_rev_reg    = hw_rev;
    dev->hw_if_cfg_reg = if_cfg;
    dev->hw_rf_id_reg  = rf_id;
    dev->gp_cntrl_reg  = gp;
    dev->rfkill_hw     = (gp & IWL_CSR_GP_CNTRL_RFKILL) == 0U;
    dev->state         = dev->fw_loaded ? WIFI_STATE_FW_LOADED : WIFI_STATE_NEEDS_FIRMWARE;
    return 0;
}

/* ==================== Firmware Validation & Loader ==================== */
int wifi_load_firmware(int idx, const uint8_t *blob, size_t len) {
    if (idx < 0 || idx >= g_wifi_count || !blob || len < 16U) return -1;
    wifi_dev_t *d = &g_wifi_devs[idx];

    uint32_t tlv_count = 0;
    if (d->family == WIFI_DRV_IWLWIFI_GEN2 || d->family == WIFI_DRV_IWLWIFI_GEN1) {
        /* Validate Intel iwlwifi TLV .ucode container header:
         * [0..3] zero, [4..7] magic 0x0A4C5749 ("IWL\n"), followed by TLV stream */
        if (len < 64U) return -2;
        uint32_t magic = w_rd32le(blob + 4);
        if (magic != IWL_UCODE_TLV_MAGIC) return -2;
        /* Walk TLV header (type:u32, len:u32) starting after 68-byte human string header */
        size_t off = 68U;
        if (off > len) off = 8U;
        while (off + 8U <= len) {
            uint32_t tlv_len = w_rd32le(blob + off + 4);
            size_t padded = (size_t)tlv_len + ((4U - (tlv_len & 3U)) & 3U);
            if (off + 8U + padded > len) break;
            tlv_count++;
            off += 8U + padded;
        }
        if (tlv_count == 0) return -2;
    }

    d->fw_loaded    = true;
    d->fw_size      = (uint32_t)len;
    d->fw_fnv32     = w_fnv1a_32(blob, len);
    d->fw_tlv_count = tlv_count;
    d->state        = WIFI_STATE_FW_LOADED;
    WIFI_LOG("[WIFI] Loaded firmware for %s (%u bytes, fnv=0x%08x, tlvs=%u)\n",
             d->name, d->fw_size, d->fw_fnv32, d->fw_tlv_count);
    return 0;
}

/* ==================== Registry & Supplicant Binding ==================== */
void wifi_registry_reset(void) {
    WIFI_MEMSET(g_wifi_devs, 0, sizeof(g_wifi_devs));
    g_wifi_count = 0;
}

int wifi_register_pci_info(uint8_t pbus, uint8_t pdev, uint8_t pfunc,
                           uint16_t vid, uint16_t did,
                           uint16_t sub_vid, uint16_t sub_did,
                           uint8_t rev, uint8_t cls, uint8_t sub, uint8_t prog_if,
                           uint64_t bar0_phys) {
    wifi_chip_desc_t desc;
    if (!wifi_lookup_pci(vid, did, sub_vid, sub_did, rev, cls, sub, prog_if, &desc)) return -1;
    if (g_wifi_count >= (int)WIFI_MAX_DEVS) return -1;

    int idx = g_wifi_count++;
    wifi_dev_t *d = &g_wifi_devs[idx];
    WIFI_MEMSET(d, 0, sizeof(*d));
    d->present          = true;
    d->bus              = WIFI_BUS_PCI;
    d->family           = desc.family;
    d->state            = WIFI_STATE_NEEDS_FIRMWARE;
    d->pci_bus          = pbus;
    d->pci_dev          = pdev;
    d->pci_func         = pfunc;
    d->vendor_id        = vid;
    d->device_id        = did;
    d->subsys_vendor_id = sub_vid;
    d->subsys_id        = sub_did;
    d->rev_id           = rev;
    d->class_code       = cls;
    d->subclass         = sub;
    d->prog_if          = prog_if;
    d->bar0_phys        = bar0_phys;
    d->caps             = desc.caps;
    WIFI_STRCPY_SAFE(d->name, desc.name, sizeof(d->name));
    WIFI_STRCPY_SAFE(d->fw_name, desc.fw_name, sizeof(d->fw_name));
    wifi_format_pci_hwid(d, d->hwid, sizeof(d->hwid));
    return idx;
}

int wifi_notify_usb_dev(uint16_t vid, uint16_t pid,
                        uint8_t iface_class, uint8_t iface_sub, uint8_t iface_proto) {
    /* Deduplicate if same VID:PID already registered from another interface */
    for (int i = 0; i < g_wifi_count; i++) {
        if (g_wifi_devs[i].bus == WIFI_BUS_USB &&
            g_wifi_devs[i].vendor_id == vid && g_wifi_devs[i].device_id == pid) {
            return i;
        }
    }
    wifi_chip_desc_t desc;
    if (!wifi_lookup_usb(vid, pid, iface_class, iface_sub, iface_proto, &desc)) return -1;
    if (g_wifi_count >= (int)WIFI_MAX_DEVS) return -1;

    int idx = g_wifi_count++;
    wifi_dev_t *d = &g_wifi_devs[idx];
    WIFI_MEMSET(d, 0, sizeof(*d));
    d->present    = true;
    d->bus        = WIFI_BUS_USB;
    d->family     = desc.family;
    d->state      = WIFI_STATE_NEEDS_FIRMWARE;
    d->vendor_id  = vid;
    d->device_id  = pid;
    d->class_code = iface_class;
    d->subclass   = iface_sub;
    d->prog_if    = iface_proto;
    d->caps       = desc.caps;
    WIFI_STRCPY_SAFE(d->name, desc.name, sizeof(d->name));
    WIFI_STRCPY_SAFE(d->fw_name, desc.fw_name, sizeof(d->fw_name));
    wifi_format_usb_hwid(d, d->hwid, sizeof(d->hwid));
    WIFI_LOG("[WIFI] USB %s (%s) — WPA1/WPA2 ready; needs fw SYS:Devs/Firmware/%s\n",
             d->name, d->hwid, d->fw_name);
    return idx;
}

int wifi_configure_psk(int idx, const char *ssid, const char *passphrase,
                       wpa_proto_t proto, wpa_cipher_t pairwise, wpa_cipher_t group,
                       const uint8_t aa[6], const uint8_t spa[6],
                       const uint8_t snonce[WPA2_NONCE_LEN]) {
    if (idx < 0 || idx >= g_wifi_count || !ssid || !passphrase || !aa || !spa || !snonce) return -1;
    if (proto != WPA_PROTO_WPA1 && proto != WPA_PROTO_WPA2) return -1;
    wifi_dev_t *d = &g_wifi_devs[idx];

    uint8_t pmk[WPA2_PMK_LEN];
    wpa2_derive_pmk(passphrase, ssid, pmk);
    wpa_ctx_init_ex(&d->wpa, proto, pairwise, group, aa, spa, pmk, snonce);
    d->active_proto = proto;
    WIFI_STRCPY_SAFE(d->ssid, ssid, sizeof(d->ssid));
    return 0;
}

int wifi_handle_eapol(int idx, const uint8_t *rx_frame, size_t rx_len,
                      uint8_t *out_reply, size_t out_cap, size_t *out_reply_len) {
    if (idx < 0 || idx >= g_wifi_count) return -1;
    wifi_dev_t *d = &g_wifi_devs[idx];
    int rc = wpa_supplicant_rx_eapol(&d->wpa, rx_frame, rx_len, out_reply, out_cap, out_reply_len);
    if (rc == 0 && d->wpa.state == WPA2_STATE_ESTABLISHED) {
        d->state = WIFI_STATE_CONNECTED;
    }
    return rc;
}

int wifi_dev_count(void) { return g_wifi_count; }

const wifi_dev_t *wifi_get_dev(int idx) {
    return (idx >= 0 && idx < g_wifi_count) ? &g_wifi_devs[idx] : NULL;
}

void wifi_driver_init(void) {
    WIFI_LOG("[WIFI] PCI/USB Wi-Fi subsystem ready (%d adapter(s) detected; WPA1/TKIP + WPA2/CCMP supplicant active).\n",
             g_wifi_count);
}

#ifndef WIFI_HOST_TEST
static uint32_t uk_mmio_rd32(void *ctx, uint32_t off) {
    volatile uint8_t *base = (volatile uint8_t *)ctx;
    return *(volatile uint32_t *)(base + off);
}

static void uk_mmio_wr32(void *ctx, uint32_t off, uint32_t val) {
    volatile uint8_t *base = (volatile uint8_t *)ctx;
    *(volatile uint32_t *)(base + off) = val;
}

int wifi_probe_pci(const pci_dev_t *d) {
    if (!d) return -1;
    int idx = wifi_register_pci_info(d->bus, d->dev, d->func,
                                     d->vendor_id, d->device_id,
                                     d->subsys_vendor_id, d->subsys_id,
                                     d->rev_id, d->class_code, d->subclass, d->prog_if,
                                     d->bar[0]);
    if (idx < 0) return -1;
    wifi_dev_t *wd = &g_wifi_devs[idx];

    if ((wd->family == WIFI_DRV_IWLWIFI_GEN2 || wd->family == WIFI_DRV_IWLWIFI_GEN1) &&
        !d->bar_is_io[0] && d->bar[0] != 0) {
        pci_enable_busmaster(d);
        vmm_map_mmio(d->bar[0], 0x4000ULL);
        int prc = wifi_iwl_probe_mmio(wd, uk_mmio_rd32, uk_mmio_wr32, (void *)(uintptr_t)d->bar[0]);
        if (prc == 0) {
            WIFI_LOG("[WIFI] Probed %s (%02x:%02x.%u %s) hw_rev=0x%08x rf_id=0x%08x rfkill=%s fw=SYS:Devs/Firmware/%s\n",
                     wd->name, d->bus, d->dev, d->func, wd->hwid,
                     wd->hw_rev_reg, wd->hw_rf_id_reg,
                     wd->rfkill_hw ? "BLOCKED" : "OFF", wd->fw_name);
            return idx;
        }
    }
    WIFI_LOG("[WIFI] Detected %s (%02x:%02x.%u %s) — WPA1/WPA2 ready; needs fw SYS:Devs/Firmware/%s\n",
             wd->name, d->bus, d->dev, d->func, wd->hwid, wd->fw_name);
    return idx;
}
#endif
