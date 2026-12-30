#ifndef AMIGAOS68K_WPA2_H
#define AMIGAOS68K_WPA2_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Clean-room IEEE 802.11i WPA1 / WPA2 Security Engine.
 * Strictly C11 / MSVC-compatible (zero VLAs, zero GNU attributes).
 *
 * Implements:
 *   - MD5 (RFC 1321) & HMAC-MD5 (RFC 2104)          [WPA1 EAPOL-Key v1 MIC]
 *   - SHA-1 (FIPS 180-4) & HMAC-SHA1 (RFC 2104)     [WPA2 EAPOL-Key v2 MIC]
 *   - PBKDF2-HMAC-SHA1 (4096 iterations -> PMK)     [WPA1/WPA2-PSK]
 *   - PRF-512 Pairwise Key Expansion (PMK -> PTK)   [WPA1/WPA2]
 *   - RC4 / ARCFOUR (RFC 6229)                      [WPA1 TKIP & Key Data]
 *   - Michael 64-bit MIC (IEEE 802.11i 8.3.2.3)     [WPA1 TKIP]
 *   - TKIP Phase 1/2 Mixing & Encap/Decap           [WPA1]
 *   - AES-128 (FIPS 197) encrypt/decrypt            [WPA2]
 *   - AES Key Wrap / Unwrap (RFC 3394)              [WPA2 GTK/KDE unwrap]
 *   - AES-128-CCMP (RFC 3610 / IEEE 802.11i)        [WPA2]
 *   - RSN IE (0x30) & WPA1 Vendor IE (00:50:F2:01)  [build / parse]
 *   - Wire-format EAPOL-Key 4-Way & Group Key       [WPA1 + WPA2 supplicant]
 */

#define WPA2_PMK_LEN       32U
#define WPA2_PTK_LEN       64U
#define WPA2_KCK_LEN       16U
#define WPA2_KEK_LEN       16U
#define WPA2_TK_LEN        16U
#define WPA_TKIP_TK_LEN    32U  /* 16B enc + 8B TX MIC + 8B RX MIC */
#define WPA_GTK_MAX_LEN    32U
#define WPA2_NONCE_LEN     32U
#define WPA2_MIC_LEN       16U
#define WPA2_CCMP_MIC      8U
#define WPA_TKIP_MIC_LEN   8U
#define WPA_EAPOL_HDR_LEN  99U  /* 4B EAPOL + 95B EAPOL-Key fixed body */

/* EAPOL-Key descriptor types */
#define WPA_KEY_DESC_WPA1  254U /* 0xFE */
#define WPA_KEY_DESC_RSN   2U   /* 0x02 */

/* EAPOL-Key Key Information bits (IEEE 802.11i Table 8-13 / Fig 8-32) */
#define WPA_KEY_INFO_VER_MASK   0x0007U
#define WPA_KEY_INFO_VER_WPA1   0x0001U /* HMAC-MD5 MIC + RC4 key data */
#define WPA_KEY_INFO_VER_WPA2   0x0002U /* HMAC-SHA1 MIC + AES Key Wrap */
#define WPA_KEY_INFO_TYPE_PAIR  0x0008U /* 1=Pairwise, 0=Group */
#define WPA_KEY_INFO_IDX_SHIFT  4U
#define WPA_KEY_INFO_IDX_MASK   0x0030U
#define WPA_KEY_INFO_INSTALL    0x0040U
#define WPA_KEY_INFO_ACK        0x0080U
#define WPA_KEY_INFO_MIC        0x0100U
#define WPA_KEY_INFO_SECURE     0x0200U
#define WPA_KEY_INFO_ERROR      0x0400U
#define WPA_KEY_INFO_REQUEST    0x0800U
#define WPA_KEY_INFO_ENC_DATA   0x1000U

/* Protocol / cipher selectors */
typedef enum {
    WPA_PROTO_OPEN = 0,
    WPA_PROTO_WPA1 = 1,
    WPA_PROTO_WPA2 = 2
} wpa_proto_t;

typedef enum {
    WPA_CIPHER_NONE = 0,
    WPA_CIPHER_TKIP = 2, /* IEEE 802.11 suite type 2 */
    WPA_CIPHER_CCMP = 4  /* IEEE 802.11 suite type 4 */
} wpa_cipher_t;

