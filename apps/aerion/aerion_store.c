#include "aerion.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

void aerion_str_trim(char *s) {
    if (!s) return;
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
    size_t i = 0;
    while (s[i] == ' ' || s[i] == '\t') i++;
    if (i > 0) memmove(s, s + i, n - i + 1);
}

bool aerion_str_icontains(const char *hay, const char *needle) {
    if (!needle || !needle[0]) return true;
    if (!hay || !hay[0]) return false;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t k = 0;
        while (k < nl && p[k] && tolower((unsigned char)p[k]) == tolower((unsigned char)needle[k])) k++;
        if (k == nl) return true;
    }
    return false;
}

static void ensure_dirs(void) {
    mkdir("/sys/Prefs/Env-Archive", 0755);
    mkdir(AERION_CFG_DIR, 0755);
    mkdir(AERION_ATTACH_DIR, 0755);
    mkdir(AERION_MAILTO_DIR, 0755);
}

void aerion_provider_preset(aerion_account_t *a, int provider) {
    if (!a) return;
    a->provider = provider;
    a->imap_tls = true;
    a->smtp_tls = true;
    a->imap_port = 993;
    a->smtp_port = 465;
    a->use_gmail_api = false;
    snprintf(a->token_url, sizeof(a->token_url), "https://oauth2.googleapis.com/token");
    snprintf(a->device_url, sizeof(a->device_url), "https://oauth2.googleapis.com/device/code");
    snprintf(a->gmail_api_base, sizeof(a->gmail_api_base), "https://gmail.googleapis.com/gmail/v1");
    snprintf(a->people_api_base, sizeof(a->people_api_base), "https://people.googleapis.com/v1");

    switch (provider) {
        case PROV_GMAIL:
            snprintf(a->label, sizeof(a->label), "Gmail");
            snprintf(a->imap_host, sizeof(a->imap_host), "imap.gmail.com");
            snprintf(a->smtp_host, sizeof(a->smtp_host), "smtp.gmail.com");
            snprintf(a->carddav_url, sizeof(a->carddav_url), "https://www.googleapis.com/carddav/v1/principals/");
            a->auth_type = AUTH_OAUTH2_GOOGLE;
            a->use_gmail_api = true;
            a->color_argb = 0xFF4285F4U;
            break;
        case PROV_OUTLOOK:
            snprintf(a->label, sizeof(a->label), "Outlook");
            snprintf(a->imap_host, sizeof(a->imap_host), "outlook.office365.com");
            snprintf(a->smtp_host, sizeof(a->smtp_host), "smtp.office365.com");
            a->smtp_port = 587;
            a->auth_type = AUTH_PASSWORD;
            a->color_argb = 0xFF0078D4U;
            break;
        case PROV_YAHOO:
            snprintf(a->label, sizeof(a->label), "Yahoo");
            snprintf(a->imap_host, sizeof(a->imap_host), "imap.mail.yahoo.com");
            snprintf(a->smtp_host, sizeof(a->smtp_host), "smtp.mail.yahoo.com");
            a->auth_type = AUTH_APP_PASSWORD;
            a->color_argb = 0xFF6001D2U;
            break;
        case PROV_FASTMAIL:
            snprintf(a->label, sizeof(a->label), "Fastmail");
            snprintf(a->imap_host, sizeof(a->imap_host), "imap.fastmail.com");
            snprintf(a->smtp_host, sizeof(a->smtp_host), "smtp.fastmail.com");
            snprintf(a->carddav_url, sizeof(a->carddav_url), "https://carddav.fastmail.com/");
            a->auth_type = AUTH_APP_PASSWORD;
            a->color_argb = 0xFF2B6CB0U;
            break;
        case PROV_ICLOUD:
            snprintf(a->label, sizeof(a->label), "iCloud");
            snprintf(a->imap_host, sizeof(a->imap_host), "imap.mail.me.com");
            snprintf(a->smtp_host, sizeof(a->smtp_host), "smtp.mail.me.com");
            a->smtp_port = 587;
            a->auth_type = AUTH_APP_PASSWORD;
            a->color_argb = 0xFF38A1F3U;
            break;
        case PROV_PROTON:
            snprintf(a->label, sizeof(a->label), "Proton Bridge");
            snprintf(a->imap_host, sizeof(a->imap_host), "127.0.0.1");
            a->imap_port = 1143;
            snprintf(a->smtp_host, sizeof(a->smtp_host), "127.0.0.1");
            a->smtp_port = 1025;
            a->auth_type = AUTH_PASSWORD;
            a->color_argb = 0xFF6D4AFFU;
            break;
        case PROV_MAILFENCE:
            snprintf(a->label, sizeof(a->label), "Mailfence");
            snprintf(a->imap_host, sizeof(a->imap_host), "imap.mailfence.com");
            snprintf(a->smtp_host, sizeof(a->smtp_host), "smtp.mailfence.com");
            a->auth_type = AUTH_PASSWORD;
            a->color_argb = 0xFF009688U;
            break;
        case PROV_ZOHO:
            snprintf(a->label, sizeof(a->label), "Zoho");
            snprintf(a->imap_host, sizeof(a->imap_host), "imap.zoho.com");
            snprintf(a->smtp_host, sizeof(a->smtp_host), "smtp.zoho.com");
            a->auth_type = AUTH_APP_PASSWORD;
            a->color_argb = 0xFFE42527U;
            break;
        case PROV_MAILBOX:
            snprintf(a->label, sizeof(a->label), "Mailbox.org");
            snprintf(a->imap_host, sizeof(a->imap_host), "imap.mailbox.org");
            snprintf(a->smtp_host, sizeof(a->smtp_host), "smtp.mailbox.org");
            a->auth_type = AUTH_PASSWORD;
            a->color_argb = 0xFF4CAF50U;
            break;
        default:
            snprintf(a->label, sizeof(a->label), "IMAP/SMTP");
            a->auth_type = AUTH_PASSWORD;
            a->color_argb = 0xFFE88D2AU;
            break;
    }
}

/* ==================== Sample Media Generators (real DataType files) ==================== */

static uint32_t crc32_update(uint32_t crc, const uint8_t *buf, size_t len) {
    for (size_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++) crc = (crc & 1U) ? ((crc >> 1) ^ 0xEDB88320U) : (crc >> 1);
    }
    return crc;
}

static uint32_t adler32_calc(const uint8_t *buf, size_t len) {
    uint32_t s1 = 1U, s2 = 0U;
    for (size_t i = 0; i < len; i++) {
        s1 = (s1 + buf[i]) % 65521U;
        s2 = (s2 + s1) % 65521U;
    }
    return (s2 << 16) | s1;
}

