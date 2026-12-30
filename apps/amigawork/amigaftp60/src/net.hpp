#ifndef AMIGAFTP60_NET_HPP
#define AMIGAFTP60_NET_HPP

#include <cstddef>
#include <cstdint>
#include <string>

namespace ftp {

typedef int Socket;
const Socket kInvalidSocket = -1;

bool net_startup(std::string &error);
void net_cleanup();
int net_last_error();
std::string net_error_text(int error);

bool net_resolve(const std::string &host, std::uint32_t &network_ip,
                 std::string &error);
Socket net_connect_ip(std::uint32_t network_ip, std::uint16_t port,
                      int timeout_seconds, std::string &error);
Socket net_connect_host(const std::string &host, std::uint16_t port,
                        int timeout_seconds, std::string &error);
Socket net_listen(const std::string &bind_ip, std::uint16_t port, int backlog,
                  std::uint16_t &actual_port, std::string &error);
Socket net_accept(Socket listener, int timeout_seconds,
                  std::uint32_t *peer_ip, std::string &error);

// Returns 1 when ready, 0 on timeout, and -1 on error.
int net_wait(Socket socket, bool for_read, int timeout_seconds);
bool net_set_blocking(Socket socket, bool blocking, std::string &error);
bool net_send_all(Socket socket, const void *data, std::size_t size,
                  std::string &error);
int net_receive(Socket socket, void *data, std::size_t size);
void net_shutdown_write(Socket socket);
void net_close(Socket &socket);

bool net_local_ip(Socket socket, std::uint32_t &network_ip);
bool net_peer_ip(Socket socket, std::uint32_t &network_ip);

} // namespace ftp

#endif
