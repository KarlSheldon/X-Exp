#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "wpa2.h"
#include "wifi_drivers.h"

static int g_checks = 0;
static int g_fails  = 0;

#define CHECK(cond, msg) do { \
    g_checks++; \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); \
        g_fails++; \
    } \
} while (0)

typedef struct {
    uint32_t int_mask;
    uint32_t gp_cntrl;
    uint32_t hw_rev;
    uint32_t hw_if_cfg;
    uint32_t hw_rf_id;
    bool     dead;
    bool     saw_int_mask_zero;
    bool     saw_mac_access_req;
} mock_iwl_mmio_t;

static uint32_t mock_rd32(void *ctx, uint32_t off) {
    mock_iwl_mmio_t *m = (mock_iwl_mmio_t *)ctx;
    if (m->dead) return 0xFFFFFFFFU;
    switch (off) {
        case IWL_CSR_HW_IF_CONFIG_REG: return m->hw_if_cfg;
        case IWL_CSR_INT_MASK:         return m->int_mask;
        case IWL_CSR_GP_CNTRL:         return m->gp_cntrl;
        case IWL_CSR_HW_REV:           return m->hw_rev;
        case IWL_CSR_HW_RF_ID:         return m->hw_rf_id;
        default:                       return 0U;
    }
}

static void mock_wr32(void *ctx, uint32_t off, uint32_t val) {
    mock_iwl_mmio_t *m = (mock_iwl_mmio_t *)ctx;
    if (off == IWL_CSR_INT_MASK) {
        m->int_mask = val;
        if (val == 0) m->saw_int_mask_zero = true;
    } else if (off == IWL_CSR_GP_CNTRL) {
        m->gp_cntrl = val;
        if (val & IWL_CSR_GP_CNTRL_MAC_ACCESS_REQ) m->saw_mac_access_req = true;
    }
}

static void build_gtk_kde(uint8_t gtk_id, const uint8_t *gtk, size_t gtk_len, uint8_t *out, size_t *out_len) {
    out[0] = 0xDDU;
    out[1] = (uint8_t)(6U + gtk_len);
    out[2] = 0x00; out[3] = 0x0F; out[4] = 0xAC; out[5] = 0x01;
    out[6] = (uint8_t)(gtk_id & 0x03U);
    out[7] = 0x00;
    memcpy(out + 8, gtk, gtk_len);
    size_t raw = 8U + gtk_len;
    /* Pad to multiple of 8 bytes for RFC 3394 */
    while ((raw & 7U) != 0) out[raw++] = 0x00;
    *out_len = raw;
}

