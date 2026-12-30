#include "ftp_gui.hpp"
#include "client.hpp"
#include "common.hpp"
#include "net.hpp"

#include <dirent.h>
#include <sys/stat.h>
#include <time.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "amigaos68k/amiga_lvo.h"
#include "bp_font_cp437.h"

namespace ftp {
namespace {

constexpr int W = 768;
constexpr int H = 512;
constexpr int CW = 8;

uint32_t now_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint32_t>(static_cast<uint64_t>(ts.tv_sec) * 1000ULL +
                                 static_cast<uint64_t>(ts.tv_nsec) / 1000000ULL);
}

void rect(uint32_t *fb, int x, int y, int w, int h, uint32_t col) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    for (int j = y; j < y + h; j++) {
        uint32_t *row = fb + j * W;
        for (int i = x; i < x + w; i++) row[i] = col;
    }
}

void border(uint32_t *fb, int x, int y, int w, int h, uint32_t col) {
    rect(fb, x, y, w, 1, col);
    rect(fb, x, y + h - 1, w, 1, col);
    rect(fb, x, y, 1, h, col);
    rect(fb, x + w - 1, y, 1, h, col);
}

void draw_text(uint32_t *fb, int x, int y, const std::string &s, uint32_t fg, int max_chars) {
    int lim = max_chars > 0 ? std::min(max_chars, static_cast<int>(s.size())) : static_cast<int>(s.size());
    for (int i = 0; i < lim; i++) {
        uint8_t rows[16];
        bp_glyph_rows(static_cast<uint8_t>(s[i]), rows);
        int px = x + i * CW;
        if (px + CW > W) break;
        for (int r = 0; r < 16; r++) {
            uint8_t b = rows[r];
            uint32_t *dst = fb + (y + r) * W + px;
            for (int c = 0; c < 8; c++) {
                if (b & (0x80U >> c)) dst[c] = fg;
            }
        }
    }
}

struct FtpGuiState {
    std::vector<uint32_t> fb;
    std::string host = "aminet.net";
    std::string port = "21";
    std::string user = "anonymous";
    std::string pass = "amiga@";
    std::string local_dir = "/sys/Samples";
    std::string remote_dir = "/";
    std::vector<std::string> local_items;
    std::vector<std::string> remote_items;
    std::vector<std::string> log_lines;
    int local_sel = 0;
    int remote_sel = 0;
    int focus = 0; /* 0=host,1=port,2=user,3=pass */
    bool passive = true;
    bool binary = true;
    bool running = true;
    bool dirty = true;
    Client client;
    std::string status = "Ready. Click Connect for live FTP session.";

    FtpGuiState() : fb(static_cast<size_t>(W * H), 0) {}

    void add_log(const std::string &line) {
        log_lines.push_back(line);
        if (log_lines.size() > 64) log_lines.erase(log_lines.begin());
        dirty = true;
    }