typedef enum {
    WPA_AKM_NONE = 0,
    WPA_AKM_PSK  = 2     /* IEEE 802.11 suite type 2 */
} wpa_akm_t;

typedef enum {
    WPA2_STATE_IDLE = 0,
    WPA2_STATE_PMK_READY,
    WPA2_STATE_WAIT_MSG1,
    WPA2_STATE_WAIT_MSG3,
    WPA2_STATE_ESTABLISHED,
    WPA2_STATE_FAILED
} wpa2_state_t;

typedef struct {
    wpa_proto_t  proto;
    wpa_cipher_t pairwise;
    wpa_cipher_t group;
    wpa_akm_t    akm;
    uint16_t     version;
    uint16_t     caps;
} wpa_ie_info_t;

typedef struct {
    uint8_t  eapol_ver;          /* 1 or 2 */
    uint8_t  desc_type;          /* WPA_KEY_DESC_WPA1 or WPA_KEY_DESC_RSN */
    uint16_t key_info;
    uint16_t key_len;
    uint64_t replay_counter;
    uint8_t  nonce[WPA2_NONCE_LEN];
    uint8_t  key_iv[16];
    uint8_t  key_rsc[8];
    uint8_t  key_id[8];
    uint8_t  key_mic[WPA2_MIC_LEN];
    uint16_t key_data_len;
} wpa_eapol_key_hdr_t;

typedef struct {
    wpa2_state_t state;
    wpa_proto_t  proto;
    wpa_cipher_t pairwise_cipher;
    wpa_cipher_t group_cipher;
    uint8_t      aa[6];              /* Authenticator (AP) MAC */
    uint8_t      spa[6];             /* Supplicant (STA) MAC */
    uint8_t      anonce[WPA2_NONCE_LEN];
    uint8_t      snonce[WPA2_NONCE_LEN];
    uint8_t      pmk[WPA2_PMK_LEN];
    uint8_t      ptk[WPA2_PTK_LEN];  /* KCK[16] | KEK[16] | TK[16..32] */
    uint8_t      gtk[WPA_GTK_MAX_LEN];
    uint8_t      gtk_len;
    uint8_t      gtk_id;
    bool         gtk_installed;
    uint8_t      assoc_ie[64];       /* Sent in EAPOL-Key Msg2 */
    uint8_t      assoc_ie_len;
    uint64_t     replay_counter;
    uint64_t     pn_tx;              /* CCMP PN or TKIP TSC (48-bit) */
    uint64_t     pn_rx;
    uint64_t     g_pn_rx;            /* Group RX PN/TSC */
    uint32_t     mic_failures;       /* TKIP Michael MIC failure counter */
    bool         countermeasure;     /* True if >=2 MIC failures (60s lockout) */
} wpa2_ctx_t;

/* ==================== Hash / HMAC / KDF Primitives ==================== */
void wpa_md5(const uint8_t *data, size_t len, uint8_t out[16]);
void wpa_hmac_md5(const uint8_t *key, size_t key_len,
                  const uint8_t *data, size_t data_len,
                  uint8_t out[16]);

void wpa2_sha1(const uint8_t *data, size_t len, uint8_t out[20]);
void wpa2_hmac_sha1(const uint8_t *key, size_t key_len,
                    const uint8_t *data, size_t data_len,
                    uint8_t out[20]);
void wpa2_pbkdf2_sha1(const uint8_t *pass, size_t pass_len,
                      const uint8_t *salt, size_t salt_len,
                      uint32_t iterations, uint8_t *out, size_t out_len);
void wpa2_derive_pmk(const char *passphrase, const char *ssid, uint8_t pmk[WPA2_PMK_LEN]);
void wpa2_derive_ptk(const uint8_t pmk[WPA2_PMK_LEN],
                     const uint8_t aa[6], const uint8_t spa[6],
                     const uint8_t anonce[WPA2_NONCE_LEN],
                     const uint8_t snonce[WPA2_NONCE_LEN],
                     uint8_t ptk[WPA2_PTK_LEN]);

/* ==================== RC4 / Michael / TKIP (WPA1) ==================== */
void wpa_rc4_crypt(const uint8_t *key, size_t key_len, size_t drop_bytes,
                   const uint8_t *in, size_t len, uint8_t *out);

