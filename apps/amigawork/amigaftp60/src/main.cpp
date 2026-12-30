#include "client.hpp"
#include "common.hpp"
#include "files.hpp"
#include "net.hpp"
#include "server.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifdef __amigaos__
#include <exec/libraries.h>
struct Library *SocketBase = NULL;
#endif

#ifndef AMIGAFTP60_VERSION
#define AMIGAFTP60_VERSION "1.0.0"
#endif

namespace {

void print_usage() {
    std::cout
        << "AmigaFTP60 " << AMIGAFTP60_VERSION << " - original C++ FTP client and server\n\n"
        << "Interactive client:\n"
        << "  AmigaFTP60 client\n\n"
        << "One-shot transfers (FTP port defaults to 21):\n"
        << "  AmigaFTP60 get HOST USER PASS REMOTE LOCAL [PORT] [active|passive]\n"
        << "  AmigaFTP60 put HOST USER PASS LOCAL REMOTE [PORT] [active|passive]\n\n"
        << "Server:\n"
        << "  AmigaFTP60 server ROOT=PATH USER=NAME PASS=WORD [PORT=2121]\n"
        << "                   [BIND=0.0.0.0] [ADVERTISE=IP] [ANONYMOUS=no]\n"
        << "                   [PASVMIN=50000] [PASVMAX=50100] [TIMEOUT=300]\n"
        << "  AmigaFTP60 server CONFIG=server.cfg [KEY=VALUE ...]\n\n"
        << "The server is IPv4 and single-session. FTP passwords and data are not encrypted.\n";
}

bool apply_server_option(ftp::ServerConfig &config, const std::string &key,
                         const std::string &value, bool &have_user,
                         bool &have_password, std::string &error) {
    const std::string name = ftp::upper(key);
    if (name == "ROOT") config.root = ftp::resolve_local_path(ftp::trim(value));
    else if (name == "USER") {
        config.user = ftp::trim(value);
        have_user = true;
    } else if (name == "PASS") {
        config.password = ftp::trim(value);
        have_password = true;
    } else if (name == "BIND") config.bind_ip = ftp::trim(value);
    else if (name == "ADVERTISE") {
        config.advertise_ip = ftp::trim(value);
        if (ftp::upper(config.advertise_ip) == "AUTO") config.advertise_ip.clear();
    } else if (name == "PORT") {
        if (!ftp::parse_port_number(value, config.port)) {
            error = "Invalid server PORT";
            return false;
        }
    } else if (name == "PASVMIN") {
        if (!ftp::parse_port_number(value, config.pasv_min)) {
            error = "Invalid PASVMIN";
            return false;
        }
    } else if (name == "PASVMAX") {
        if (!ftp::parse_port_number(value, config.pasv_max)) {
            error = "Invalid PASVMAX";
            return false;
        }
    } else if (name == "ANONYMOUS") {
        if (!ftp::parse_yes_no(value, config.anonymous)) {
            error = "ANONYMOUS must be yes or no";
            return false;
        }
    } else if (name == "TIMEOUT") {
        char *end = NULL;
        const long timeout = std::strtol(value.c_str(), &end, 10);
        if (end == value.c_str() || *end != '\0' || timeout < 30 || timeout > 86400) {
            error = "TIMEOUT must be between 30 and 86400 seconds";
            return false;
        }
        config.control_timeout = static_cast<int>(timeout);
    } else if (name == "CONFIG") {
        // Handled before ordinary options.
    } else {
        error = "Unknown server option: " + key;
        return false;
    }
    return true;
}

bool load_server_config(const std::string &path, ftp::ServerConfig &config,
                        bool &have_user, bool &have_password, std::string &error) {
    const std::string local_path = ftp::resolve_local_path(path);
    std::ifstream input(local_path.c_str());
    if (!input) {
        error = "Cannot open server config: " + path;
        return false;
    }
    std::string line;
    int line_number = 0;
    while (std::getline(input, line)) {
        ++line_number;
        line = ftp::trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const std::string::size_type equals = line.find('=');
        if (equals == std::string::npos) {
            error = "Invalid config line " + std::to_string(line_number);
            return false;
        }
        if (!apply_server_option(config, ftp::trim(line.substr(0, equals)),
                                 line.substr(equals + 1), have_user,
                                 have_password, error)) {
            error = "Config line " + std::to_string(line_number) + ": " + error;
            return false;
        }
    }
    return true;
}

int run_server(int argc, char **argv) {
    ftp::ServerConfig config;
    bool have_user = false;
    bool have_password = false;
    std::string error;
    for (int i = 2; i < argc; ++i) {
        const std::string argument = argv[i];
        const std::string::size_type equals = argument.find('=');
        if (equals != std::string::npos &&
            ftp::upper(argument.substr(0, equals)) == "CONFIG") {
            if (!load_server_config(argument.substr(equals + 1), config,
                                    have_user, have_password, error)) {
                std::cerr << error << std::endl;
                return 2;
            }
        }
    }
    for (int i = 2; i < argc; ++i) {
        const std::string argument = argv[i];
        const std::string::size_type equals = argument.find('=');
        if (equals == std::string::npos) {
            std::cerr << "Server options must be KEY=VALUE: " << argument << std::endl;
            return 2;
        }
        if (!apply_server_option(config, argument.substr(0, equals),
                                 argument.substr(equals + 1), have_user,
                                 have_password, error)) {
            std::cerr << error << std::endl;
            return 2;
        }
    }
    if (config.root.empty()) error = "ROOT is required";
    else if (!config.anonymous && !have_user) error = "USER is required unless ANONYMOUS=yes";
    else if (!config.anonymous && !have_password) error = "PASS is required (PASS= allows an empty password)";
    else if (config.pasv_min < 1024 || config.pasv_max < config.pasv_min ||
             static_cast<unsigned int>(config.pasv_max) - config.pasv_min > 1000U) {
        error = "Passive range must be 1024-65535, ordered, and contain at most 1001 ports";
    }
    if (!error.empty()) {
        std::cerr << error << std::endl;
        return 2;
    }
    if (!ftp::net_startup(error)) {
        std::cerr << error << std::endl;
        return 1;
    }
    ftp::Server server(config);
    const bool ok = server.run(error);
    ftp::net_cleanup();
    if (!ok) {
        std::cerr << error << std::endl;
        return 1;
    }
    return 0;
}

int one_shot(bool download, int argc, char **argv) {
    if (argc < 7 || argc > 9) {
        print_usage();
        return 2;
    }
    const std::string host = argv[2];
    const std::string user = argv[3];
    const std::string password = argv[4];
    const std::string source = argv[5];
    const std::string destination = argv[6];
    std::uint16_t port = 21;
    if (argc >= 8 && !ftp::parse_port_number(argv[7], port)) {
        std::cerr << "Invalid FTP port" << std::endl;
        return 2;
    }
    bool passive = true;
    if (argc == 9) {
        const std::string mode = ftp::lower(argv[8]);
        if (mode == "active") passive = false;
        else if (mode == "passive") passive = true;
        else {
            std::cerr << "Transfer mode must be active or passive" << std::endl;
            return 2;
        }
    }
    std::string error;
    if (!ftp::net_startup(error)) {
        std::cerr << error << std::endl;
        return 1;
    }
    ftp::Client client;
    client.set_passive(passive);
    client.set_binary(true);
    bool ok = client.open(host, port, error) && client.login(user, password, error);
    if (ok) {
        ok = download ? client.retrieve(source, destination, error)
                      : client.store(source, destination, false, error);
    }
    if (client.is_open()) client.quit();
    ftp::net_cleanup();
    if (!ok) {
        std::cerr << "Transfer failed: " << error << std::endl;
        return 1;
    }
    return 0;
}

int run_interactive() {
    std::string error;
    if (!ftp::net_startup(error)) {
        std::cerr << error << std::endl;
        return 1;
    }
    ftp::Client client;
    std::cout << "AmigaFTP60 " << AMIGAFTP60_VERSION
              << " interactive client. Type help for commands.\n";
    bool running = true;
    while (running) {
        std::cout << (client.is_open() ? "ftp> " : "ftp[closed]> ");
        std::cout.flush();
        std::string line;
        if (!std::getline(std::cin, line)) break;
        const std::vector<std::string> words = ftp::split_words(line);
        if (words.empty()) continue;
        const std::string command = ftp::lower(words[0]);
        const std::string argument = ftp::command_and_argument(line).second;
        error.clear();
        try {
            if (command == "quit" || command == "bye" || command == "exit") {
                if (client.is_open()) client.quit();
                running = false;
            } else if (command == "help" || command == "?") {
                ftp::print_client_help();
            } else if (command == "status") {
                std::cout << (client.is_open() ? "Connected" : "Not connected")
                          << "; " << (client.passive() ? "passive" : "active")
                          << "; " << (client.binary() ? "binary" : "ascii") << std::endl;
            } else if (command == "passive" || command == "active") {
                client.set_passive(command == "passive");
                std::cout << "Data mode: " << command << std::endl;
            } else if (command == "binary" || command == "ascii") {
                client.set_binary(command == "binary");
                std::cout << "Transfer type: " << command << std::endl;
            } else if (command == "close") {
                client.close();
            } else if (command == "open") {
                if (words.size() < 2 || words.size() > 3) error = "Usage: open HOST [PORT]";
                else {
                    std::uint16_t port = 21;
                    if (words.size() == 3 && !ftp::parse_port_number(words[2], port)) error = "Invalid port";
                    else client.open(words[1], port, error);
                }
            } else if (command == "login") {
                if (words.size() < 4 || words.size() > 5) error = "Usage: login HOST USER PASS [PORT]";
                else {
                    std::uint16_t port = 21;
                    if (words.size() == 5 && !ftp::parse_port_number(words[4], port)) error = "Invalid port";
                    else if (client.open(words[1], port, error)) client.login(words[2], words[3], error);
                }
            } else if (!client.is_open()) {
                error = "Use open or login first";
            } else if (command == "user") {
                if (words.size() < 2 || words.size() > 3) error = "Usage: user USER [PASS]";
                else client.login(words[1], words.size() == 3 ? words[2] : "", error);
            } else if (command == "pwd") {
                client.simple("PWD", error);
            } else if (command == "cd") {
                if (argument.empty()) error = "Usage: cd PATH";
                else client.simple("CWD " + argument, error);
            } else if (command == "cdup") {
                client.simple("CDUP", error);
            } else if (command == "ls" || command == "dir") {
                client.list(argument, false, error);
            } else if (command == "nlist") {
                client.list(argument, true, error);
            } else if (command == "get") {
                if (words.size() < 2 || words.size() > 3) error = "Usage: get REMOTE [LOCAL]";
                else client.retrieve(words[1], words.size() == 3 ? words[2] : ftp::leaf_name(words[1]), error);
            } else if (command == "put" || command == "append") {
                if (words.size() < 2 || words.size() > 3) error = "Usage: " + command + " LOCAL [REMOTE]";
                else client.store(words[1], words.size() == 3 ? words[2] : ftp::leaf_name(words[1]), command == "append", error);
            } else if (command == "size") {
                unsigned long long bytes = 0;
                if (argument.empty()) error = "Usage: size REMOTE";
                else client.size(argument, bytes, error);
            } else if (command == "delete") {
                if (argument.empty()) error = "Usage: delete REMOTE";
                else client.simple("DELE " + argument, error);
            } else if (command == "mkdir") {
                if (argument.empty()) error = "Usage: mkdir PATH";
                else client.simple("MKD " + argument, error);
            } else if (command == "rmdir") {
                if (argument.empty()) error = "Usage: rmdir PATH";
                else client.simple("RMD " + argument, error);
            } else if (command == "rename") {
                if (words.size() != 3) error = "Usage: rename FROM TO";
                else if (client.simple("RNFR " + words[1], error)) client.simple("RNTO " + words[2], error);
            } else if (command == "quote") {
                if (argument.empty()) error = "Usage: quote COMMAND";
                else client.quote(argument, error);
            } else {
                error = "Unknown command; type help";
            }
        } catch (...) {
            error = "Operation failed";
        }
        if (!error.empty()) std::cout << "Error: " << error << std::endl;
    }
    if (client.is_open()) client.quit();
    ftp::net_cleanup();
    return 0;
}

} // namespace

#include "ftp_gui.hpp"

int main(int argc, char **argv) {
    int hold_ms = 0;
    for (int i = 1; i + 1 < argc; i++) {
        if (std::string(argv[i]) == "--hold-ms") hold_ms = std::atoi(argv[i + 1]);
    }
    if (argc < 2) {
        return ftp::run_gui("", hold_ms);
    }
    const std::string mode = ftp::lower(argv[1]);
    if (mode == "gui" || mode == "--gui") return ftp::run_gui("", hold_ms);
    if (mode.find("ftp://") == 0) return ftp::run_gui(argv[1], hold_ms);
    if (mode == "help" || mode == "--help" || mode == "-h" || mode == "version" || mode == "--version") {
        print_usage();
        return 0;
    }
    if (mode == "server") return run_server(argc, argv);
    if (mode == "client") return run_interactive();
    if (mode == "get") return one_shot(true, argc, argv);
    if (mode == "put") return one_shot(false, argc, argv);
    print_usage();
    return 2;
}