static void png_write_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len) {
    uint8_t lbuf[4] = {
        (uint8_t)(len >> 24), (uint8_t)(len >> 16), (uint8_t)(len >> 8), (uint8_t)len
    };
    fwrite(lbuf, 1, 4, f);
    fwrite(type, 1, 4, f);
    if (len > 0 && data) fwrite(data, 1, len, f);
    uint32_t crc = 0xFFFFFFFFU;
    crc = crc32_update(crc, (const uint8_t *)type, 4);
    if (len > 0 && data) crc = crc32_update(crc, data, len);
    crc ^= 0xFFFFFFFFU;
    uint8_t cbuf[4] = {
        (uint8_t)(crc >> 24), (uint8_t)(crc >> 16), (uint8_t)(crc >> 8), (uint8_t)crc
    };
    fwrite(cbuf, 1, 4, f);
}

/* Generates a valid uncompressed-zlib RGB PNG (Amiga Aerion sunset & boing ball banner) */
static void generate_sample_png(const char *path) {
    const int W = 192, H = 72;
    FILE *f = fopen(path, "wb");
    if (!f) return;
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);

    uint8_t ihdr[13] = {
        0, 0, (uint8_t)(W >> 8), (uint8_t)W,
        0, 0, (uint8_t)(H >> 8), (uint8_t)H,
        8, 2, 0, 0, 0
    };
    png_write_chunk(f, "IHDR", ihdr, 13);

    size_t row_sz = 1 + (size_t)W * 3;
    size_t raw_sz = row_sz * (size_t)H;
    uint8_t *raw = (uint8_t *)malloc(raw_sz);
    if (!raw) { fclose(f); return; }

    for (int y = 0; y < H; y++) {
        uint8_t *r = raw + (size_t)y * row_sz;
        r[0] = 0; /* filter None */
        for (int x = 0; x < W; x++) {
            uint8_t cr = (uint8_t)(24 + (x * 48) / W);
            uint8_t cg = (uint8_t)(46 + (y * 90) / H);
            uint8_t cb = (uint8_t)(108 + (x * 110) / W);
            /* Horizon stripe */
            if (y == H / 2 + 12) { cr = 72; cg = 160; cb = 250; }
            if (y > H / 2 + 12 && (((x / 12) + (y / 8)) & 1)) { cr = 18; cg = 32; cb = 64; }
            /* Boing checkered sphere on left */
            int dx = x - 44, dy = y - 34;
            int d2 = dx * dx + dy * dy;
            if (d2 <= 22 * 22) {
                int chk = (((dx + 44) / 7) + ((dy + 44) / 7)) & 1;
                if (chk) { cr = 228; cg = 42; cb = 46; }
                else     { cr = 248; cg = 248; cb = 252; }
                if (dx < -4 && dy < -4) {
                    if (cr < 235) cr += 20;
                    if (cg < 235) cg += 20;
                    if (cb < 235) cb += 20;
                }
            }
            /* Envelope emblem on right */
            if (x >= 104 && x <= 168 && y >= 18 && y <= 54) {
                cr = 244; cg = 248; cb = 255;
                int ex = x - 136;
                int ey = y - 18;
                int flap = (ex < 0 ? -ex : ex) * 18 / 32;
                if (ey == flap || ey == flap + 1 ||
                    x <= 105 || x >= 167 || y <= 19 || y >= 53) {
                    cr = 66; cg = 133; cb = 244;
                }
            }
            r[1 + x * 3 + 0] = cr;
            r[1 + x * 3 + 1] = cg;
            r[1 + x * 3 + 2] = cb;
        }
    }

    /* Wrap raw in stored zlib blocks (max 65535 B per block) */
    size_t max_z = raw_sz + (raw_sz / 65535 + 1) * 5 + 6;
    uint8_t *z = (uint8_t *)malloc(max_z);
    if (z) {
        size_t zp = 0;
        z[zp++] = 0x78; z[zp++] = 0x01;
        size_t off = 0;
        while (off < raw_sz) {
            size_t blk = raw_sz - off;
            if (blk > 65535) blk = 65535;
            uint8_t final = (off + blk >= raw_sz) ? 1 : 0;
            z[zp++] = final;
            z[zp++] = (uint8_t)(blk & 0xFF);
            z[zp++] = (uint8_t)((blk >> 8) & 0xFF);
            uint16_t nb = (uint16_t)(~blk);
            z[zp++] = (uint8_t)(nb & 0xFF);
            z[zp++] = (uint8_t)((nb >> 8) & 0xFF);
            memcpy(z + zp, raw + off, blk);
            zp += blk;
            off += blk;
        }
        uint32_t ad = adler32_calc(raw, raw_sz);
        z[zp++] = (uint8_t)(ad >> 24);
        z[zp++] = (uint8_t)(ad >> 16);
        z[zp++] = (uint8_t)(ad >> 8);
        z[zp++] = (uint8_t)ad;
        png_write_chunk(f, "IDAT", z, (uint32_t)zp);
        free(z);
    }
    free(raw);
    png_write_chunk(f, "IEND", NULL, 0);
    fclose(f);
}

static void generate_sample_wav(const char *path) {
    const uint32_t rate = 11025U;
    const uint32_t ns = 2205U; /* 0.2s chime */
    const uint32_t data_sz = ns * 2U;
    FILE *f = fopen(path, "wb");
    if (!f) return;
    uint8_t hdr[44];
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr + 0, "RIFF", 4);
    uint32_t rsz = 36U + data_sz;
    hdr[4] = (uint8_t)rsz; hdr[5] = (uint8_t)(rsz >> 8); hdr[6] = (uint8_t)(rsz >> 16); hdr[7] = (uint8_t)(rsz >> 24);
    memcpy(hdr + 8, "WAVEfmt ", 8);
    hdr[16] = 16; hdr[20] = 1; hdr[22] = 1;
    hdr[24] = (uint8_t)rate; hdr[25] = (uint8_t)(rate >> 8); hdr[26] = (uint8_t)(rate >> 16); hdr[27] = (uint8_t)(rate >> 24);
    uint32_t br = rate * 2U;
    hdr[28] = (uint8_t)br; hdr[29] = (uint8_t)(br >> 8); hdr[30] = (uint8_t)(br >> 16); hdr[31] = (uint8_t)(br >> 24);
    hdr[32] = 2; hdr[34] = 16;
    memcpy(hdr + 36, "data", 4);
    hdr[40] = (uint8_t)data_sz; hdr[41] = (uint8_t)(data_sz >> 8); hdr[42] = (uint8_t)(data_sz >> 16); hdr[43] = (uint8_t)(data_sz >> 24);
    fwrite(hdr, 1, 44, f);
    for (uint32_t i = 0; i < ns; i++) {
        /* Triangle wave chime A5 -> E6 */
        uint32_t period = (i < ns / 2) ? 12U : 8U;
        uint32_t p = i % period;
        int32_t amp = (p < period / 2) ? (int32_t)(p * 24000 / (period / 2) - 12000)
                                       : (int32_t)(12000 - (p - period / 2) * 24000 / (period / 2));
        amp = (amp * (int32_t)(ns - i)) / (int32_t)ns;
        int16_t s = (int16_t)amp;
        fwrite(&s, 2, 1, f);
    }
    fclose(f);
}

