#ifndef AERION_H
#define AERION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "amigaos68k/amiga_lvo.h"

#define AERION_VERSION        "0.3.8-aix"
#define AERION_CFG_DIR        "/sys/Prefs/Env-Archive/Aerion"
#define AERION_ACCOUNTS_PATH  "/sys/Prefs/Env-Archive/Aerion/accounts.ini"
#define AERION_CONTACTS_PATH  "/sys/Prefs/Env-Archive/Aerion/contacts.vcf"
#define AERION_MESSAGES_PATH  "/sys/Prefs/Env-Archive/Aerion/messages.dat"
#define AERION_ATTACH_DIR     "/sys/Prefs/Env-Archive/Aerion/attachments"
#define AERION_MAILTO_DIR     "/ram/mailto_queue"
#define AERION_GDRIVE_CFG     "/sys/Prefs/Env-Archive/GDrive/config.ini"

#define AERION_MAX_ACCOUNTS   8
#define AERION_MAX_FOLDERS    24
#define AERION_MAX_MSGS       96
#define AERION_MAX_ATTACH     6
#define AERION_MAX_CONTACTS   192
#define AERION_MAX_FILT       96

/* Provider presets (matches upstream hkdb/aerion) */
enum {
    PROV_GMAIL = 0,
    PROV_OUTLOOK,
    PROV_YAHOO,
    PROV_FASTMAIL,
    PROV_ICLOUD,
    PROV_PROTON,
    PROV_MAILFENCE,
    PROV_ZOHO,
    PROV_MAILBOX,
    PROV_CUSTOM
};

/* Auth types */
enum {
    AUTH_OAUTH2_GOOGLE = 0,
    AUTH_PASSWORD,
    AUTH_APP_PASSWORD
};

/* Folder roles */
enum {
    FLD_UNIFIED = 0,
    FLD_INBOX,
    FLD_STARRED,
    FLD_SENT,
    FLD_DRAFTS,
    FLD_ARCHIVE,
    FLD_SPAM,
    FLD_TRASH,
    FLD_CUSTOM
};

/* Message flags */
#define MSG_UNREAD             0x0001U
#define MSG_STARRED            0x0002U
#define MSG_HAS_ATTACH         0x0004U
#define MSG_TRACKERS_STRIPPED  0x0008U
#define MSG_PGP_SIGNED         0x0010U
#define MSG_SMIME_SIGNED       0x0020U
#define MSG_DRAFT              0x0040U

/* Contact sources */
enum {
    CONTACT_LOCAL = 0,
    CONTACT_GOOGLE,
    CONTACT_CARDDAV
};

/* Views */
enum {
    VIEW_MAIL = 0,
    VIEW_COMPOSE,
    VIEW_CONTACTS,
    VIEW_ACCOUNTS,
    VIEW_PALETTE,
    VIEW_HELP
};

/* Themes */
enum {
    THEME_DARK = 0,
    THEME_LIGHT,
    THEME_AMIGA
};

/* Filter chips */
enum {
    FILT_ALL = 0,
    FILT_UNREAD,
    FILT_STARRED,
    FILT_ATTACH
};

/* Ribbon tabs (1..5) */
enum {
    TAB_MAIL = 1,
    TAB_COMPOSE,
    TAB_CONTACTS,
    TAB_GOOGLE,
    TAB_VIEW
};

/* DataType groups (matching Amiga datatypes.h GID_*) */
#define AE_GID_SYSTEM    0x73797374UL
#define AE_GID_TEXT      0x74657874UL
#define AE_GID_DOCUMENT  0x646F6375UL
#define AE_GID_SOUND     0x736F756EUL
#define AE_GID_INSTR     0x696E7374UL
#define AE_GID_MUSIC     0x6D757369UL
#define AE_GID_PICTURE   0x70696374UL
#define AE_GID_ANIM      0x616E696DUL
#define AE_GID_MOVIE     0x6D6F7669UL

typedef struct aerion_account {
    bool     used;
    int      provider;
    int      auth_type;
    char     label[32];
    char     name[64];
    char     email[96];
    uint32_t color_argb;
    char     imap_host[96];
    uint16_t imap_port;
    bool     imap_tls;
    char     smtp_host[96];
    uint16_t smtp_port;
    bool     smtp_tls;
    char     password[96];
    char     carddav_url[192];
    char     signature[160];
    /* Google OAuth2 */
    char     client_id[160];
    char     client_secret[160];
    char     refresh_token[256];
    char     access_token[512];
    long     token_expiry;
    char     device_code[192];
    char     user_code[32];
    char     verify_url[128];
    char     gmail_api_base[160];
    char     people_api_base[160];
    char     token_url[160];
    char     device_url[160];
    /* Status */
    char     status[96];
    long     last_sync_ts;
    bool     use_gmail_api;
} aerion_account_t;

