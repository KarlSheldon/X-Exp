#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "ami_http.h"

static ahp_result fail(ahp *parser)
{
    parser->state = AHP_STATE_ERROR;
    return AHP_ERROR;
}

static int name_equal(const char *name, size_t size, const char *expected)
{
    size_t i;
    if (strlen(expected) != size) return 0;
    for (i = 0; i < size; ++i) {
        if (tolower((unsigned char)name[i]) != tolower((unsigned char)expected[i])) return 0;
    }
    return 1;
}

static int value_equal(const char *value, size_t size, const char *expected)
{
    return name_equal(value, size, expected);
}

static int token_char(unsigned char c)
{
    if (isalnum(c)) return 1;
    return c == '!' || c == '#' || c == '$' || c == '%' || c == '&' ||
           c == '\'' || c == '*' || c == '+' || c == '-' || c == '.' ||
           c == '^' || c == '_' || c == '`' || c == '|' || c == '~';
}

static int parse_content_length(ahp *parser, const char *value, size_t size)
{
    size_t number = 0;
    size_t i;
    if (!size) return 0;
    for (i = 0; i < size; ++i) {
        unsigned digit;
        if (!isdigit((unsigned char)value[i])) return 0;
        digit = (unsigned)(value[i] - '0');
        if (number > (((size_t)-1) - digit) / 10U) return 0;
        number = number * 10U + digit;
    }
    if (number > parser->body_limit) return 0;
    parser->content_length = number;
    return 1;
}

static int parse_headers(ahp *parser)
{
    size_t line_end;
    size_t pos;
    int have_length = 0;
    int have_transfer = 0;
    int no_body;
    if (parser->head_size < 12U || memcmp(parser->head, "HTTP/1.", 7) != 0 ||
        (parser->head[7] != '0' && parser->head[7] != '1') || parser->head[8] != ' ' ||
        !isdigit((unsigned char)parser->head[9]) ||
        !isdigit((unsigned char)parser->head[10]) ||
        !isdigit((unsigned char)parser->head[11])) return 0;
    parser->status = (unsigned)(parser->head[9] - '0') * 100U +
                     (unsigned)(parser->head[10] - '0') * 10U +
                     (unsigned)(parser->head[11] - '0');
    if (parser->status < 100U) return 0;
    for (line_end = 12; line_end + 1U < parser->head_size; ++line_end) {
        if (parser->head[line_end] == '\r' && parser->head[line_end + 1U] == '\n') break;
    }
    if (line_end + 1U >= parser->head_size) return 0;
    pos = line_end + 2U;
    while (pos + 1U < parser->head_size) {
        size_t raw_end = pos;
        size_t value_end;
        size_t colon;
        size_t start;
        if (parser->head[pos] == '\r' && parser->head[pos + 1U] == '\n') break;
        while (raw_end + 1U < parser->head_size &&
               !(parser->head[raw_end] == '\r' && parser->head[raw_end + 1U] == '\n')) ++raw_end;
        if (raw_end + 1U >= parser->head_size) return 0;
        colon = pos;
        while (colon < raw_end && parser->head[colon] != ':') ++colon;
        if (colon == pos || colon == raw_end) return 0;
        {
            size_t i;
            for (i = pos; i < colon; ++i) {
                if (!token_char((unsigned char)parser->head[i])) return 0;
            }
        }
        start = colon + 1U;
        while (start < raw_end && (parser->head[start] == ' ' || parser->head[start] == '\t')) ++start;
        value_end = raw_end;
        while (value_end > start &&
               (parser->head[value_end - 1U] == ' ' || parser->head[value_end - 1U] == '\t')) --value_end;
        if (name_equal(parser->head + pos, colon - pos, "content-length")) {
            if (have_length++ || !parse_content_length(parser, parser->head + start, value_end - start)) return 0;
        } else if (name_equal(parser->head + pos, colon - pos, "transfer-encoding")) {
            if (have_transfer++ || !value_equal(parser->head + start, value_end - start, "chunked")) return 0;
            parser->chunked = 1;
        } else if (name_equal(parser->head + pos, colon - pos, "content-type")) {
            size_t ct_size = value_end - start;
            if (ct_size >= sizeof(parser->content_type)) ct_size = sizeof(parser->content_type) - 1U;
            memcpy(parser->content_type, parser->head + start, ct_size);
            parser->content_type[ct_size] = 0;
        } else if (name_equal(parser->head + pos, colon - pos, "connection")) {
            if (value_equal(parser->head + start, value_end - start, "keep-alive")) parser->keep_alive = 1;
            else if (value_equal(parser->head + start, value_end - start, "close")) parser->keep_alive = 0;
        } else if (name_equal(parser->head + pos, colon - pos, "location")) {
            size_t location_size = value_end - start;
            if (location_size >= sizeof(parser->location)) return 0;
            memcpy(parser->location, parser->head + start, location_size);
            parser->location[location_size] = 0;
        }
        pos = raw_end + 2U;
    }
    no_body = parser->is_head ||
              (parser->status >= 100U && parser->status < 200U) ||
              parser->status == 204U || parser->status == 304U;
    if (parser->chunked && have_length) return 0;
    if (no_body || (have_length && parser->content_length == 0)) {
        parser->state = AHP_STATE_DONE;
    } else if (parser->chunked) {
        parser->state = AHP_STATE_CHUNK_SIZE;
    } else if (have_length) {
        parser->state = AHP_STATE_LENGTH;
    } else {
        parser->eof_body = 1;
        parser->state = AHP_STATE_EOF;
    }
    return 1;
}