static void generate_sample_notes(const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f,
            "AmI x64 OS 3.2 + Aerion Email Client\n"
            "=================================\n"
            "- Native MC68060 Workbench binary (/usr/bin/aerion)\n"
            "- Window-attached menus (toolbar.library v47.1)\n"
            "- Tabbed icon/text toolbar (ribbon.library v47.1)\n"
            "- Full DataTypes rendering (PNG/IFF/JPEG/SVG/WAV/PDF/TXT)\n"
            "- Gmail REST API v1 + IMAPS/SMTPS + Google People Contacts Sync\n"
            "- ARexx port: AERION.1\n"
            "- MAILTO: DOS handler + MailtoHandler Commodity (Ctrl+Alt+E)\n");
    fclose(f);
}

/* ==================== Accounts Persistence ==================== */

void aerion_store_load_accounts(aerion_app_t *app) {
    app->account_count = 0;
    memset(app->accounts, 0, sizeof(app->accounts));
    FILE *f = fopen(AERION_ACCOUNTS_PATH, "r");
    if (!f) return;
    char line[768];
    int cur = -1;
    while (fgets(line, sizeof(line), f)) {
        aerion_str_trim(line);
        if (!line[0] || line[0] == '#' || line[0] == ';') continue;
        if (strcmp(line, "[prefs]") == 0) { cur = -2; continue; }
        if (strncmp(line, "[account", 8) == 0) {
            if (app->account_count < AERION_MAX_ACCOUNTS) {
                cur = app->account_count++;
                memset(&app->accounts[cur], 0, sizeof(app->accounts[cur]));
                app->accounts[cur].used = true;
                aerion_provider_preset(&app->accounts[cur], PROV_CUSTOM);
            } else {
                cur = -1;
            }
            continue;
        }
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq++ = '\0';
        aerion_str_trim(line);
        aerion_str_trim(eq);
        if (cur == -2) {
            if (strcmp(line, "theme") == 0) app->theme = atoi(eq);
            else if (strcmp(line, "ribbon_mode") == 0) app->ribbon_mode = atoi(eq) ? 1 : 0;
            continue;
        }
        if (cur < 0 || cur >= AERION_MAX_ACCOUNTS) continue;
        aerion_account_t *a = &app->accounts[cur];
        if (strcmp(line, "provider") == 0) aerion_provider_preset(a, atoi(eq));
        else if (strcmp(line, "auth_type") == 0) a->auth_type = atoi(eq);
        else if (strcmp(line, "label") == 0) snprintf(a->label, sizeof(a->label), "%s", eq);
        else if (strcmp(line, "name") == 0) snprintf(a->name, sizeof(a->name), "%s", eq);
        else if (strcmp(line, "email") == 0) snprintf(a->email, sizeof(a->email), "%s", eq);
        else if (strcmp(line, "color") == 0) a->color_argb = (uint32_t)strtoul(eq, NULL, 0);
        else if (strcmp(line, "imap_host") == 0) snprintf(a->imap_host, sizeof(a->imap_host), "%s", eq);
        else if (strcmp(line, "imap_port") == 0) a->imap_port = (uint16_t)atoi(eq);
        else if (strcmp(line, "smtp_host") == 0) snprintf(a->smtp_host, sizeof(a->smtp_host), "%s", eq);
        else if (strcmp(line, "smtp_port") == 0) a->smtp_port = (uint16_t)atoi(eq);
        else if (strcmp(line, "password") == 0) snprintf(a->password, sizeof(a->password), "%s", eq);
        else if (strcmp(line, "carddav_url") == 0) snprintf(a->carddav_url, sizeof(a->carddav_url), "%s", eq);
        else if (strcmp(line, "signature") == 0) snprintf(a->signature, sizeof(a->signature), "%s", eq);
        else if (strcmp(line, "client_id") == 0) snprintf(a->client_id, sizeof(a->client_id), "%s", eq);
        else if (strcmp(line, "client_secret") == 0) snprintf(a->client_secret, sizeof(a->client_secret), "%s", eq);
        else if (strcmp(line, "refresh_token") == 0) snprintf(a->refresh_token, sizeof(a->refresh_token), "%s", eq);
        else if (strcmp(line, "access_token") == 0) snprintf(a->access_token, sizeof(a->access_token), "%s", eq);
        else if (strcmp(line, "token_expiry") == 0) a->token_expiry = strtol(eq, NULL, 10);
        else if (strcmp(line, "gmail_api_base") == 0 && eq[0]) snprintf(a->gmail_api_base, sizeof(a->gmail_api_base), "%s", eq);
        else if (strcmp(line, "people_api_base") == 0 && eq[0]) snprintf(a->people_api_base, sizeof(a->people_api_base), "%s", eq);
        else if (strcmp(line, "token_url") == 0 && eq[0]) snprintf(a->token_url, sizeof(a->token_url), "%s", eq);
        else if (strcmp(line, "device_url") == 0 && eq[0]) snprintf(a->device_url, sizeof(a->device_url), "%s", eq);
        else if (strcmp(line, "use_gmail_api") == 0) a->use_gmail_api = atoi(eq) != 0;
    }
    fclose(f);
}

int aerion_store_save_accounts(const aerion_app_t *app) {
    ensure_dirs();
    FILE *f = fopen(AERION_ACCOUNTS_PATH, "w");
    if (!f) return -1;
    fprintf(f, "[prefs]\ntheme=%d\nribbon_mode=%d\n\n", app->theme, app->ribbon_mode);
    for (int i = 0; i < app->account_count; i++) {
        const aerion_account_t *a = &app->accounts[i];
        if (!a->used) continue;
        fprintf(f, "[account%d]\n", i);
        fprintf(f, "provider=%d\nauth_type=%d\nlabel=%s\nname=%s\nemail=%s\ncolor=0x%08lX\n",
                a->provider, a->auth_type, a->label, a->name, a->email, (unsigned long)a->color_argb);
        fprintf(f, "imap_host=%s\nimap_port=%u\nsmtp_host=%s\nsmtp_port=%u\n",
                a->imap_host, (unsigned)a->imap_port, a->smtp_host, (unsigned)a->smtp_port);
        fprintf(f, "password=%s\ncarddav_url=%s\nsignature=%s\n",
                a->password, a->carddav_url, a->signature);
        fprintf(f, "client_id=%s\nclient_secret=%s\nrefresh_token=%s\naccess_token=%s\ntoken_expiry=%ld\n",
                a->client_id, a->client_secret, a->refresh_token, a->access_token, a->token_expiry);
        fprintf(f, "gmail_api_base=%s\npeople_api_base=%s\ntoken_url=%s\ndevice_url=%s\nuse_gmail_api=%d\n\n",
                a->gmail_api_base, a->people_api_base, a->token_url, a->device_url, a->use_gmail_api ? 1 : 0);
    }
    fclose(f);
    return 0;
}

