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

static wifi_ap_t  g_wifi_aps[WIFI_MAX_APS];
static int        g_wifi_ap_count = 0;
static int        g_wifi_last_err = WIFI_ERR_OK;
static char       g_wifi_last_msg[96] = "Wi-Fi ready (no scan run yet).";

static uint8_t w_rssi_to_pct(int8_t dbm) {
    if (dbm >= -50) return 100U;
    if (dbm <= -100) return 0U;
    return (uint8_t)(2 * (dbm + 100));
}

static bool w_memeq6(const uint8_t a[6], const uint8_t b[6]) {
    for (int i = 0; i < 6; i++) if (a[i] != b[i]) return false;
    return true;
}

static void w_set_msg(wifi_dev_t *d, int err, const char *msg) {
    g_wifi_last_err = err;
    WIFI_STRCPY_SAFE(g_wifi_last_msg, msg ? msg : "", sizeof(g_wifi_last_msg));
    if (d) {
        d->last_err = err;
        WIFI_STRCPY_SAFE(d->last_msg, msg ? msg : "", sizeof(d->last_msg));
    }
}

static void w_format_sec_label(wifi_ap_t *ap) {
    if (ap->has_wpa2 && ap->has_wpa1) {
        WIFI_STRCPY_SAFE(ap->sec_label, "WPA/WPA2", sizeof(ap->sec_label));
    } else if (ap->has_wpa2 && ap->has_wpa3) {
        WIFI_STRCPY_SAFE(ap->sec_label, "WPA2/WPA3", sizeof(ap->sec_label));
    } else if (ap->has_wpa2) {
        WIFI_STRCPY_SAFE(ap->sec_label,
                         (ap->pairwise == WPA_CIPHER_TKIP) ? "WPA2-TKIP" : "WPA2-CCMP",
                         sizeof(ap->sec_label));
    } else if (ap->has_wpa1) {
        WIFI_STRCPY_SAFE(ap->sec_label,
                         (ap->pairwise == WPA_CIPHER_CCMP) ? "WPA1-CCMP" : "WPA1-TKIP",
                         sizeof(ap->sec_label));
    } else if (ap->has_wpa3) {
        WIFI_STRCPY_SAFE(ap->sec_label, "WPA3-SAE", sizeof(ap->sec_label));
    } else if (ap->has_wep) {
        WIFI_STRCPY_SAFE(ap->sec_label, "WEP (unsup)", sizeof(ap->sec_label));
    } else {
        WIFI_STRCPY_SAFE(ap->sec_label, "Open", sizeof(ap->sec_label));
    }
}

static void w_sort_aps_desc(void) {
    for (int i = 0; i < g_wifi_ap_count - 1; i++) {
        for (int j = i + 1; j < g_wifi_ap_count; j++) {
            if (g_wifi_aps[j].rssi_dbm > g_wifi_aps[i].rssi_dbm) {
                wifi_ap_t tmp = g_wifi_aps[i];
                g_wifi_aps[i] = g_wifi_aps[j];
                g_wifi_aps[j] = tmp;
            }
        }
    }
}

/* ==================== Registry & Supplicant Binding ==================== */
void wifi_registry_reset(void) {
    WIFI_MEMSET(g_wifi_devs, 0, sizeof(g_wifi_devs));
    WIFI_MEMSET(g_wifi_aps, 0, sizeof(g_wifi_aps));
    g_wifi_count = 0;
    g_wifi_ap_count = 0;
    g_wifi_last_err = WIFI_ERR_OK;
    WIFI_STRCPY_SAFE(g_wifi_last_msg, "Wi-Fi ready.", sizeof(g_wifi_last_msg));
}

int wifi_register_hw_ops(int idx, const wifi_hw_ops_t *ops) {
    if (idx < 0 || idx >= g_wifi_count) return WIFI_ERR_NO_ADAPTER;
    wifi_dev_t *d = &g_wifi_devs[idx];
    if (ops) {
        d->hw_ops = *ops;
        d->has_hw_ops = true;
        if (d->state == WIFI_STATE_FW_LOADED || d->state == WIFI_STATE_NEEDS_FIRMWARE) {
            d->state = WIFI_STATE_READY;
        }
    } else {
        WIFI_MEMSET(&d->hw_ops, 0, sizeof(d->hw_ops));
        d->has_hw_ops = false;
    }
    return WIFI_ERR_OK;
}