static int append_body(ahp *parser, const unsigned char *data, size_t size)
{
    size_t required;
    if (size > parser->body_limit - parser->body_size) return 0;
    if (parser->sink) {
        if (!parser->sink(parser->sink_context, data, size)) return 0;
        parser->body_size += size;
        return 1;
    }
    required = parser->body_size + size;
    if (required > parser->body_capacity) {
        size_t capacity = parser->body_capacity ? parser->body_capacity : 256U;
        unsigned char *resized;
        while (capacity < required) {
            if (capacity >= parser->body_limit) {
                capacity = parser->body_limit;
                break;
            }
            if (capacity > parser->body_limit / 2U) capacity = parser->body_limit;
            else capacity *= 2U;
        }
        if (capacity < required) return 0;
        resized = (unsigned char *)realloc(parser->body, capacity ? capacity : 1U);
        if (!resized) return 0;
        parser->body = resized;
        parser->body_capacity = capacity;
    }
    if (size) memcpy(parser->body + parser->body_size, data, size);
    parser->body_size = required;
    return 1;
}

/* Returns one for a complete line, zero for more input, and minus one for error. */
static int append_line(ahp *parser, unsigned char c)
{
    if (parser->line_size == 0 && c == '\n') return -1;
    if (c == '\n') {
        if (!parser->line_size || parser->line[parser->line_size - 1U] != '\r') return -1;
        parser->line[--parser->line_size] = 0;
        return 1;
    }
    if (parser->line_size + 1U >= sizeof(parser->line)) return -1;
    parser->line[parser->line_size++] = (char)c;
    return 0;
}