static void test_hw_database_and_compat_ids(void) {
    wifi_registry_reset();

    /* Exact Intel AX201 160MHz from user request */
    int ax201 = wifi_register_pci_info(0, 0x14, 3,
                                       0x8086U, 0x06F0U,
                                       0x8086U, 0x0074U,
                                       0x00U, 0x02U, 0x80U, 0x00U,
                                       0xD0400000ULL);
    CHECK(ax201 == 0, "register AX201 8086:06F0 subsys 8086:0074");
    const wifi_dev_t *d = wifi_get_dev(ax201);
    CHECK(d != NULL, "get AX201 dev");
    if (!d) return;
    CHECK(d->family == WIFI_DRV_IWLWIFI_GEN2, "AX201 uses iwlwifi GEN2");
    CHECK((d->caps & (WIFI_CAP_WPA1_TKIP | WIFI_CAP_WPA2_CCMP | WIFI_CAP_CNVI | WIFI_CAP_160MHZ)) ==
          (WIFI_CAP_WPA1_TKIP | WIFI_CAP_WPA2_CCMP | WIFI_CAP_CNVI | WIFI_CAP_160MHZ),
          "AX201 caps include WPA1/WPA2/CNVi/160MHz");
    CHECK(strcmp(d->hwid, "PCI\\VEN_8086&DEV_06F0&SUBSYS_00748086&REV_00") == 0, "AX201 HWID exact format");
    CHECK(strstr(d->fw_name, "iwlwifi-QuZ-a0-hr-b0") != NULL, "AX201 firmware hint QuZ-a0-hr-b0");

    /* Check every single Windows HWID / Compatible ID listed by the user */
    static const char *const compat_ids[] = {
        "PCI\\VEN_8086&DEV_06F0&SUBSYS_00748086&REV_0",
        "PCI\\VEN_8086&DEV_06F0&SUBSYS_00748086&REV_00",
        "PCI\\VEN_8086&DEV_06F0&SUBSYS_00748086",
        "PCI\\VEN_8086&DEV_06F0&CC_028000",
        "PCI\\VEN_8086&DEV_06F0&CC_0280",
        "PCI\\VEN_8086&DEV_06F0&REV_00",
        "PCI\\VEN_8086&DEV_06F0",
        "PCI\\VEN_8086",
        "PCI\\CC_028000&DT_9",
        "PCI\\CC_028000",
        "PCI\\CC_0280&DT_9",
        "PCI\\CC_0280"
    };
    for (size_t i = 0; i < sizeof(compat_ids) / sizeof(compat_ids[0]); i++) {
        CHECK(wifi_match_compat_id(d, compat_ids[i]), compat_ids[i]);
    }
    CHECK(!wifi_match_compat_id(d, "PCI\\VEN_10EC&DEV_B822"), "AX201 does not match RTL8822BE");

    /* All other requested PCI devices & vendors */
    wifi_chip_desc_t desc;
    CHECK(wifi_lookup_pci(0x8086, 0x24FD, 0, 0, 0, 0x02, 0x80, 0, &desc) &&
          desc.family == WIFI_DRV_IWLWIFI_GEN1 && strstr(desc.name, "8265"), "Intel AC-8265");
    CHECK(wifi_lookup_pci(0x168C, 0x0042, 0, 0, 0, 0x02, 0x80, 0, &desc) &&
          desc.family == WIFI_DRV_ATH10K && strstr(desc.name, "QCA9377"), "Qualcomm Atheros QCA9377");
    CHECK(wifi_lookup_pci(0x10EC, 0xB822, 0, 0, 0, 0x02, 0x80, 0, &desc) &&
          desc.family == WIFI_DRV_RTW88 && strstr(desc.name, "8822BE"), "Realtek RTL8822BE");
    CHECK(wifi_lookup_pci(0x168C, 0xFFFF, 0, 0, 0, 0x02, 0x80, 0, &desc) &&
          desc.family == WIFI_DRV_ATH10K, "PCI VEN_168C fallback");
    CHECK(wifi_lookup_pci(0x10EC, 0xFFFF, 0, 0, 0, 0x02, 0x80, 0, &desc) &&
          desc.family == WIFI_DRV_RTW88, "PCI VEN_10EC fallback");
    CHECK(wifi_lookup_pci(0x14E4, 0x43A0, 0, 0, 0, 0x02, 0x80, 0, &desc) &&
          desc.family == WIFI_DRV_BRCMFMAC, "PCI VEN_14E4 Broadcom");
    CHECK(wifi_lookup_pci(0x1814, 0x3290, 0, 0, 0, 0x02, 0x80, 0, &desc) &&
          desc.family == WIFI_DRV_RT2X00_PCI, "PCI VEN_1814 Ralink");
    CHECK(wifi_lookup_pci(0x14C3, 0x7961, 0, 0, 0, 0x02, 0x80, 0, &desc) &&
          desc.family == WIFI_DRV_MT76, "PCI VEN_14C3 MediaTek");

    /* Non-wireless Ethernet class 0x02/0x00 must NOT match Wi-Fi */
    CHECK(!wifi_lookup_pci(0x8086, 0x100E, 0, 0, 0, 0x02, 0x00, 0, &desc), "Ethernet ignored by Wi-Fi table");

    /* All requested USB devices & vendors */
    CHECK(wifi_lookup_usb(0x0BDA, 0x8812, 0xFF, 0xFF, 0xFF, &desc) &&
          desc.family == WIFI_DRV_RTL_USB && strstr(desc.name, "8812AU"), "Realtek USB RTL8812AU");
    CHECK(wifi_lookup_usb(0x148F, 0x5370, 0xFF, 0xFF, 0xFF, &desc) &&
          desc.family == WIFI_DRV_RT2800_USB && strstr(desc.name, "RT5370"), "MediaTek/Ralink RT5370");
    CHECK(wifi_lookup_usb(0x0BDA, 0x0179, 0xFF, 0x00, 0x00, &desc) && desc.family == WIFI_DRV_RTL_USB, "USB VID_0BDA");
    CHECK(wifi_lookup_usb(0x148F, 0x3070, 0xFF, 0x00, 0x00, &desc) && desc.family == WIFI_DRV_RT2800_USB, "USB VID_148F");
    CHECK(wifi_lookup_usb(0x0CF3, 0x9271, 0xFF, 0x00, 0x00, &desc) && desc.family == WIFI_DRV_ATH_USB, "USB VID_0CF3");
    CHECK(wifi_lookup_usb(0x04E8, 0x2018, 0xFF, 0x00, 0x00, &desc) && desc.family == WIFI_DRV_SAMSUNG_USB, "USB VID_04E8");
    CHECK(wifi_lookup_usb(0x04B4, 0x1234, 0xFF, 0x00, 0x00, &desc) && desc.family == WIFI_DRV_CYPRESS_USB, "USB VID_04B4");
    /* BT HCI interface must NOT be misclassified as Wi-Fi */
    CHECK(!wifi_lookup_usb(0x0CF3, 0x3004, 0xE0, 0x01, 0x01, &desc), "USB BT HCI excluded from Wi-Fi");

    int u_rtl = wifi_notify_usb_dev(0x0BDA, 0x8812, 0xFF, 0xFF, 0xFF);
    CHECK(u_rtl >= 0 && strcmp(wifi_get_dev(u_rtl)->hwid, "USB\\VID_0BDA&PID_8812") == 0,
          "USB RTL8812AU registered with Windows HWID");
    int u_dup = wifi_notify_usb_dev(0x0BDA, 0x8812, 0xFF, 0xFF, 0xFF);
    CHECK(u_dup == u_rtl, "USB Wi-Fi deduplicated across interfaces");
}

