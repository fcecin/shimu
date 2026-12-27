#ifndef _S2_NETDB_H
#define _S2_NETDB_H
#include <sys/socket.h>
#include <netinet/in.h>
#define AI_PASSIVE 1
#define AI_CANONNAME 2
#define AI_NUMERICHOST 4
#if defined(__APPLE__)
#define AI_ADDRCONFIG 0x0400
#define AI_NUMERICSERV 0x1000
struct addrinfo {
  int ai_flags, ai_family, ai_socktype, ai_protocol; socklen_t ai_addrlen;
  char *ai_canonname; struct sockaddr *ai_addr; struct addrinfo *ai_next;
};
#else
#define AI_ADDRCONFIG 0x0020
#define AI_NUMERICSERV 0x0400
struct addrinfo {
  int ai_flags, ai_family, ai_socktype, ai_protocol; socklen_t ai_addrlen;
  struct sockaddr *ai_addr; char *ai_canonname; struct addrinfo *ai_next;
};
#endif
int getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **);
void freeaddrinfo(struct addrinfo *);
const char *gai_strerror(int);
#endif