static int parse_chunk_size(ahp *parser)
{
    size_t i = 0;
    size_t number = 0;
    if (!parser->line_size) return 0;
    while (i < parser->line_size && parser->line[i] != ';') {
        unsigned digit;
        unsigned char c = (unsigned char)parser->line[i];
        if (c >= '0' && c <= '9') digit = (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') digit = (unsigned)(c - 'a') + 10U;
        else if (c >= 'A' && c <= 'F') digit = (unsigned)(c - 'A') + 10U;
        else return 0;
        if (number > (((size_t)-1) - digit) / 16U) return 0;
        number = number * 16U + digit;
        ++i;
    }
    if (number > parser->body_limit - parser->body_size) return 0;
    parser->chunk_remaining = number;
    parser->state = number ? AHP_STATE_CHUNK_DATA : AHP_STATE_TRAILERS;
    parser->line_size = 0;
    return 1;
}

static int parser_init(ahp *parser, size_t header_limit, size_t body_limit)
{
    if (!parser || !header_limit || header_limit > AH_HEADER_LIMIT || body_limit > AH_STREAM_LIMIT) return 0;
    memset(parser, 0, sizeof(*parser));
    parser->head = (char *)malloc(header_limit + 1U);
    if (!parser->head) return 0;
    parser->head_limit = header_limit;
    parser->body_limit = body_limit;
    parser->state = AHP_STATE_HEADERS;
    return 1;
}

int ahp_init(ahp *parser, size_t header_limit, size_t body_limit)
{
    if (body_limit > AH_BODY_LIMIT) return 0;
    return parser_init(parser, header_limit, body_limit);
}

int ahp_init_stream(ahp *parser, size_t header_limit, size_t byte_limit,
                    ahp_write sink, void *sink_context)
{
    if (!sink || !parser_init(parser, header_limit, byte_limit)) return 0;
    parser->sink = sink;
    parser->sink_context = sink_context;
    return 1;
}

ahp_result ahp_feed(ahp *parser, const void *data, size_t size)
{
    const unsigned char *bytes = (const unsigned char *)data;
    if (!parser || (!data && size) || parser->state == AHP_STATE_ERROR) return AHP_ERROR;
    while (size) {
        unsigned char c = *bytes++;
        --size;
        switch (parser->state) {
        case AHP_STATE_HEADERS:
            if (parser->head_size >= parser->head_limit) return fail(parser);
            parser->head[parser->head_size++] = (char)c;
            if (parser->head_size >= 4U &&
                memcmp(parser->head + parser->head_size - 4U, "\r\n\r\n", 4) == 0) {
                parser->head[parser->head_size] = 0;
                if (!parse_headers(parser)) return fail(parser);
            }
            break;
        case AHP_STATE_LENGTH: {
            size_t remaining = parser->content_length - parser->body_size;
            size_t take = size + 1U;
            --bytes;
            if (take > remaining) take = remaining;
            if (!append_body(parser, bytes, take)) return fail(parser);
            bytes += take;
            size -= take - 1U;
            if (parser->body_size == parser->content_length) parser->state = AHP_STATE_DONE;
            break;
        }
        case AHP_STATE_EOF:
            --bytes;
            if (!append_body(parser, bytes, size + 1U)) return fail(parser);
            size = 0;
            ++bytes;
            break;
        case AHP_STATE_CHUNK_SIZE:
            {
                int line = append_line(parser, c);
                if (line < 0 || (line > 0 && !parse_chunk_size(parser))) return fail(parser);
            }
            break;
        case AHP_STATE_CHUNK_DATA: {
            size_t take = size + 1U;
            --bytes;
            if (take > parser->chunk_remaining) take = parser->chunk_remaining;
            if (!append_body(parser, bytes, take)) return fail(parser);
            parser->chunk_remaining -= take;
            bytes += take;
            size -= take - 1U;
            if (!parser->chunk_remaining) parser->state = AHP_STATE_CHUNK_CR;
            break;
        }
        case AHP_STATE_CHUNK_CR:
            if (c != '\r') return fail(parser);
            parser->state = AHP_STATE_CHUNK_LF;
            break;
        case AHP_STATE_CHUNK_LF:
            if (c != '\n') return fail(parser);
            parser->state = AHP_STATE_CHUNK_SIZE;
            parser->line_size = 0;
            break;
        case AHP_STATE_TRAILERS:
            {
                int line = append_line(parser, c);
                if (line < 0) return fail(parser);
                if (line > 0) {
                    if (!parser->line_size) parser->state = AHP_STATE_DONE;
                    else if (!strchr(parser->line, ':')) return fail(parser);
                    parser->line_size = 0;
                }
            }
            break;
        case AHP_STATE_DONE:
        case AHP_STATE_ERROR:
            return fail(parser);
        default:
            return fail(parser);
        }
    }
    if (parser->state == AHP_STATE_ERROR) return AHP_ERROR;
    return parser->state == AHP_STATE_DONE ? AHP_DONE : AHP_MORE;
}

ahp_result ahp_finish(ahp *parser)
{
    if (!parser || parser->state == AHP_STATE_ERROR) return AHP_ERROR;
    if (parser->state == AHP_STATE_DONE) return AHP_DONE;
    if (parser->state == AHP_STATE_EOF) {
        parser->state = AHP_STATE_DONE;
        return AHP_DONE;
    }
    return fail(parser);
}

void ahp_free(ahp *parser)
{
    if (!parser) return;
    free(parser->head);
    free(parser->body);
    memset(parser, 0, sizeof(*parser));
}