static void test_iwl_mmio_and_firmware(void) {
    wifi_dev_t dev;
    memset(&dev, 0, sizeof(dev));
    dev.family = WIFI_DRV_IWLWIFI_GEN2;
    dev.state  = WIFI_STATE_DETECTED;

    mock_iwl_mmio_t m;
    memset(&m, 0, sizeof(m));
    m.int_mask  = 0xFFFFFFFFU;
    m.hw_rev    = 0x00000354U; /* Real AX201 Comet Lake QuZ rev */
    m.hw_if_cfg = 0x00000040U;
    m.hw_rf_id  = 0x0010A100U;
    m.gp_cntrl  = IWL_CSR_GP_CNTRL_RFKILL | IWL_CSR_GP_CNTRL_MAC_CLOCK_READY;

    CHECK(wifi_iwl_probe_mmio(&dev, mock_rd32, mock_wr32, &m) == 0, "iwl MMIO probe OK");
    CHECK(m.saw_int_mask_zero, "iwl probe masks interrupts");
    CHECK(m.saw_mac_access_req, "iwl probe requests MAC access");
    CHECK(dev.hw_rev_reg == 0x354U && dev.hw_rf_id_reg == 0x10A100U && !dev.rfkill_hw,
          "iwl probe reads HW_REV/RF_ID/RFKILL");
    CHECK(dev.state == WIFI_STATE_NEEDS_FIRMWARE, "iwl probe transitions to NEEDS_FIRMWARE");

    m.dead = true;
    CHECK(wifi_iwl_probe_mmio(&dev, mock_rd32, mock_wr32, &m) == -2, "iwl probe rejects dead BAR0");

    /* Firmware TLV validation on registered AX201 (index 0) */
    uint8_t bad_fw[64];
    memset(bad_fw, 0xAA, sizeof(bad_fw));
    CHECK(wifi_load_firmware(0, bad_fw, sizeof(bad_fw)) == -2, "reject invalid Intel ucode magic");

    uint8_t good_fw[96];
    memset(good_fw, 0, sizeof(good_fw));
    good_fw[4] = 'I'; good_fw[5] = 'W'; good_fw[6] = 'L'; good_fw[7] = '\n';
    /* Synthetic TLV #1 at offset 68: type=1, len=16 */
    good_fw[68] = 1; good_fw[72] = 16;
    CHECK(wifi_load_firmware(0, good_fw, sizeof(good_fw)) == 0, "accept valid Intel TLV ucode");
    CHECK(wifi_get_dev(0)->fw_loaded && wifi_get_dev(0)->fw_tlv_count == 1U &&
          wifi_get_dev(0)->state == WIFI_STATE_FW_LOADED, "AX201 firmware metadata recorded");
}

static void test_wpa2_full_handshake_and_data(void) {
    uint8_t aa[6] = { 0xAA,0xBB,0xCC,0x10,0x20,0x30 };
    uint8_t spa[6] = { 0x02,0x80,0x86,0x06,0xF0,0x01 };
    uint8_t an[32], sn[32], pmk[32], ap_ptk[64], gtk[16];
    for (int i = 0; i < 32; i++) { an[i] = (uint8_t)(0xA0 + i); sn[i] = (uint8_t)(0x20 + i); }
    for (int i = 0; i < 16; i++) gtk[i] = (uint8_t)(0xC0 + i);

    CHECK(wifi_configure_psk(0, "AiXBench-Lab", "correct-horse-battery",
                             WPA_PROTO_WPA2, WPA_CIPHER_CCMP, WPA_CIPHER_CCMP,
                             aa, spa, sn) == 0, "configure WPA2-PSK on AX201");
    wpa2_derive_pmk("correct-horse-battery", "AiXBench-Lab", pmk);
    wpa2_derive_ptk(pmk, aa, spa, an, sn, ap_ptk);

    /* Msg1 (AP -> STA) */
    wpa_eapol_key_hdr_t h;
    uint8_t m1[160], reply[256];
    size_t rlen = 0;
    memset(&h, 0, sizeof(h));
    h.eapol_ver = 2; h.desc_type = WPA_KEY_DESC_RSN;
    h.key_info = WPA_KEY_INFO_VER_WPA2 | WPA_KEY_INFO_TYPE_PAIR | WPA_KEY_INFO_ACK;
    h.key_len = 16; h.replay_counter = 10;
    memcpy(h.nonce, an, 32);
    size_t m1_len = wpa_eapol_encode(&h, NULL, m1, sizeof(m1));
    CHECK(wifi_handle_eapol(0, m1, m1_len, reply, sizeof(reply), &rlen) == 0, "WPA2 Msg1->Msg2");
    CHECK(rlen == WPA_EAPOL_HDR_LEN + 22U, "WPA2 Msg2 carries 22B RSN IE");
    wpa_eapol_key_hdr_t m2h;
    CHECK(wpa_eapol_decode(reply, rlen, &m2h, NULL) == 0 && (m2h.key_info & WPA_KEY_INFO_MIC),
          "WPA2 Msg2 MIC flag set");

    /* Msg3 (AP -> STA) with RFC 3394 wrapped GTK KDE */
    uint8_t kde[32], wrapped[40], m3[256];
    size_t kde_len = 0;
    build_gtk_kde(1, gtk, 16, kde, &kde_len);
    CHECK(wpa2_aes_key_wrap(ap_ptk + 16, kde, kde_len, wrapped) == 0, "AP wrap GTK KDE");
    memset(&h, 0, sizeof(h));
    h.eapol_ver = 2; h.desc_type = WPA_KEY_DESC_RSN;
    h.key_info = WPA_KEY_INFO_VER_WPA2 | WPA_KEY_INFO_TYPE_PAIR | WPA_KEY_INFO_INSTALL |
                 WPA_KEY_INFO_ACK | WPA_KEY_INFO_MIC | WPA_KEY_INFO_SECURE | WPA_KEY_INFO_ENC_DATA;
    h.key_len = 16; h.replay_counter = 11;
    memcpy(h.nonce, an, 32);
    h.key_data_len = (uint16_t)(kde_len + 8U);
    size_t m3_len = wpa_eapol_encode(&h, wrapped, m3, sizeof(m3));
    wpa_eapol_mic_for_proto(WPA_PROTO_WPA2, ap_ptk, m3, m3_len, m3 + 81);
    CHECK(wifi_handle_eapol(0, m3, m3_len, reply, sizeof(reply), &rlen) == 0, "WPA2 Msg3->Msg4");
    const wifi_dev_t *d = wifi_get_dev(0);
    CHECK(d->state == WIFI_STATE_CONNECTED && d->wpa.gtk_installed &&
          d->wpa.gtk_id == 1 && memcmp(d->wpa.gtk, gtk, 16) == 0,
          "WPA2 connected + GTK unwrapped accurately");

    /* Replay rejection on Msg3 */
    CHECK(wifi_handle_eapol(0, m3, m3_len, reply, sizeof(reply), &rlen) < 0, "WPA2 rejects replayed Msg3");

    /* Group Key Handshake rekey (GTK id=2) */
    uint8_t gtk2[16];
    for (int i = 0; i < 16; i++) gtk2[i] = (uint8_t)(0xD0 + i);
    build_gtk_kde(2, gtk2, 16, kde, &kde_len);
    CHECK(wpa2_aes_key_wrap(ap_ptk + 16, kde, kde_len, wrapped) == 0, "AP wrap GTK2 KDE");
    memset(&h, 0, sizeof(h));
    h.eapol_ver = 2; h.desc_type = WPA_KEY_DESC_RSN;
    h.key_info = WPA_KEY_INFO_VER_WPA2 | WPA_KEY_INFO_ACK | WPA_KEY_INFO_MIC |
                 WPA_KEY_INFO_SECURE | WPA_KEY_INFO_ENC_DATA | (2U << WPA_KEY_INFO_IDX_SHIFT);
    h.key_len = 16; h.replay_counter = 12;
    h.key_data_len = (uint16_t)(kde_len + 8U);
    size_t gm1_len = wpa_eapol_encode(&h, wrapped, m3, sizeof(m3));
    wpa_eapol_mic_for_proto(WPA_PROTO_WPA2, ap_ptk, m3, gm1_len, m3 + 81);
    CHECK(wifi_handle_eapol(0, m3, gm1_len, reply, sizeof(reply), &rlen) == 0, "WPA2 Group Msg1->Msg2");
    CHECK(d->wpa.gtk_id == 2 && memcmp(d->wpa.gtk, gtk2, 16) == 0, "WPA2 GTK rekeyed to id=2");

    /* Data plane CCMP round-trip + replay rejection */
    wpa2_ctx_t peer = d->wpa;
    memcpy(peer.aa, spa, 6); memcpy(peer.spa, aa, 6); /* swap roles for AP->STA decrypt */
    const uint8_t payload[] = "AX201 WPA2-CCMP live frame payload";
    uint8_t hdr8[8], ct[128], pt[128];
    size_t ct_len = 0, pt_len = 0;
    CHECK(wpa_ctx_encrypt_data(&peer, 0, payload, sizeof(payload), hdr8, ct, &ct_len) == 0, "WPA2 encrypt data");
    wpa2_ctx_t sta = d->wpa;
    CHECK(wpa_ctx_decrypt_data(&sta, false, 0, hdr8, ct, ct_len, pt, &pt_len) == 0 &&
          pt_len == sizeof(payload) && memcmp(pt, payload, sizeof(payload)) == 0, "WPA2 decrypt data");
    CHECK(wpa_ctx_decrypt_data(&sta, false, 0, hdr8, ct, ct_len, pt, &pt_len) == -5, "WPA2 replay rejected");
}