void wifi_scan_clear(void) {
    WIFI_MEMSET(g_wifi_aps, 0, sizeof(g_wifi_aps));
    g_wifi_ap_count = 0;
}

int wifi_ingest_beacon(const uint8_t bssid[6], int8_t rssi_dbm, uint16_t cap_info,
                       const uint8_t *ies, size_t ies_len) {
    if (!bssid || (ies_len > 0 && !ies)) return WIFI_ERR_BAD_ARG;
    wpa_beacon_info_t bi;
    if (wpa_parse_beacon_ies(cap_info, ies, ies_len, &bi) != 0) return WIFI_ERR_BAD_ARG;

    int slot = -1;
    for (int i = 0; i < g_wifi_ap_count; i++) {
        if (w_memeq6(g_wifi_aps[i].bssid, bssid)) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        if (g_wifi_ap_count < (int)WIFI_MAX_APS) {
            slot = g_wifi_ap_count++;
        } else {
            /* Replace weakest AP if new signal is stronger */
            int weakest = 0;
            for (int i = 1; i < g_wifi_ap_count; i++) {
                if (g_wifi_aps[i].rssi_dbm < g_wifi_aps[weakest].rssi_dbm) weakest = i;
            }
            if (rssi_dbm <= g_wifi_aps[weakest].rssi_dbm) return -1;
            slot = weakest;
        }
    }

    wifi_ap_t *ap = &g_wifi_aps[slot];
    WIFI_MEMSET(ap, 0, sizeof(*ap));
    WIFI_STRCPY_SAFE(ap->ssid, bi.ssid, sizeof(ap->ssid));
    WIFI_MEMCPY(ap->bssid, bssid, 6);
    ap->channel     = bi.channel;
    ap->rssi_dbm    = rssi_dbm;
    ap->quality_pct = w_rssi_to_pct(rssi_dbm);
    ap->hidden      = bi.hidden;
    ap->has_wpa1    = bi.has_wpa1;
    ap->has_wpa2    = bi.has_wpa2;
    ap->has_wep     = bi.has_wep;
    ap->has_wpa3    = bi.has_wpa3_sae;
    ap->best_proto  = bi.best_proto;
    ap->pairwise    = bi.best_pairwise;
    ap->group       = bi.best_group;
    ap->beacon_caps = cap_info;
    w_format_sec_label(ap);
    w_sort_aps_desc();
    return 0;
}

int wifi_scan_count(void) { return g_wifi_ap_count; }

const wifi_ap_t *wifi_scan_get(int ap_idx) {
    return (ap_idx >= 0 && ap_idx < g_wifi_ap_count) ? &g_wifi_aps[ap_idx] : NULL;
}

int wifi_find_ap_by_ssid(const char *ssid) {
    if (!ssid || !ssid[0]) return -1;
    int best = -1;
    for (int i = 0; i < g_wifi_ap_count; i++) {
        if (w_strieq(g_wifi_aps[i].ssid, ssid)) {
            if (best < 0 || g_wifi_aps[i].rssi_dbm > g_wifi_aps[best].rssi_dbm) {
                best = i;
            }
        }
    }
    return best;
}

