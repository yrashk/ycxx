/* Clean-room POSIX <unistd.h> (#3680). */
#ifndef __YCXX_CROSS_UNISTD_H
#define __YCXX_CROSS_UNISTD_H

#include <stddef.h>
#include <sys/types.h>
#include <ycxx_abi/target_abi.h>

#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2

#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4

#ifndef SEEK_SET
#  define SEEK_SET 0
#  define SEEK_CUR 1
#  define SEEK_END 2
#endif

__YCXX_EXTERN_C_BEGIN

extern char** environ;

ssize_t read(int, void*, size_t);
ssize_t write(int, const void*, size_t);
ssize_t pread(int, void*, size_t, off_t);
ssize_t pwrite(int, const void*, size_t, off_t);
int close(int);
off_t lseek(int, off_t, int);
int fsync(int);
int ftruncate(int, off_t);
int truncate(const char*, off_t);
int unlink(const char*);
int rmdir(const char*);
int link(const char*, const char*);
int symlink(const char*, const char*);
ssize_t readlink(const char*, char*, size_t);
char* getcwd(char*, size_t);
int chdir(const char*);
int access(const char*, int);
int isatty(int);
int pipe(int[2]);
int dup(int);
int dup2(int, int);
pid_t fork(void);
int execve(const char*, char* const[], char* const[]);
void _exit(int);
pid_t getpid(void);
pid_t getppid(void);
uid_t getuid(void);
uid_t geteuid(void);
gid_t getgid(void);
gid_t getegid(void);
long sysconf(int);
unsigned int sleep(unsigned int);
int usleep(unsigned int);

#if defined(__linux__) && __YCXX_GLIBC_LT(2, 25)
__YCXX_UNAVAILABLE_FN(getentropy, int, (void*, size_t), "getentropy requires glibc 2.25 or newer");
#elif defined(__APPLE__) && __YCXX_MACOS_LT(10, 12)
__YCXX_UNAVAILABLE_FN(getentropy, int, (void*, size_t), "getentropy requires macOS 10.12 or newer");
#else
int getentropy(void*, size_t);
#endif

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_UNISTD_H */
