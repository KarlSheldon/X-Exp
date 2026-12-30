#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include "wayland-client.h"

int _aix_wl_send_msg(int fd, uint32_t obj_id, uint16_t opcode, const uint8_t *payload, uint16_t plen, int pass_fd) {
    uint16_t total = (uint16_t)(8U + plen);
    uint8_t buf[2048];
    if (total > sizeof(buf)) return -1;
    buf[0] = (uint8_t)(obj_id >> 24); buf[1] = (uint8_t)(obj_id >> 16);
    buf[2] = (uint8_t)(obj_id >> 8);  buf[3] = (uint8_t)obj_id;
    uint32_t sz_op = ((uint32_t)total << 16) | (uint32_t)opcode;
    buf[4] = (uint8_t)(sz_op >> 24); buf[5] = (uint8_t)(sz_op >> 16);
    buf[6] = (uint8_t)(sz_op >> 8);  buf[7] = (uint8_t)sz_op;
    if (plen && payload) memcpy(buf + 8, payload, plen);

    struct iovec iov = { buf, total };
    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;

    union {
        char buf[CMSG_SPACE(sizeof(int))];
        struct cmsghdr align;
    } ctrl;
    if (pass_fd >= 0) {
        memset(&ctrl, 0, sizeof(ctrl));
        msg.msg_control = ctrl.buf;
        msg.msg_controllen = sizeof(ctrl.buf);
        struct cmsghdr *cm = CMSG_FIRSTHDR(&msg);
        cm->cmsg_level = SOL_SOCKET;
        cm->cmsg_type  = SCM_RIGHTS;
        cm->cmsg_len   = CMSG_LEN(sizeof(int));
        memcpy(CMSG_DATA(cm), &pass_fd, sizeof(int));
    }

    size_t sent = 0;
    while (sent < total) {
        if (sent > 0) {
            ssize_t n = send(fd, buf + sent, total - sent, MSG_NOSIGNAL);
            if (n > 0) { sent += (size_t)n; continue; }
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
                struct pollfd pfd = { fd, POLLOUT, 0 };
                poll(&pfd, 1, 50);
                continue;
            }
            return -1;
        }
        ssize_t n = sendmsg(fd, &msg, MSG_NOSIGNAL);
        if (n > 0) { sent += (size_t)n; continue; }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            struct pollfd pfd = { fd, POLLOUT, 0 };
            poll(&pfd, 1, 50);
            continue;
        }
        return -1;
    }
    return 0;
}

static ssize_t recv_exact_fd(int fd, uint8_t *dst, size_t nbytes, int *got_fd, int nonblock_first) {
    size_t got = 0;
    int first_fd = -1;
    while (got < nbytes) {
        struct iovec iov = { dst + got, nbytes - got };
        struct msghdr msg;
        memset(&msg, 0, sizeof(msg));
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        union {
            char buf[CMSG_SPACE(sizeof(int))];
            struct cmsghdr align;
        } ctrl;
        if (got == 0) {
            memset(&ctrl, 0, sizeof(ctrl));
            msg.msg_control = ctrl.buf;
            msg.msg_controllen = sizeof(ctrl.buf);
        }
        ssize_t r = recvmsg(fd, &msg, 0);
        if (r == 0) return got ? (ssize_t)got : 0;
        if (r < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                if (got == 0 && nonblock_first) return -EAGAIN;
                struct pollfd pfd = { fd, POLLIN, 0 };
                if (poll(&pfd, 1, 100) <= 0) return got ? (ssize_t)got : -EAGAIN;
                continue;
            }
            return -1;
        }
        if (got == 0) {
            for (struct cmsghdr *cm = CMSG_FIRSTHDR(&msg); cm; cm = CMSG_NXTHDR(&msg, cm)) {
                if (cm->cmsg_level == SOL_SOCKET && cm->cmsg_type == SCM_RIGHTS &&
                    cm->cmsg_len >= CMSG_LEN(sizeof(int))) {
                    memcpy(&first_fd, CMSG_DATA(cm), sizeof(int));
                }
            }
        }
        got += (size_t)r;
    }
    if (got_fd) *got_fd = first_fd;
    else if (first_fd >= 0) close(first_fd);
    return (ssize_t)got;
}

int _aix_wl_recv_msg(int fd, uint32_t *obj_id, uint16_t *opcode, uint8_t *payload, uint16_t cap, uint16_t *plen, int *got_fd) {
    if (got_fd) *got_fd = -1;
    uint8_t hdr[8];
    int rfd = -1;
    ssize_t r = recv_exact_fd(fd, hdr, 8, &rfd, 1);
    if (r == -EAGAIN) return 0; /* no message ready */
    if (r <= 0) return -1;      /* EOF or error */
    uint32_t oid = ((uint32_t)hdr[0] << 24) | ((uint32_t)hdr[1] << 16) | ((uint32_t)hdr[2] << 8) | hdr[3];
    uint32_t so  = ((uint32_t)hdr[4] << 24) | ((uint32_t)hdr[5] << 16) | ((uint32_t)hdr[6] << 8) | hdr[7];
    uint16_t total = (uint16_t)(so >> 16);
    uint16_t op    = (uint16_t)(so & 0xFFFFU);
    if (total < 8U) { if (rfd >= 0) close(rfd); return -1; }
    uint16_t pl = (uint16_t)(total - 8U);
    if (pl > cap) {
        uint8_t discard[256];
        uint16_t rem = pl;
        while (rem) {
            uint16_t ch = rem > sizeof(discard) ? sizeof(discard) : rem;
            if (recv_exact_fd(fd, discard, ch, NULL, 0) <= 0) { if (rfd >= 0) close(rfd); return -1; }
            rem -= ch;
        }
        pl = 0;
    } else if (pl > 0) {
        if (recv_exact_fd(fd, payload, pl, NULL, 0) <= 0) { if (rfd >= 0) close(rfd); return -1; }
    }
    *obj_id = oid;
    *opcode = op;
    *plen   = pl;
    if (got_fd) *got_fd = rfd;
    else if (rfd >= 0) close(rfd);
    return 1;
}
