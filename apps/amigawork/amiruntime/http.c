#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ami_http.h"

static int valid_method(const char *method)
{
    return method && (!strcmp(method, "GET") || !strcmp(method, "HEAD") ||
                      !strcmp(method, "POST") || !strcmp(method, "PUT") ||
                      !strcmp(method, "PATCH") || !strcmp(method, "DELETE"));
}

int ah_is_redirect(unsigned status)
{
    return status == 301U || status == 302U || status == 303U ||
           status == 307U || status == 308U;
}

static void *ami_memdup(const void *src, size_t size)
{
    void *copy = malloc(size ? size : 1U);
    if (copy && size) memcpy(copy, src, size);
    return copy;
}

static int build_request(ah_operation *op)
{
    char host[AMI_HOST_MAX + 16];
    size_t capacity = strlen(op->url.path) + strlen(op->url.host) + 512U;
    int length;
    if ((op->url.tls && op->url.port == 443) || (!op->url.tls && op->url.port == 80)) {
        snprintf(host, sizeof(host), "%s", op->url.host);
    } else {
        snprintf(host, sizeof(host), "%s:%u", op->url.host, (unsigned)op->url.port);
    }
    op->request = (char *)malloc(capacity);
    if (!op->request) return 0;
    length = snprintf(op->request, capacity,
                      "%s %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: AmiRuntime/2.0\r\n"
                      "Connection: close\r\nContent-Length: %lu\r\n\r\n",
                      op->method, op->url.path, host, (unsigned long)op->body_size);
    if (length < 0 || (size_t)length >= capacity) return 0;
    op->request_size = (size_t)length;
    return 1;
}

static int request_common(ah_operation *op, const ami_transport *io, const char *url,
                          const char *method, const void *body, size_t body_size,
                          size_t stream_limit, ahp_write sink, void *sink_context)
{
    if (!op) return 0;
    memset(op, 0, sizeof(*op));
    if (!io || !io->context || !io->resolve_start || !io->connect_start ||
        !io->poll || !io->read || !io->write || !io->close ||
        !valid_method(method) || strlen(method) >= sizeof(op->method) ||
        body_size > AH_BODY_LIMIT || (!body && body_size)) return 0;
    op->io = io;
    if (!au_parse(url, &op->url) || (op->url.tls && !io->tls_start)) {
        op->io = NULL;
        return 0;
    }
    strcpy(op->method, method);
    if (body_size) {
        op->body = ami_memdup(body, body_size);
        if (!op->body) goto memory_error;
    }
    op->body_size = body_size;
    if (!build_request(op)) goto memory_error;
    if (sink) {
        if (!ahp_init_stream(&op->parser, AH_HEADER_LIMIT, stream_limit, sink, sink_context)) {
            goto memory_error;
        }
    } else if (!ahp_init(&op->parser, AH_HEADER_LIMIT, AH_BODY_LIMIT)) goto memory_error;
    op->parser.is_head = (strcmp(method, "HEAD") == 0);
    op->parser_ready = 1;
    op->state = AH_RESOLVE;
    return 1;

memory_error:
    ah_cancel(op);
    return 0;
}

int ah_request(ah_operation *op, const ami_transport *io, const char *url,
               const char *method, const void *body, size_t body_size)
{
    return request_common(op, io, url, method, body, body_size, 0, NULL, NULL);
}

int ah_request_stream(ah_operation *op, const ami_transport *io, const char *url,
                      const char *method, const void *body, size_t body_size,
                      size_t stream_limit, ahp_write sink, void *sink_context)
{
    if (!sink) return 0;
    return request_common(op, io, url, method, body, body_size,
                          stream_limit, sink, sink_context);
}

static int fail(ah_operation *op, ah_error error)
{
    op->error = error;
    op->state = AH_FAILED;
    return AMI_ERROR;
}

