#ifndef AMIGAOS68K_WIFI_DRIVERS_H
#define AMIGAOS68K_WIFI_DRIVERS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "wpa2.h"

/* Clean-room PCIe/CNVi & USB Wi-Fi Hardware Database, Intel iwlwifi MMIO Probe,
 * Firmware Loader Framework, and WPA1/WPA2 Supplicant Binding.
 * Strictly C11 / MSVC-compatible (zero VLAs, zero GNU attributes).
 *
 * NOTE: Proprietary vendor firmware microcode (e.g. Intel iwlwifi-*.ucode,
 * Realtek/Atheros/MediaTek .bin blobs) is NOT bundled in this repository.
 * Supply matching firmware images in SYS:Devs/Firmware/ for live RF operation. */

#define WIFI_MAX_DEVS      8U

/* Driver family IDs */
typedef enum {
    WIFI_DRV_GENERIC = 0,
    WIFI_DRV_IWLWIFI_GEN2,   /* Intel AX200/AX201/AX210/AX211/BE200 (CNVi / 22000+ TFH) */
    WIFI_DRV_IWLWIFI_GEN1,   /* Intel AC-8265/9260/9560 (8000/9000) */
    WIFI_DRV_ATH10K,         /* Qualcomm Atheros QCA9377 / QCA PCIe */
    WIFI_DRV_RTW88,          /* Realtek RTL8822BE / RTL8821CE / RTL8852 / RTL8922 */
    WIFI_DRV_MT76,           /* MediaTek / AMD RZ608/616/717/738 */
    WIFI_DRV_BRCMFMAC,       /* Broadcom PCIe Wi-Fi */
    WIFI_DRV_RT2X00_PCI,     /* Ralink PCIe Wi-Fi (VEN_1814) */
    WIFI_DRV_RTL_USB,        /* Realtek USB Wi-Fi (e.g. RTL8812AU 0BDA:8812) */
    WIFI_DRV_RT2800_USB,     /* Ralink/MediaTek USB Wi-Fi (e.g. RT5370 148F:5370) */
    WIFI_DRV_ATH_USB,        /* Atheros USB Wi-Fi (VID_0CF3) */
    WIFI_DRV_SAMSUNG_USB,    /* Samsung USB Wi-Fi (VID_04E8) */
    WIFI_DRV_CYPRESS_USB     /* Cypress USB Wi-Fi (VID_04B4) */
} wifi_drv_family_t;

typedef enum {
    WIFI_BUS_PCI = 0,
    WIFI_BUS_USB = 1
} wifi_bus_t;

typedef enum {
    WIFI_STATE_ABSENT = 0,
    WIFI_STATE_DETECTED,
    WIFI_STATE_PROBED,         /* MMIO mapped & HW registers read */
    WIFI_STATE_NEEDS_FIRMWARE, /* Waiting for vendor .ucode / .bin blob */
    WIFI_STATE_FW_LOADED,      /* Firmware verified & loaded */
    WIFI_STATE_READY,          /* Ready to scan/associate */
    WIFI_STATE_ASSOCIATED,
    WIFI_STATE_CONNECTED       /* WPA1/WPA2 4-way handshake complete */
} wifi_state_t;

/* Capability flags */
#define WIFI_CAP_WPA1_TKIP   (1U << 0)
#define WIFI_CAP_WPA2_CCMP   (1U << 1)
#define WIFI_CAP_80211AC     (1U << 2)
#define WIFI_CAP_80211AX     (1U << 3)
#define WIFI_CAP_160MHZ      (1U << 4)
#define WIFI_CAP_CNVI        (1U << 5)

/* Intel iwlwifi CSR register offsets (PCIe/CNVi BAR0 MMIO) */
#define IWL_CSR_HW_IF_CONFIG_REG  0x000U
#define IWL_CSR_INT               0x008U
#define IWL_CSR_INT_MASK          0x00CU
#define IWL_CSR_FH_INT_STATUS     0x010U
#define IWL_CSR_RESET             0x020U
#define IWL_CSR_GP_CNTRL          0x024U
#define IWL_CSR_HW_REV            0x028U
#define IWL_CSR_HW_RF_ID          0x09CU
#define IWL_CSR_GP_CNTRL_MAC_ACCESS_REQ  (1U << 3)
#define IWL_CSR_GP_CNTRL_MAC_CLOCK_READY (1U << 0)
#define IWL_CSR_GP_CNTRL_RFKILL          (1U << 27)
#define IWL_UCODE_TLV_MAGIC       0x0A4C5749U /* "IWL\n" little-endian */

