#include "../src/common.hpp"

#include <iostream>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const std::string &name) {
    if (!condition) {
        std::cerr << "FAIL: " << name << "\n";
        ++failures;
    }
}

void path(const std::string &cwd, const std::string &input,
          const std::string &expected) {
    std::string actual;
    check(ftp::normalize_virtual_path(cwd, input, actual), "path accepted: " + input);
    check(actual == expected, "path " + input + " => " + actual + ", expected " + expected);
}

} // namespace

int main() {
    path("/", "docs/file.txt", "/docs/file.txt");
    path("/docs", "../file.txt", "/file.txt");
    path("/a/b", "../../..", "/");
    path("/", "/a//b/./c", "/a/b/c");
    path("/a/b", "", "/a/b");
    path("/a/b", "/../../outside", "/outside");
    std::string result;
    check(!ftp::normalize_virtual_path("/", "DH0:secret", result), "reject volume escape");
    check(!ftp::normalize_virtual_path("/", "bad\\path", result), "reject backslash");
    check(!ftp::normalize_virtual_path("/", std::string("bad\nname"), result), "reject control character");
    check(ftp::map_virtual_path("DH0:ftp", "/docs/a") == "DH0:ftp/docs/a", "map volume root");
    check(ftp::map_virtual_path("DH0:ftp/", "/docs/a") == "DH0:ftp/docs/a", "map slash root");
    check(ftp::map_virtual_path("DH0:ftp", "/") == "DH0:ftp", "map root");
    check(ftp::virtual_parent("/a/b") == "/a", "virtual parent");
    check(ftp::virtual_parent("/a") == "/", "virtual root parent");
    check(ftp::leaf_name("DH0:folder/file") == "file", "Amiga leaf name");

    std::string ip;
    std::uint16_t port = 0;
    check(ftp::parse_ipv4_port_tuple("227 Entering Passive Mode (127,0,0,1,195,80).", ip, port), "parse PASV");
    check(ip == "127.0.0.1" && port == 50000, "PASV values");
    check(!ftp::parse_ipv4_port_tuple("227 (256,0,0,1,1,1)", ip, port), "reject octet 256");
    check(!ftp::parse_ipv4_port_tuple("227 (127,0,0,1,0,0)", ip, port), "reject port zero");
    check(!ftp::parse_ipv4_port_tuple("227 (127,0,0,1,1)", ip, port), "reject short tuple");
    std::uint32_t network_ip = 0;
    check(ftp::ipv4_from_string("192.168.1.20", network_ip), "parse IPv4");
    const std::string tuple = ftp::make_ipv4_port_tuple(network_ip, 50000);
    check(tuple == "192,168,1,20,195,80", "make tuple: " + tuple);
    check(ftp::parse_ipv4_port_tuple("(" + tuple + ")", ip, port), "round-trip tuple");
    check(ip == "192.168.1.20" && port == 50000, "round-trip values");
    check(ftp::quote_pwd("/a\"b") == "\"/a\"\"b\"", "PWD quoting");
    check(ftp::format_bytes(1024) == "1.0 KiB", "format KiB");
    check(ftp::format_bytes(900) == "900 bytes", "format bytes");

    if (failures == 0) {
        std::cout << "All protocol and path unit tests passed.\n";
        return 0;
    }
    std::cerr << failures << " unit test(s) failed.\n";
    return 1;
}