int wifi_scan_start(int idx) {
    if (g_wifi_count <= 0) {
        w_set_msg(NULL, WIFI_ERR_NO_ADAPTER, "No Wi-Fi adapter detected (wired Ethernet only).");
        return WIFI_ERR_NO_ADAPTER;
    }
    if (idx < 0 || idx >= g_wifi_count) idx = 0;
    wifi_dev_t *d = &g_wifi_devs[idx];
    if (d->rfkill_hw) {
        w_set_msg(d, WIFI_ERR_RFKILL, "Wi-Fi radio is hardware-disabled (RF-Kill active).");
        return WIFI_ERR_RFKILL;
    }
    if (d->has_hw_ops && d->hw_ops.scan) {
        wifi_scan_clear();
        int rc = d->hw_ops.scan(d->hw_ops.ctx);
        if (rc < 0) {
            w_set_msg(d, WIFI_ERR_UNSUPPORTED_HW, "Wi-Fi scan failed on radio transport.");
            return WIFI_ERR_UNSUPPORTED_HW;
        }
        char msg[96];
        WIFI_SNPRINTF(msg, sizeof(msg), "Scan complete: %d network(s) found.", g_wifi_ap_count);
        w_set_msg(d, WIFI_ERR_OK, msg);
        return g_wifi_ap_count;
    }
    if (!d->fw_loaded) {
        char msg[96];
        WIFI_SNPRINTF(msg, sizeof(msg), "Needs fw SYS:Devs/Firmware/%s", d->fw_name);
        w_set_msg(d, WIFI_ERR_NEEDS_FIRMWARE, msg);
        return WIFI_ERR_NEEDS_FIRMWARE;
    }
    w_set_msg(d, WIFI_ERR_UNSUPPORTED_HW, "Chipset RF scan transport not active for this card.");
    return WIFI_ERR_UNSUPPORTED_HW;
}

int wifi_auto_negotiate(const wifi_ap_t *ap, wifi_sec_mode_t req_mode,
                        wpa_proto_t *out_proto, wpa_cipher_t *out_pw, wpa_cipher_t *out_grp) {
    if (!ap || !out_proto || !out_pw || !out_grp) return WIFI_ERR_BAD_ARG;

    if (req_mode == WIFI_SEC_AUTO || req_mode == WIFI_SEC_WPA_MIXED) {
        if (ap->has_wpa2) {
            *out_proto = WPA_PROTO_WPA2;
            *out_pw    = (ap->pairwise != WPA_CIPHER_NONE) ? ap->pairwise : WPA_CIPHER_CCMP;
            *out_grp   = (ap->group != WPA_CIPHER_NONE) ? ap->group : *out_pw;
            return WIFI_ERR_OK;
        }
        if (ap->has_wpa1) {
            *out_proto = WPA_PROTO_WPA1;
            *out_pw    = (ap->pairwise != WPA_CIPHER_NONE) ? ap->pairwise : WPA_CIPHER_TKIP;
            *out_grp   = (ap->group != WPA_CIPHER_NONE) ? ap->group : *out_pw;
            return WIFI_ERR_OK;
        }
        if (ap->has_wep || ap->has_wpa3) {
            return WIFI_ERR_SEC_MISMATCH;
        }
        *out_proto = WPA_PROTO_OPEN;
        *out_pw    = WPA_CIPHER_NONE;
        *out_grp   = WPA_CIPHER_NONE;
        return WIFI_ERR_OK;
    }

    if (req_mode == WIFI_SEC_WPA2_PSK) {
        if (!ap->has_wpa2) return WIFI_ERR_SEC_MISMATCH;
        *out_proto = WPA_PROTO_WPA2;
        *out_pw    = (ap->pairwise != WPA_CIPHER_NONE) ? ap->pairwise : WPA_CIPHER_CCMP;
        *out_grp   = (ap->group != WPA_CIPHER_NONE) ? ap->group : *out_pw;
        return WIFI_ERR_OK;
    }
    if (req_mode == WIFI_SEC_WPA1_PSK) {
        if (!ap->has_wpa1) return WIFI_ERR_SEC_MISMATCH;
        *out_proto = WPA_PROTO_WPA1;
        *out_pw    = (ap->pairwise != WPA_CIPHER_NONE) ? ap->pairwise : WPA_CIPHER_TKIP;
        *out_grp   = (ap->group != WPA_CIPHER_NONE) ? ap->group : *out_pw;
        return WIFI_ERR_OK;
    }
    if (req_mode == WIFI_SEC_OPEN) {
        if (ap->has_wpa1 || ap->has_wpa2 || ap->has_wep || ap->has_wpa3) return WIFI_ERR_SEC_MISMATCH;
        *out_proto = WPA_PROTO_OPEN;
        *out_pw    = WPA_CIPHER_NONE;
        *out_grp   = WPA_CIPHER_NONE;
        return WIFI_ERR_OK;
    }
    return WIFI_ERR_BAD_ARG;
}

