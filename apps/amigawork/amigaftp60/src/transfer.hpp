#ifndef AMIGAFTP60_TRANSFER_HPP
#define AMIGAFTP60_TRANSFER_HPP

#include "net.hpp"

#include <cstdio>
#include <string>

namespace ftp {

// ASCII mode translates between local LF and network CRLF line endings.
// Binary mode copies bytes unchanged. transferred counts local file bytes.
bool socket_to_file(Socket socket, std::FILE *file, bool ascii,
                    unsigned long long &transferred, std::string &error);
bool file_to_socket(Socket socket, std::FILE *file, bool ascii,
                    unsigned long long &transferred, std::string &error);
bool socket_to_text(Socket socket, std::string &text, unsigned long long &transferred,
                    std::string &error);

} // namespace ftp

#endif
