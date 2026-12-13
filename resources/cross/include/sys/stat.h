/* Clean-room POSIX <sys/stat.h> (#3680). */
#ifndef __YCXX_CROSS_SYS_STAT_H
#define __YCXX_CROSS_SYS_STAT_H

#include <sys/types.h>
#include <time.h>
#include <ycxx_abi/target_abi.h>

struct stat {
  __YCXX_STAT_FIELDS;
};

#define S_IFMT 0170000
#define S_IFIFO 0010000
#define S_IFCHR 0020000
#define S_IFDIR 0040000
#define S_IFBLK 0060000
#define S_IFREG 0100000
#define S_IFLNK 0120000
#define S_IFSOCK 0140000

#define S_ISREG(_m) (((_m) & S_IFMT) == S_IFREG)
#define S_ISDIR(_m) (((_m) & S_IFMT) == S_IFDIR)
#define S_ISCHR(_m) (((_m) & S_IFMT) == S_IFCHR)
#define S_ISBLK(_m) (((_m) & S_IFMT) == S_IFBLK)
#define S_ISFIFO(_m) (((_m) & S_IFMT) == S_IFIFO)
#define S_ISLNK(_m) (((_m) & S_IFMT) == S_IFLNK)
#define S_ISSOCK(_m) (((_m) & S_IFMT) == S_IFSOCK)

#define S_IRWXU 0700
#define S_IRUSR 0400
#define S_IWUSR 0200
#define S_IXUSR 0100
#define S_IRWXG 0070
#define S_IRGRP 0040
#define S_IWGRP 0020
#define S_IXGRP 0010
#define S_IRWXO 0007
#define S_IROTH 0004
#define S_IWOTH 0002
#define S_IXOTH 0001

__YCXX_EXTERN_C_BEGIN

int stat(const char*, struct stat*);
int fstat(int, struct stat*);
int lstat(const char*, struct stat*);
int mkdir(const char*, mode_t);
int chmod(const char*, mode_t);
int fchmod(int, mode_t);
mode_t umask(mode_t);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_SYS_STAT_H */
