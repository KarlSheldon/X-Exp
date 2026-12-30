#ifndef AMITELNET_TELNET_H
#define AMITELNET_TELNET_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TN_IAC 255
#define TN_DONT 254
#define TN_DO 253
#define TN_WONT 252
#define TN_WILL 251
#define TN_SB 250
#define TN_SE 240
#define TN_TELOPT_ECHO 1
#define TN_TELOPT_SGA 3
#define TN_TELOPT_TTYPE 24
#define TN_TELOPT_NAWS 31

typedef int (*tn_sink)(const unsigned char *data, size_t length, void *context);

typedef struct {
    int state;
    int verb;
    int option;
    int sub_iac;
    unsigned char suboption;
    unsigned char subdata[64];
    size_t sublength;
    unsigned short width;
    unsigned short height;
    int remote_echo;
} tn_state;

void tn_init(tn_state *state, unsigned short width, unsigned short height);
int tn_receive(tn_state *state, const unsigned char *data, size_t length,
               tn_sink display, tn_sink reply, void *context);
size_t tn_encode_input(const unsigned char *data, size_t length,
                       unsigned char *output, size_t capacity);

#ifdef __cplusplus
}
#endif

#endif