static void test_wpa1_full_handshake_and_countermeasure(void) {
    uint8_t aa[6] = { 0x00,0x11,0x22,0x33,0x44,0x55 };
    uint8_t spa[6] = { 0x02,0x80,0x86,0x06,0xF0,0x02 };
    uint8_t an[32], sn[32], pmk[32], ap_ptk[64], gtk[32];
    for (int i = 0; i < 32; i++) {
        an[i] = (uint8_t)(0x55 + i);
        sn[i] = (uint8_t)(0x11 + i);
        gtk[i] = (uint8_t)(0x90 + i);
    }

    CHECK(wifi_configure_psk(0, "Legacy-AP", "wpa1-tkip-secret",
                             WPA_PROTO_WPA1, WPA_CIPHER_TKIP, WPA_CIPHER_TKIP,
                             aa, spa, sn) == 0, "configure WPA1-PSK on AX201");
    wpa2_derive_pmk("wpa1-tkip-secret", "Legacy-AP", pmk);
    wpa2_derive_ptk(pmk, aa, spa, an, sn, ap_ptk);

    wpa_eapol_key_hdr_t h;
    uint8_t frame[256], reply[256], enc_gtk[32], rc4k[32];
    size_t rlen = 0;

    /* WPA1 Msg1 */
    memset(&h, 0, sizeof(h));
    h.eapol_ver = 1; h.desc_type = WPA_KEY_DESC_WPA1;
    h.key_info = WPA_KEY_INFO_VER_WPA1 | WPA_KEY_INFO_TYPE_PAIR | WPA_KEY_INFO_ACK;
    h.key_len = 32; h.replay_counter = 1;
    memcpy(h.nonce, an, 32);
    size_t flen = wpa_eapol_encode(&h, NULL, frame, sizeof(frame));
    CHECK(wifi_handle_eapol(0, frame, flen, reply, sizeof(reply), &rlen) == 0, "WPA1 Msg1->Msg2");
    CHECK(rlen == WPA_EAPOL_HDR_LEN + 24U, "WPA1 Msg2 carries 24B WPA IE");

    /* WPA1 Msg3 (no GTK yet, then Group Msg1 with RC4-encrypted GTK) */
    memset(&h, 0, sizeof(h));
    h.eapol_ver = 1; h.desc_type = WPA_KEY_DESC_WPA1;
    h.key_info = WPA_KEY_INFO_VER_WPA1 | WPA_KEY_INFO_TYPE_PAIR |
                 WPA_KEY_INFO_INSTALL | WPA_KEY_INFO_ACK | WPA_KEY_INFO_MIC;
    h.key_len = 32; h.replay_counter = 2;
    memcpy(h.nonce, an, 32);
    flen = wpa_eapol_encode(&h, NULL, frame, sizeof(frame));
    wpa_eapol_mic_for_proto(WPA_PROTO_WPA1, ap_ptk, frame, flen, frame + 81);
    CHECK(wifi_handle_eapol(0, frame, flen, reply, sizeof(reply), &rlen) == 0, "WPA1 Msg3->Msg4");

    /* WPA1 Group Msg1 (RC4 key = key_iv || KEK, drop 256) */
    memset(&h, 0, sizeof(h));
    h.eapol_ver = 1; h.desc_type = WPA_KEY_DESC_WPA1;
    h.key_info = WPA_KEY_INFO_VER_WPA1 | WPA_KEY_INFO_ACK | WPA_KEY_INFO_MIC |
                 WPA_KEY_INFO_SECURE | WPA_KEY_INFO_ENC_DATA | (1U << WPA_KEY_INFO_IDX_SHIFT);
    h.key_len = 32; h.replay_counter = 3;
    for (int i = 0; i < 16; i++) h.key_iv[i] = (uint8_t)(0x77 + i);
    memcpy(rc4k, h.key_iv, 16);
    memcpy(rc4k + 16, ap_ptk + 16, 16);
    wpa_rc4_crypt(rc4k, 32, 256, gtk, 32, enc_gtk);
    h.key_data_len = 32;
    flen = wpa_eapol_encode(&h, enc_gtk, frame, sizeof(frame));
    wpa_eapol_mic_for_proto(WPA_PROTO_WPA1, ap_ptk, frame, flen, frame + 81);
    CHECK(wifi_handle_eapol(0, frame, flen, reply, sizeof(reply), &rlen) == 0, "WPA1 Group Msg1->Msg2");
    const wifi_dev_t *d = wifi_get_dev(0);
    CHECK(d->wpa.gtk_installed && d->wpa.gtk_id == 1 && d->wpa.gtk_len == 32 &&
          memcmp(d->wpa.gtk, gtk, 32) == 0, "WPA1 RC4 GTK decrypted");

    /* TKIP data round-trip (note: mirror TX/RX MIC keys for AP->STA simulation) */
    wpa2_ctx_t sta = d->wpa;
    wpa2_ctx_t ap  = d->wpa;
    memcpy(ap.aa, spa, 6); memcpy(ap.spa, aa, 6);
    memcpy(ap.ptk + 32 + 16, sta.ptk + 32 + 24, 8);
    memcpy(ap.ptk + 32 + 24, sta.ptk + 32 + 16, 8);

    const uint8_t payload[] = "AX201 WPA1-TKIP frame";
    uint8_t hdr8[8], ct[128], pt[128];
    size_t ct_len = 0, pt_len = 0;
    CHECK(wpa_ctx_encrypt_data(&ap, 0, payload, sizeof(payload), hdr8, ct, &ct_len) == 0, "WPA1 TKIP encrypt");
    CHECK(wpa_ctx_decrypt_data(&sta, false, 0, hdr8, ct, ct_len, pt, &pt_len) == 0 &&
          pt_len == sizeof(payload) && memcmp(pt, payload, sizeof(payload)) == 0, "WPA1 TKIP decrypt");
    CHECK(wpa_ctx_decrypt_data(&sta, false, 0, hdr8, ct, ct_len, pt, &pt_len) == -5, "WPA1 TKIP replay rejected");

    /* Test Michael MIC countermeasure lockout after 2 corrupted MIC frames */
    uint8_t bad_tk32[32];
    memcpy(bad_tk32, ap.ptk + 32, 32);
    bad_tk32[16] ^= 0xFFU; /* corrupt TX MIC key so ICV stays valid while Michael MIC fails */
    uint8_t b_hdr[8], b_ct[128];
    size_t b_ct_len = 0;
    CHECK(wpa_tkip_encrypt(bad_tk32, aa, spa, aa, 0, 99ULL, payload, sizeof(payload), b_hdr, b_ct, &b_ct_len) == 0,
          "craft bad-MIC TKIP frame");
    CHECK(wpa_ctx_decrypt_data(&sta, false, 0, b_hdr, b_ct, b_ct_len, pt, &pt_len) == -3, "1st Michael MIC failure");
    CHECK(!sta.countermeasure, "countermeasure not triggered on 1st failure");
    CHECK(wpa_ctx_decrypt_data(&sta, false, 0, b_hdr, b_ct, b_ct_len, pt, &pt_len) == -3, "2nd Michael MIC failure");
    CHECK(sta.countermeasure, "countermeasure triggered on 2nd failure");
}

