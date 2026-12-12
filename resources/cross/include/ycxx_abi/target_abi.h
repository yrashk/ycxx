/* Clean-room per-(os, arch) ABI layout constants and OS/libc availability macros (#3680).
   Authored strictly from published psABI, POSIX (IEEE 1003.1), ISO C23, and arm64 Darwin specs. */
#ifndef __YCXX_ABI_TARGET_ABI_H
#define __YCXX_ABI_TARGET_ABI_H

#include <stddef.h>

/* Compile-time OS / libc availability gating (#3676, #3679, #3680). */
#if defined(__YCXX_TARGET_GLIBC_MAJOR__) && defined(__YCXX_TARGET_GLIBC_MINOR__)
#  define __YCXX_GLIBC_LT(_maj, _min) \
     ((__YCXX_TARGET_GLIBC_MAJOR__ < (_maj)) || \
      (__YCXX_TARGET_GLIBC_MAJOR__ == (_maj) && __YCXX_TARGET_GLIBC_MINOR__ < (_min)))
#else
#  define __YCXX_GLIBC_LT(_maj, _min) 0
#endif

#if defined(__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__)
#  define __YCXX_MACOS_LT(_maj, _min) \
     (__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ < ((_maj) * 10000 + (_min) * 100))
#else
#  define __YCXX_MACOS_LT(_maj, _min) 0
#endif

#ifdef __cplusplus
#  define __YCXX_EXTERN_C_BEGIN extern "C" {
#  define __YCXX_EXTERN_C_END }
#  define __YCXX_UNAVAILABLE_FN(_name, _ret, _params, _msg) \
     extern "C++" { \
     template <typename... __ycxx_Args> \
     inline _ret _name(__ycxx_Args&&...) { \
       static_assert(sizeof...(__ycxx_Args) + 1 == 0, _msg); \
       return _ret{}; \
     } \
     }
#else
#  define __YCXX_EXTERN_C_BEGIN
#  define __YCXX_EXTERN_C_END
#  define __YCXX_UNAVAILABLE_FN(_name, _ret, _params, _msg) _ret _name _params __attribute__((error(_msg)))
#endif

/* Fundamental POSIX scalar types (LP64 on x86_64-linux, aarch64-linux, arm64-darwin). */
typedef long __ycxx_ssize_t;
typedef long long __ycxx_off_t;
typedef int __ycxx_pid_t;
typedef unsigned int __ycxx_uid_t;
typedef unsigned int __ycxx_gid_t;
typedef unsigned int __ycxx_id_t;
typedef long __ycxx_time_t;
typedef long __ycxx_clock_t;
typedef int __ycxx_clockid_t;
typedef long __ycxx_blkcnt_t;

struct __ycxx_timespec {
  __ycxx_time_t tv_sec;
  long tv_nsec;
};

#if defined(__APPLE__) && defined(__aarch64__)
/* arm64-apple-darwin (LP64) ABI layout table. */
typedef int __ycxx_dev_t;
typedef unsigned long long __ycxx_ino_t;
typedef unsigned short __ycxx_mode_t;
typedef unsigned short __ycxx_nlink_t;
typedef int __ycxx_blksize_t;
typedef int __ycxx_suseconds_t;

#  define __YCXX_EAGAIN 35
#  define __YCXX_ENOSYS 78
#  define __YCXX_ENOTEMPTY 66
#  define __YCXX_ETIMEDOUT 60
#  define __YCXX_EDEADLK 11
#  define __YCXX_ENAMETOOLONG 63
#  define __YCXX_ELOOP 62
#  define __YCXX_EOPNOTSUPP 102
#  define __YCXX_ECONNRESET 54
#  define __YCXX_ECONNREFUSED 61
#  define __YCXX_EADDRINUSE 48
#  define __YCXX_EINPROGRESS 36
#  define __YCXX_EOVERFLOW 84

#  define __YCXX_O_RDONLY 0x0000
#  define __YCXX_O_WRONLY 0x0001
#  define __YCXX_O_RDWR 0x0002
#  define __YCXX_O_NONBLOCK 0x0004
#  define __YCXX_O_APPEND 0x0008
#  define __YCXX_O_CREAT 0x0200
#  define __YCXX_O_TRUNC 0x0400
#  define __YCXX_O_EXCL 0x0800
#  define __YCXX_O_DIRECTORY 0x100000
#  define __YCXX_O_CLOEXEC 0x1000000

#  define __YCXX_MAP_SHARED 0x0001
#  define __YCXX_MAP_PRIVATE 0x0002
#  define __YCXX_MAP_FIXED 0x0010
#  define __YCXX_MAP_ANON 0x1000

