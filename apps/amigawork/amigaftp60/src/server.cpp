#include "server.hpp"
#include "files.hpp"
#include "transfer.hpp"

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iostream>

namespace ftp {
namespace {

volatile std::sig_atomic_t g_server_stop = 0;

std::string transfer_error;

std::string format_list_entry(const FileEntry &entry) {
    char date[32] = "Jan  1  1970";
    const std::time_t stamp = static_cast<std::time_t>(entry.modified);
    const std::tm *parts = std::gmtime(&stamp);
    if (parts) {
        std::strftime(date, sizeof(date), "%b %e  %Y", parts);
    }
    char line[512];
    std::snprintf(line, sizeof(line), "%s 1 owner group %10lu %s %s\r\n",
                  entry.directory ? "drwxr-xr-x" : "-rw-r--r--",
                  static_cast<unsigned long>(entry.size), date, entry.name.c_str());
    return line;
}

bool entry_name_less(const FileEntry &a, const FileEntry &b) {
    return lower(a.name) < lower(b.name);
}

std::string format_mdtm(long long modified) {
    const std::time_t stamp = static_cast<std::time_t>(modified);
    const std::tm *parts = std::gmtime(&stamp);
    if (!parts) return std::string();
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y%m%d%H%M%S", parts);
    return buffer;
}

} // namespace

void server_signal_handler(int) { g_server_stop = 1; }

Server::Session::Session(Socket socket)
    : control(socket), passive_listener(kInvalidSocket), peer_ip(0), cwd("/"),
      authenticated(false), pending_user_valid(false), pending_anonymous(false),
      binary(true), data_passive(false), active_ip(0), active_port(0) {}

Server::Session::~Session() {
    net_close(passive_listener);
    net_close(control);
}

Server::Server(const ServerConfig &config) : config_(config), next_pasv_(config.pasv_min) {}

bool Server::send_raw(Session &session, const std::string &text) {
    std::string error;
    return net_send_all(session.control, text.data(), text.size(), error);
}

bool Server::reply(Session &session, int code, const std::string &text) {
    char prefix[8];
    std::snprintf(prefix, sizeof(prefix), "%03d ", code);
    return send_raw(session, prefix + text + "\r\n");
}

bool Server::read_line(Session &session, std::string &line, std::string &error) {
    for (;;) {
        const std::string::size_type newline = session.input.find('\n');
        if (newline != std::string::npos) {
            line = session.input.substr(0, newline);
            session.input.erase(0, newline + 1);
            if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
            if (line.size() > 1024) {
                error = "Command too long";
                return false;
            }
            return true;
        }
        if (session.input.size() > 2048) {
            error = "Command too long";
            return false;
        }
        const int ready = net_wait(session.control, true, config_.control_timeout);
        if (ready <= 0) {
            error = ready == 0 ? "Control connection idle timeout" : "Control wait failed";
            return false;
        }
        char buffer[1024];
        const int count = net_receive(session.control, buffer, sizeof(buffer));
        if (count <= 0) {
            error = count == 0 ? "Client disconnected" : "Control receive failed";
            return false;
        }
        session.input.append(buffer, static_cast<std::size_t>(count));
    }
}

bool Server::resolve_path(Session &session, const std::string &input,
                          std::string &virtual_path, std::string &local_path) {
    if (!normalize_virtual_path(session.cwd, input.empty() ? "." : input,
                                virtual_path)) {
        reply(session, 550, "Invalid path");
        return false;
    }
    local_path = map_virtual_path(config_.root, virtual_path);
    return true;
}

bool Server::require_auth(Session &session) {
    if (session.authenticated) return true;
    reply(session, 530, "Please login with USER and PASS");
    return false;
}

void Server::reset_data(Session &session) {
    net_close(session.passive_listener);
    session.data_passive = false;
    session.active_ip = 0;
    session.active_port = 0;
}

bool Server::setup_pasv(Session &session) {
    reset_data(session);
    std::uint32_t local_ip = 0;
    if (!net_local_ip(session.control, local_ip)) {
        reply(session, 425, "Cannot determine the local address");
        return false;
    }
    std::uint32_t advertised = local_ip;
    if (!config_.advertise_ip.empty() &&
        !ipv4_from_string(config_.advertise_ip, advertised)) {
        reply(session, 425, "Invalid configured ADVERTISE address");
        return false;
    }
    const unsigned int range = static_cast<unsigned int>(config_.pasv_max) -
                               static_cast<unsigned int>(config_.pasv_min) + 1U;
    for (unsigned int attempt = 0; attempt < range; ++attempt) {
        const std::uint16_t port = next_pasv_;
        next_pasv_ = next_pasv_ == config_.pasv_max
                         ? config_.pasv_min
                         : static_cast<std::uint16_t>(next_pasv_ + 1U);
        std::string error;
        std::uint16_t actual = 0;
        const Socket listener = net_listen(ipv4_to_string(local_ip), port, 1, actual, error);
        if (listener != kInvalidSocket) {
            session.passive_listener = listener;
            session.data_passive = true;
            reply(session, 227, "Entering Passive Mode (" +
                                    make_ipv4_port_tuple(advertised, actual) + ")");
            return true;
        }
    }
    reply(session, 425, "No passive port is available");
    return false;
}

bool Server::setup_port(Session &session, const std::string &argument) {
    reset_data(session);
    std::string ip_text;
    std::uint16_t port = 0;
    std::uint32_t ip = 0;
    if (!parse_ipv4_port_tuple("(" + argument + ")", ip_text, port) ||
        !ipv4_from_string(ip_text, ip)) {
        reply(session, 501, "Malformed PORT argument");
        return false;
    }
    if (ip != session.peer_ip || port < 1024) {
        reply(session, 501, "PORT must use the control peer address and an unprivileged port");
        return false;
    }
    session.active_ip = ip;
    session.active_port = port;
    session.data_passive = false;
    reply(session, 200, "PORT command successful");
    return true;
}

Socket Server::open_data(Session &session) {
    std::string error;
    Socket data = kInvalidSocket;
    if (session.data_passive) {
        std::uint32_t peer = 0;
        data = net_accept(session.passive_listener, 60, &peer, error);
        if (data != kInvalidSocket && peer != session.peer_ip) {
            net_close(data);
            error = "Passive data peer does not match the control peer";
        }
    } else if (session.active_ip != 0 && session.active_port != 0) {
        data = net_connect_ip(session.active_ip, session.active_port, 30, error);
    } else {
        error = "Use PASV or PORT before the transfer command";
    }
    if (data == kInvalidSocket) {
        reply(session, 425, "Cannot open data connection: " + error);
        reset_data(session);
    }
    return data;
}

bool Server::list_files(Session &session, const std::string &argument, bool names_only) {
    std::string virtual_path;
    std::string local_path;
    std::string clean_argument = argument;
    if (!clean_argument.empty() && clean_argument[0] == '-') clean_argument.clear();
    if (!resolve_path(session, clean_argument, virtual_path, local_path)) return true;
    FileEntry info;
    if (!file_info(local_path, info)) {
        reply(session, 550, "Path not found");
        return true;
    }
    std::vector<FileEntry> entries;
    if (info.directory) {
        std::string error;
        if (!directory_entries(local_path, entries, error)) {
            reply(session, 550, error);
            return true;
        }
        std::sort(entries.begin(), entries.end(), entry_name_less);
    } else {
        info.name = leaf_name(virtual_path);
        entries.push_back(info);
    }
    if (!reply(session, 150, "Opening data connection for directory listing")) return false;
    Socket data = open_data(session);
    if (data == kInvalidSocket) return true;
    bool ok = true;
    for (std::vector<FileEntry>::const_iterator it = entries.begin(); it != entries.end(); ++it) {
        if (it->name.find_first_of("\r\n") != std::string::npos) continue;
        const std::string line = names_only ? it->name + "\r\n" : format_list_entry(*it);
        if (!net_send_all(data, line.data(), line.size(), transfer_error)) {
            ok = false;
            break;
        }
    }
    net_shutdown_write(data);
    net_close(data);
    reset_data(session);
    reply(session, ok ? 226 : 426, ok ? "Directory send OK" : "Directory send failed");
    return true;
}

bool Server::send_file(Session &session, const std::string &argument) {
    if (argument.empty()) {
        reply(session, 501, "RETR requires a path");
        return true;
    }
    std::string virtual_path;
    std::string local_path;
    if (!resolve_path(session, argument, virtual_path, local_path)) return true;
    FileEntry info;
    if (!file_info(local_path, info) || info.directory) {
        reply(session, 550, "File not found");
        return true;
    }
    std::FILE *file = std::fopen(local_path.c_str(), "rb");
    if (!file) {
        reply(session, 550, "Cannot open file");
        return true;
    }
    if (!reply(session, 150, "Opening data connection for file transfer")) {
        std::fclose(file);
        return false;
    }
    Socket data = open_data(session);
    if (data == kInvalidSocket) {
        std::fclose(file);
        return true;
    }
    unsigned long long bytes = 0;
    const bool ok = file_to_socket(data, file, !session.binary, bytes, transfer_error);
    std::fclose(file);
    net_close(data);
    reset_data(session);
    std::cout << "Sent " << virtual_path << " (" << format_bytes(bytes) << ")\n";
    reply(session, ok ? 226 : 426, ok ? "Transfer complete" : "Transfer failed");
    return true;
}

bool Server::receive_file(Session &session, const std::string &argument, bool append) {
    if (argument.empty()) {
        reply(session, 501, "STOR/APPE requires a path");
        return true;
    }
    std::string virtual_path;
    std::string local_path;
    if (!resolve_path(session, argument, virtual_path, local_path)) return true;
    if (virtual_path == "/" || path_is_directory(local_path)) {
        reply(session, 550, "Invalid destination file");
        return true;
    }
    std::FILE *file = std::fopen(local_path.c_str(), append ? "ab" : "wb");
    if (!file) {
        reply(session, 550, "Cannot create destination file");
        return true;
    }
    if (!reply(session, 150, "Ready to receive file")) {
        std::fclose(file);
        return false;
    }
    Socket data = open_data(session);
    if (data == kInvalidSocket) {
        std::fclose(file);
        if (!append) delete_file(local_path, transfer_error);
        return true;
    }
    unsigned long long bytes = 0;
    const bool ok = socket_to_file(data, file, !session.binary, bytes, transfer_error);
    const bool close_ok = std::fclose(file) == 0;
    net_close(data);
    reset_data(session);
    if ((!ok || !close_ok) && !append) delete_file(local_path, transfer_error);
    std::cout << "Received " << virtual_path << " (" << format_bytes(bytes) << ")\n";
    reply(session, ok && close_ok ? 226 : 426,
          ok && close_ok ? "Transfer complete" : "Transfer failed");
    return true;
}

bool Server::serve_session(Session &session) {
    session.peer_ip = 0;
    net_peer_ip(session.control, session.peer_ip);
    if (!reply(session, 220, "AmigaFTP60 1.0.0 FTP server ready")) return false;
    for (;;) {
        if (g_server_stop) {
            reply(session, 421, "Server shutting down");
            return true;
        }
        std::string line;
        std::string error;
        if (!read_line(session, line, error)) {
            std::cout << "Session ended: " << error << "\n";
            return !g_server_stop;
        }
        const std::pair<std::string, std::string> parsed = command_and_argument(line);
        const std::string &command = parsed.first;
        const std::string &argument = parsed.second;
        std::cout << "Client " << ipv4_to_string(session.peer_ip) << ": "
                  << (command == "PASS" ? "PASS ********" : line) << "\n";
        if (command.empty()) {
            if (!reply(session, 500, "Empty command")) return false;
            continue;
        }
        if (command == "QUIT") {
            reply(session, 221, "Goodbye");
            return true;
        }
        if (command == "USER") {
            session.authenticated = false;
            session.rename_from.clear();
            const bool is_anonymous = config_.anonymous && upper(argument) == "ANONYMOUS";
            session.pending_anonymous = is_anonymous;
            session.pending_user_valid = is_anonymous || argument == config_.user;
            if (session.pending_user_valid && config_.password.empty()) {
                session.authenticated = true;
                reply(session, 230, "User logged in");
            } else {
                reply(session, 331, "Password required");
            }
            continue;
        }
        if (command == "PASS") {
            if (session.pending_user_valid &&
                (session.pending_anonymous || argument == config_.password)) {
                session.authenticated = true;
                reply(session, 230, "Login successful");
            } else {
                session.authenticated = false;
                reply(session, 530, "Login incorrect");
            }
            continue;
        }
        if (command == "NOOP") {
            reply(session, 200, "NOOP ok");
            continue;
        }
        if (command == "SYST") {
            reply(session, 215, "UNIX Type: L8");
            continue;
        }
        if (command == "FEAT") {
            if (!send_raw(session, "211-Extensions supported\r\n SIZE\r\n MDTM\r\n211 End\r\n")) return false;
            continue;
        }
        if (command == "HELP") {
            reply(session, 214, "USER PASS QUIT PWD CWD CDUP LIST NLST RETR STOR APPE PASV PORT TYPE DELE MKD RMD RNFR RNTO SIZE MDTM NOOP SYST FEAT STAT");
            continue;
        }
        if (command == "CLNT") {
            reply(session, 200, "Client noted");
            continue;
        }
        if (!require_auth(session)) continue;
        if (command == "PWD" || command == "XPWD") {
            reply(session, 257, quote_pwd(session.cwd) + " is the current directory");
        } else if (command == "CWD" || command == "XCWD") {
            std::string virt, local;
            if (resolve_path(session, argument, virt, local)) {
                if (!path_is_directory(local)) reply(session, 550, "Not a directory");
                else {
                    session.cwd = virt;
                    session.rename_from.clear();
                    reply(session, 250, "Directory changed");
                }
            }
        } else if (command == "CDUP" || command == "XCUP") {
            std::string virt, local;
            if (resolve_path(session, "..", virt, local)) {
                session.cwd = virt;
                reply(session, 250, "Directory changed");
            }
        } else if (command == "TYPE") {
            const std::string type = upper(argument);
            if (type == "I" || type == "L 8") {
                session.binary = true;
                reply(session, 200, "Type set to I");
            } else if (type == "A") {
                session.binary = false;
                reply(session, 200, "Type set to A");
            } else reply(session, 504, "Only TYPE A and TYPE I are supported");
        } else if (command == "STRU") {
            if (upper(argument) == "F") reply(session, 200, "Structure set to F");
            else reply(session, 504, "Only STRU F is supported");
        } else if (command == "MODE") {
            if (upper(argument) == "S") reply(session, 200, "Mode set to S");
            else reply(session, 504, "Only MODE S is supported");
        } else if (command == "PASV") {
            setup_pasv(session);
        } else if (command == "PORT") {
            setup_port(session, argument);
        } else if (command == "LIST") {
            if (!list_files(session, argument, false)) return false;
        } else if (command == "NLST") {
            if (!list_files(session, argument, true)) return false;
        } else if (command == "RETR") {
            if (!send_file(session, argument)) return false;
        } else if (command == "STOR") {
            if (!receive_file(session, argument, false)) return false;
        } else if (command == "APPE") {
            if (!receive_file(session, argument, true)) return false;
        } else if (command == "DELE") {
            std::string virt, local, error;
            if (resolve_path(session, argument, virt, local)) {
                if (virt == "/" || !delete_file(local, error)) reply(session, 550, error.empty() ? "Cannot delete root" : error);
                else reply(session, 250, "File deleted");
            }
        } else if (command == "MKD" || command == "XMKD") {
            std::string virt, local, error;
            if (resolve_path(session, argument, virt, local)) {
                if (!make_directory(local, error)) reply(session, 550, error);
                else reply(session, 257, quote_pwd(virt) + " created");
            }
        } else if (command == "RMD" || command == "XRMD") {
            std::string virt, local, error;
            if (resolve_path(session, argument, virt, local)) {
                if (virt == "/" || !delete_directory(local, error)) reply(session, 550, error.empty() ? "Cannot remove root" : error);
                else reply(session, 250, "Directory removed");
            }
        } else if (command == "RNFR") {
            std::string virt, local;
            FileEntry info;
            if (resolve_path(session, argument, virt, local)) {
                if (virt == "/" || !file_info(local, info)) reply(session, 550, "Rename source not found");
                else {
                    session.rename_from = virt;
                    reply(session, 350, "Ready for RNTO");
                }
            }
        } else if (command == "RNTO") {
            if (session.rename_from.empty()) reply(session, 503, "RNFR required first");
            else {
                std::string virt, local, error;
                if (resolve_path(session, argument, virt, local)) {
                    const std::string from = map_virtual_path(config_.root, session.rename_from);
                    if (virt == "/" || !rename_file(from, local, error)) reply(session, 550, error.empty() ? "Invalid destination" : error);
                    else {
                        session.rename_from.clear();
                        reply(session, 250, "Rename successful");
                    }
                }
            }
        } else if (command == "SIZE") {
            std::string virt, local;
            FileEntry info;
            if (resolve_path(session, argument, virt, local)) {
                if (!file_info(local, info) || info.directory) reply(session, 550, "File not found");
                else {
                    char number[64];
                    std::snprintf(number, sizeof(number), "%lu", static_cast<unsigned long>(info.size));
                    reply(session, 213, number);
                }
            }
        } else if (command == "MDTM") {
            std::string virt, local;
            FileEntry info;
            if (resolve_path(session, argument, virt, local)) {
                if (!file_info(local, info)) reply(session, 550, "Path not found");
                else {
                    const std::string stamp = format_mdtm(info.modified);
                    if (stamp.empty()) reply(session, 550, "Timestamp unavailable");
                    else reply(session, 213, stamp);
                }
            }
        } else if (command == "ALLO") {
            reply(session, 200, "ALLO ignored; no allocation is required");
        } else if (command == "ABOR") {
            reset_data(session);
            reply(session, 226, "No transfer is active between commands");
        } else if (command == "STAT") {
            reply(session, 211, std::string("AmigaFTP60; ") + (session.data_passive ? "passive" : "active") + " data mode");
        } else if (command == "REST") {
            reply(session, 502, "REST is not supported");
        } else {
            reply(session, 502, "Command not implemented");
        }
        if (g_server_stop) {
            reply(session, 421, "Server shutting down");
            return true;
        }
    }
}

bool Server::run(std::string &error) {
    g_server_stop = 0;
    std::signal(SIGINT, server_signal_handler);
    std::signal(SIGTERM, server_signal_handler);
    FileEntry root_info;
    if (!file_info(config_.root, root_info) || !root_info.directory) {
        error = "Server ROOT is not an accessible directory: " + config_.root;
        return false;
    }
    std::uint16_t actual_port = 0;
    Socket listener = net_listen(config_.bind_ip, config_.port, 2, actual_port, error);
    if (listener == kInvalidSocket) return false;
    std::cout << "AmigaFTP60 server listening on " << config_.bind_ip << ":" << actual_port
              << "\nRoot: " << config_.root
              << "\nPassive ports: " << config_.pasv_min << "-" << config_.pasv_max
              << "\nSingle-session mode. Press Ctrl+C to stop.\n";
    std::cout.flush();
    bool result = true;
    while (!g_server_stop) {
        const int ready = net_wait(listener, true, 1);
        if (ready < 0) {
            error = "Server listen wait failed";
            result = false;
            break;
        }
        if (ready == 0) continue;
        std::uint32_t peer = 0;
        std::string accept_error;
        Socket control = net_accept(listener, 5, &peer, accept_error);
        if (control == kInvalidSocket) {
            std::cout << accept_error << "\n";
            continue;
        }
        std::cout << "Connection from " << ipv4_to_string(peer) << "\n";
        Session session(control);
        if (!serve_session(session)) {
            error = "Control channel write failed";
            result = false;
        }
        std::cout << "Session closed\n";
    }
    net_close(listener);
    return result;
}

} // namespace ftp
