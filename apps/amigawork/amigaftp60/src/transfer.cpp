#include "transfer.hpp"

#include <cstring>

namespace ftp {
namespace {

const std::size_t kBufferSize = 16384;

bool wait_readable(Socket socket, std::string &error) {
    const int ready = net_wait(socket, true, 60);
    if (ready > 0) return true;
    error = ready == 0 ? "Data connection timed out" : "Data connection wait failed";
    return false;
}

bool write_output(std::FILE *file, const char *data, std::size_t size,
                  std::string &error) {
    if (size == 0) return true;
    if (std::fwrite(data, 1, size, file) != size) {
        error = "Local file write failed";
        return false;
    }
    return true;
}

bool decode_ascii(const char *input, std::size_t size, bool &pending_cr,
                  std::string &output) {
    output.clear();
    output.reserve(size + 16);
    for (std::size_t i = 0; i < size; ++i) {
        const char c = input[i];
        if (pending_cr) {
            output += '\n';
            pending_cr = false;
            if (c == '\n') continue;
        }
        if (c == '\r') pending_cr = true;
        else output += c;
    }
    return true;
}

void encode_ascii(const char *input, std::size_t size, bool &pending_cr,
                  std::string &output) {
    output.clear();
    output.reserve(size + size / 16 + 16);
    for (std::size_t i = 0; i < size; ++i) {
        char c = input[i];
        if (pending_cr) {
            output += "\r\n";
            pending_cr = false;
            if (c == '\n') continue;
        }
        if (c == '\r') {
            pending_cr = true;
        } else if (c == '\n') {
            output += "\r\n";
        } else {
            output += c;
        }
    }
}

bool flush_ascii_decoder(std::FILE *file, bool &pending_cr,
                         unsigned long long &transferred, std::string &error) {
    if (!pending_cr) return true;
    pending_cr = false;
    if (!write_output(file, "\n", 1, error)) return false;
    ++transferred;
    return true;
}

} // namespace

bool socket_to_file(Socket socket, std::FILE *file, bool ascii,
                    unsigned long long &transferred, std::string &error) {
    char input[kBufferSize];
    std::string decoded;
    bool pending_cr = false;
    transferred = 0;
    for (;;) {
        if (!wait_readable(socket, error)) return false;
        const int count = net_receive(socket, input, sizeof(input));
        if (count < 0) {
            error = "Data receive failed: " + net_error_text(net_last_error());
            return false;
        }
        if (count == 0) break;
        if (ascii) {
            decode_ascii(input, static_cast<std::size_t>(count), pending_cr, decoded);
            if (!write_output(file, decoded.data(), decoded.size(), error)) return false;
            transferred += decoded.size();
        } else {
            if (!write_output(file, input, static_cast<std::size_t>(count), error)) {
                return false;
            }
            transferred += static_cast<unsigned long long>(count);
        }
    }
    if (ascii && !flush_ascii_decoder(file, pending_cr, transferred, error)) return false;
    if (std::fflush(file) != 0) {
        error = "Local file flush failed";
        return false;
    }
    return true;
}

bool file_to_socket(Socket socket, std::FILE *file, bool ascii,
                    unsigned long long &transferred, std::string &error) {
    char input[kBufferSize];
    std::string encoded;
    bool pending_cr = false;
    transferred = 0;
    for (;;) {
        const std::size_t count = std::fread(input, 1, sizeof(input), file);
        if (count > 0) {
            transferred += count;
            const char *data = input;
            std::size_t size = count;
            if (ascii) {
                encode_ascii(input, count, pending_cr, encoded);
                data = encoded.data();
                size = encoded.size();
            }
            if (net_wait(socket, false, 60) <= 0) {
                error = "Data connection timed out while sending";
                return false;
            }
            if (!net_send_all(socket, data, size, error)) return false;
        }
        if (count < sizeof(input)) {
            if (std::ferror(file)) {
                error = "Local file read failed";
                return false;
            }
            break;
        }
    }
    if (ascii && pending_cr) {
        if (!net_send_all(socket, "\r\n", 2, error)) return false;
    }
    net_shutdown_write(socket);
    return true;
}

bool socket_to_text(Socket socket, std::string &text, unsigned long long &transferred,
                    std::string &error) {
    char input[kBufferSize];
    bool pending_cr = false;
    std::string decoded;
    text.clear();
    transferred = 0;
    for (;;) {
        if (!wait_readable(socket, error)) return false;
        const int count = net_receive(socket, input, sizeof(input));
        if (count < 0) {
            error = "Directory receive failed: " + net_error_text(net_last_error());
            return false;
        }
        if (count == 0) break;
        decode_ascii(input, static_cast<std::size_t>(count), pending_cr, decoded);
        if (text.size() + decoded.size() > 8U * 1024U * 1024U) {
            error = "Directory listing exceeds the 8 MiB safety limit";
            return false;
        }
        text += decoded;
        transferred += decoded.size();
    }
    if (pending_cr) {
        text += '\n';
        ++transferred;
    }
    return true;
}

} // namespace ftp
