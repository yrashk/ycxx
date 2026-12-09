/* Clean-room POSIX <fcntl.h> (#3680). */
#ifndef __YCXX_CROSS_FCNTL_H
#define __YCXX_CROSS_FCNTL_H

#include <sys/types.h>
#include <ycxx_abi/target_abi.h>

#define O_RDONLY __YCXX_O_RDONLY
#define O_WRONLY __YCXX_O_WRONLY
#define O_RDWR __YCXX_O_RDWR
#define O_CREAT __YCXX_O_CREAT
#define O_EXCL __YCXX_O_EXCL
#define O_TRUNC __YCXX_O_TRUNC
#define O_APPEND __YCXX_O_APPEND
#define O_NONBLOCK __YCXX_O_NONBLOCK
#define O_DIRECTORY __YCXX_O_DIRECTORY
#define O_CLOEXEC __YCXX_O_CLOEXEC

#define F_DUPFD 0
#define F_GETFD 1
#define F_SETFD 2
#define F_GETFL 3
#define F_SETFL 4
#define FD_CLOEXEC 1

__YCXX_EXTERN_C_BEGIN

int open(const char*, int, ...);
int openat(int, const char*, int, ...);
int fcntl(int, int, ...);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_FCNTL_H */
