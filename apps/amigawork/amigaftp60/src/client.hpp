#ifndef AMIGAFTP60_CLIENT_HPP
#define AMIGAFTP60_CLIENT_HPP

#include "common.hpp"
#include "net.hpp"

#include <string>

namespace ftp {

class Client {
public:
    Client();
    ~Client();

    bool is_open() const { return control_ != kInvalidSocket; }
    bool passive() const { return passive_; }
    bool binary() const { return binary_; }
    void set_passive(bool value) { passive_ = value; }
    void set_binary(bool value) { binary_ = value; }

    bool open(const std::string &host, std::uint16_t port, std::string &error);
    bool login(const std::string &user, const std::string &password,
               std::string &error);
    void close();
    bool quit();

    bool list(const std::string &path, bool names_only, std::string &error);
    bool retrieve(const std::string &remote, const std::string &local,
                  std::string &error);
    bool store(const std::string &local, const std::string &remote, bool append,
               std::string &error);
    bool simple(const std::string &command, std::string &error);
    bool size(const std::string &remote, unsigned long long &bytes,
              std::string &error);
    Reply quote(const std::string &command, std::string &error);

private:
    struct DataSession {
        Socket listener = kInvalidSocket;
        Socket data = kInvalidSocket;
        bool active = false;
    };

    bool read_line(std::string &line, std::string &error);
    Reply read_reply(std::string &error);
    Reply request(const std::string &command, std::string &error);
    bool set_transfer_type(std::string &error);
    bool prepare_data(DataSession &session, std::string &error);
    bool begin_data(DataSession &session, const std::string &command,
                    std::string &error);
    bool finish_data(DataSession &session, std::string &error);
    void abort_data(DataSession &session);

    Socket control_;
    std::string input_;
    std::string host_;
    std::uint16_t port_;
    bool passive_;
    bool binary_;
};

void print_client_help();

} // namespace ftp

#endif