/* ==================== Contacts (vCard 3.0) ==================== */

static uint32_t avatar_color_for(const char *s) {
    static const uint32_t pal[8] = {
        0xFF4285F4U, 0xFFEA4335U, 0xFF34A853U, 0xFFFBBC05U,
        0xFFAB47BCU, 0xFF00ACC1U, 0xFFE88D2AU, 0xFF5C6BC0U
    };
    uint32_t h = 2166136261U;
    for (const char *p = s ? s : ""; *p; p++) h = (h ^ (uint8_t)*p) * 16777619U;
    return pal[h & 7U];
}

int aerion_add_contact(aerion_app_t *app, const char *name, const char *email,
                       const char *phone, const char *org, int source, const char *res_name) {
    if (!app || !email || !email[0]) return -1;
    for (int i = 0; i < app->contact_count; i++) {
        if (app->contacts[i].used && strcasecmp(app->contacts[i].email, email) == 0) {
            if (name && name[0]) snprintf(app->contacts[i].name, sizeof(app->contacts[i].name), "%s", name);
            if (phone && phone[0]) snprintf(app->contacts[i].phone, sizeof(app->contacts[i].phone), "%s", phone);
            if (org && org[0]) snprintf(app->contacts[i].org, sizeof(app->contacts[i].org), "%s", org);
            if (source != CONTACT_LOCAL) app->contacts[i].source = source;
            if (res_name && res_name[0]) snprintf(app->contacts[i].resource_name, sizeof(app->contacts[i].resource_name), "%s", res_name);
            return i;
        }
    }
    if (app->contact_count >= AERION_MAX_CONTACTS) return -1;
    int idx = app->contact_count++;
    aerion_contact_t *c = &app->contacts[idx];
    memset(c, 0, sizeof(*c));
    c->used = true;
    c->source = source;
    snprintf(c->name, sizeof(c->name), "%s", (name && name[0]) ? name : email);
    snprintf(c->email, sizeof(c->email), "%s", email);
    if (phone) snprintf(c->phone, sizeof(c->phone), "%s", phone);
    if (org) snprintf(c->org, sizeof(c->org), "%s", org);
    if (res_name) snprintf(c->resource_name, sizeof(c->resource_name), "%s", res_name);
    c->avatar_color = avatar_color_for(email);
    return idx;
}

int aerion_import_vcard_file(aerion_app_t *app, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[512];
    char name[64] = "", email[96] = "", phone[36] = "", org[64] = "", res[80] = "";
    int src = CONTACT_LOCAL;
    int imported = 0;
    while (fgets(line, sizeof(line), f)) {
        aerion_str_trim(line);
        if (strcasecmp(line, "BEGIN:VCARD") == 0) {
            name[0] = email[0] = phone[0] = org[0] = res[0] = '\0';
            src = CONTACT_LOCAL;
        } else if (strncasecmp(line, "FN:", 3) == 0) {
            snprintf(name, sizeof(name), "%s", line + 3);
        } else if (strncasecmp(line, "EMAIL", 5) == 0) {
            char *col = strchr(line, ':');
            if (col) snprintf(email, sizeof(email), "%s", col + 1);
        } else if (strncasecmp(line, "TEL", 3) == 0) {
            char *col = strchr(line, ':');
            if (col) snprintf(phone, sizeof(phone), "%s", col + 1);
        } else if (strncasecmp(line, "ORG:", 4) == 0) {
            snprintf(org, sizeof(org), "%s", line + 4);
        } else if (strncasecmp(line, "X-AERION-SRC:", 13) == 0) {
            src = atoi(line + 13);
        } else if (strncasecmp(line, "X-GOOGLE-RES:", 13) == 0) {
            snprintf(res, sizeof(res), "%s", line + 13);
        } else if (strcasecmp(line, "END:VCARD") == 0) {
            if (email[0] && aerion_add_contact(app, name, email, phone, org, src, res) >= 0) imported++;
        }
    }
    fclose(f);
    return imported;
}

int aerion_export_vcard_file(const aerion_app_t *app, const char *path) {
    ensure_dirs();
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    int saved = 0;
    for (int i = 0; i < app->contact_count; i++) {
        const aerion_contact_t *c = &app->contacts[i];
        if (!c->used || !c->email[0]) continue;
        fprintf(f, "BEGIN:VCARD\r\nVERSION:3.0\r\nFN:%s\r\nEMAIL:%s\r\n", c->name, c->email);
        if (c->phone[0]) fprintf(f, "TEL:%s\r\n", c->phone);
        if (c->org[0]) fprintf(f, "ORG:%s\r\n", c->org);
        fprintf(f, "X-AERION-SRC:%d\r\n", c->source);
        if (c->resource_name[0]) fprintf(f, "X-GOOGLE-RES:%s\r\n", c->resource_name);
        fprintf(f, "END:VCARD\r\n\r\n");
        saved++;
    }
    fclose(f);
    return saved;
}

void aerion_store_load_contacts(aerion_app_t *app) {
    app->contact_count = 0;
    memset(app->contacts, 0, sizeof(app->contacts));
    (void)aerion_import_vcard_file(app, AERION_CONTACTS_PATH);
}

int aerion_store_save_contacts(const aerion_app_t *app) {
    return aerion_export_vcard_file(app, AERION_CONTACTS_PATH);
}

/* ==================== Messages Persistence ==================== */

void aerion_store_load_messages(aerion_app_t *app) {
    app->msg_count = 0;
    memset(app->msgs, 0, sizeof(app->msgs));
    FILE *f = fopen(AERION_MESSAGES_PATH, "rb");
    if (!f) return;
    uint32_t magic = 0, count = 0;
    if (fread(&magic, 4, 1, f) != 1 || magic != 0x41455231U || fread(&count, 4, 1, f) != 1) {
        fclose(f);
        return;
    }
    if (count > AERION_MAX_MSGS) count = AERION_MAX_MSGS;
    for (uint32_t i = 0; i < count; i++) {
        aerion_msg_t *m = &app->msgs[i];
        if (fread(m, sizeof(*m), 1, f) != 1) break;
        for (int a = 0; a < AERION_MAX_ATTACH; a++) {
            m->attach[a].preview_argb = NULL;
            m->attach[a].preview_text = NULL;
            m->attach[a].preview_w = m->attach[a].preview_h = 0;
            m->attach[a].preview_text_len = 0;
            m->attach[a].decoded = false;
            m->attach[a].probed = false;
        }
        app->msg_count++;
    }
    fclose(f);
}

int aerion_store_save_messages(const aerion_app_t *app) {
    ensure_dirs();
    FILE *f = fopen(AERION_MESSAGES_PATH, "wb");
    if (!f) return -1;
    uint32_t magic = 0x41455231U;
    uint32_t count = (uint32_t)app->msg_count;
    fwrite(&magic, 4, 1, f);
    fwrite(&count, 4, 1, f);
    for (int i = 0; i < app->msg_count; i++) {
        fwrite(&app->msgs[i], sizeof(aerion_msg_t), 1, f);
    }
    fclose(f);
    return 0;
}