int wifi_disconnect(int idx) {
    if (g_wifi_count <= 0) {
        w_set_msg(NULL, WIFI_ERR_NO_ADAPTER, "No Wi-Fi adapter detected.");
        return WIFI_ERR_NO_ADAPTER;
    }
    if (idx < 0 || idx >= g_wifi_count) idx = 0;
    wifi_dev_t *d = &g_wifi_devs[idx];
    if (d->has_hw_ops && d->hw_ops.disconnect) {
        d->hw_ops.disconnect(d->hw_ops.ctx);
    }
    WIFI_MEMSET(&d->wpa, 0, sizeof(d->wpa));
    d->ssid[0] = '\0';
    WIFI_MEMSET(d->bssid, 0, 6);
    d->channel = 0;
    d->rssi_dbm = 0;
    d->quality_pct = 0;
    d->active_proto = WPA_PROTO_OPEN;
    d->active_pairwise = WPA_CIPHER_NONE;
    d->active_group = WPA_CIPHER_NONE;
    d->state = d->has_hw_ops ? WIFI_STATE_READY : (d->fw_loaded ? WIFI_STATE_FW_LOADED : WIFI_STATE_NEEDS_FIRMWARE);
    w_set_msg(d, WIFI_ERR_OK, "Wi-Fi disconnected.");
    return WIFI_ERR_OK;
}