void wpa_michael_mic(const uint8_t key[8],
                     const uint8_t da[6], const uint8_t sa[6], uint8_t priority,
                     const uint8_t *data, size_t len,
                     uint8_t out_mic[WPA_TKIP_MIC_LEN]);

void wpa_tkip_mix_p1(const uint8_t tk[16], const uint8_t ta[6], uint32_t iv32, uint16_t p1k[5]);
void wpa_tkip_mix_p2(const uint8_t tk[16], const uint16_t p1k[5], uint16_t iv16, uint8_t rc4key[16]);

/* Encrypt/decrypt payload with TKIP (Michael MIC + IEEE 802.11 CRC32 ICV + RC4).
 * out_ct must hold (pt_len + 8 [MIC] + 4 [ICV]) bytes; out_iv8 holds 8-byte TKIP IV/ExtIV. */
int  wpa_tkip_encrypt(const uint8_t tk32[WPA_TKIP_TK_LEN],
                      const uint8_t ta[6], const uint8_t da[6], const uint8_t sa[6],
                      uint8_t priority, uint64_t tsc48,
                      const uint8_t *pt, size_t pt_len,
                      uint8_t out_iv8[8], uint8_t *out_ct, size_t *out_ct_len);
int  wpa_tkip_decrypt(const uint8_t tk32[WPA_TKIP_TK_LEN],
                      const uint8_t ta[6], const uint8_t da[6], const uint8_t sa[6],
                      uint8_t priority, const uint8_t iv8[8],
                      const uint8_t *ct, size_t ct_len,
                      uint8_t *out_pt, size_t *out_pt_len,
                      uint64_t *out_tsc48);

/* ==================== AES-128 / Key Wrap / CCMP (WPA2) ==================== */
void wpa2_aes128_encrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]);
void wpa2_aes128_decrypt_block(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]);

/* RFC 3394 AES Key Wrap / Unwrap (KEK=128-bit, plain_len must be multiple of 8 >= 16) */
int  wpa2_aes_key_wrap(const uint8_t kek[16], const uint8_t *plain, size_t plain_len,
                       uint8_t *out_wrapped);
int  wpa2_aes_key_unwrap(const uint8_t kek[16], const uint8_t *wrapped, size_t wrapped_len,
                         uint8_t *out_plain);

/* AES-128-CCMP (RFC 3610, nonce_len=13, mic_len=8) */
int  wpa2_ccmp_encrypt(const uint8_t tk[16], const uint8_t nonce[13],
                       const uint8_t *aad, size_t aad_len,
                       const uint8_t *pt, size_t pt_len,
                       uint8_t *ct, uint8_t mic[8]);
int  wpa2_ccmp_decrypt(const uint8_t tk[16], const uint8_t nonce[13],
                       const uint8_t *aad, size_t aad_len,
                       const uint8_t *ct, size_t ct_len,
                       const uint8_t mic[8], uint8_t *pt);

#define WPA_AKM_SAE_SUITE 8U /* IEEE 802.11 suite type 8 (WPA3-Personal SAE) */

typedef struct {
    char         ssid[33];
    uint8_t      channel;
    bool         hidden;
    bool         has_privacy;    /* 802.11 Capability Privacy bit (0x0010) */
    bool         has_wpa1;
    bool         has_wpa2;
    bool         has_wpa3_sae;
    bool         has_wep;        /* Privacy bit set with no WPA1/RSN IE */
    wpa_ie_info_t wpa1_ie;
    wpa_ie_info_t rsn_ie;
    wpa_proto_t  best_proto;     /* Auto-negotiated: WPA2 > WPA1 > Open */
    wpa_cipher_t best_pairwise;  /* CCMP > TKIP > NONE */
    wpa_cipher_t best_group;
} wpa_beacon_info_t;

bool   wpa2_is_valid_psk(const char *passphrase);
int    wpa_parse_beacon_ies(uint16_t cap_info, const uint8_t *ies, size_t ies_len,
                            wpa_beacon_info_t *out);

