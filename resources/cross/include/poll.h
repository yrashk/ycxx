/* Clean-room POSIX <poll.h> (#3680). */
#ifndef __YCXX_CROSS_POLL_H
#define __YCXX_CROSS_POLL_H

#include <ycxx_abi/target_abi.h>

typedef unsigned long nfds_t;

struct pollfd {
  int fd;
  short events;
  short revents;
};

#define POLLIN 0x0001
#define POLLPRI 0x0002
#define POLLOUT 0x0004
#define POLLERR 0x0008
#define POLLHUP 0x0010
#define POLLNVAL 0x0020

__YCXX_EXTERN_C_BEGIN

int poll(struct pollfd*, nfds_t, int);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_POLL_H */