/* ==================== Seeded Demo Mailbox ==================== */

void aerion_store_seed_demo(aerion_app_t *app) {
    ensure_dirs();
    char png_path[192], wav_path[192], txt_path[192];
    snprintf(png_path, sizeof(png_path), "%s/aerion_welcome.png", AERION_ATTACH_DIR);
    snprintf(wav_path, sizeof(wav_path), "%s/newmail_chime.wav", AERION_ATTACH_DIR);
    snprintf(txt_path, sizeof(txt_path), "%s/aerion_release_notes.txt", AERION_ATTACH_DIR);
    generate_sample_png(png_path);
    generate_sample_wav(wav_path);
    generate_sample_notes(txt_path);

    if (app->account_count == 0) {
        aerion_account_t *g = &app->accounts[0];
        memset(g, 0, sizeof(*g));
        g->used = true;
        aerion_provider_preset(g, PROV_GMAIL);
        snprintf(g->name, sizeof(g->name), "AmI x64 User");
        snprintf(g->email, sizeof(g->email), "user@gmail.com");
        snprintf(g->signature, sizeof(g->signature), "Sent from Aerion on AmI x64 OS (MC68060)");
        snprintf(g->status, sizeof(g->status), "Ready (configure Google OAuth2 to sync live)");
        aerion_google_load_shared_creds(g);

        aerion_account_t *am = &app->accounts[1];
        memset(am, 0, sizeof(*am));
        am->used = true;
        aerion_provider_preset(am, PROV_CUSTOM);
        snprintf(am->label, sizeof(am->label), "Amiga.org");
        snprintf(am->name, sizeof(am->name), "Workbench Dev");
        snprintf(am->email, sizeof(am->email), "amiga@workbench.org");
        snprintf(am->imap_host, sizeof(am->imap_host), "imap.workbench.org");
        snprintf(am->smtp_host, sizeof(am->smtp_host), "smtp.workbench.org");
        snprintf(am->signature, sizeof(am->signature), "-- AmigaOS 3.2 / AmI x64 68060");
        snprintf(am->status, sizeof(am->status), "Offline local store");
        am->color_argb = 0xFFE88D2AU;
        app->account_count = 2;
        aerion_store_save_accounts(app);
    }

    if (app->contact_count == 0) {
        aerion_add_contact(app, "Carl Sassenrath", "carl@amiga.org", "+1-555-0101", "Amiga Engineering", CONTACT_GOOGLE, "people/c101");
        aerion_add_contact(app, "RJ Mical", "rj@intuition.org", "+1-555-0102", "Intuition Labs", CONTACT_GOOGLE, "people/c102");
        aerion_add_contact(app, "Dale Luck", "dale@graphics.org", "+1-555-0103", "Graphics.library", CONTACT_GOOGLE, "people/c103");
        aerion_add_contact(app, "hkdb (Aerion Author)", "hkdb@3df.io", "", "Aerion Project", CONTACT_LOCAL, "");
        aerion_add_contact(app, "Aminet Archive", "uploads@aminet.net", "", "Aminet", CONTACT_CARDDAV, "");
        aerion_add_contact(app, "Google Sync Support", "workspace-noreply@google.com", "", "Google", CONTACT_GOOGLE, "people/c106");
        aerion_add_contact(app, "AmI x64 Release Bot", "releases@aix-os.org", "", "AmI x64 OS", CONTACT_LOCAL, "");
        aerion_add_contact(app, "Developer Mailing List", "dev@amiga.org", "", "Amiga Dev", CONTACT_CARDDAV, "");
        aerion_store_save_contacts(app);
    }

    if (app->msg_count == 0) {
        struct stat st;
        aerion_msg_t *m;

        /* 0: Welcome with inline PNG image + TXT attachment + stripped tracking pixels */
        m = &app->msgs[app->msg_count++];
        memset(m, 0, sizeof(*m));
        m->used = true;
        snprintf(m->id, sizeof(m->id), "msg-1001");
        snprintf(m->thread_id, sizeof(m->thread_id), "thr-welcome");
        m->account_idx = 0;
        m->folder_role = FLD_INBOX;
        snprintf(m->folder_name, sizeof(m->folder_name), "INBOX");
        snprintf(m->from_name, sizeof(m->from_name), "Aerion Team");
        snprintf(m->from_addr, sizeof(m->from_addr), "hkdb@3df.io");
        snprintf(m->to, sizeof(m->to), "user@gmail.com");
        snprintf(m->subject, sizeof(m->subject), "Welcome to Aerion for AmI x64 OS!");
        snprintf(m->date_str, sizeof(m->date_str), "Today 10:15");
        m->timestamp = (long)time(NULL) - 1200;
        m->flags = MSG_UNREAD | MSG_STARRED | MSG_HAS_ATTACH | MSG_TRACKERS_STRIPPED;
        m->trackers_blocked = 2;
        snprintf(m->body_plain, sizeof(m->body_plain),
                 "Hi there!\n\n"
                 "Welcome to the native MC68060 port of Aerion (inspired by hkdb/aerion).\n\n"
                 "Highlights in this Workbench build:\n"
                 "  * Window-attached pull-down menus (toolbar.library v47.1)\n"
                 "  * Tabbed icon/text toolbar (ribbon.library v47.1)\n"
                 "  * Inline Amiga DataTypes preview for PNG/IFF/JPEG/SVG/WAV/PDF/TXT\n"
                 "  * Gmail REST API v1 + Google People Contacts sync via OAuth2\n"
                 "  * Full ARexx port (AERION.1) & MAILTO: handler + commodity\n\n"
                 "The embedded PNG banner below is decoded live via Amiga DataTypes!");
        snprintf(m->rendered, sizeof(m->rendered), "%s", m->body_plain);
        snprintf(m->body_html, sizeof(m->body_html),
                 "<p>Welcome to <b>Aerion</b> on AmI x64 OS!</p>"
                 "<img src=\"https://open.track/pixel.gif\" width=\"1\" height=\"1\">"
                 "<img src=\"https://mailtrack.io/beacon.png\" width=\"1\" height=\"1\">");
        m->attach_count = 2;
        m->attach[0].used = true;
        snprintf(m->attach[0].filename, sizeof(m->attach[0].filename), "aerion_welcome.png");
        snprintf(m->attach[0].mime, sizeof(m->attach[0].mime), "image/png");
        snprintf(m->attach[0].path, sizeof(m->attach[0].path), "%s", png_path);
        m->attach[0].size_bytes = (stat(png_path, &st) == 0) ? (uint32_t)st.st_size : 0U;
        m->attach[0].is_inline = true;

        m->attach[1].used = true;
        snprintf(m->attach[1].filename, sizeof(m->attach[1].filename), "aerion_release_notes.txt");
        snprintf(m->attach[1].mime, sizeof(m->attach[1].mime), "text/plain");
        snprintf(m->attach[1].path, sizeof(m->attach[1].path), "%s", txt_path);
        m->attach[1].size_bytes = (stat(txt_path, &st) == 0) ? (uint32_t)st.st_size : 0U;

        /* 1: Audio notification DataType attachment (secondary account for Unified Inbox color coding) */
        m = &app->msgs[app->msg_count++];
        memset(m, 0, sizeof(*m));
        m->used = true;
        snprintf(m->id, sizeof(m->id), "msg-1002");
        snprintf(m->thread_id, sizeof(m->thread_id), "thr-audio");
        m->account_idx = 1;
        m->folder_role = FLD_INBOX;
        snprintf(m->folder_name, sizeof(m->folder_name), "INBOX");
        snprintf(m->from_name, sizeof(m->from_name), "Carl Sassenrath");
        snprintf(m->from_addr, sizeof(m->from_addr), "carl@amiga.org");
        snprintf(m->to, sizeof(m->to), "amiga@workbench.org");
        snprintf(m->subject, sizeof(m->subject), "New Mail Chime & DataType Audio Test");
        snprintf(m->date_str, sizeof(m->date_str), "Today 09:42");
        m->timestamp = (long)time(NULL) - 3600;
        m->flags = MSG_UNREAD | MSG_HAS_ATTACH | MSG_PGP_SIGNED;
        snprintf(m->body_plain, sizeof(m->body_plain),
                 "Hey team,\n\n"
                 "Attached is the crisp 11 kHz WAV chime for new mail notifications.\n"
                 "Click [Play] in the DataTypes attachment dock below to audition it via AHI/Paula audio.\n\n"
                 "Cheers,\nCarl");
        snprintf(m->rendered, sizeof(m->rendered), "%s", m->body_plain);
        m->attach_count = 1;
        m->attach[0].used = true;
        snprintf(m->attach[0].filename, sizeof(m->attach[0].filename), "newmail_chime.wav");
        snprintf(m->attach[0].mime, sizeof(m->attach[0].mime), "audio/wav");
        snprintf(m->attach[0].path, sizeof(m->attach[0].path), "%s", wav_path);
        m->attach[0].size_bytes = (stat(wav_path, &st) == 0) ? (uint32_t)st.st_size : 0U;

        /* 2 & 3: Conversation thread (2 messages) */
        m = &app->msgs[app->msg_count++];
        memset(m, 0, sizeof(*m));
        m->used = true;
        snprintf(m->id, sizeof(m->id), "msg-1003");
        snprintf(m->thread_id, sizeof(m->thread_id), "thr-sync");
        m->account_idx = 0;
        m->folder_role = FLD_INBOX;
        snprintf(m->folder_name, sizeof(m->folder_name), "INBOX");
        snprintf(m->from_name, sizeof(m->from_name), "RJ Mical");
        snprintf(m->from_addr, sizeof(m->from_addr), "rj@intuition.org");
        snprintf(m->to, sizeof(m->to), "user@gmail.com");
        snprintf(m->subject, sizeof(m->subject), "Re: Google Contacts & OAuth2 Device Auth");
        snprintf(m->date_str, sizeof(m->date_str), "Yesterday 18:20");
        m->timestamp = (long)time(NULL) - 62000;
        m->flags = MSG_STARRED;
        snprintf(m->body_plain, sizeof(m->body_plain),
                 "Aerion shares your OAuth2 client_id/secret with ENVARC:GDrive/config.ini!\n\n"
                 "Open the 'Google / Sync' ribbon tab to start Device Authorization,\n"
                 "pull Gmail threads over TLS 1.3, and sync Google People contacts directly\n"
                 "into ENVARC:Aerion/contacts.vcf for instant recipient autocomplete.");
        snprintf(m->rendered, sizeof(m->rendered), "%s", m->body_plain);

        m = &app->msgs[app->msg_count++];
        memset(m, 0, sizeof(*m));
        m->used = true;
        snprintf(m->id, sizeof(m->id), "msg-1004");
        snprintf(m->thread_id, sizeof(m->thread_id), "thr-sync");
        m->account_idx = 0;
        m->folder_role = FLD_INBOX;
        snprintf(m->folder_name, sizeof(m->folder_name), "INBOX");
        snprintf(m->from_name, sizeof(m->from_name), "Dale Luck");
        snprintf(m->from_addr, sizeof(m->from_addr), "dale@graphics.org");
        snprintf(m->to, sizeof(m->to), "user@gmail.com, rj@intuition.org");
        snprintf(m->subject, sizeof(m->subject), "Re: Google Contacts & OAuth2 Device Auth");
        snprintf(m->date_str, sizeof(m->date_str), "Yesterday 19:04");
        m->timestamp = (long)time(NULL) - 58000;
        m->flags = 0;
        snprintf(m->body_plain, sizeof(m->body_plain),
                 "Confirmed! Conversation threading and ARexx automation both work smoothly.\n"
                 "Try: RX \"ADDRESS 'AERION.1'; GETSTATUS; SAY RESULT\"\n"
                 "And try: Echo > \"MAILTO:dev@amiga.org?subject=Hi\" \"Hello from Shell!\"");
        snprintf(m->rendered, sizeof(m->rendered), "%s", m->body_plain);

        /* 4: Sent message */
        m = &app->msgs[app->msg_count++];
        memset(m, 0, sizeof(*m));
        m->used = true;
        snprintf(m->id, sizeof(m->id), "msg-1005");
        snprintf(m->thread_id, sizeof(m->thread_id), "thr-sent");
        m->account_idx = 0;
        m->folder_role = FLD_SENT;
        snprintf(m->folder_name, sizeof(m->folder_name), "Sent");
        snprintf(m->from_name, sizeof(m->from_name), "AmI x64 User");
        snprintf(m->from_addr, sizeof(m->from_addr), "user@gmail.com");
        snprintf(m->to, sizeof(m->to), "dev@amiga.org");
        snprintf(m->subject, sizeof(m->subject), "Testing MAILTO: & ribbon.library v47.1");
        snprintf(m->date_str, sizeof(m->date_str), "Dec 28 14:12");
        m->timestamp = (long)time(NULL) - 120000;
        snprintf(m->body_plain, sizeof(m->body_plain),
                 "Sending this test message from Aerion on AmI x64 OS.\n"
                 "Tabbed toolbar chrome and window-attached pull-down menus look razor sharp!");
        snprintf(m->rendered, sizeof(m->rendered), "%s", m->body_plain);

        /* 5: Draft message */
        m = &app->msgs[app->msg_count++];
        memset(m, 0, sizeof(*m));
        m->used = true;
        snprintf(m->id, sizeof(m->id), "msg-1006");
        snprintf(m->thread_id, sizeof(m->thread_id), "thr-draft");
        m->account_idx = 1;
        m->folder_role = FLD_DRAFTS;
        snprintf(m->folder_name, sizeof(m->folder_name), "Drafts");
        snprintf(m->from_name, sizeof(m->from_name), "Workbench Dev");
        snprintf(m->from_addr, sizeof(m->from_addr), "amiga@workbench.org");
        snprintf(m->to, sizeof(m->to), "uploads@aminet.net");
        snprintf(m->subject, sizeof(m->subject), "Aerion 0.3.8-aix Aminet README draft");
        snprintf(m->date_str, sizeof(m->date_str), "Dec 27 21:00");
        m->timestamp = (long)time(NULL) - 180000;
        m->flags = MSG_DRAFT;
        snprintf(m->body_plain, sizeof(m->body_plain),
                 "Short: Lightweight multi-account mail client (Gmail + Contacts + DataTypes)\n"
                 "Architecture: m68k-amigaos (MC68060)\n"
                 "Requires: AmI x64 OS 3.2, ribbon.library v47.1, toolbar.library v47.1\n");
        snprintf(m->rendered, sizeof(m->rendered), "%s", m->body_plain);

        aerion_store_save_messages(app);
    }
}

