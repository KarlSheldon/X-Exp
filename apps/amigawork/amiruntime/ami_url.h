#ifndef AMI_URL_H
#define AMI_URL_H

#ifdef __cplusplus
extern "C" {
#endif

#define AMI_URL_MAX 4096U
#define AMI_HOST_MAX 256U

typedef struct ami_url {
    char host[AMI_HOST_MAX];
    char path[AMI_URL_MAX];
    unsigned short port;
    int tls;
} ami_url;

int au_parse(const char *text, ami_url *out);
int au_redirect(const ami_url *base, const char *location, ami_url *out);

#ifdef __cplusplus
}
#endif
#endif