#  define __YCXX_CLOCK_REALTIME 0
#  define __YCXX_CLOCK_MONOTONIC 6

#  define __YCXX_RTLD_LAZY 0x1
#  define __YCXX_RTLD_NOW 0x2
#  define __YCXX_RTLD_LOCAL 0x4
#  define __YCXX_RTLD_GLOBAL 0x8

#  define __YCXX_PTHREAD_MUTEX_SIZE 64
#  define __YCXX_PTHREAD_COND_SIZE 48
#  define __YCXX_PTHREAD_RWLOCK_SIZE 200
#  define __YCXX_PTHREAD_ATTR_SIZE 64
#  define __YCXX_PTHREAD_MUTEXATTR_SIZE 16
#  define __YCXX_PTHREAD_CONDATTR_SIZE 16
#  define __YCXX_PTHREAD_ONCE_SIZE 16
#  define __YCXX_PTHREAD_KEY_TYPE unsigned long
#  define __YCXX_JMP_BUF_LONGS 48
#  define __YCXX_SIGSET_TYPE unsigned int

#  define __YCXX_STAT_FIELDS \
    __ycxx_dev_t st_dev; \
    __ycxx_mode_t st_mode; \
    __ycxx_nlink_t st_nlink; \
    __ycxx_ino_t st_ino; \
    __ycxx_uid_t st_uid; \
    __ycxx_gid_t st_gid; \
    __ycxx_dev_t st_rdev; \
    struct __ycxx_timespec st_atimespec; \
    struct __ycxx_timespec st_mtimespec; \
    struct __ycxx_timespec st_ctimespec; \
    struct __ycxx_timespec st_birthtimespec; \
    __ycxx_off_t st_size; \
    __ycxx_blkcnt_t st_blocks; \
    __ycxx_blksize_t st_blksize; \
    unsigned int st_flags; \
    unsigned int st_gen; \
    int st_lspare; \
    long long st_qspare[2]

#elif defined(__linux__) && defined(__aarch64__)
/* aarch64-linux-gnu (LP64) ABI layout table. */
typedef unsigned long __ycxx_dev_t;
typedef unsigned long __ycxx_ino_t;
typedef unsigned int __ycxx_mode_t;
typedef unsigned int __ycxx_nlink_t;
typedef int __ycxx_blksize_t;
typedef long __ycxx_suseconds_t;

#  define __YCXX_EAGAIN 11
#  define __YCXX_ENOSYS 38
#  define __YCXX_ENOTEMPTY 39
#  define __YCXX_ETIMEDOUT 110
#  define __YCXX_EDEADLK 35
#  define __YCXX_ENAMETOOLONG 36
#  define __YCXX_ELOOP 40
#  define __YCXX_EOPNOTSUPP 95
#  define __YCXX_ECONNRESET 104
#  define __YCXX_ECONNREFUSED 111
#  define __YCXX_EADDRINUSE 98
#  define __YCXX_EINPROGRESS 115
#  define __YCXX_EOVERFLOW 75

#  define __YCXX_O_RDONLY 0
#  define __YCXX_O_WRONLY 1
#  define __YCXX_O_RDWR 2
#  define __YCXX_O_CREAT 0100
#  define __YCXX_O_EXCL 0200
#  define __YCXX_O_TRUNC 01000
#  define __YCXX_O_APPEND 02000
#  define __YCXX_O_NONBLOCK 04000
#  define __YCXX_O_DIRECTORY 040000
#  define __YCXX_O_CLOEXEC 02000000

#  define __YCXX_MAP_SHARED 1
#  define __YCXX_MAP_PRIVATE 2
#  define __YCXX_MAP_FIXED 16
#  define __YCXX_MAP_ANON 0x20

#  define __YCXX_CLOCK_REALTIME 0
#  define __YCXX_CLOCK_MONOTONIC 1

#  define __YCXX_RTLD_LAZY 1
#  define __YCXX_RTLD_NOW 2
#  define __YCXX_RTLD_LOCAL 0
#  define __YCXX_RTLD_GLOBAL 256

#  define __YCXX_PTHREAD_MUTEX_SIZE 48
#  define __YCXX_PTHREAD_COND_SIZE 48
#  define __YCXX_PTHREAD_RWLOCK_SIZE 56
#  define __YCXX_PTHREAD_ATTR_SIZE 64
#  define __YCXX_PTHREAD_MUTEXATTR_SIZE 8
#  define __YCXX_PTHREAD_CONDATTR_SIZE 8
#  define __YCXX_PTHREAD_ONCE_SIZE 4
#  define __YCXX_PTHREAD_KEY_TYPE unsigned int
#  define __YCXX_JMP_BUF_LONGS 39
#  define __YCXX_SIGSET_LONGS 16

