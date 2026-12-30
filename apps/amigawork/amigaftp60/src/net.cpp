#include "net.hpp"
#include "common.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>

#ifdef __amigaos__
#include <exec/libraries.h>
#include <proto/exec.h>
#include <proto/bsdsocket.h>
#include <sys/filio.h>
#else
#include <arpa/inet.h>
#include <csignal>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace ftp {
namespace {

void set_error(std::string &error, const std::string &operation) {
    const int number = net_last_error();
    error = operation + ": " + net_error_text(number);
}

bool error_is_in_progress(int number) {
    return number == EINPROGRESS || number == EWOULDBLOCK || number == EAGAIN;
}

} // namespace

bool net_startup(std::string &error) {
#ifdef __amigaos__
    if (SocketBase != NULL) return true;
    SocketBase = OpenLibrary((CONST_STRPTR) "bsdsocket.library", 0);
    if (SocketBase == NULL) {
        error = "Cannot open bsdsocket.library. Start Roadshow, AmiTCP, Miami, or another compatible TCP/IP stack.";
        return false;
    }
#else
    (void)error;
    std::signal(SIGPIPE, SIG_IGN);
#endif
    return true;
}

void net_cleanup() {
#ifdef __amigaos__
    if (SocketBase != NULL) {
        CloseLibrary(SocketBase);
        SocketBase = NULL;
    }
#endif
}

int net_last_error() {
#ifdef __amigaos__
    return static_cast<int>(Errno());
#else
    return errno;
#endif
}

std::string net_error_text(int error) {
    const char *message = std::strerror(error);
    return message ? message : "unknown socket error";
}

bool net_resolve(const std::string &host, std::uint32_t &network_ip,
                 std::string &error) {
    if (host.empty()) {
        error = "Empty host name";
        return false;
    }
    if (ipv4_from_string(host, network_ip)) return true;
#ifdef __amigaos__
    hostent *entry = gethostbyname(const_cast<char *>(host.c_str()));
#else
    hostent *entry = gethostbyname(host.c_str());
#endif
    if (entry == NULL || entry->h_addr_list == NULL ||
        entry->h_addr_list[0] == NULL || entry->h_length < 4) {
        error = "Cannot resolve host: " + host;
        return false;
    }
    std::memcpy(&network_ip, entry->h_addr_list[0], sizeof(network_ip));
    return true;
}

bool net_set_blocking(Socket socket, bool blocking, std::string &error) {
#ifdef __amigaos__
    ULONG value = blocking ? 0UL : 1UL;
    if (IoctlSocket(socket, FIONBIO, &value) < 0) {
        set_error(error, "Cannot change socket blocking mode");
        return false;
    }
#else
    int flags = fcntl(socket, F_GETFL, 0);
    if (flags < 0 || fcntl(socket, F_SETFL,
                           blocking ? (flags & ~O_NONBLOCK)
                                    : (flags | O_NONBLOCK)) < 0) {
        set_error(error, "Cannot change socket blocking mode");
        return false;
    }
#endif
    return true;
}

int net_wait(Socket socket, bool for_read, int timeout_seconds) {
    if (socket == kInvalidSocket) return -1;
    for (;;) {
        fd_set read_set;
        fd_set write_set;
        FD_ZERO(&read_set);
        FD_ZERO(&write_set);
        if (for_read) FD_SET(socket, &read_set);
        else FD_SET(socket, &write_set);
        struct timeval timeout;
        timeout.tv_sec = timeout_seconds;
        timeout.tv_usec = 0;
#ifdef __amigaos__
        const int result = WaitSelect(socket + 1, for_read ? &read_set : NULL,
                                      for_read ? NULL : &write_set, NULL,
                                      &timeout, NULL);
#else
        const int result = select(socket + 1, for_read ? &read_set : NULL,
                                  for_read ? NULL : &write_set, NULL, &timeout);
#endif
        if (result < 0 && net_last_error() == EINTR) continue;
        return result;
    }
}

Socket net_connect_ip(std::uint32_t network_ip, std::uint16_t port,
                      int timeout_seconds, std::string &error) {
    Socket socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0) {
        set_error(error, "Cannot create socket");
        return kInvalidSocket;
    }
    if (!net_set_blocking(socket_handle, false, error)) {
        net_close(socket_handle);
        return kInvalidSocket;
    }
    sockaddr_in address;
    std::memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = network_ip;
    const int result = connect(socket_handle,
                               reinterpret_cast<sockaddr *>(&address),
                               sizeof(address));
    if (result < 0) {
        const int saved = net_last_error();
        if (!error_is_in_progress(saved)) {
            error = "Connect failed: " + net_error_text(saved);
            net_close(socket_handle);
            return kInvalidSocket;
        }
        const int ready = net_wait(socket_handle, false, timeout_seconds);
        if (ready <= 0) {
            error = ready == 0 ? "Connection timed out" : "Connection wait failed";
            net_close(socket_handle);
            return kInvalidSocket;
        }
        int socket_error = 0;
        socklen_t length = sizeof(socket_error);
        if (getsockopt(socket_handle, SOL_SOCKET, SO_ERROR, &socket_error,
                       &length) < 0 || socket_error != 0) {
            if (socket_error == 0) socket_error = net_last_error();
            error = "Connect failed: " + net_error_text(socket_error);
            net_close(socket_handle);
            return kInvalidSocket;
        }
    }
    if (!net_set_blocking(socket_handle, true, error)) {
        net_close(socket_handle);
        return kInvalidSocket;
    }
    return socket_handle;
}