/* ==================== Folders, Threading, Filtering ==================== */

int aerion_count_unread(const aerion_app_t *app, int account_idx, int role) {
    int n = 0;
    for (int i = 0; i < app->msg_count; i++) {
        const aerion_msg_t *m = &app->msgs[i];
        if (!m->used) continue;
        if (account_idx >= 0 && m->account_idx != account_idx) continue;
        if (role == FLD_UNIFIED) {
            if (m->folder_role != FLD_INBOX) continue;
        } else if (role == FLD_STARRED) {
            if (!(m->flags & MSG_STARRED)) continue;
        } else if (m->folder_role != role) {
            continue;
        }
        if (m->flags & MSG_UNREAD) n++;
    }
    return n;
}

int aerion_thread_count(const aerion_app_t *app, const char *thread_id) {
    if (!thread_id || !thread_id[0]) return 1;
    int n = 0;
    for (int i = 0; i < app->msg_count; i++) {
        if (app->msgs[i].used && strcmp(app->msgs[i].thread_id, thread_id) == 0) n++;
    }
    return n > 0 ? n : 1;
}

void aerion_rebuild_folders(aerion_app_t *app) {
    app->folder_count = 0;
    memset(app->folders, 0, sizeof(app->folders));

    /* Unified Inbox */
    aerion_folder_t *u = &app->folders[app->folder_count++];
    u->used = true;
    u->account_idx = -1;
    u->role = FLD_UNIFIED;
    snprintf(u->name, sizeof(u->name), "Unified Inbox");
    u->unread_count = aerion_count_unread(app, -1, FLD_UNIFIED);

    /* Core roles per account */
    static const struct { int role; const char *name; } core[] = {
        { FLD_INBOX,   "Inbox" },
        { FLD_STARRED, "Starred" },
        { FLD_SENT,    "Sent" },
        { FLD_DRAFTS,  "Drafts" },
        { FLD_ARCHIVE, "Archive" },
        { FLD_SPAM,    "Spam" },
        { FLD_TRASH,   "Trash" },
    };
    for (int r = 0; r < 7 && app->folder_count < AERION_MAX_FOLDERS; r++) {
        aerion_folder_t *f = &app->folders[app->folder_count++];
        f->used = true;
        f->account_idx = -1;
        f->role = core[r].role;
        snprintf(f->name, sizeof(f->name), "%s", core[r].name);
        f->unread_count = aerion_count_unread(app, -1, core[r].role);
    }
    for (int ai = 0; ai < app->account_count && app->folder_count < AERION_MAX_FOLDERS; ai++) {
        if (!app->accounts[ai].used) continue;
        aerion_folder_t *af = &app->folders[app->folder_count++];
        af->used = true;
        af->account_idx = ai;
        af->role = FLD_INBOX;
        snprintf(af->name, sizeof(af->name), "%s", app->accounts[ai].label[0] ? app->accounts[ai].label : app->accounts[ai].email);
        af->unread_count = aerion_count_unread(app, ai, FLD_INBOX);
    }
    if (app->sel_folder_idx >= app->folder_count) app->sel_folder_idx = 0;
}

