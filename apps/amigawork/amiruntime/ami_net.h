#ifndef AMI_NET_H
#define AMI_NET_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum ami_io_status {
    AMI_EOF = -4,
    AMI_WANT_WRITE = -3,
    AMI_WANT_READ = -2,
    AMI_ERROR = -1,
    AMI_PENDING = 0,
    AMI_READY = 1
};

typedef struct ami_transport {
    void *context;
    int (*resolve_start)(void *context, const char *host, unsigned short port);
    int (*connect_start)(void *context);
    int (*tls_start)(void *context, const char *host);
    int (*poll)(void *context);
    int (*read)(void *context, void *data, size_t capacity);
    int (*write)(void *context, const void *data, size_t size);
    void (*close)(void *context);
} ami_transport;

typedef enum an_state {
    AN_IDLE,
    AN_RESOLVING,
    AN_CONNECT_READY,
    AN_CONNECTING,
    AN_TLS,
    AN_READY,
    AN_FAILED
} an_state;

typedef struct an_net {
    ami_transport io;
    char host[256];
    unsigned short port;
    unsigned char address[4];
    int socket_fd;
    an_state state;
    int opened;
    int resolved;
    int auto_connect;
    int tls_active;
    int tls_initialized;
    void *ssl_context;
    void *ssl;
    void *dns_port;
    void *dns_job;
    long error;
} an_net;

int an_open(an_net *net);
void an_close(an_net *net);
int an_resolve_start(an_net *net, const char *host, unsigned short port);
int an_connect_start(an_net *net, const char *host, unsigned short port);
int an_poll(an_net *net);
int an_read(an_net *net, void *data, size_t capacity);
int an_write(an_net *net, const void *data, size_t size);
ami_transport *an_transport(an_net *net);

int an_tls_start(an_net *net, const char *host);
int an_tls_poll(an_net *net);
int an_tls_read(an_net *net, void *data, size_t capacity);
int an_tls_write(an_net *net, const void *data, size_t size);
void an_tls_close(an_net *net);

#ifdef __cplusplus
}
#endif
#endif
