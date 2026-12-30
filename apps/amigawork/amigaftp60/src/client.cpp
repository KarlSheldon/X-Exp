#include "client.hpp"
#include "files.hpp"
#include "transfer.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>

namespace ftp {
namespace {

bool reply_is(const Reply &reply, int code) { return reply.code == code; }

void display_reply(const Reply &reply) {
    if (!reply.text.empty()) std::cout << reply.text;
    std::cout.flush();
}

} // namespace

Client::Client()
    : control_(kInvalidSocket), port_(21), passive_(true), binary_(true) {}

Client::~Client() { close(); }

void Client::abort_data(DataSession &session) {
    net_close(session.data);
    net_close(session.listener);
}

bool Client::read_line(std::string &line, std::string &error) {
    for (;;) {
        const std::string::size_type newline = input_.find('\n');
        if (newline != std::string::npos) {
            line = input_.substr(0, newline);
            input_.erase(0, newline + 1);
            if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
            return true;
        }
        if (input_.size() > 8192) {
            error = "FTP control reply line is too long";
            return false;
        }
        const int ready = net_wait(control_, true, 120);
        if (ready <= 0) {
            error = ready == 0 ? "Control connection timed out" : "Control wait failed";
            return false;
        }
        char buffer[2048];
        const int count = net_receive(control_, buffer, sizeof(buffer));
        if (count <= 0) {
            error = count == 0 ? "Server closed the control connection"
                               : "Control receive failed";
            return false;
        }
        input_.append(buffer, static_cast<std::size_t>(count));
    }
}

Reply Client::read_reply(std::string &error) {
    Reply reply;
    std::string line;
    if (!read_line(line, error)) return reply;
    if (line.size() < 4 || line[0] < '0' || line[0] > '9' ||
        line[1] < '0' || line[1] > '9' || line[2] < '0' || line[2] > '9') {
        error = "Malformed FTP reply: " + line;
        return Reply();
    }
    reply.code = (line[0] - '0') * 100 + (line[1] - '0') * 10 + (line[2] - '0');
    reply.text = line + "\n";
    reply.last_line = line;
    if (line[3] == '-') {
        const std::string terminator = line.substr(0, 3) + " ";
        for (;;) {
            if (!read_line(line, error)) return Reply();
            reply.text += line + "\n";
            reply.last_line = line;
            if (line.compare(0, 4, terminator) == 0) break;
            if (reply.text.size() > 65536) {
                error = "Multiline FTP reply exceeds 64 KiB";
                return Reply();
            }
        }
    }
    display_reply(reply);
    return reply;
}

Reply Client::request(const std::string &command, std::string &error) {
    if (!is_open()) {
        error = "Not connected";
        return Reply();
    }
    const bool password = upper(command).compare(0, 4, "PASS") == 0;
    std::cout << "> " << (password ? "PASS ********" : command) << std::endl;
    const std::string wire = command + "\r\n";
    if (!net_send_all(control_, wire.data(), wire.size(), error)) {
        return Reply();
    }
    return read_reply(error);
}

bool Client::open(const std::string &host, std::uint16_t port, std::string &error) {
    close();
    control_ = net_connect_host(host, port, 30, error);
    if (!is_open()) return false;
    host_ = host;
    port_ = port;
    input_.clear();
    const Reply greeting = read_reply(error);
    if (!reply_is(greeting, 220)) {
        if (error.empty()) error = "Server did not return a 220 greeting";
        close();
        return false;
    }
    return true;
}

bool Client::login(const std::string &user, const std::string &password,
                   std::string &error) {
    Reply reply = request("USER " + user, error);
    if (reply.code == 230) return true;
    if (reply.code != 331) {
        if (error.empty()) error = "USER was rejected";
        return false;
    }
    reply = request("PASS " + password, error);
    if (reply.code != 230) {
        if (error.empty()) error = "Login failed";
        return false;
    }
    return true;
}

void Client::close() {
    net_close(control_);
    input_.clear();
    host_.clear();
}

bool Client::quit() {
    if (!is_open()) return true;
    std::string error;
    const Reply reply = request("QUIT", error);
    close();
    return error.empty() && reply.code == 221;
}

bool Client::set_transfer_type(std::string &error) {
    const Reply reply = request(binary_ ? "TYPE I" : "TYPE A", error);
    if (!error.empty()) return false;
    if (reply.code != 200) {
        error = "Server rejected the transfer type";
        return false;
    }
    return true;
}

bool Client::prepare_data(DataSession &session, std::string &error) {
    if (passive_) {
        const Reply reply = request("PASV", error);
        if (!error.empty()) return false;
        if (reply.code != 227) {
            error = "PASV was rejected";
            return false;
        }
        std::string ip_text;
        std::uint16_t port = 0;
        if (!parse_ipv4_port_tuple(reply.last_line, ip_text, port)) {
            error = "Cannot parse the PASV response";
            return false;
        }
        std::uint32_t ip = 0;
        if (!ipv4_from_string(ip_text, ip)) {
            error = "PASV returned an invalid IPv4 address";
            return false;
        }
        session.data = net_connect_ip(ip, port, 30, error);
        return session.data != kInvalidSocket;
    }
    session.active = true;
    std::uint16_t port = 0;
    session.listener = net_listen("0.0.0.0", 0, 1, port, error);
    if (session.listener == kInvalidSocket) return false;
    std::uint32_t local_ip = 0;
    if (!net_local_ip(control_, local_ip)) {
        error = "Cannot determine the local address for PORT";
        abort_data(session);
        return false;
    }
    const Reply reply = request("PORT " + make_ipv4_port_tuple(local_ip, port), error);
    if (!error.empty() || reply.code != 200) {
        if (error.empty()) error = "PORT was rejected";
        abort_data(session);
        return false;
    }
    return true;
}

bool Client::begin_data(DataSession &session, const std::string &command,
                        std::string &error) {
    if (!prepare_data(session, error)) return false;
    const Reply reply = request(command, error);
    if (!error.empty()) {
        abort_data(session);
        return false;
    }
    if (!reply.preliminary()) {
        error = "Transfer command was rejected";
        abort_data(session);
        return false;
    }
    if (session.active) {
        session.data = net_accept(session.listener, 60, NULL, error);
        if (session.data == kInvalidSocket) {
            abort_data(session);
            return false;
        }
    }
    return true;
}

bool Client::finish_data(DataSession &session, std::string &error) {
    abort_data(session);
    const Reply reply = read_reply(error);
    if (!error.empty()) return false;
    if (reply.code != 226 && reply.code != 225 && reply.code != 250) {
        error = "Server reported an incomplete transfer";
        return false;
    }
    return true;
}

bool Client::list(const std::string &path, bool names_only, std::string &error) {
    DataSession session;
    const std::string command = std::string(names_only ? "NLST" : "LIST") +
                                (path.empty() ? "" : " " + path);
    if (!begin_data(session, command, error)) return false;
    std::string listing;
    unsigned long long bytes = 0;
    const bool received = socket_to_text(session.data, listing, bytes, error);
    net_shutdown_write(session.data);
    const bool finished = finish_data(session, error);
    if (!received || !finished) return false;
    std::cout << listing;
    std::cout << "Directory listing: " << format_bytes(bytes) << std::endl;
    return true;
}

bool Client::retrieve(const std::string &remote, const std::string &local,
                      std::string &error) {
    if (!set_transfer_type(error)) return false;
    DataSession session;
    if (!begin_data(session, "RETR " + remote, error)) return false;
    const std::string local_path = resolve_local_path(local);
    std::FILE *file = std::fopen(local_path.c_str(), "wb");
    if (!file) {
        error = "Cannot create local file: " + local;
        abort_data(session);
        std::string ignored;
        read_reply(ignored);
        return false;
    }
    unsigned long long bytes = 0;
    const bool received = socket_to_file(session.data, file, !binary_, bytes, error);
    const bool close_ok = std::fclose(file) == 0;
    const bool finished = finish_data(session, error);
    if (!received || !finished || !close_ok) {
        std::remove(local_path.c_str());
        if (error.empty()) error = "Cannot close local file";
        return false;
    }
    std::cout << "Downloaded " << local << " (" << format_bytes(bytes) << ")"
              << std::endl;
    return true;
}

bool Client::store(const std::string &local, const std::string &remote, bool append,
                   std::string &error) {
    const std::string local_path = resolve_local_path(local);
    std::FILE *file = std::fopen(local_path.c_str(), "rb");
    if (!file) {
        error = "Cannot open local file: " + local;
        return false;
    }
    if (!set_transfer_type(error)) {
        std::fclose(file);
        return false;
    }
    DataSession session;
    if (!begin_data(session, std::string(append ? "APPE " : "STOR ") + remote, error)) {
        std::fclose(file);
        return false;
    }
    unsigned long long bytes = 0;
    const bool sent = file_to_socket(session.data, file, !binary_, bytes, error);
    std::fclose(file);
    const bool finished = finish_data(session, error);
    if (!sent || !finished) return false;
    std::cout << (append ? "Appended " : "Uploaded ") << local << " ("
              << format_bytes(bytes) << ")" << std::endl;
    return true;
}

bool Client::simple(const std::string &command, std::string &error) {
    const Reply reply = request(command, error);
    if (!error.empty()) return false;
    if (!reply.success()) {
        error = "Command failed";
        return false;
    }
    return true;
}

bool Client::size(const std::string &remote, unsigned long long &bytes,
                  std::string &error) {
    const Reply reply = request("SIZE " + remote, error);
    if (!error.empty()) return false;
    if (reply.code != 213 || reply.last_line.size() < 5) {
        error = "SIZE failed";
        return false;
    }
    char *end = NULL;
    const char *start = reply.last_line.c_str() + 4;
    bytes = std::strtoull(start, &end, 10);
    if (end == start) {
        error = "Malformed SIZE reply";
        return false;
    }
    std::cout << "Remote size: " << format_bytes(bytes) << std::endl;
    return true;
}

Reply Client::quote(const std::string &command, std::string &error) {
    return request(command, error);
}

void print_client_help() {
    std::cout
        << "Commands:\n"
        << "  open HOST [PORT]          Connect to an FTP server\n"
        << "  login HOST USER PASS [PORT] Connect and authenticate\n"
        << "  user USER [PASS]          Authenticate the current connection\n"
        << "  passive | active          Select the data connection mode\n"
        << "  binary | ascii            Select the file transfer type\n"
        << "  pwd                      Print the remote directory\n"
        << "  cd PATH | cdup            Change the remote directory\n"
        << "  ls [PATH] | nlist [PATH]  List remote files\n"
        << "  get REMOTE [LOCAL]        Download a file\n"
        << "  put LOCAL [REMOTE]        Upload a file\n"
        << "  append LOCAL [REMOTE]     Append to a remote file\n"
        << "  size REMOTE               Query remote file size\n"
        << "  delete REMOTE             Delete a remote file\n"
        << "  mkdir PATH | rmdir PATH   Create or remove a remote directory\n"
        << "  rename FROM TO            Rename a remote file or directory\n"
        << "  quote COMMAND             Send a raw FTP command\n"
        << "  status                    Show local transfer settings\n"
        << "  close                     Close without QUIT\n"
        << "  help                      Show this command list\n"
        << "  quit                      Send QUIT and leave the client\n";
}

} // namespace ftp