static size_t append_ie(uint8_t *buf, size_t off, uint8_t id, const uint8_t *data, uint8_t len) {
    buf[off++] = id;
    buf[off++] = len;
    if (len && data) memcpy(buf + off, data, len);
    return off + len;
}

static size_t build_beacon_ies(uint8_t *out, const char *ssid, uint8_t ch,
                               bool add_rsn, wpa_cipher_t rsn_pw, bool add_sae,
                               bool add_wpa1, wpa_cipher_t w1_pw) {
    size_t off = 0;
    size_t slen = ssid ? strlen(ssid) : 0;
    off = append_ie(out, off, 0x00U, (const uint8_t *)ssid, (uint8_t)slen);
    off = append_ie(out, off, 0x03U, &ch, 1U);
    if (add_rsn) {
        if (add_sae) {
            /* RSN IE with AKM = SAE (00:0F:AC:08) only */
            uint8_t sae_ie[22];
            wpa_build_rsn_ie(sae_ie, sizeof(sae_ie), rsn_pw, rsn_pw);
            sae_ie[19] = 0x08U;
            memcpy(out + off, sae_ie, 22);
            off += 22;
        } else {
            off += wpa_build_rsn_ie(out + off, 64, rsn_pw, rsn_pw);
        }
    }
    if (add_wpa1) {
        off += wpa_build_wpa1_ie(out + off, 64, w1_pw, w1_pw);
    }
    return off;
}

