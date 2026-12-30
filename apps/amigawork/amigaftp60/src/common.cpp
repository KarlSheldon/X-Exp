#include "common.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ftp {

std::string trim(const std::string &value) {
    std::string::size_type first = 0;
    while (first < value.size() &&
           std::isspace(static_cast<unsigned char>(value[first]))) {
        ++first;
    }
    std::string::size_type last = value.size();
    while (last > first &&
           std::isspace(static_cast<unsigned char>(value[last - 1]))) {
        --last;
    }
    return value.substr(first, last - first);
}

std::string upper(const std::string &value) {
    std::string result(value);
    for (std::string::size_type i = 0; i < result.size(); ++i) {
        result[i] = static_cast<char>(
            std::toupper(static_cast<unsigned char>(result[i])));
    }
    return result;
}

std::string lower(const std::string &value) {
    std::string result(value);
    for (std::string::size_type i = 0; i < result.size(); ++i) {
        result[i] = static_cast<char>(
            std::tolower(static_cast<unsigned char>(result[i])));
    }
    return result;
}

std::vector<std::string> split_words(const std::string &line) {
    std::vector<std::string> words;
    std::string::size_type pos = 0;
    while (pos < line.size()) {
        while (pos < line.size() &&
               std::isspace(static_cast<unsigned char>(line[pos]))) {
            ++pos;
        }
        if (pos == line.size()) break;
        const std::string::size_type start = pos;
        while (pos < line.size() &&
               !std::isspace(static_cast<unsigned char>(line[pos]))) {
            ++pos;
        }
        words.push_back(line.substr(start, pos - start));
    }
    return words;
}

std::pair<std::string, std::string>
command_and_argument(const std::string &line) {
    const std::string clean = trim(line);
    const std::string::size_type split = clean.find_first_of(" \t");
    if (split == std::string::npos) {
        return std::make_pair(upper(clean), std::string());
    }
    return std::make_pair(upper(clean.substr(0, split)),
                          trim(clean.substr(split + 1)));
}

bool parse_port_number(const std::string &text, std::uint16_t &port) {
    if (text.empty() || text.size() > 5) return false;
    unsigned long value = 0;
    for (std::string::size_type i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (!std::isdigit(c)) return false;
        value = value * 10UL + static_cast<unsigned long>(c - '0');
    }
    if (value == 0 || value > 65535UL) return false;
    port = static_cast<std::uint16_t>(value);
    return true;
}

bool parse_yes_no(const std::string &text, bool &value) {
    const std::string v = upper(trim(text));
    if (v == "1" || v == "YES" || v == "TRUE" || v == "ON") {
        value = true;
        return true;
    }
    if (v == "0" || v == "NO" || v == "FALSE" || v == "OFF") {
        value = false;
        return true;
    }
    return false;
}

bool parse_ipv4_port_tuple(const std::string &text, std::string &ip,
                           std::uint16_t &port) {
    const std::string::size_type open = text.find('(');
    const std::string::size_type close = text.rfind(')');
    if (open == std::string::npos || close == std::string::npos ||
        close <= open) {
        return false;
    }
    const std::string body = text.substr(open + 1, close - open - 1);
    unsigned int values[6] = {0, 0, 0, 0, 0, 0};
    std::string::size_type pos = 0;
    for (int index = 0; index < 6; ++index) {
        const std::string::size_type start = pos;
        while (pos < body.size() &&
               std::isdigit(static_cast<unsigned char>(body[pos]))) {
            ++pos;
        }
        if (start == pos || pos - start > 3) return false;
        unsigned int number = 0;
        for (std::string::size_type i = start; i < pos; ++i) {
            number = number * 10U + static_cast<unsigned int>(body[i] - '0');
        }
        if (number > 255U) return false;
        values[index] = number;
        if (index < 5) {
            if (pos >= body.size() || body[pos] != ',') return false;
            ++pos;
        }
    }
    while (pos < body.size() &&
           std::isspace(static_cast<unsigned char>(body[pos]))) {
        ++pos;
    }
    if (pos != body.size()) return false;
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%u.%u.%u.%u", values[0], values[1],
                  values[2], values[3]);
    ip = buffer;
    const unsigned int number = values[4] * 256U + values[5];
    if (number == 0 || number > 65535U) return false;
    port = static_cast<std::uint16_t>(number);
    return true;
}