int wifi_connect(int idx, const char *ssid, const char *passphrase, wifi_sec_mode_t sec_mode) {
    if (!ssid || !ssid[0]) {
        w_set_msg(NULL, WIFI_ERR_BAD_ARG, "Enter or select a Wi-Fi SSID first.");
        return WIFI_ERR_BAD_ARG;
    }
    if (g_wifi_count <= 0) {
        w_set_msg(NULL, WIFI_ERR_NO_ADAPTER, "No Wi-Fi adapter detected (wired Ethernet only).");
        return WIFI_ERR_NO_ADAPTER;
    }
    if (idx < 0 || idx >= g_wifi_count) idx = 0;
    wifi_dev_t *d = &g_wifi_devs[idx];
    if (d->rfkill_hw) {
        w_set_msg(d, WIFI_ERR_RFKILL, "Wi-Fi radio is hardware-disabled (RF-Kill active).");
        return WIFI_ERR_RFKILL;
    }
    if (!d->has_hw_ops && !d->fw_loaded) {
        char msg[96];
        WIFI_SNPRINTF(msg, sizeof(msg), "Needs fw SYS:Devs/Firmware/%s", d->fw_name);
        w_set_msg(d, WIFI_ERR_NEEDS_FIRMWARE, msg);
        return WIFI_ERR_NEEDS_FIRMWARE;
    }
    if (!d->has_hw_ops) {
        w_set_msg(d, WIFI_ERR_UNSUPPORTED_HW, "Firmware loaded, but chipset RF TX/RX driver not active.");
        return WIFI_ERR_UNSUPPORTED_HW;
    }

    int ap_idx = wifi_find_ap_by_ssid(ssid);
    if (ap_idx < 0 && d->hw_ops.scan) {
        wifi_scan_clear();
        (void)d->hw_ops.scan(d->hw_ops.ctx);
        ap_idx = wifi_find_ap_by_ssid(ssid);
    }
    if (ap_idx < 0) {
        char msg[96];
        WIFI_SNPRINTF(msg, sizeof(msg), "SSID '%s' not found in scan results.", ssid);
        w_set_msg(d, WIFI_ERR_AP_NOT_FOUND, msg);
        return WIFI_ERR_AP_NOT_FOUND;
    }

    const wifi_ap_t *ap = &g_wifi_aps[ap_idx];
    wpa_proto_t proto = WPA_PROTO_OPEN;
    wpa_cipher_t pw = WPA_CIPHER_NONE, grp = WPA_CIPHER_NONE;
    if (wifi_auto_negotiate(ap, sec_mode, &proto, &pw, &grp) != WIFI_ERR_OK) {
        char msg[96];
        WIFI_SNPRINTF(msg, sizeof(msg), "Security mismatch for '%s' (AP is %s).", ap->ssid, ap->sec_label);
        w_set_msg(d, WIFI_ERR_SEC_MISMATCH, msg);
        return WIFI_ERR_SEC_MISMATCH;
    }

    if ((proto == WPA_PROTO_WPA1 || proto == WPA_PROTO_WPA2) && !wpa2_is_valid_psk(passphrase)) {
        w_set_msg(d, WIFI_ERR_BAD_PSK, "Invalid Wi-Fi password (need 8-63 ASCII chars or 64 hex).");
        return WIFI_ERR_BAD_PSK;
    }

    /* Build IE for association */
    uint8_t ie[32];
    size_t ie_len = 0;
    if (proto == WPA_PROTO_WPA2) ie_len = wpa_build_rsn_ie(ie, sizeof(ie), pw, grp);
    else if (proto == WPA_PROTO_WPA1) ie_len = wpa_build_wpa1_ie(ie, sizeof(ie), pw, grp);

    uint8_t snonce[WPA2_NONCE_LEN];
    WIFI_MEMSET(snonce, 0, sizeof(snonce));
    if (d->mac[0] == 0 && d->mac[1] == 0 && d->mac[2] == 0 &&
        d->mac[3] == 0 && d->mac[4] == 0 && d->mac[5] == 0) {
        d->mac[0] = 0x02U; d->mac[1] = 0x80U; d->mac[2] = 0x86U;
        d->mac[3] = (uint8_t)(d->device_id >> 8);
        d->mac[4] = (uint8_t)(d->device_id & 0xFFU);
        d->mac[5] = (uint8_t)(idx + 1);
    }

    if (!d->hw_ops.assoc || d->hw_ops.assoc(d->hw_ops.ctx, ap, d->mac, ie, ie_len, snonce) != 0) {
        d->state = WIFI_STATE_FAILED;
        w_set_msg(d, WIFI_ERR_AUTH_FAILED, "802.11 association failed with access point.");
        return WIFI_ERR_AUTH_FAILED;
    }
    d->state = WIFI_STATE_ASSOCIATED;

    if (wifi_configure_psk(idx, ap->ssid, passphrase ? passphrase : "",
                           proto, pw, grp, ap->bssid, d->mac, snonce) != 0) {
        d->state = WIFI_STATE_FAILED;
        w_set_msg(d, WIFI_ERR_BAD_PSK, "Failed to initialize WPA supplicant context.");
        return WIFI_ERR_BAD_PSK;
    }

    d->active_pairwise = pw;
    d->active_group = grp;
    WIFI_MEMCPY(d->bssid, ap->bssid, 6);
    d->channel = ap->channel;
    d->rssi_dbm = ap->rssi_dbm;
    d->quality_pct = ap->quality_pct;

    if (proto == WPA_PROTO_OPEN) {
        d->state = WIFI_STATE_CONNECTED;
        if (d->hw_ops.set_keys) (void)d->hw_ops.set_keys(d->hw_ops.ctx, &d->wpa);
        char msg[96];
        WIFI_SNPRINTF(msg, sizeof(msg), "Connected to '%s' (Open, ch %u).", ap->ssid, (unsigned)ap->channel);
        w_set_msg(d, WIFI_ERR_OK, msg);
        return WIFI_ERR_OK;
    }

    /* Run EAPOL-Key 4-way handshake via radio transport (Msg1->Msg2, Msg3->Msg4) */
    if (!d->hw_ops.exchange_eapol) {
        d->state = WIFI_STATE_FAILED;
        w_set_msg(d, WIFI_ERR_UNSUPPORTED_HW, "Radio driver lacks EAPOL exchange transport.");
        return WIFI_ERR_UNSUPPORTED_HW;
    }
    uint8_t rx[512], tx[512];
    size_t rx_len = 0, tx_len = 0;
    if (d->hw_ops.exchange_eapol(d->hw_ops.ctx, NULL, 0, rx, sizeof(rx), &rx_len) != 0 || rx_len == 0) {
        d->state = WIFI_STATE_FAILED;
        w_set_msg(d, WIFI_ERR_AUTH_FAILED, "Timed out waiting for EAPOL-Key Msg1.");
        return WIFI_ERR_AUTH_FAILED;
    }
    for (int step = 0; step < 4; step++) {
        int hrc = wifi_handle_eapol(idx, rx, rx_len, tx, sizeof(tx), &tx_len);
        if (hrc != 0) {
            d->state = WIFI_STATE_FAILED;
            w_set_msg(d, WIFI_ERR_AUTH_FAILED,
                      (hrc == -2) ? "WPA authentication failed (wrong password or bad MIC)."
                                  : "EAPOL-Key 4-way handshake failed.");
            return WIFI_ERR_AUTH_FAILED;
        }
        rx_len = 0;
        if (d->hw_ops.exchange_eapol(d->hw_ops.ctx, tx, tx_len, rx, sizeof(rx), &rx_len) != 0) {
            if (d->wpa.state == WPA2_STATE_ESTABLISHED) break;
            d->state = WIFI_STATE_FAILED;
            w_set_msg(d, WIFI_ERR_AUTH_FAILED, "EAPOL-Key transport failed during handshake.");
            return WIFI_ERR_AUTH_FAILED;
        }
        if (d->wpa.state == WPA2_STATE_ESTABLISHED && rx_len == 0) break;
    }

    if (d->wpa.state != WPA2_STATE_ESTABLISHED) {
        d->state = WIFI_STATE_FAILED;
        w_set_msg(d, WIFI_ERR_AUTH_FAILED, "WPA handshake did not complete.");
        return WIFI_ERR_AUTH_FAILED;
    }
    if (d->hw_ops.set_keys) {
        if (d->hw_ops.set_keys(d->hw_ops.ctx, &d->wpa) != 0) {
            d->state = WIFI_STATE_FAILED;
            w_set_msg(d, WIFI_ERR_AUTH_FAILED, "Failed to install PTK/GTK on radio hardware.");
            return WIFI_ERR_AUTH_FAILED;
        }
    }
    d->state = WIFI_STATE_CONNECTED;
    char msg[96];
    WIFI_SNPRINTF(msg, sizeof(msg), "Connected to '%s' (%s, ch %u).",
                  ap->ssid, ap->sec_label, (unsigned)ap->channel);
    w_set_msg(d, WIFI_ERR_OK, msg);
    return WIFI_ERR_OK;
}