typedef struct {
    int        eapol_step;
    bool       keys_installed;
    bool       disconnected;
    wpa_proto_t ap_proto;
    uint8_t    ap_mac[6];
    uint8_t    sta_mac[6];
    uint8_t    anonce[32];
    uint8_t    snonce[32];
    uint8_t    ap_pmk[32];
    uint8_t    ap_ptk[64];
} mock_ap_radio_t;

static int mock_radio_scan(void *ctx) {
    (void)ctx;
    uint8_t ies[128];
    const uint8_t b_open[6]  = { 0x00,0x11,0x22,0x33,0x44,0x01 };
    const uint8_t b_mix[6]   = { 0x00,0x11,0x22,0x33,0x44,0x02 };
    const uint8_t b_wpa1[6]  = { 0x00,0x11,0x22,0x33,0x44,0x03 };
    const uint8_t b_wep[6]   = { 0x00,0x11,0x22,0x33,0x44,0x04 };
    const uint8_t b_wpa3[6]  = { 0x00,0x11,0x22,0x33,0x44,0x05 };
    const uint8_t b_hid[6]   = { 0x00,0x11,0x22,0x33,0x44,0x06 };

    size_t n = build_beacon_ies(ies, "CafeOpen", 1, false, WPA_CIPHER_NONE, false, false, WPA_CIPHER_NONE);
    wifi_ingest_beacon(b_open, -72, 0x0001U, ies, n);

    n = build_beacon_ies(ies, "HomeMixed", 6, true, WPA_CIPHER_CCMP, false, true, WPA_CIPHER_TKIP);
    wifi_ingest_beacon(b_mix, -48, 0x0011U, ies, n);

    /* Duplicate BSSID with stronger RSSI should update in place, not duplicate */
    wifi_ingest_beacon(b_mix, -44, 0x0011U, ies, n);

    n = build_beacon_ies(ies, "LegacyWPA1", 11, false, WPA_CIPHER_NONE, false, true, WPA_CIPHER_TKIP);
    wifi_ingest_beacon(b_wpa1, -60, 0x0011U, ies, n);

    n = build_beacon_ies(ies, "OldWEP", 3, false, WPA_CIPHER_NONE, false, false, WPA_CIPHER_NONE);
    wifi_ingest_beacon(b_wep, -80, 0x0011U, ies, n);

    n = build_beacon_ies(ies, "OnlyWPA3", 36, true, WPA_CIPHER_CCMP, true, false, WPA_CIPHER_NONE);
    wifi_ingest_beacon(b_wpa3, -55, 0x0011U, ies, n);

    n = build_beacon_ies(ies, "", 9, true, WPA_CIPHER_CCMP, false, false, WPA_CIPHER_NONE);
    wifi_ingest_beacon(b_hid, -88, 0x0011U, ies, n);
    return 6;
}

static int mock_radio_assoc(void *ctx, const wifi_ap_t *ap, const uint8_t spa[6],
                            const uint8_t *ie, size_t ie_len, uint8_t out_snonce[32]) {
    (void)ie; (void)ie_len;
    mock_ap_radio_t *r = (mock_ap_radio_t *)ctx;
    r->eapol_step = 0;
    r->keys_installed = false;
    r->disconnected = false;
    r->ap_proto = ap->best_proto;
    memcpy(r->ap_mac, ap->bssid, 6);
    memcpy(r->sta_mac, spa, 6);
    for (int i = 0; i < 32; i++) {
        r->anonce[i] = (uint8_t)(0xA1 + i);
        r->snonce[i] = (uint8_t)(0x31 + i);
    }
    memcpy(out_snonce, r->snonce, 32);
    return 0;
}