typedef struct aerion_folder {
    bool     used;
    int      account_idx; /* -1 for Unified Inbox */
    int      role;
    char     name[32];
    char     remote_id[48];
    int      unread_count;
    int      total_count;
} aerion_folder_t;

typedef struct aerion_attach {
    bool            used;
    char            filename[64];
    char            mime[48];
    char            path[192];
    uint32_t        size_bytes;
    bool            is_inline;
    bool            probed;
    bool            decoded;
    amiga_dt_info_t dt_info;
    uint32_t       *preview_argb;
    int             preview_w;
    int             preview_h;
    char           *preview_text;
    size_t          preview_text_len;
    char            dt_summary[64];
    /* Gmail lazy fetch ID */
    char            gmail_att_id[160];
} aerion_attach_t;

typedef struct aerion_msg {
    bool            used;
    char            id[64];
    char            thread_id[64];
    int             account_idx;
    int             folder_role;
    char            folder_name[32];
    char            from_name[64];
    char            from_addr[96];
    char            to[192];
    char            cc[128];
    char            bcc[128];
    char            subject[160];
    char            date_str[40];
    long            timestamp;
    uint32_t        flags;
    int             trackers_blocked;
    char            body_plain[4096];
    char            body_html[4096];
    char            rendered[4096];
    int             attach_count;
    aerion_attach_t attach[AERION_MAX_ATTACH];
} aerion_msg_t;

typedef struct aerion_contact {
    bool     used;
    int      source;
    char     name[64];
    char     email[96];
    char     phone[36];
    char     org[64];
    char     notes[96];
    char     resource_name[80];
    uint32_t avatar_color;
} aerion_contact_t;

typedef struct aerion_compose {
    int  account_idx;
    char to[192];
    char cc[128];
    char bcc[128];
    char subject[160];
    char body[4096];
    char attach_paths[4][192];
    int  attach_count;
    int  focus_field; /* 0=to, 1=cc, 2=subj, 3=body */
    bool show_ac;
    int  ac_matches[6];
    int  ac_count;
    int  ac_sel;
    bool fmt_bold;
    bool fmt_italic;
} aerion_compose_t;

typedef struct aerion_app {
    int               wb_win;
    int               win_w;
    int               win_h;
    uint32_t         *fb;
    bool              running;
    bool              dirty;

    int               theme;
    int               view_mode;
    int               ribbon_mode; /* 1=RBM_TABBED, 0=RBM_RIBBON */
    int               active_tab;
    bool              show_raw_html;

    aerion_account_t  accounts[AERION_MAX_ACCOUNTS];
    int               account_count;
    int               sel_account;

    aerion_folder_t   folders[AERION_MAX_FOLDERS];
    int               folder_count;
    int               sel_folder_idx;

    aerion_msg_t      msgs[AERION_MAX_MSGS];
    int               msg_count;
    int               filtered[AERION_MAX_FILT];
    int               filtered_count;
    int               sel_filt_idx;
    int               sel_msg_idx;
    int               sel_att_idx;

    int               filter_chip;
    char              search_q[96];
    bool              search_focused;
    int               msg_scroll;
    int               body_scroll;
    int               contact_scroll;

    aerion_contact_t  contacts[AERION_MAX_CONTACTS];
    int               contact_count;
    int               sel_contact;
    char              contact_q[64];
    bool              contact_q_focused;

    aerion_compose_t  comp;

    /* Command palette */
    char              pal_q[64];
    int               pal_sel;

    /* Audio state */
    bool              audio_playing;
    int               audio_att_msg;
    int               audio_att_idx;

    /* ARexx */
    int               rexx_handle;
    char              rexx_port[32];

    /* Status & timing */
    char              status[160];
    int               mailto_poll_tick;
    bool              needs_ribbon_rebuild;
} aerion_app_t;

/* Palette per theme */
typedef struct aerion_pal {
    uint32_t bg;
    uint32_t sidebar;
    uint32_t list_bg;
    uint32_t panel;
    uint32_t panel_alt;
    uint32_t border;
    uint32_t accent;
    uint32_t accent_soft;
    uint32_t text;
    uint32_t text_dim;
    uint32_t unread;
    uint32_t star;
    uint32_t danger;
    uint32_t ok;
    uint32_t btn;
    uint32_t btn_hi;
    uint32_t input_bg;
} aerion_pal_t;