void aerion_apply_filter(aerion_app_t *app) {
    app->filtered_count = 0;
    aerion_folder_t *fld = (app->sel_folder_idx >= 0 && app->sel_folder_idx < app->folder_count)
                           ? &app->folders[app->sel_folder_idx] : NULL;
    for (int i = 0; i < app->msg_count && app->filtered_count < AERION_MAX_FILT; i++) {
        const aerion_msg_t *m = &app->msgs[i];
        if (!m->used) continue;
        if (fld) {
            if (fld->account_idx >= 0 && m->account_idx != fld->account_idx) continue;
            if (fld->role == FLD_UNIFIED) {
                if (m->folder_role != FLD_INBOX) continue;
            } else if (fld->role == FLD_STARRED) {
                if (!(m->flags & MSG_STARRED)) continue;
            } else if (m->folder_role != fld->role) {
                continue;
            }
        }
        if (app->filter_chip == FILT_UNREAD && !(m->flags & MSG_UNREAD)) continue;
        if (app->filter_chip == FILT_STARRED && !(m->flags & MSG_STARRED)) continue;
        if (app->filter_chip == FILT_ATTACH && !(m->flags & MSG_HAS_ATTACH) && m->attach_count == 0) continue;
        if (app->search_q[0]) {
            if (!aerion_str_icontains(m->subject, app->search_q) &&
                !aerion_str_icontains(m->from_name, app->search_q) &&
                !aerion_str_icontains(m->from_addr, app->search_q) &&
                !aerion_str_icontains(m->body_plain, app->search_q)) {
                continue;
            }
        }
        app->filtered[app->filtered_count++] = i;
    }
    if (app->sel_filt_idx >= app->filtered_count) app->sel_filt_idx = 0;
    app->sel_msg_idx = (app->filtered_count > 0) ? app->filtered[app->sel_filt_idx] : -1;
}

/* ==================== RFC 6068 mailto: & Queue ==================== */

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void url_decode(const char *src, size_t slen, char *dst, size_t dsz) {
    if (!dst || dsz == 0) return;
    size_t di = 0;
    for (size_t i = 0; i < slen && di + 1 < dsz; i++) {
        if (src[i] == '%' && i + 2 < slen) {
            int hi = hex_val(src[i + 1]);
            int lo = hex_val(src[i + 2]);
            if (hi >= 0 && lo >= 0) {
                dst[di++] = (char)((hi << 4) | lo);
                i += 2;
                continue;
            }
        }
        dst[di++] = (src[i] == '+') ? ' ' : src[i];
    }
    dst[di] = '\0';
}