static int mock_radio_exchange_eapol(void *ctx, const uint8_t *tx, size_t tx_len,
                                     uint8_t *rx, size_t rx_cap, size_t *rx_len) {
    mock_ap_radio_t *r = (mock_ap_radio_t *)ctx;
    wpa_eapol_key_hdr_t h;
    *rx_len = 0;
    if (r->eapol_step == 0 && tx == NULL) {
        /* AP -> STA Msg1 */
        memset(&h, 0, sizeof(h));
        h.eapol_ver = (r->ap_proto == WPA_PROTO_WPA1) ? 1 : 2;
        h.desc_type = (r->ap_proto == WPA_PROTO_WPA1) ? WPA_KEY_DESC_WPA1 : WPA_KEY_DESC_RSN;
        h.key_info  = (uint16_t)(((r->ap_proto == WPA_PROTO_WPA1) ? WPA_KEY_INFO_VER_WPA1 : WPA_KEY_INFO_VER_WPA2) |
                                 WPA_KEY_INFO_TYPE_PAIR | WPA_KEY_INFO_ACK);
        h.key_len   = (r->ap_proto == WPA_PROTO_WPA1) ? 32 : 16;
        h.replay_counter = 1;
        memcpy(h.nonce, r->anonce, 32);
        *rx_len = wpa_eapol_encode(&h, NULL, rx, rx_cap);
        r->eapol_step = 1;
        return 0;
    }
    if (r->eapol_step == 1 && tx && tx_len >= WPA_EAPOL_HDR_LEN) {
        /* STA -> AP Msg2, verify and reply Msg3 */
        wpa2_derive_ptk(r->ap_pmk, r->ap_mac, r->sta_mac, r->anonce, r->snonce, r->ap_ptk);
        wpa_eapol_key_hdr_t m2h;
        if (wpa_eapol_decode(tx, tx_len, &m2h, NULL) != 0) return -1;
        uint8_t copy[256], exp_mic[16];
        memcpy(copy, tx, tx_len);
        memset(copy + 81, 0, 16);
        wpa_eapol_mic_for_proto(r->ap_proto, r->ap_ptk, copy, tx_len, exp_mic);
        if (memcmp(exp_mic, m2h.key_mic, 16) != 0) {
            /* Send a Msg3 signed with wrong key so supplicant cleanly rejects MIC */
            uint8_t bad_ptk[64];
            memset(bad_ptk, 0xEE, sizeof(bad_ptk));
            memset(&h, 0, sizeof(h));
            h.eapol_ver = (r->ap_proto == WPA_PROTO_WPA1) ? 1 : 2;
            h.desc_type = (r->ap_proto == WPA_PROTO_WPA1) ? WPA_KEY_DESC_WPA1 : WPA_KEY_DESC_RSN;
            h.key_info  = (uint16_t)(((r->ap_proto == WPA_PROTO_WPA1) ? WPA_KEY_INFO_VER_WPA1 : WPA_KEY_INFO_VER_WPA2) |
                                     WPA_KEY_INFO_TYPE_PAIR | WPA_KEY_INFO_INSTALL | WPA_KEY_INFO_ACK | WPA_KEY_INFO_MIC);
            h.replay_counter = 2;
            memcpy(h.nonce, r->anonce, 32);
            *rx_len = wpa_eapol_encode(&h, NULL, rx, rx_cap);
            wpa_eapol_mic_for_proto(r->ap_proto, bad_ptk, rx, *rx_len, rx + 81);
            r->eapol_step = 2;
            return 0;
        }
        uint8_t gtk[16], kde[32], wrapped[40];
        for (int i = 0; i < 16; i++) gtk[i] = (uint8_t)(0x40 + i);
        memset(&h, 0, sizeof(h));
        h.eapol_ver = (r->ap_proto == WPA_PROTO_WPA1) ? 1 : 2;
        h.desc_type = (r->ap_proto == WPA_PROTO_WPA1) ? WPA_KEY_DESC_WPA1 : WPA_KEY_DESC_RSN;
        h.key_info  = (uint16_t)(((r->ap_proto == WPA_PROTO_WPA1) ? WPA_KEY_INFO_VER_WPA1 : WPA_KEY_INFO_VER_WPA2) |
                                 WPA_KEY_INFO_TYPE_PAIR | WPA_KEY_INFO_INSTALL | WPA_KEY_INFO_ACK | WPA_KEY_INFO_MIC);
        h.key_len   = (r->ap_proto == WPA_PROTO_WPA1) ? 32 : 16;
        h.replay_counter = 2;
        memcpy(h.nonce, r->anonce, 32);
        if (r->ap_proto == WPA_PROTO_WPA2) {
            size_t kde_len = 0;
            build_gtk_kde(1, gtk, 16, kde, &kde_len);
            wpa2_aes_key_wrap(r->ap_ptk + 16, kde, kde_len, wrapped);
            h.key_info |= WPA_KEY_INFO_SECURE | WPA_KEY_INFO_ENC_DATA;
            h.key_data_len = (uint16_t)(kde_len + 8U);
            *rx_len = wpa_eapol_encode(&h, wrapped, rx, rx_cap);
        } else {
            *rx_len = wpa_eapol_encode(&h, NULL, rx, rx_cap);
        }
        wpa_eapol_mic_for_proto(r->ap_proto, r->ap_ptk, rx, *rx_len, rx + 81);
        r->eapol_step = 2;
        return 0;
    }
    if (r->eapol_step == 2) {
        r->eapol_step = 3;
        return 0; /* Msg4 received, done */
    }
    return -1;
}

static int mock_radio_set_keys(void *ctx, const wpa2_ctx_t *wpa) {
    (void)wpa;
    ((mock_ap_radio_t *)ctx)->keys_installed = true;
    return 0;
}

static void mock_radio_disconnect(void *ctx) {
    ((mock_ap_radio_t *)ctx)->disconnected = true;
}

