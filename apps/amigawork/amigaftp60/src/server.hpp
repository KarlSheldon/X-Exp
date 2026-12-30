#ifndef AMIGAFTP60_SERVER_HPP
#define AMIGAFTP60_SERVER_HPP

#include "common.hpp"
#include "net.hpp"

#include <cstdint>
#include <string>

namespace ftp {

struct ServerConfig {
    std::string root;
    std::string user;
    std::string password;
    std::string bind_ip = "0.0.0.0";
    std::string advertise_ip;
    std::uint16_t port = 2121;
    std::uint16_t pasv_min = 50000;
    std::uint16_t pasv_max = 50100;
    bool anonymous = false;
    int control_timeout = 300;
};

class Server {
public:
    explicit Server(const ServerConfig &config);
    bool run(std::string &error);

private:
    struct Session {
        explicit Session(Socket socket);
        ~Session();
        Socket control;
        Socket passive_listener;
        std::uint32_t peer_ip;
        std::string input;
        std::string cwd;
        std::string rename_from;
        bool authenticated;
        bool pending_user_valid;
        bool pending_anonymous;
        bool binary;
        bool data_passive;
        std::uint32_t active_ip;
        std::uint16_t active_port;
    };

    bool serve_session(Session &session);
    bool read_line(Session &session, std::string &line, std::string &error);
    bool send_raw(Session &session, const std::string &text);
    bool reply(Session &session, int code, const std::string &text);
    bool resolve_path(Session &session, const std::string &input,
                      std::string &virtual_path, std::string &local_path);
    bool require_auth(Session &session);
    void reset_data(Session &session);
    bool setup_pasv(Session &session);
    bool setup_port(Session &session, const std::string &argument);
    Socket open_data(Session &session);
    bool list_files(Session &session, const std::string &argument, bool names_only);
    bool receive_file(Session &session, const std::string &argument, bool append);
    bool send_file(Session &session, const std::string &argument);

    ServerConfig config_;
    std::uint16_t next_pasv_;
};

void server_signal_handler(int signal_number);

} // namespace ftp

#endif
