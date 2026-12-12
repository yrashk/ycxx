/* Clean-room POSIX <sys/types.h> (#3680). */
#ifndef __YCXX_CROSS_SYS_TYPES_H
#define __YCXX_CROSS_SYS_TYPES_H

#include <stddef.h>
#include <stdint.h>
#include <ycxx_abi/target_abi.h>

typedef __ycxx_ssize_t ssize_t;
typedef __ycxx_off_t off_t;
typedef __ycxx_pid_t pid_t;
typedef __ycxx_uid_t uid_t;
typedef __ycxx_gid_t gid_t;
typedef __ycxx_id_t id_t;
typedef __ycxx_mode_t mode_t;
typedef __ycxx_dev_t dev_t;
typedef __ycxx_ino_t ino_t;
typedef __ycxx_nlink_t nlink_t;
typedef __ycxx_blksize_t blksize_t;
typedef __ycxx_blkcnt_t blkcnt_t;
typedef __ycxx_suseconds_t suseconds_t;
typedef __ycxx_time_t time_t;
typedef __ycxx_clock_t clock_t;
typedef __ycxx_clockid_t clockid_t;

#endif /* __YCXX_CROSS_SYS_TYPES_H */