static void test_discovery_scan_and_autoconnect(void) {
    /* 1. PSK validation & 64-hex raw PMK derivation */
    CHECK(!wpa2_is_valid_psk("short"), "reject PSK < 8 chars");
    CHECK(wpa2_is_valid_psk("valid-wpa2-key"), "accept ASCII 8..63 PSK");
    uint8_t pmk_ascii[32], pmk_hex[32];
    wpa2_derive_pmk("valid-wpa2-key", "HomeMixed", pmk_ascii);
    char hex64[65];
    for (int i = 0; i < 32; i++) sprintf(hex64 + i * 2, "%02x", pmk_ascii[i]);
    hex64[64] = '\0';
    CHECK(wpa2_is_valid_psk(hex64), "accept 64-hex raw PMK");
    wpa2_derive_pmk(hex64, "HomeMixed", pmk_hex);
    CHECK(memcmp(pmk_ascii, pmk_hex, 32) == 0, "64-hex PSK decodes directly to identical PMK");

    /* 2. Honest error when zero adapters exist */
    wifi_registry_reset();
    CHECK(wifi_scan_start(0) == WIFI_ERR_NO_ADAPTER, "scan reports NO_ADAPTER when absent");
    CHECK(wifi_connect(0, "HomeMixed", "valid-wpa2-key", WIFI_SEC_AUTO) == WIFI_ERR_NO_ADAPTER,
          "connect reports NO_ADAPTER when absent");

    /* 3. Honest error when AX201 detected without firmware */
    int ax = wifi_register_pci_info(0, 0x14, 3, 0x8086, 0x06F0, 0x8086, 0x0074, 0, 2, 0x80, 0, 0xD0400000ULL);
    CHECK(ax == 0, "re-register AX201");
    CHECK(wifi_scan_start(ax) == WIFI_ERR_NEEDS_FIRMWARE, "scan reports NEEDS_FIRMWARE without ucode");

    /* 4. Attach mock radio ops & verify scan dedup + RSSI sorting + auto-discovery */
    mock_ap_radio_t ap;
    memset(&ap, 0, sizeof(ap));
    wifi_hw_ops_t ops = {
        &ap, mock_radio_scan, mock_radio_assoc, mock_radio_exchange_eapol,
        mock_radio_set_keys, mock_radio_disconnect
    };
    CHECK(wifi_register_hw_ops(ax, &ops) == WIFI_ERR_OK, "register hw_ops");
    CHECK(wifi_scan_start(ax) == 6, "scan discovers 6 unique APs (duplicate BSSID merged)");
    CHECK(wifi_scan_get(0) && strcmp(wifi_scan_get(0)->ssid, "HomeMixed") == 0 &&
          wifi_scan_get(0)->rssi_dbm == -44 && strcmp(wifi_scan_get(0)->sec_label, "WPA/WPA2") == 0,
          "strongest AP sorted first & mixed WPA/WPA2 detected");
    CHECK(wifi_scan_get(0)->quality_pct == 100U, "-44 dBm maps to 100% quality");

    int idx_wep = wifi_find_ap_by_ssid("OldWEP");
    CHECK(idx_wep >= 0 && wifi_scan_get(idx_wep)->has_wep, "WEP AP flagged honestly");
    int idx_wpa3 = wifi_find_ap_by_ssid("OnlyWPA3");
    CHECK(idx_wpa3 >= 0 && wifi_scan_get(idx_wpa3)->has_wpa3, "WPA3-SAE-only AP flagged");

    /* 5. Auto-connect to mixed WPA/WPA2 AP -> negotiates WPA2-CCMP & completes 4-way */
    wpa2_derive_pmk("valid-wpa2-key", "HomeMixed", ap.ap_pmk);
    CHECK(wifi_connect(ax, "HomeMixed", "valid-wpa2-key", WIFI_SEC_AUTO) == WIFI_ERR_OK,
          "auto-connect to mixed WPA/WPA2 succeeds");
    wifi_status_t st;
    CHECK(wifi_get_status(ax, &st) == 0 && st.connected &&
          st.active_proto == WPA_PROTO_WPA2 && st.active_pairwise == WPA_CIPHER_CCMP &&
          strcmp(st.ssid, "HomeMixed") == 0 && ap.keys_installed,
          "status reports connected WPA2-CCMP with keys installed");

    /* 6. Wrong password rejected with WIFI_ERR_AUTH_FAILED */
    CHECK(wifi_connect(ax, "HomeMixed", "wrong-password-123", WIFI_SEC_AUTO) == WIFI_ERR_AUTH_FAILED,
          "wrong password fails EAPOL MIC check");
    CHECK(wifi_get_status(ax, &st) == 0 && !st.connected && st.state == WIFI_STATE_FAILED,
          "status transitions to FAILED on wrong password");

    /* 7. Forced OPEN on WPA2 AP rejected with WIFI_ERR_SEC_MISMATCH */
    CHECK(wifi_connect(ax, "HomeMixed", "", WIFI_SEC_OPEN) == WIFI_ERR_SEC_MISMATCH,
          "reject OPEN forced on WPA2 AP");

    /* 8. Auto-connect to legacy WPA1-TKIP AP */
    wpa2_derive_pmk("legacy-pass-1", "LegacyWPA1", ap.ap_pmk);
    CHECK(wifi_connect(ax, "LegacyWPA1", "legacy-pass-1", WIFI_SEC_AUTO) == WIFI_ERR_OK,
          "auto-connect to WPA1-TKIP succeeds");
    CHECK(wifi_get_status(ax, &st) == 0 && st.connected &&
          st.active_proto == WPA_PROTO_WPA1 && st.active_pairwise == WPA_CIPHER_TKIP,
          "status reports connected WPA1-TKIP");

    /* 9. Auto-connect to Open AP without password */
    CHECK(wifi_connect(ax, "CafeOpen", "", WIFI_SEC_AUTO) == WIFI_ERR_OK,
          "auto-connect to Open AP succeeds");
    CHECK(wifi_get_status(ax, &st) == 0 && st.connected && st.active_proto == WPA_PROTO_OPEN,
          "status reports connected Open");

    /* 10. Disconnect clears active connection cleanly */
    CHECK(wifi_disconnect(ax) == WIFI_ERR_OK && ap.disconnected, "disconnect calls hw_ops");
    CHECK(wifi_get_status(ax, &st) == 0 && !st.connected && st.ssid[0] == '\0',
          "status cleared after disconnect");
}

int main(void) {
    CHECK(wpa2_selftest(), "wpa2_selftest() RFC/FIPS/IEEE 802.11i vectors");
    test_hw_database_and_compat_ids();
    test_iwl_mmio_and_firmware();
    test_wpa2_full_handshake_and_data();
    test_wpa1_full_handshake_and_countermeasure();
    test_discovery_scan_and_autoconnect();

    printf("[WIFI-WPA-TEST] %d / %d checks PASSED (%d failed)\n",
           g_checks - g_fails, g_checks, g_fails);
    return g_fails ? 1 : 0;
}