    void refresh_local() {
        local_items.clear();
        DIR *dp = opendir(local_dir.c_str());
        if (!dp) {
            local_items.push_back("(cannot open " + local_dir + ")");
            local_sel = 0;
            return;
        }
        struct dirent *de;
        while ((de = readdir(dp)) != NULL && local_items.size() < 48) {
            std::string nm = de->d_name;
            if (nm == "." || nm == "..") continue;
            struct stat st{};
            std::string fp = local_dir + (local_dir.back() == '/' ? "" : "/") + nm;
            if (stat(fp.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) nm += "/";
            local_items.push_back(nm);
        }
        closedir(dp);
        std::sort(local_items.begin(), local_items.end());
        if (local_items.empty()) local_items.push_back("(empty)");
        local_sel = 0;
        dirty = true;
    }

    void capture_remote_list() {
        remote_items.clear();
        if (!client.is_open()) {
            remote_items.push_back("(not connected)");
            return;
        }
        std::ostringstream oss;
        auto *old_buf = std::cout.rdbuf(oss.rdbuf());
        std::string err;
        bool ok = client.list("", true, err);
        std::cout.rdbuf(old_buf);
        if (!ok) {
            add_log("LIST error: " + err);
            remote_items.push_back("(LIST failed)");
            return;
        }
        std::istringstream iss(oss.str());
        std::string ln;
        while (std::getline(iss, ln) && remote_items.size() < 64) {
            if (!ln.empty() && ln.back() == '\r') ln.pop_back();
            if (ln.empty() || ln[0] == '>' || ln.find("Directory listing:") == 0 ||
                ln.find("150 ") == 0 || ln.find("226 ") == 0) continue;
            remote_items.push_back(ln);
        }
        if (remote_items.empty()) remote_items.push_back("(empty directory)");
        remote_sel = 0;
        status = "Listed " + std::to_string(remote_items.size()) + " remote item(s)";
        dirty = true;
    }

    void do_connect() {
        if (client.is_open()) { client.quit(); }
        uint16_t p = 21;
        parse_port_number(port, p);
        client.set_passive(passive);
        client.set_binary(binary);
        std::string err;
        std::ostringstream oss;
        auto *old_buf = std::cout.rdbuf(oss.rdbuf());
        bool ok = client.open(host, p, err) && client.login(user, pass, err);
        std::cout.rdbuf(old_buf);
        if (!ok) {
            status = "Connect failed: " + err;
            add_log(status);
            return;
        }
        status = "Connected: ftp://" + host + ":" + std::to_string(p);
        add_log("Logged in as " + user + " @ " + host);
        capture_remote_list();
    }

    void do_get() {
        if (!client.is_open() || remote_items.empty()) { add_log("Connect & select remote file first."); return; }
        std::string rf = remote_items[remote_sel];
        if (rf.empty() || rf[0] == '(') return;
        std::string lf = local_dir + (local_dir.back() == '/' ? "" : "/") + leaf_name(rf);
        std::string err;
        if (client.retrieve(rf, lf, err)) {
            status = "Downloaded " + rf;
            add_log("GET OK -> " + lf);
            refresh_local();
        } else {
            status = "GET failed: " + err;
            add_log(status);
        }
    }

    void do_put() {
        if (!client.is_open() || local_items.empty()) { add_log("Connect & select local file first."); return; }
        std::string nm = local_items[local_sel];
        if (nm.empty() || nm[0] == '(' || nm.back() == '/') return;
        std::string lf = local_dir + (local_dir.back() == '/' ? "" : "/") + nm;
        std::string err;
        if (client.store(lf, nm, false, err)) {
            status = "Uploaded " + nm;
            add_log("PUT OK <- " + nm);
            capture_remote_list();
        } else {
            status = "PUT failed: " + err;
            add_log(status);
        }
    }

    void render() {
        uint32_t *p = fb.data();
        rect(p, 0, 0, W, H, 0xFF1A2230U);
        /* Connection Bar */
        rect(p, 0, 0, W, 56, 0xFF253145U);
        draw_text(p, 10, 8, "Host:", 0xFFE2E8F0U, 5);
        rect(p, 52, 6, 178, 22, 0xFF0F172AU);
        border(p, 52, 6, 178, 22, focus == 0 ? 0xFF63B3EDU : 0xFF4A5568U);
        draw_text(p, 58, 9, host, 0xFFFFFFFFU, 21);

        draw_text(p, 238, 8, "Port:", 0xFFE2E8F0U, 5);
        rect(p, 280, 6, 52, 22, 0xFF0F172AU);
        border(p, 280, 6, 52, 22, focus == 1 ? 0xFF63B3EDU : 0xFF4A5568U);
        draw_text(p, 286, 9, port, 0xFFFFFFFFU, 5);

        draw_text(p, 340, 8, "User:", 0xFFE2E8F0U, 5);
        rect(p, 382, 6, 100, 22, 0xFF0F172AU);
        border(p, 382, 6, 100, 22, focus == 2 ? 0xFF63B3EDU : 0xFF4A5568U);
        draw_text(p, 388, 9, user, 0xFFFFFFFFU, 11);

        draw_text(p, 490, 8, "Pass:", 0xFFE2E8F0U, 5);
        rect(p, 532, 6, 86, 22, 0xFF0F172AU);
        border(p, 532, 6, 86, 22, focus == 3 ? 0xFF63B3EDU : 0xFF4A5568U);
        draw_text(p, 538, 9, std::string(pass.size(), '*'), 0xFFFFFFFFU, 9);

        rect(p, 626, 6, 64, 22, passive ? 0xFF2B6CB0U : 0xFF4A5568U);
        draw_text(p, 638, 9, passive ? "PASV" : "ACTV", 0xFFFFFFFFU, 4);
        rect(p, 696, 6, 62, 22, client.is_open() ? 0xFF2F855AU : 0xFF2B6CB0U);
        draw_text(p, 706, 9, "Conn", 0xFFFFFFFFU, 4);

        /* Quick Volume Buttons */
        static const char *vols[] = { "SYS:", "RAM:", "GDRIVE:", "DL:" };
        for (int i = 0; i < 4; i++) {
            rect(p, 10 + i * 74, 32, 68, 20, 0xFF334155U);
            border(p, 10 + i * 74, 32, 68, 20, 0xFF64748BU);
            draw_text(p, 18 + i * 74, 34, vols[i], 0xFF90CDF4U, 7);
        }
        draw_text(p, 320, 34, "Local: " + local_dir, 0xFFCBD5E1U, 26);
        draw_text(p, 560, 34, "Remote: " + remote_dir, 0xFF9AE6B4U, 24);

        /* Dual Panes */
        rect(p, 10, 62, 368, 296, 0xFF0F172AU);
        border(p, 10, 62, 368, 296, 0xFF4A5568U);
        draw_text(p, 18, 66, "LOCAL FILES", 0xFF63B3EDU, 20);
        rect(p, 10, 84, 368, 1, 0xFF334155U);
        for (int i = 0; i < 16 && i < static_cast<int>(local_items.size()); i++) {
            if (i == local_sel) rect(p, 12, 88 + i * 16, 364, 16, 0xFF2B6CB0U);
            draw_text(p, 18, 88 + i * 16, local_items[i], 0xFFE2E8F0U, 42);
        }

        rect(p, 390, 62, 368, 296, 0xFF0F172AU);
        border(p, 390, 62, 368, 296, 0xFF4A5568U);
        draw_text(p, 398, 66, "REMOTE FTP FILES", 0xFF9AE6B4U, 20);
        rect(p, 390, 84, 368, 1, 0xFF334155U);
        for (int i = 0; i < 16 && i < static_cast<int>(remote_items.size()); i++) {
            if (i == remote_sel) rect(p, 392, 88 + i * 16, 364, 16, 0xFF2F855AU);
            draw_text(p, 398, 88 + i * 16, remote_items[i], 0xFFE2E8F0U, 42);
        }

        /* Action Bar */
        static const char *acts[] = { "<- Get", "Put ->", "Refresh", "BIN/ASC", "Disconn", "Quit" };
        for (int i = 0; i < 6; i++) {
            int bx = 10 + i * 126;
            rect(p, bx, 366, 118, 26, (i == 0 || i == 1) ? 0xFF2B6CB0U : 0xFF334155U);
            border(p, bx, 366, 118, 26, 0xFF63B3EDU);
            draw_text(p, bx + 26, 371, acts[i], 0xFFFFFFFFU, 8);
        }

        /* Log Pane */
        rect(p, 10, 400, 748, 82, 0xFF0B1218U);
        border(p, 10, 400, 748, 82, 0xFF334155U);
        int start = log_lines.size() > 4 ? static_cast<int>(log_lines.size()) - 4 : 0;
        for (int i = start; i < static_cast<int>(log_lines.size()); i++) {
            draw_text(p, 16, 406 + (i - start) * 18, log_lines[i], 0xFF9AE6B4U, 90);
        }

        /* Status Bar */
        rect(p, 0, 488, W, 24, 0xFF111827U);
        draw_text(p, 10, 492, status + " | " + (binary ? "BIN" : "ASC"), 0xFF90CDF4U, 72);
        draw_text(p, W - 160, 492, "AmigaFTP60 1.1 GUI", 0xFFA0AEC0U, 18);
    }
};

} // namespace

