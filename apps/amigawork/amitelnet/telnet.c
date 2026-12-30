#include <string.h>
#include "telnet.h"

enum {
    ST_DATA = 0,
    ST_IAC,
    ST_NEGOTIATION,
    ST_SUBNEGOTIATION,
    ST_SUBNEGOTIATION_IAC
};

static int emit(tn_sink sink, const unsigned char *data, size_t length, void *context)
{
    if (!sink || length == 0) return 0;
    return sink(data, length, context);
}

static int emit_negotiation(tn_sink reply, unsigned char verb,
                            unsigned char option, void *context)
{
    unsigned char message[3];
    message[0] = TN_IAC;
    message[1] = verb;
    message[2] = option;
    return emit(reply, message, sizeof(message), context);
}

static int emit_naws(const tn_state *state, tn_sink reply, void *context)
{
    unsigned char message[9];
    message[0] = TN_IAC;
    message[1] = TN_SB;
    message[2] = TN_TELOPT_NAWS;
    message[3] = (unsigned char)(state->width >> 8);
    message[4] = (unsigned char)(state->width & 0xff);
    message[5] = (unsigned char)(state->height >> 8);
    message[6] = (unsigned char)(state->height & 0xff);
    message[7] = TN_IAC;
    message[8] = TN_SE;
    return emit(reply, message, sizeof(message), context);
}

static int process_negotiation(tn_state *state, tn_sink reply, void *context)
{
    unsigned char verb = (unsigned char)state->verb;
    unsigned char option = (unsigned char)state->option;

    switch (verb) {
    case TN_DO:
        if (option == TN_TELOPT_NAWS) {
            if (emit_negotiation(reply, TN_WILL, option, context) != 0) return -1;
            return emit_naws(state, reply, context);
        }
        if (option == TN_TELOPT_TTYPE)
            return emit_negotiation(reply, TN_WILL, option, context);
        return emit_negotiation(reply, TN_WONT, option, context);
    case TN_DONT:
        return emit_negotiation(reply, TN_WONT, option, context);
    case TN_WILL:
        if (option == TN_TELOPT_ECHO) {
            state->remote_echo = 1;
            return emit_negotiation(reply, TN_DO, option, context);
        }
        if (option == TN_TELOPT_SGA)
            return emit_negotiation(reply, TN_DO, option, context);
        return emit_negotiation(reply, TN_DONT, option, context);
    case TN_WONT:
        if (option == TN_TELOPT_ECHO) state->remote_echo = 0;
        return emit_negotiation(reply, TN_DONT, option, context);
    default:
        return 0;
    }
}

static int process_subnegotiation(tn_state *state, tn_sink reply, void *context)
{
    static const unsigned char terminal_name[] = { 'A', 'N', 'S', 'I' };
    unsigned char response[10];

    if (state->suboption != TN_TELOPT_TTYPE || state->sublength == 0 ||
        state->subdata[0] != 1)
        return 0;

    response[0] = TN_IAC;
    response[1] = TN_SB;
    response[2] = TN_TELOPT_TTYPE;
    response[3] = 0;
    memcpy(response + 4, terminal_name, sizeof(terminal_name));
    response[8] = TN_IAC;
    response[9] = TN_SE;
    return emit(reply, response, sizeof(response), context);
}

void tn_init(tn_state *state, unsigned short width, unsigned short height)
{
    memset(state, 0, sizeof(*state));
    state->width = width;
    state->height = height;
}

int tn_receive(tn_state *state, const unsigned char *data, size_t length,
               tn_sink display, tn_sink reply, void *context)
{
    size_t i;

    if (!state || (!data && length != 0)) return -1;

    for (i = 0; i < length; ++i) {
        unsigned char byte = data[i];

        switch (state->state) {
        case ST_DATA:
            if (byte == TN_IAC) {
                state->state = ST_IAC;
            } else if (emit(display, &byte, 1, context) != 0) {
                return -1;
            }
            break;

        case ST_IAC:
            if (byte == TN_IAC) {
                state->state = ST_DATA;
                if (emit(display, &byte, 1, context) != 0) return -1;
            } else if (byte == TN_SB) {
                state->sublength = 0;
                state->suboption = 0;
                state->sub_iac = 0;
                state->state = ST_SUBNEGOTIATION;
            } else if (byte == TN_DO || byte == TN_DONT ||
                       byte == TN_WILL || byte == TN_WONT) {
                state->verb = byte;
                state->state = ST_NEGOTIATION;
            } else {
                state->state = ST_DATA;
            }
            break;

        case ST_NEGOTIATION:
            state->option = byte;
            state->state = ST_DATA;
            if (process_negotiation(state, reply, context) != 0) return -1;
            break;

        case ST_SUBNEGOTIATION:
            if (byte == TN_IAC) {
                state->state = ST_SUBNEGOTIATION_IAC;
            } else if (state->sublength == 0) {
                state->suboption = byte;
                state->sublength = 1;
            } else if (state->sublength <= sizeof(state->subdata)) {
                state->subdata[state->sublength - 1] = byte;
                ++state->sublength;
            }
            break;

        case ST_SUBNEGOTIATION_IAC:
            if (byte == TN_SE) {
                state->state = ST_DATA;
                if (process_subnegotiation(state, reply, context) != 0) return -1;
            } else {
                if (state->sublength <= sizeof(state->subdata)) {
                    state->subdata[state->sublength - 1] = byte;
                    ++state->sublength;
                }
                state->state = ST_SUBNEGOTIATION;
            }
            break;

        default:
            state->state = ST_DATA;
            break;
        }
    }
    return 0;
}

size_t tn_encode_input(const unsigned char *data, size_t length,
                       unsigned char *output, size_t capacity)
{
    size_t i;
    size_t needed = 0;

    if (!data && length != 0) return 0;
    for (i = 0; i < length; ++i)
        needed += (data[i] == TN_IAC || data[i] == '\r' || data[i] == '\n') ? 2 : 1;
    if (needed > capacity || (!output && needed != 0)) return 0;

    needed = 0;
    for (i = 0; i < length; ++i) {
        unsigned char byte = data[i];
        output[needed++] = byte;
        if (byte == TN_IAC)
            output[needed++] = TN_IAC;
        else if (byte == '\r' || byte == '\n') {
            output[needed - 1] = '\r';
            output[needed++] = '\n';
        }
    }
    return needed;
}
