#ifndef _S2_SYS_SOCKET_H
#define _S2_SYS_SOCKET_H
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/uio.h>
typedef uint32_t socklen_t;
#define AF_UNSPEC 0
#define AF_UNIX 1
#define AF_LOCAL 1
#define AF_INET 2
#define PF_UNSPEC AF_UNSPEC
#define PF_UNIX AF_UNIX
#define PF_INET AF_INET
#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define SOCK_RAW 3
#define SHUT_RD 0
#define SHUT_WR 1
#define SHUT_RDWR 2
#define SCM_RIGHTS 1
#define MSG_PEEK 0x02
#if defined(__APPLE__)
typedef uint8_t sa_family_t;
#define AF_INET6 30
#define PF_INET6 30
#define SOL_SOCKET 0xffff
#define SO_REUSEADDR 0x0004
#define SO_KEEPALIVE 0x0008
#define SO_REUSEPORT 0x0200
#define SO_SNDTIMEO 0x1005
#define SO_RCVTIMEO 0x1006
#define SO_ERROR 0x1007
#define SO_TYPE 0x1008
#define MSG_DONTWAIT 0x0080
struct sockaddr { uint8_t sa_len; sa_family_t sa_family; char sa_data[14]; };
struct sockaddr_storage { uint8_t ss_len; sa_family_t ss_family; char __p1[6]; int64_t __al; char __p2[112]; };
struct msghdr { void *msg_name; socklen_t msg_namelen; struct iovec *msg_iov; int msg_iovlen; void *msg_control; socklen_t msg_controllen; int msg_flags; };
struct cmsghdr { socklen_t cmsg_len; int cmsg_level, cmsg_type; };
#define _S2_CA(n) (((size_t)(n) + 3u) & ~(size_t)3u)
#else
typedef uint16_t sa_family_t;
#define AF_INET6 10
#define PF_INET6 10
#define SOCK_NONBLOCK 04000
#define SOCK_CLOEXEC 02000000
#define SOL_SOCKET 1
#define SO_REUSEADDR 2
#define SO_TYPE 3
#define SO_ERROR 4
#define SO_KEEPALIVE 9
#define SO_REUSEPORT 15
#define SO_RCVTIMEO 20
#define SO_SNDTIMEO 21
#define MSG_DONTWAIT 0x40
#define MSG_NOSIGNAL 0x4000
#define MSG_CMSG_CLOEXEC 0x40000000
struct sockaddr { sa_family_t sa_family; char sa_data[14]; };
struct sockaddr_storage { sa_family_t ss_family; char __p[118]; unsigned long __al; };
struct msghdr { void *msg_name; socklen_t msg_namelen; struct iovec *msg_iov; size_t msg_iovlen; void *msg_control; size_t msg_controllen; int msg_flags; };
struct cmsghdr { size_t cmsg_len; int cmsg_level, cmsg_type; };
#define _S2_CA(n) (((size_t)(n) + sizeof(size_t) - 1u) & ~(sizeof(size_t) - 1u))
#endif
#define CMSG_ALIGN(n) _S2_CA(n)
#define CMSG_SPACE(l) (_S2_CA(sizeof(struct cmsghdr)) + _S2_CA(l))
#define CMSG_LEN(l) (_S2_CA(sizeof(struct cmsghdr)) + (size_t)(l))
#define CMSG_DATA(c) ((unsigned char *)(c) + _S2_CA(sizeof(struct cmsghdr)))
#define CMSG_FIRSTHDR(m) ((size_t)(m)->msg_controllen >= sizeof(struct cmsghdr) ? (struct cmsghdr *)(m)->msg_control : (struct cmsghdr *)0)
static inline struct cmsghdr *__s2_cnxt(struct msghdr *m, struct cmsghdr *c) {
  unsigned char *nx, *en;
  if (!c || (size_t)c->cmsg_len < sizeof(struct cmsghdr)) return (struct cmsghdr *)0;
  nx = (unsigned char *)c + _S2_CA(c->cmsg_len);
  en = (unsigned char *)m->msg_control + (size_t)m->msg_controllen;
  return nx + sizeof(struct cmsghdr) > en ? (struct cmsghdr *)0 : (struct cmsghdr *)nx;
}
#define CMSG_NXTHDR(m, c) __s2_cnxt((m), (c))
int socket(int, int, int), socketpair(int, int, int, int[2]), bind(int, const struct sockaddr *, socklen_t),
    listen(int, int), accept(int, struct sockaddr *, socklen_t *), connect(int, const struct sockaddr *, socklen_t),
    shutdown(int, int), getsockname(int, struct sockaddr *, socklen_t *), getpeername(int, struct sockaddr *, socklen_t *),
    setsockopt(int, int, int, const void *, socklen_t), getsockopt(int, int, int, void *, socklen_t *);
ssize_t send(int, const void *, size_t, int), recv(int, void *, size_t, int),
        sendto(int, const void *, size_t, int, const struct sockaddr *, socklen_t),
        recvfrom(int, void *, size_t, int, struct sockaddr *, socklen_t *),
        sendmsg(int, const struct msghdr *, int), recvmsg(int, struct msghdr *, int);
#endif