int run_gui(const std::string &init_url, int hold_ms) {
    std::string err;
    net_startup(err);
    FtpGuiState st;
    if (!init_url.empty()) {
        std::string u = init_url;
        if (u.find("ftp://") == 0) u = u.substr(6);
        auto sl = u.find('/');
        if (sl != std::string::npos) { st.remote_dir = u.substr(sl); u = u.substr(0, sl); }
        auto col = u.find(':');
        if (col != std::string::npos) { st.port = u.substr(col + 1); u = u.substr(0, col); }
        if (!u.empty()) st.host = u;
    }
    st.add_log("AmigaFTP60 1.1 dual-pane Workbench FTP client ready.");
    st.refresh_local();
    st.remote_items.push_back("(click Conn to connect & list)");

    int win = amiga_wb_win_open("AmigaFTP60 1.1 (MC68060)", W, H, 0);
    if (win < 0) {
        std::cerr << "AmigaFTP60: Workbench GUI unavailable (" << win << ")\n";
        net_cleanup();
        return 1;
    }
    {
        amiga_wb_menu_spec_t ms;
        memset(&ms, 0, sizeof(ms));
        ms.attach_to_win = 1;
        ms.menu_count = 1;
        strcpy(ms.menu_titles[0], "Project");
        ms.items[0].menu_idx = 0; strcpy(ms.items[0].label, "Print..."); ms.items[0].shortcut = 'P';
        ms.items[1].menu_idx = 0; strcpy(ms.items[1].label, "Quit");     ms.items[1].shortcut = 'Q';
        ms.item_count = 2;
        (void)amiga_wb_win_chrome(win, 0, &ms, 1);
    }

    uint32_t t0 = now_ms();
    bool printed = false;
#ifdef __AMIGAOS68K_POSIX__
    char rx_port_name[32]; rx_port_name[0] = '\0';
    int rx_port = amiga_rexx_port_open("AMIGAFTP", rx_port_name, sizeof(rx_port_name));
    if (rx_port >= 0) {
        std::cout << "[AMIGAFTP-AREXX] port='" << rx_port_name << "'\n";
        std::cout.flush();
    }
#endif
    while (st.running) {
#ifdef __AMIGAOS68K_POSIX__
        if (rx_port >= 0) {
            char rx_cmd[256];
            int mid = amiga_rexx_port_poll(rx_port, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                std::string line(rx_cmd);
                auto pair = command_and_argument(line);
                std::string verb = lower(pair.first);
                std::string arg = pair.second;
                char rres[256]; rres[0] = '\0'; int rrc = 0;
                if (verb == "status") {
                    std::snprintf(rres, sizeof(rres), "%s %s:%s local=%s",
                                  st.client.is_open() ? "CONNECTED" : "DISCONNECTED",
                                  st.host.c_str(), st.port.c_str(), st.local_dir.c_str());
                } else if (verb == "host") {
                    if (!arg.empty()) { st.host = arg; st.dirty = true; }
                    std::snprintf(rres, sizeof(rres), "%s", st.host.c_str());
                } else if (verb == "port") {
                    if (!arg.empty()) { st.port = arg; st.dirty = true; }
                    std::snprintf(rres, sizeof(rres), "%s", st.port.c_str());
                } else if (verb == "user") {
                    if (!arg.empty()) { st.user = arg; st.dirty = true; }
                    std::snprintf(rres, sizeof(rres), "%s", st.user.c_str());
                } else if (verb == "localdir") {
                    if (!arg.empty()) { st.local_dir = arg; st.refresh_local(); st.dirty = true; }
                    std::snprintf(rres, sizeof(rres), "%s", st.local_dir.c_str());
                } else if (verb == "connect") {
                    st.do_connect(); st.dirty = true;
                    std::snprintf(rres, sizeof(rres), "%s", st.client.is_open() ? "OK" : "ERR");
                    if (!st.client.is_open()) rrc = 10;
                } else if (verb == "disconnect") {
                    if (st.client.is_open()) st.client.quit();
                    st.status = "Disconnected"; st.dirty = true;
                    std::snprintf(rres, sizeof(rres), "OK");
                } else if (verb == "refresh") {
                    st.refresh_local(); st.dirty = true;
                    std::snprintf(rres, sizeof(rres), "OK");
                } else if (verb == "version") {
                    std::snprintf(rres, sizeof(rres), "AmigaFTP60 1.1");
                } else if (verb == "quit") {
                    st.running = false;
                    std::snprintf(rres, sizeof(rres), "OK");
                } else if (verb == "help") {
                    std::snprintf(rres, sizeof(rres), "STATUS HOST PORT USER LOCALDIR CONNECT DISCONNECT REFRESH VERSION QUIT HELP");
                } else {
                    std::snprintf(rres, sizeof(rres), "ERR unknown command: %s", verb.c_str());
                    rrc = 10;
                }
                amiga_rexx_port_reply(rx_port, mid, rrc, rres);
            }
        }
#endif
        if (st.dirty) {
            st.render();
            amiga_wb_win_blit(win, st.fb.data(), W, H);
            st.dirty = false;
            if (!printed) {
                printed = true;
                std::cout << "[AMIGAFTP60-GUI-READY] host='" << st.host << "' local='" << st.local_dir << "'\n";
                std::cout.flush();
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 50) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) st.running = false;
            else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                int x = ev.x, y = ev.y;
                if (y >= 6 && y <= 28) {
                    if (x >= 52 && x <= 230) st.focus = 0;
                    else if (x >= 280 && x <= 332) st.focus = 1;
                    else if (x >= 382 && x <= 482) st.focus = 2;
                    else if (x >= 532 && x <= 618) st.focus = 3;
                    else if (x >= 626 && x <= 690) st.passive = !st.passive;
                    else if (x >= 696 && x <= 758) st.do_connect();
                } else if (y >= 32 && y <= 52) {
                    if (x >= 10 && x < 78) { st.local_dir = "/sys"; st.refresh_local(); }
                    else if (x >= 84 && x < 152) { st.local_dir = "/ram"; st.refresh_local(); }
                    else if (x >= 158 && x < 226) { st.local_dir = "/mnt/gdrive"; st.refresh_local(); }
                    else if (x >= 232 && x < 300) { st.local_dir = "/sys/Downloads"; st.refresh_local(); }
                } else if (y >= 88 && y <= 344) {
                    int idx = (y - 88) / 16;
                    if (x >= 10 && x <= 378 && idx >= 0 && idx < static_cast<int>(st.local_items.size()))
                        st.local_sel = idx;
                    else if (x >= 390 && x <= 758 && idx >= 0 && idx < static_cast<int>(st.remote_items.size()))
                        st.remote_sel = idx;
                } else if (y >= 366 && y <= 392) {
                    int b = (x - 10) / 126;
                    if (b == 0) st.do_get();
                    else if (b == 1) st.do_put();
                    else if (b == 2) { st.refresh_local(); st.capture_remote_list(); }
                    else if (b == 3) { st.binary = !st.binary; st.client.set_binary(st.binary); }
                    else if (b == 4) { if (st.client.is_open()) st.client.quit(); st.status = "Disconnected"; }
                    else if (b == 5) st.running = false;
                }
                st.dirty = true;
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                int mn = static_cast<int>(ev.code & 0x1FU), it = static_cast<int>((ev.code >> 5) & 0x3FU);
                if (mn == 0 && it == 0) (void)amiga_wb_print_window(win, "AmigaFTP60 Listing", 0, 0);
                else if (mn == 0 && it == 1) st.running = false;
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                if (ev.code == 16 || ((ev.qual & 0x08U) && (ev.code == 'p' || ev.code == 'P'))) {
                    (void)amiga_wb_print_window(win, "AmigaFTP60 Listing", 0, 0);
                    continue;
                }
                std::string *dst = (st.focus == 0) ? &st.host :
                                   (st.focus == 1) ? &st.port :
                                   (st.focus == 2) ? &st.user : &st.pass;
                if (ev.code == '\r' || ev.code == '\n') st.do_connect();
                else if (ev.code == '\t') st.focus = (st.focus + 1) % 4;
                else if (ev.code == 8 || ev.code == 127) { if (!dst->empty()) dst->pop_back(); }
                else if (ev.code >= 32 && ev.code < 127 && dst->size() < 64) dst->push_back(static_cast<char>(ev.code));
                st.dirty = true;
            }
        }
        if (hold_ms > 0 && static_cast<int>(now_ms() - t0) >= hold_ms) st.running = false;
    }

    if (st.client.is_open()) st.client.quit();
#ifdef __AMIGAOS68K_POSIX__
    if (rx_port >= 0) amiga_rexx_port_close(rx_port);
#endif
    amiga_wb_win_close(win);
    net_cleanup();
    return 0;
}

} // namespace ftp