int wifi_get_status(int idx, wifi_status_t *out) {
    if (!out) return WIFI_ERR_BAD_ARG;
    WIFI_MEMSET(out, 0, sizeof(*out));
    out->dev_count = g_wifi_count;
    out->ap_count = g_wifi_ap_count;
    out->last_err = g_wifi_last_err;
    WIFI_STRCPY_SAFE(out->last_msg, g_wifi_last_msg, sizeof(out->last_msg));
    if (g_wifi_count <= 0) {
        out->state = WIFI_STATE_ABSENT;
        out->dev_idx = -1;
        return 0;
    }
    if (idx < 0 || idx >= g_wifi_count) idx = 0;
    const wifi_dev_t *d = &g_wifi_devs[idx];
    out->dev_idx         = idx;
    out->bus             = d->bus;
    out->state           = d->state;
    out->present         = d->present;
    out->fw_loaded       = d->fw_loaded;
    out->rfkill_hw       = d->rfkill_hw;
    out->hw_radio_ready  = d->has_hw_ops;
    out->connected       = (d->state == WIFI_STATE_CONNECTED);
    out->fw_size         = d->fw_size;
    out->fw_tlv_count    = d->fw_tlv_count;
    out->caps            = d->caps;
    out->channel         = d->channel;
    out->rssi_dbm        = d->rssi_dbm;
    out->quality_pct     = d->quality_pct;
    out->active_proto    = d->active_proto;
    out->active_pairwise = d->active_pairwise;
    out->active_group    = d->active_group;
    WIFI_MEMCPY(out->bssid, d->bssid, 6);
    WIFI_STRCPY_SAFE(out->name, d->name, sizeof(out->name));
    WIFI_STRCPY_SAFE(out->hwid, d->hwid, sizeof(out->hwid));
    WIFI_STRCPY_SAFE(out->fw_name, d->fw_name, sizeof(out->fw_name));
    WIFI_STRCPY_SAFE(out->ssid, d->ssid, sizeof(out->ssid));
    if (d->last_msg[0]) {
        out->last_err = d->last_err;
        WIFI_STRCPY_SAFE(out->last_msg, d->last_msg, sizeof(out->last_msg));
    }
    return 0;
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
    WIFI_SNPRINTF(d->last_msg, sizeof(d->last_msg), "Needs fw SYS:Devs/Firmware/%s", d->fw_name);
    d->last_err = WIFI_ERR_NEEDS_FIRMWARE;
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
    WIFI_SNPRINTF(d->last_msg, sizeof(d->last_msg), "Needs fw SYS:Devs/Firmware/%s", d->fw_name);
    d->last_err = WIFI_ERR_NEEDS_FIRMWARE;
    WIFI_LOG("[WIFI] USB %s (%s) - WPA1/WPA2 ready; needs fw SYS:Devs/Firmware/%s\n",
             d->name, d->hwid, d->fw_name);
    return idx;
}