#  define __YCXX_STAT_FIELDS \
    __ycxx_dev_t st_dev; \
    __ycxx_ino_t st_ino; \
    __ycxx_mode_t st_mode; \
    __ycxx_nlink_t st_nlink; \
    __ycxx_uid_t st_uid; \
    __ycxx_gid_t st_gid; \
    __ycxx_dev_t st_rdev; \
    unsigned long __pad1; \
    __ycxx_off_t st_size; \
    __ycxx_blksize_t st_blksize; \
    int __pad2; \
    __ycxx_blkcnt_t st_blocks; \
    struct __ycxx_timespec st_atim; \
    struct __ycxx_timespec st_mtim; \
    struct __ycxx_timespec st_ctim; \
    int __glibc_reserved[2]

#else
/* x86_64-linux-gnu (LP64) ABI layout table (default Linux fallback). */
typedef unsigned long __ycxx_dev_t;
typedef unsigned long __ycxx_ino_t;
typedef unsigned int __ycxx_mode_t;
typedef unsigned long __ycxx_nlink_t;
typedef long __ycxx_blksize_t;
typedef long __ycxx_suseconds_t;

#  define __YCXX_EAGAIN 11
#  define __YCXX_ENOSYS 38
#  define __YCXX_ENOTEMPTY 39
#  define __YCXX_ETIMEDOUT 110
#  define __YCXX_EDEADLK 35
#  define __YCXX_ENAMETOOLONG 36
#  define __YCXX_ELOOP 40
#  define __YCXX_EOPNOTSUPP 95
#  define __YCXX_ECONNRESET 104
#  define __YCXX_ECONNREFUSED 111
#  define __YCXX_EADDRINUSE 98
#  define __YCXX_EINPROGRESS 115
#  define __YCXX_EOVERFLOW 75

#  define __YCXX_O_RDONLY 0
#  define __YCXX_O_WRONLY 1
#  define __YCXX_O_RDWR 2
#  define __YCXX_O_CREAT 0100
#  define __YCXX_O_EXCL 0200
#  define __YCXX_O_TRUNC 01000
#  define __YCXX_O_APPEND 02000
#  define __YCXX_O_NONBLOCK 04000
#  define __YCXX_O_DIRECTORY 0200000
#  define __YCXX_O_CLOEXEC 02000000

#  define __YCXX_MAP_SHARED 1
#  define __YCXX_MAP_PRIVATE 2
#  define __YCXX_MAP_FIXED 16
#  define __YCXX_MAP_ANON 0x20

#  define __YCXX_CLOCK_REALTIME 0
#  define __YCXX_CLOCK_MONOTONIC 1

#  define __YCXX_RTLD_LAZY 1
#  define __YCXX_RTLD_NOW 2
#  define __YCXX_RTLD_LOCAL 0
#  define __YCXX_RTLD_GLOBAL 256

#  define __YCXX_PTHREAD_MUTEX_SIZE 40
#  define __YCXX_PTHREAD_COND_SIZE 48
#  define __YCXX_PTHREAD_RWLOCK_SIZE 56
#  define __YCXX_PTHREAD_ATTR_SIZE 56
#  define __YCXX_PTHREAD_MUTEXATTR_SIZE 4
#  define __YCXX_PTHREAD_CONDATTR_SIZE 4
#  define __YCXX_PTHREAD_ONCE_SIZE 4
#  define __YCXX_PTHREAD_KEY_TYPE unsigned int
#  define __YCXX_JMP_BUF_LONGS 25
#  define __YCXX_SIGSET_LONGS 16

#  define __YCXX_STAT_FIELDS \
    __ycxx_dev_t st_dev; \
    __ycxx_ino_t st_ino; \
    __ycxx_nlink_t st_nlink; \
    __ycxx_mode_t st_mode; \
    __ycxx_uid_t st_uid; \
    __ycxx_gid_t st_gid; \
    int __pad0; \
    __ycxx_dev_t st_rdev; \
    __ycxx_off_t st_size; \
    __ycxx_blksize_t st_blksize; \
    __ycxx_blkcnt_t st_blocks; \
    struct __ycxx_timespec st_atim; \
    struct __ycxx_timespec st_mtim; \
    struct __ycxx_timespec st_ctim; \
    long __glibc_reserved[3]

#endif

#endif /* __YCXX_ABI_TARGET_ABI_H */