/* aerion_store.c */
void aerion_provider_preset(aerion_account_t *a, int provider);
void aerion_store_init(aerion_app_t *app);
void aerion_store_load_accounts(aerion_app_t *app);
int  aerion_store_save_accounts(const aerion_app_t *app);
void aerion_store_load_contacts(aerion_app_t *app);
int  aerion_store_save_contacts(const aerion_app_t *app);
void aerion_store_load_messages(aerion_app_t *app);
int  aerion_store_save_messages(const aerion_app_t *app);
void aerion_store_seed_demo(aerion_app_t *app);
void aerion_rebuild_folders(aerion_app_t *app);
void aerion_apply_filter(aerion_app_t *app);
int  aerion_count_unread(const aerion_app_t *app, int account_idx, int role);
int  aerion_thread_count(const aerion_app_t *app, const char *thread_id);
int  aerion_parse_mailto(const char *uri, char *to, size_t to_sz,
                         char *cc, size_t cc_sz, char *bcc, size_t bcc_sz,
                         char *subj, size_t subj_sz, char *body, size_t body_sz);
void aerion_open_mailto(aerion_app_t *app, const char *uri, const char *extra_body);
int  aerion_poll_mailto_queue(aerion_app_t *app);
int  aerion_add_contact(aerion_app_t *app, const char *name, const char *email,
                        const char *phone, const char *org, int source, const char *res_name);
int  aerion_import_vcard_file(aerion_app_t *app, const char *path);
int  aerion_export_vcard_file(const aerion_app_t *app, const char *path);
void aerion_compose_update_autocomplete(aerion_app_t *app);
void aerion_str_trim(char *s);
bool aerion_str_icontains(const char *hay, const char *needle);

/* aerion_net.c */
void aerion_net_init(void);
void aerion_net_shutdown(void);
void aerion_html_to_readable(const char *html, char *out, size_t out_sz, int *trackers_blocked);
int  aerion_google_load_shared_creds(aerion_account_t *a);
int  aerion_google_device_auth_start(aerion_account_t *a, char *err_out, size_t err_sz);
int  aerion_google_device_auth_poll(aerion_account_t *a, char *err_out, size_t err_sz);
int  aerion_google_refresh_token(aerion_account_t *a, char *err_out, size_t err_sz);
int  aerion_gmail_sync(aerion_app_t *app, int acc_idx, char *msg_out, size_t msg_sz);
int  aerion_gmail_send(aerion_app_t *app, int acc_idx, const aerion_compose_t *c, char *msg_out, size_t msg_sz);
int  aerion_imap_sync(aerion_app_t *app, int acc_idx, char *msg_out, size_t msg_sz);
int  aerion_smtp_send(aerion_app_t *app, int acc_idx, const aerion_compose_t *c, char *msg_out, size_t msg_sz);
int  aerion_google_contacts_sync(aerion_app_t *app, int acc_idx, char *msg_out, size_t msg_sz);
int  aerion_google_contact_create(aerion_app_t *app, int acc_idx, const aerion_contact_t *ct, char *msg_out, size_t msg_sz);
int  aerion_carddav_sync(aerion_app_t *app, int acc_idx, char *msg_out, size_t msg_sz);
int  aerion_sync_account(aerion_app_t *app, int acc_idx, char *msg_out, size_t msg_sz);
int  aerion_send_compose(aerion_app_t *app, char *msg_out, size_t msg_sz);

/* aerion_dt.c */
const char *aerion_dt_group_name(uint32_t gid);
void aerion_dt_probe_attach(aerion_attach_t *att);
int  aerion_dt_decode_attach(aerion_attach_t *att, int max_w, int max_h);
void aerion_dt_free_attach(aerion_attach_t *att);
void aerion_dt_free_all(aerion_app_t *app);
int  aerion_dt_play_audio(aerion_app_t *app, int msg_idx, int att_idx);
void aerion_dt_stop_audio(aerion_app_t *app);
int  aerion_dt_open_external(const aerion_attach_t *att);
int  aerion_dt_save_to_downloads(const aerion_attach_t *att, char *saved_path, size_t cap);

/* aerion_gui.c */
void aerion_get_palette(int theme, aerion_pal_t *p);
void aerion_switch_tab(aerion_app_t *app, int tab_id);
void aerion_set_theme(aerion_app_t *app, int theme);
void aerion_select_message(aerion_app_t *app, int filt_idx);
void aerion_start_compose_reply(aerion_app_t *app, int msg_idx, bool reply_all, bool forward);
void aerion_render(aerion_app_t *app);
int  aerion_handle_arexx(aerion_app_t *app, const char *cmd, char *res_out, size_t res_cap);

#endif /* AERION_H */
