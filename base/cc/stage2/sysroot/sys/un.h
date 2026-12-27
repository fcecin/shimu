#ifndef _S2_SYS_UN_H
#define _S2_SYS_UN_H
#include <sys/socket.h>
#if defined(__APPLE__)
struct sockaddr_un { uint8_t sun_len; sa_family_t sun_family; char sun_path[104]; };
#else
struct sockaddr_un { sa_family_t sun_family; char sun_path[108]; };
#endif
#endif