int wifi_configure_psk(int idx, const char *ssid, const char *passphrase,
                       wpa_proto_t proto, wpa_cipher_t pairwise, wpa_cipher_t group,
                       const uint8_t aa[6], const uint8_t spa[6],
                       const uint8_t snonce[WPA2_NONCE_LEN]) {
    if (idx < 0 || idx >= g_wifi_count || !ssid || !aa || !spa || !snonce) return -1;
    if (proto != WPA_PROTO_OPEN && proto != WPA_PROTO_WPA1 && proto != WPA_PROTO_WPA2) return -1;
    wifi_dev_t *d = &g_wifi_devs[idx];

    uint8_t pmk[WPA2_PMK_LEN];
    WIFI_MEMSET(pmk, 0, sizeof(pmk));
    if (proto == WPA_PROTO_WPA1 || proto == WPA_PROTO_WPA2) {
        if (!passphrase || !wpa2_is_valid_psk(passphrase)) return -1;
        wpa2_derive_pmk(passphrase, ssid, pmk);
    }
    wpa_ctx_init_ex(&d->wpa, proto, pairwise, group, aa, spa, pmk, snonce);
    d->active_proto = proto;
    d->active_pairwise = pairwise;
    d->active_group = group;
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
    } else if (rc == -2 || d->wpa.state == WPA2_STATE_FAILED) {
        d->state = WIFI_STATE_FAILED;
    }
    return rc;
}

int wifi_dev_count(void) { return g_wifi_count; }

const wifi_dev_t *wifi_get_dev(int idx) {
    return (idx >= 0 && idx < g_wifi_count) ? &g_wifi_devs[idx] : NULL;
}

void wifi_driver_init(void) {
    if (g_wifi_count > 0) {
        WIFI_SNPRINTF(g_wifi_last_msg, sizeof(g_wifi_last_msg),
                      "Detected %s; stage fw SYS:Devs/Firmware/%s",
                      g_wifi_devs[0].name, g_wifi_devs[0].fw_name);
        g_wifi_last_err = WIFI_ERR_NEEDS_FIRMWARE;
    } else {
        WIFI_STRCPY_SAFE(g_wifi_last_msg,
                         "No Wi-Fi adapter detected (using wired Ethernet).",
                         sizeof(g_wifi_last_msg));
        g_wifi_last_err = WIFI_ERR_NO_ADAPTER;
    }
    WIFI_LOG("[WIFI] PCI/USB Wi-Fi subsystem ready (%d adapter(s) detected; WPA1/TKIP + WPA2/CCMP auto-discovery supplicant active).\n",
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