int aerion_parse_mailto(const char *uri, char *to, size_t to_sz,
                        char *cc, size_t cc_sz, char *bcc, size_t bcc_sz,
                        char *subj, size_t subj_sz, char *body, size_t body_sz) {
    if (to && to_sz) to[0] = '\0';
    if (cc && cc_sz) cc[0] = '\0';
    if (bcc && bcc_sz) bcc[0] = '\0';
    if (subj && subj_sz) subj[0] = '\0';
    if (body && body_sz) body[0] = '\0';
    if (!uri) return -1;
    while (*uri == ' ' || *uri == '\t') uri++;
    if (strncasecmp(uri, "mailto:", 7) == 0) uri += 7;
    const char *q = strchr(uri, '?');
    size_t tlen = q ? (size_t)(q - uri) : strlen(uri);
    if (to && to_sz) url_decode(uri, tlen, to, to_sz);
    if (q) {
        const char *p = q + 1;
        while (*p) {
            const char *amp = strchr(p, '&');
            size_t plen = amp ? (size_t)(amp - p) : strlen(p);
            const char *eq = memchr(p, '=', plen);
            if (eq) {
                size_t kl = (size_t)(eq - p);
                const char *val = eq + 1;
                size_t vl = plen - kl - 1;
                if (kl == 7 && strncasecmp(p, "subject", 7) == 0 && subj) url_decode(val, vl, subj, subj_sz);
                else if (kl == 2 && strncasecmp(p, "cc", 2) == 0 && cc) url_decode(val, vl, cc, cc_sz);
                else if (kl == 3 && strncasecmp(p, "bcc", 3) == 0 && bcc) url_decode(val, vl, bcc, bcc_sz);
                else if (kl == 4 && strncasecmp(p, "body", 4) == 0 && body) url_decode(val, vl, body, body_sz);
            }
            if (!amp) break;
            p = amp + 1;
        }
    }
    return 0;
}

void aerion_open_mailto(aerion_app_t *app, const char *uri, const char *extra_body) {
    if (!app) return;
    memset(&app->comp, 0, sizeof(app->comp));
    app->comp.account_idx = (app->sel_account >= 0 && app->sel_account < app->account_count) ? app->sel_account : 0;
    aerion_parse_mailto(uri,
                        app->comp.to, sizeof(app->comp.to),
                        app->comp.cc, sizeof(app->comp.cc),
                        app->comp.bcc, sizeof(app->comp.bcc),
                        app->comp.subject, sizeof(app->comp.subject),
                        app->comp.body, sizeof(app->comp.body));
    if (extra_body && extra_body[0]) {
        size_t cur = strlen(app->comp.body);
        if (cur > 0 && cur + 2 < sizeof(app->comp.body)) {
            app->comp.body[cur++] = '\n';
            app->comp.body[cur] = '\0';
        }
        snprintf(app->comp.body + cur, sizeof(app->comp.body) - cur, "%s", extra_body);
    }
    app->comp.focus_field = app->comp.to[0] ? 2 : 0;
    aerion_compose_update_autocomplete(app);
    aerion_switch_tab(app, TAB_COMPOSE);
    app->view_mode = VIEW_COMPOSE;
    snprintf(app->status, sizeof(app->status), "MAILTO: compose -> %s", app->comp.to[0] ? app->comp.to : "(new)");
    app->dirty = true;
}

int aerion_poll_mailto_queue(aerion_app_t *app) {
    DIR *d = opendir(AERION_MAILTO_DIR);
    if (!d) return 0;
    struct dirent *de;
    int handled = 0;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        size_t nl = strlen(de->d_name);
        if (nl < 8 || strcasecmp(de->d_name + nl - 7, ".mailto") != 0) continue;
        char full[256];
        snprintf(full, sizeof(full), "%s/%s", AERION_MAILTO_DIR, de->d_name);
        FILE *f = fopen(full, "r");
        if (!f) continue;
        char uri[256] = "", to[192] = "", cc[128] = "", bcc[128] = "", subj[160] = "", body[2048] = "";
        char line[384];
        bool in_body = false;
        while (fgets(line, sizeof(line), f)) {
            if (in_body) {
                size_t bl = strlen(body);
                if (bl + 2 < sizeof(body)) snprintf(body + bl, sizeof(body) - bl, "%s", line);
                continue;
            }
            aerion_str_trim(line);
            if (strncmp(line, "URI=", 4) == 0) snprintf(uri, sizeof(uri), "%s", line + 4);
            else if (strncmp(line, "TO=", 3) == 0) snprintf(to, sizeof(to), "%s", line + 3);
            else if (strncmp(line, "CC=", 3) == 0) snprintf(cc, sizeof(cc), "%s", line + 3);
            else if (strncmp(line, "BCC=", 4) == 0) snprintf(bcc, sizeof(bcc), "%s", line + 4);
            else if (strncmp(line, "SUBJECT=", 8) == 0) snprintf(subj, sizeof(subj), "%s", line + 8);
            else if (strcmp(line, "BODY:") == 0) in_body = true;
        }
        fclose(f);
        unlink(full);
        if (uri[0]) aerion_open_mailto(app, uri, body);
        else {
            char synth[384];
            snprintf(synth, sizeof(synth), "mailto:%s", to);
            aerion_open_mailto(app, synth, body);
            if (cc[0]) snprintf(app->comp.cc, sizeof(app->comp.cc), "%s", cc);
            if (bcc[0]) snprintf(app->comp.bcc, sizeof(app->comp.bcc), "%s", bcc);
            if (subj[0]) snprintf(app->comp.subject, sizeof(app->comp.subject), "%s", subj);
        }
        handled++;
        break; /* one compose window at a time */
    }
    closedir(d);
    return handled;
}

void aerion_compose_update_autocomplete(aerion_app_t *app) {
    app->comp.ac_count = 0;
    app->comp.show_ac = false;
    if (app->comp.focus_field != 0 || !app->comp.to[0]) return;
    /* Match substring after last comma */
    const char *q = strrchr(app->comp.to, ',');
    q = q ? q + 1 : app->comp.to;
    while (*q == ' ') q++;
    if (!q[0]) return;
    for (int i = 0; i < app->contact_count && app->comp.ac_count < 6; i++) {
        const aerion_contact_t *c = &app->contacts[i];
        if (!c->used) continue;
        if (aerion_str_icontains(c->name, q) || aerion_str_icontains(c->email, q)) {
            app->comp.ac_matches[app->comp.ac_count++] = i;
        }
    }
    app->comp.show_ac = (app->comp.ac_count > 0);
    if (app->comp.ac_sel >= app->comp.ac_count) app->comp.ac_sel = 0;
}

void aerion_store_init(aerion_app_t *app) {
    ensure_dirs();
    app->theme = THEME_DARK;
    app->ribbon_mode = 1; /* RBM_TABBED */
    app->active_tab = TAB_MAIL;
    app->audio_att_msg = -1;
    app->audio_att_idx = -1;
    aerion_store_load_accounts(app);
    aerion_store_load_contacts(app);
    aerion_store_load_messages(app);
    aerion_store_seed_demo(app);
    aerion_rebuild_folders(app);
    aerion_apply_filter(app);
}
