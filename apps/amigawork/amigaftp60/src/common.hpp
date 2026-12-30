#ifndef AMIGAFTP60_COMMON_HPP
#define AMIGAFTP60_COMMON_HPP

#include <cstdint>
#include <string>
#include <vector>

namespace ftp {

struct Reply {
    int code = 0;
    std::string text;
    std::string last_line;

    bool preliminary() const { return code >= 100 && code < 200; }
    bool success() const { return code >= 200 && code < 400; }
};

std::string trim(const std::string &value);
std::string upper(const std::string &value);
std::string lower(const std::string &value);
std::vector<std::string> split_words(const std::string &line);
std::pair<std::string, std::string> command_and_argument(const std::string &line);
bool parse_port_number(const std::string &text, std::uint16_t &port);
bool parse_yes_no(const std::string &text, bool &value);

// Parses the six decimal octets used by PASV and PORT.
bool parse_ipv4_port_tuple(const std::string &text, std::string &ip,
                           std::uint16_t &port);
std::string make_ipv4_port_tuple(std::uint32_t network_ip, std::uint16_t port);
std::string ipv4_to_string(std::uint32_t network_ip);
bool ipv4_from_string(const std::string &text, std::uint32_t &network_ip);

// FTP paths are POSIX-like virtual paths. The server never passes an
// unvalidated virtual path to AmigaDOS.
bool normalize_virtual_path(const std::string &cwd, const std::string &input,
                            std::string &result);
std::string map_virtual_path(const std::string &root,
                             const std::string &virtual_path);
std::string virtual_parent(const std::string &path);
std::string leaf_name(const std::string &path);
std::string quote_pwd(const std::string &path);
std::string format_bytes(unsigned long long value);

} // namespace ftp

#endif
