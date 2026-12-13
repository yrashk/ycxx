/* Clean-room ISO C23 / POSIX <errno.h> (#3680). */
#ifndef __YCXX_CROSS_ERRNO_H
#define __YCXX_CROSS_ERRNO_H

#include <ycxx_abi/target_abi.h>

__YCXX_EXTERN_C_BEGIN

#if defined(__APPLE__)
int* __error(void);
#  define errno (*__error())
#else
int* __errno_location(void);
#  define errno (*__errno_location())
#endif

__YCXX_EXTERN_C_END

#define EPERM 1
#define ENOENT 2
#define ESRCH 3
#define EINTR 4
#define EIO 5
#define ENXIO 6
#define E2BIG 7
#define ENOEXEC 8
#define EBADF 9
#define ECHILD 10
#define EAGAIN __YCXX_EAGAIN
#define EWOULDBLOCK __YCXX_EAGAIN
#define ENOMEM 12
#define EACCES 13
#define EFAULT 14
#define EBUSY 16
#define EEXIST 17
#define EXDEV 18
#define ENODEV 19
#define ENOTDIR 20
#define EISDIR 21
#define EINVAL 22
#define ENFILE 23
#define EMFILE 24
#define ENOTTY 25
#define EFBIG 27
#define ENOSPC 28
#define ESPIPE 29
#define EROFS 30
#define EMLINK 31
#define EPIPE 32
#define EDOM 33
#define ERANGE 34
#define EDEADLK __YCXX_EDEADLK
#define ENAMETOOLONG __YCXX_ENAMETOOLONG
#define ENOSYS __YCXX_ENOSYS
#define ENOTEMPTY __YCXX_ENOTEMPTY
#define ELOOP __YCXX_ELOOP
#define EOVERFLOW __YCXX_EOVERFLOW
#define EOPNOTSUPP __YCXX_EOPNOTSUPP
#define EADDRINUSE __YCXX_EADDRINUSE
#define ECONNRESET __YCXX_ECONNRESET
#define ETIMEDOUT __YCXX_ETIMEDOUT
#define ECONNREFUSED __YCXX_ECONNREFUSED
#define EINPROGRESS __YCXX_EINPROGRESS

#endif /* __YCXX_CROSS_ERRNO_H */
