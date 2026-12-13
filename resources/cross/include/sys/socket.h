/* Clean-room POSIX <sys/socket.h> (#3680). */
#ifndef __YCXX_CROSS_SYS_SOCKET_H
#define __YCXX_CROSS_SYS_SOCKET_H

#include <sys/types.h>
#include <ycxx_abi/target_abi.h>

typedef unsigned int socklen_t;
#if defined(__APPLE__)
typedef unsigned char sa_family_t;
struct sockaddr {
  unsigned char sa_len;
  sa_family_t sa_family;
  char sa_data[14];
};
#else
typedef unsigned short sa_family_t;
struct sockaddr {
  sa_family_t sa_family;
  char sa_data[14];
};
#endif

#define AF_UNSPEC 0
#define AF_UNIX 1
#define AF_LOCAL 1
#define AF_INET 2
#if defined(__APPLE__)
#  define AF_INET6 30
#else
#  define AF_INET6 10
#endif

#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define SOCK_RAW 3

#define SHUT_RD 0
#define SHUT_WR 1
#define SHUT_RDWR 2

__YCXX_EXTERN_C_BEGIN

int socket(int, int, int);
int bind(int, const struct sockaddr*, socklen_t);
int listen(int, int);
int accept(int, struct sockaddr*, socklen_t*);
int connect(int, const struct sockaddr*, socklen_t);
ssize_t send(int, const void*, size_t, int);
ssize_t recv(int, void*, size_t, int);
int shutdown(int, int);
int setsockopt(int, int, int, const void*, socklen_t);
int getsockopt(int, int, int, void*, socklen_t*);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_SYS_SOCKET_H */