/* ==================== RSN (WPA2) & WPA1 Information Elements ==================== */
size_t wpa_build_rsn_ie(uint8_t *out, size_t cap, wpa_cipher_t pairwise, wpa_cipher_t group);
int    wpa_parse_rsn_ie(const uint8_t *ie, size_t ie_len, wpa_ie_info_t *out);
size_t wpa_build_wpa1_ie(uint8_t *out, size_t cap, wpa_cipher_t pairwise, wpa_cipher_t group);
int    wpa_parse_wpa1_ie(const uint8_t *ie, size_t ie_len, wpa_ie_info_t *out);
int    wpa_extract_gtk_kde(const uint8_t *key_data, size_t key_data_len,
                           uint8_t *out_gtk, uint8_t *out_gtk_len, uint8_t *out_gtk_id);

/* ==================== EAPOL-Key Supplicant (WPA1 + WPA2) ==================== */
void wpa2_ctx_init(wpa2_ctx_t *ctx, const uint8_t aa[6], const uint8_t spa[6],
                   const uint8_t pmk[WPA2_PMK_LEN], const uint8_t snonce[WPA2_NONCE_LEN]);
void wpa_ctx_init_ex(wpa2_ctx_t *ctx, wpa_proto_t proto,
                     wpa_cipher_t pairwise, wpa_cipher_t group,
                     const uint8_t aa[6], const uint8_t spa[6],
                     const uint8_t pmk[WPA2_PMK_LEN], const uint8_t snonce[WPA2_NONCE_LEN]);

/* Legacy & proto-aware MIC helpers */
void wpa2_eapol_mic(const uint8_t kck[WPA2_KCK_LEN], const uint8_t *eapol, size_t len, uint8_t out_mic[WPA2_MIC_LEN]);
void wpa_eapol_mic_for_proto(wpa_proto_t proto, const uint8_t kck[WPA2_KCK_LEN],
                             const uint8_t *eapol, size_t len, uint8_t out_mic[WPA2_MIC_LEN]);

/* Wire-format EAPOL-Key header serialize/parse */
size_t wpa_eapol_encode(const wpa_eapol_key_hdr_t *hdr, const uint8_t *key_data,
                        uint8_t *out_frame, size_t out_cap);
int    wpa_eapol_decode(const uint8_t *frame, size_t frame_len,
                        wpa_eapol_key_hdr_t *out_hdr, const uint8_t **out_key_data);

/* Legacy 4-Way helpers (preserved for backward compatibility) */
int  wpa2_handle_msg1(wpa2_ctx_t *ctx, const uint8_t anonce[WPA2_NONCE_LEN], uint64_t replay,
                      uint8_t out_mic[WPA2_MIC_LEN], const uint8_t *eapol_msg2_zeroed, size_t msg2_len);
int  wpa2_handle_msg3(wpa2_ctx_t *ctx, uint64_t replay,
                      const uint8_t *eapol_msg3, size_t msg3_len,
                      const uint8_t msg3_mic[WPA2_MIC_LEN],
                      const uint8_t *eapol_msg4_zeroed, size_t msg4_len,
                      uint8_t out_msg4_mic[WPA2_MIC_LEN]);

/* Full wire-format supplicant state machine (handles 4-Way Msg1, Msg3 + GTK unwrap, Group Msg1).
 * Returns bytes written into out_reply (>0) on success, <0 on error/reject. */
int  wpa_supplicant_rx_eapol(wpa2_ctx_t *ctx,
                             const uint8_t *rx_frame, size_t rx_len,
                             uint8_t *out_reply, size_t out_cap, size_t *out_reply_len);

/* Context data-plane helpers (auto-selects CCMP or TKIP, updates PN/TSC & checks replay) */
int  wpa_ctx_encrypt_data(wpa2_ctx_t *ctx, uint8_t priority,
                          const uint8_t *pt, size_t pt_len,
                          uint8_t out_hdr8[8], uint8_t *out_ct, size_t *out_ct_len);
int  wpa_ctx_decrypt_data(wpa2_ctx_t *ctx, bool is_group, uint8_t priority,
                          const uint8_t hdr8[8],
                          const uint8_t *ct, size_t ct_len,
                          uint8_t *out_pt, size_t *out_pt_len);

/* Init & self-test against RFC/FIPS/IEEE 802.11i vectors */
bool wpa2_selftest(void);
void wpa2_driver_init(void);

#endif /* AMIGAOS68K_WPA2_H */