static int poll_wait(ah_operation *op, ah_state next)
{
    int status = op->io->poll(op->io->context);
    if (status == AMI_PENDING || status == AMI_WANT_READ || status == AMI_WANT_WRITE) {
        return AMI_PENDING;
    }
    if (status != AMI_READY) return fail(op, AH_ERROR_TRANSPORT);
    op->state = next;
    return AMI_PENDING;
}

static int write_part(ah_operation *op, const unsigned char *data, size_t size,
                      size_t *offset, ah_state next)
{
    int count;
    if (*offset == size) {
        op->state = next;
        return AMI_PENDING;
    }
    count = op->io->write(op->io->context, data + *offset, size - *offset);
    if (count == AMI_WANT_WRITE || count == AMI_WANT_READ) return AMI_PENDING;
    if (count <= 0 || (size_t)count > size - *offset) return fail(op, AH_ERROR_TRANSPORT);
    *offset += (size_t)count;
    if (*offset == size) op->state = next;
    return AMI_PENDING;
}

int ah_poll(ah_operation *op)
{
    if (!op || !op->io) return AMI_ERROR;
    for (;;) {
        int status;
        switch (op->state) {
        case AH_RESOLVE:
            if (!op->io->resolve_start(op->io->context, op->url.host, op->url.port)) {
                return fail(op, AH_ERROR_TRANSPORT);
            }
            op->state = AH_RESOLVE_WAIT;
            return AMI_PENDING;
        case AH_RESOLVE_WAIT:
            return poll_wait(op, AH_CONNECT);
        case AH_CONNECT:
            if (!op->io->connect_start(op->io->context)) return fail(op, AH_ERROR_TRANSPORT);
            op->state = AH_CONNECT_WAIT;
            return AMI_PENDING;
        case AH_CONNECT_WAIT:
            return poll_wait(op, op->url.tls ? AH_TLS : AH_WRITE_HEADERS);
        case AH_TLS:
            if (!op->io->tls_start(op->io->context, op->url.host)) {
                return fail(op, AH_ERROR_TRANSPORT);
            }
            op->state = AH_TLS_WAIT;
            return AMI_PENDING;
        case AH_TLS_WAIT:
            return poll_wait(op, AH_WRITE_HEADERS);
        case AH_WRITE_HEADERS:
            return write_part(op, (const unsigned char *)op->request, op->request_size,
                              &op->request_offset, op->body_size ? AH_WRITE_BODY : AH_READ);
        case AH_WRITE_BODY:
            return write_part(op, (const unsigned char *)op->body, op->body_size,
                              &op->body_offset, AH_READ);
        case AH_READ: {
            unsigned char buffer[16384];
            ahp_result parsed;
            status = op->io->read(op->io->context, buffer, sizeof(buffer));
            if (status == AMI_WANT_READ || status == AMI_WANT_WRITE || status == AMI_PENDING) {
                return AMI_PENDING;
            }
            if (status == AMI_EOF) {
                parsed = ahp_finish(&op->parser);
            } else if (status < 0) {
                return fail(op, AH_ERROR_TRANSPORT);
            } else if (status == 0) {
                return fail(op, AH_ERROR_TRANSPORT);
            } else {
                parsed = ahp_feed(&op->parser, buffer, (size_t)status);
            }
            if (parsed == AHP_ERROR) return fail(op, AH_ERROR_RESPONSE);
            if (parsed == AHP_MORE) return AMI_PENDING;
            op->status = op->parser.status;
            op->state = AH_DONE;
            return AMI_READY;
        }
        case AH_DONE:
            return AMI_READY;
        case AH_FAILED:
        case AH_IDLE:
        default:
            return AMI_ERROR;
        }
    }
}

void ah_cancel(ah_operation *op)
{
    if (!op) return;
    if (op->io && !op->closed) {
        op->io->close(op->io->context);
        op->closed = 1;
    }
    if (op->parser_ready) ahp_free(&op->parser);
    free(op->request);
    free(op->body);
    memset(op, 0, sizeof(*op));
}
