#ifndef AMI_HTTP_H
#define AMI_HTTP_H

#include <stddef.h>
#include "ami_net.h"
#include "ami_url.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AH_HEADER_LIMIT 32768U
#define AH_BODY_LIMIT (16U * 1024U * 1024U)
#define AH_STREAM_LIMIT (512UL * 1024UL * 1024UL)

typedef int (*ahp_write)(void *context, const void *data, size_t size);

typedef enum ahp_result {
    AHP_ERROR = -1,
    AHP_MORE = 0,
    AHP_DONE = 1
} ahp_result;

typedef enum ahp_state {
    AHP_STATE_HEADERS,
    AHP_STATE_LENGTH,
    AHP_STATE_EOF,
    AHP_STATE_CHUNK_SIZE,
    AHP_STATE_CHUNK_DATA,
    AHP_STATE_CHUNK_CR,
    AHP_STATE_CHUNK_LF,
    AHP_STATE_TRAILERS,
    AHP_STATE_DONE,
    AHP_STATE_ERROR
} ahp_state;

typedef struct ahp {
    unsigned status;
    unsigned char *body;
    size_t body_size;
    size_t body_capacity;
    size_t body_limit;
    char *head;
    size_t head_size;
    size_t head_limit;
    size_t content_length;
    char location[AMI_URL_MAX];
    char content_type[128];
    int chunked;
    int eof_body;
    int keep_alive;
    int is_head;
    ahp_state state;
    size_t chunk_remaining;
    char line[1024];
    size_t line_size;
    ahp_write sink;
    void *sink_context;
} ahp;

int ahp_init(ahp *parser, size_t header_limit, size_t body_limit);
int ahp_init_stream(ahp *parser, size_t header_limit, size_t byte_limit,
                    ahp_write sink, void *sink_context);
ahp_result ahp_feed(ahp *parser, const void *data, size_t size);
ahp_result ahp_finish(ahp *parser);
void ahp_free(ahp *parser);
int ah_is_redirect(unsigned status);

typedef enum ah_state {
    AH_IDLE,
    AH_RESOLVE,
    AH_RESOLVE_WAIT,
    AH_CONNECT,
    AH_CONNECT_WAIT,
    AH_TLS,
    AH_TLS_WAIT,
    AH_WRITE_HEADERS,
    AH_WRITE_BODY,
    AH_READ,
    AH_DONE,
    AH_FAILED
} ah_state;

typedef enum ah_error {
    AH_ERROR_NONE,
    AH_ERROR_MEMORY,
    AH_ERROR_TRANSPORT,
    AH_ERROR_RESPONSE
} ah_error;

typedef struct ah_operation {
    const ami_transport *io;
    ami_url url;
    char method[8];
    void *body;
    size_t body_size;
    size_t body_offset;
    char *request;
    size_t request_size;
    size_t request_offset;
    ahp parser;
    int parser_ready;
    unsigned status;
    ah_error error;
    ah_state state;
    int closed;
} ah_operation;

int ah_request(ah_operation *op, const ami_transport *io, const char *url,
               const char *method, const void *body, size_t body_size);
int ah_request_stream(ah_operation *op, const ami_transport *io, const char *url,
                      const char *method, const void *body, size_t body_size,
                      size_t stream_limit, ahp_write sink, void *sink_context);
int ah_poll(ah_operation *op);
void ah_cancel(ah_operation *op);

#ifdef __cplusplus
}
#endif
#endif