bool ipv4_from_string(const std::string &text, std::uint32_t &network_ip) {
    unsigned int octets[4] = {0, 0, 0, 0};
    std::string::size_type position = 0;
    for (int index = 0; index < 4; ++index) {
        const std::string::size_type start = position;
        while (position < text.size() &&
               std::isdigit(static_cast<unsigned char>(text[position]))) {
            ++position;
        }
        if (start == position || position - start > 3) return false;
        for (std::string::size_type i = start; i < position; ++i) {
            octets[index] = octets[index] * 10U +
                            static_cast<unsigned int>(text[i] - '0');
        }
        if (octets[index] > 255U) return false;
        if (index < 3) {
            if (position >= text.size() || text[position] != '.') return false;
            ++position;
        }
    }
    if (position != text.size()) return false;
    unsigned char *bytes = reinterpret_cast<unsigned char *>(&network_ip);
    for (int index = 0; index < 4; ++index) {
        bytes[index] = static_cast<unsigned char>(octets[index]);
    }
    return true;
}

std::string ipv4_to_string(std::uint32_t network_ip) {
    const unsigned char *b = reinterpret_cast<const unsigned char *>(&network_ip);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    return buffer;
}

std::string make_ipv4_port_tuple(std::uint32_t network_ip, std::uint16_t port) {
    const std::string ip = ipv4_to_string(network_ip);
    std::string result;
    for (std::string::size_type i = 0; i < ip.size(); ++i) {
        result += (ip[i] == '.') ? ',' : ip[i];
    }
    char suffix[20];
    std::snprintf(suffix, sizeof(suffix), ",%u,%u",
                  static_cast<unsigned int>(port / 256U),
                  static_cast<unsigned int>(port % 256U));
    result += suffix;
    return result;
}

bool normalize_virtual_path(const std::string &cwd, const std::string &input,
                            std::string &result) {
    if (input.size() > 1024 || input.find('\0') != std::string::npos) return false;
    std::string combined;
    if (!input.empty() && input[0] == '/') {
        combined = input;
    } else {
        combined = cwd.empty() ? "/" : cwd;
        if (combined.empty() || combined[0] != '/') combined = "/" + combined;
        if (combined[combined.size() - 1] != '/') combined += '/';
        combined += input;
    }
    std::vector<std::string> parts;
    std::string::size_type pos = 0;
    while (pos <= combined.size()) {
        const std::string::size_type slash = combined.find('/', pos);
        const std::string::size_type end =
            slash == std::string::npos ? combined.size() : slash;
        const std::string part = combined.substr(pos, end - pos);
        if (part.empty() || part == ".") {
            // Nothing.
        } else if (part == "..") {
            if (!parts.empty()) parts.pop_back();
        } else {
            if (part.size() > 107 || part.find(':') != std::string::npos ||
                part.find('\\') != std::string::npos) {
                return false;
            }
            for (std::string::size_type i = 0; i < part.size(); ++i) {
                const unsigned char c = static_cast<unsigned char>(part[i]);
                if (c < 32 || c == 127) return false;
            }
            parts.push_back(part);
        }
        if (slash == std::string::npos) break;
        pos = slash + 1;
    }
    result = "/";
    for (std::vector<std::string>::size_type i = 0; i < parts.size(); ++i) {
        if (i) result += '/';
        result += parts[i];
    }
    return true;
}

std::string map_virtual_path(const std::string &root,
                             const std::string &virtual_path) {
    if (virtual_path.empty() || virtual_path == "/") return root;
    const std::string relative = virtual_path[0] == '/'
                                     ? virtual_path.substr(1)
                                     : virtual_path;
    if (root.empty()) return relative;
    const char last = root[root.size() - 1];
    if (last == ':' || last == '/') return root + relative;
    return root + "/" + relative;
}

std::string virtual_parent(const std::string &path) {
    if (path.empty() || path == "/") return "/";
    const std::string::size_type slash = path.rfind('/');
    if (slash == std::string::npos || slash == 0) return "/";
    return path.substr(0, slash);
}

std::string leaf_name(const std::string &path) {
    const std::string::size_type slash = path.find_last_of("/:");
    if (slash == std::string::npos) return path;
    return path.substr(slash + 1);
}

std::string quote_pwd(const std::string &path) {
    std::string result("\"");
    for (std::string::size_type i = 0; i < path.size(); ++i) {
        if (path[i] == '"') result += '"';
        result += path[i];
    }
    result += '"';
    return result;
}

std::string format_bytes(unsigned long long value) {
    char buffer[80];
    if (value >= 1024ULL * 1024ULL * 1024ULL) {
        std::snprintf(buffer, sizeof(buffer), "%.1f GiB",
                      static_cast<double>(value) / (1024.0 * 1024.0 * 1024.0));
    } else if (value >= 1024ULL * 1024ULL) {
        std::snprintf(buffer, sizeof(buffer), "%.1f MiB",
                      static_cast<double>(value) / (1024.0 * 1024.0));
    } else if (value >= 1024ULL) {
        std::snprintf(buffer, sizeof(buffer), "%.1f KiB",
                      static_cast<double>(value) / 1024.0);
    } else {
        std::snprintf(buffer, sizeof(buffer), "%llu bytes", value);
    }
    return buffer;
}

} // namespace ftp