typedef struct {
    wifi_bus_t        bus;
    wifi_drv_family_t family;
    uint16_t          vendor_id;
    uint16_t          device_id;
    uint16_t          subsys_vendor_id;
    uint16_t          subsys_id;
    uint8_t           rev_id;
    uint8_t           class_code;
    uint8_t           subclass;
    uint8_t           prog_if;
    const char       *name;
    const char       *fw_name;
    uint32_t          caps;
} wifi_chip_desc_t;

typedef struct {
    bool              present;
    wifi_bus_t        bus;
    wifi_drv_family_t family;
    wifi_state_t      state;
    uint8_t           pci_bus, pci_dev, pci_func;
    uint16_t          vendor_id;
    uint16_t          device_id;
    uint16_t          subsys_vendor_id;
    uint16_t          subsys_id;
    uint8_t           rev_id;
    uint8_t           class_code, subclass, prog_if;
    uint64_t          bar0_phys;
    uint32_t          hw_rev_reg;
    uint32_t          hw_if_cfg_reg;
    uint32_t          hw_rf_id_reg;
    uint32_t          gp_cntrl_reg;
    bool              rfkill_hw;
    uint32_t          caps;
    char              name[64];
    char              hwid[64];
    char              fw_name[64];
    bool              fw_loaded;
    uint32_t          fw_size;
    uint32_t          fw_fnv32;
    uint32_t          fw_tlv_count;
    char              ssid[33];
    wpa_proto_t       active_proto;
    wpa2_ctx_t        wpa;
} wifi_dev_t;

/* Hardware lookup & ID formatting (pure C11, host-testable) */
bool wifi_lookup_pci(uint16_t vid, uint16_t did,
                     uint16_t sub_vid, uint16_t sub_did,
                     uint8_t rev, uint8_t cls, uint8_t sub, uint8_t prog_if,
                     wifi_chip_desc_t *out);
bool wifi_lookup_usb(uint16_t vid, uint16_t pid,
                     uint8_t iface_class, uint8_t iface_sub, uint8_t iface_proto,
                     wifi_chip_desc_t *out);
void wifi_format_pci_hwid(const wifi_dev_t *d, char *out, size_t cap);
void wifi_format_usb_hwid(const wifi_dev_t *d, char *out, size_t cap);
bool wifi_match_compat_id(const wifi_dev_t *d, const char *compat_id);

/* Intel iwlwifi MMIO probe helper (accepts reader/writer callbacks for host testing) */
typedef uint32_t (*wifi_mmio_rd32_fn)(void *ctx, uint32_t off);
typedef void     (*wifi_mmio_wr32_fn)(void *ctx, uint32_t off, uint32_t val);
int wifi_iwl_probe_mmio(wifi_dev_t *dev, wifi_mmio_rd32_fn rd32, wifi_mmio_wr32_fn wr32, void *ctx);

/* Firmware validation & loader (validates Intel TLV ucode or generic vendor firmware) */
int wifi_load_firmware(int idx, const uint8_t *blob, size_t len);

/* Registry & Supplicant binding */
void wifi_registry_reset(void);
int  wifi_register_pci_info(uint8_t pbus, uint8_t pdev, uint8_t pfunc,
                            uint16_t vid, uint16_t did,
                            uint16_t sub_vid, uint16_t sub_did,
                            uint8_t rev, uint8_t cls, uint8_t sub, uint8_t prog_if,
                            uint64_t bar0_phys);
int  wifi_notify_usb_dev(uint16_t vid, uint16_t pid,
                         uint8_t iface_class, uint8_t iface_sub, uint8_t iface_proto);

int  wifi_configure_psk(int idx, const char *ssid, const char *passphrase,
                        wpa_proto_t proto, wpa_cipher_t pairwise, wpa_cipher_t group,
                        const uint8_t aa[6], const uint8_t spa[6],
                        const uint8_t snonce[WPA2_NONCE_LEN]);
int  wifi_handle_eapol(int idx, const uint8_t *rx_frame, size_t rx_len,
                       uint8_t *out_reply, size_t out_cap, size_t *out_reply_len);

int               wifi_dev_count(void);
const wifi_dev_t *wifi_get_dev(int idx);
void              wifi_driver_init(void);

#ifndef WIFI_HOST_TEST
#include "ukernel.h"
int wifi_probe_pci(const pci_dev_t *d);
#endif

#endif /* AMIGAOS68K_WIFI_DRIVERS_H */