Socket net_connect_host(const std::string &host, std::uint16_t port,
                        int timeout_seconds, std::string &error) {
    std::uint32_t ip = 0;
    if (!net_resolve(host, ip, error)) return kInvalidSocket;
    return net_connect_ip(ip, port, timeout_seconds, error);
}

Socket net_listen(const std::string &bind_ip, std::uint16_t port, int backlog,
                  std::uint16_t &actual_port, std::string &error) {
    Socket socket_handle = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_handle < 0) {
        set_error(error, "Cannot create listening socket");
        return kInvalidSocket;
    }
    int reuse = 1;
    if (setsockopt(socket_handle, SOL_SOCKET, SO_REUSEADDR, &reuse,
                   sizeof(reuse)) < 0) {
        set_error(error, "Cannot set SO_REUSEADDR");
        net_close(socket_handle);
        return kInvalidSocket;
    }
    std::uint32_t ip = htonl(INADDR_ANY);
    if (!bind_ip.empty() && bind_ip != "*" && bind_ip != "0.0.0.0") {
        if (!ipv4_from_string(bind_ip, ip)) {
            error = "BIND must be a numeric IPv4 address";
            net_close(socket_handle);
            return kInvalidSocket;
        }
    }
    sockaddr_in address;
    std::memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = ip;
    if (bind(socket_handle, reinterpret_cast<sockaddr *>(&address),
             sizeof(address)) < 0) {
        set_error(error, "Cannot bind listening socket");
        net_close(socket_handle);
        return kInvalidSocket;
    }
    if (listen(socket_handle, backlog) < 0) {
        set_error(error, "Cannot listen on socket");
        net_close(socket_handle);
        return kInvalidSocket;
    }
    sockaddr_in actual;
    socklen_t length = sizeof(actual);
    std::memset(&actual, 0, sizeof(actual));
    if (getsockname(socket_handle, reinterpret_cast<sockaddr *>(&actual),
                    &length) == 0) {
        actual_port = ntohs(actual.sin_port);
    } else {
        actual_port = port;
    }
    return socket_handle;
}

Socket net_accept(Socket listener, int timeout_seconds,
                  std::uint32_t *peer_ip, std::string &error) {
    const int ready = net_wait(listener, true, timeout_seconds);
    if (ready <= 0) {
        error = ready == 0 ? "Accept timed out" : "Accept wait failed";
        return kInvalidSocket;
    }
    sockaddr_in address;
    socklen_t length = sizeof(address);
    std::memset(&address, 0, sizeof(address));
    const Socket accepted = accept(listener, reinterpret_cast<sockaddr *>(&address),
                                   &length);
    if (accepted < 0) {
        set_error(error, "Accept failed");
        return kInvalidSocket;
    }
    if (peer_ip) *peer_ip = address.sin_addr.s_addr;
    return accepted;
}

bool net_send_all(Socket socket, const void *data, std::size_t size,
                  std::string &error) {
    const char *position = static_cast<const char *>(data);
    std::size_t remaining = size;
    while (remaining > 0) {
        const long chunk = remaining > 32768U ? 32768L : static_cast<long>(remaining);
#ifdef __amigaos__
        const long sent = send(socket, const_cast<char *>(position), chunk, 0);
#else
        const long sent = static_cast<long>(send(socket, position, chunk, 0));
#endif
        if (sent < 0) {
            if (net_last_error() == EINTR) continue;
            set_error(error, "Socket send failed");
            return false;
        }
        if (sent == 0) {
            error = "Socket closed while sending";
            return false;
        }
        position += sent;
        remaining -= static_cast<std::size_t>(sent);
    }
    return true;
}

int net_receive(Socket socket, void *data, std::size_t size) {
    for (;;) {
#ifdef __amigaos__
        const long result = recv(socket, data, static_cast<LONG>(size), 0);
#else
        const long result = static_cast<long>(recv(socket, data, size, 0));
#endif
        if (result < 0 && net_last_error() == EINTR) continue;
        return static_cast<int>(result);
    }
}

void net_shutdown_write(Socket socket) {
    if (socket != kInvalidSocket) shutdown(socket, SHUT_WR);
}

void net_close(Socket &socket) {
    if (socket == kInvalidSocket) return;
#ifdef __amigaos__
    CloseSocket(socket);
#else
    close(socket);
#endif
    socket = kInvalidSocket;
}

bool net_local_ip(Socket socket, std::uint32_t &network_ip) {
    sockaddr_in address;
    socklen_t length = sizeof(address);
    std::memset(&address, 0, sizeof(address));
    if (getsockname(socket, reinterpret_cast<sockaddr *>(&address), &length) < 0) {
        return false;
    }
    network_ip = address.sin_addr.s_addr;
    return true;
}

bool net_peer_ip(Socket socket, std::uint32_t &network_ip) {
    sockaddr_in address;
    socklen_t length = sizeof(address);
    std::memset(&address, 0, sizeof(address));
    if (getpeername(socket, reinterpret_cast<sockaddr *>(&address), &length) < 0) {
        return false;
    }
    network_ip = address.sin_addr.s_addr;
    return true;
}

} // namespace ftp
