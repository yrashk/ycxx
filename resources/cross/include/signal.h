/* Clean-room ISO C23 / POSIX <signal.h> (#3680). */
#ifndef __YCXX_CROSS_SIGNAL_H
#define __YCXX_CROSS_SIGNAL_H

#include <ycxx_abi/target_abi.h>

typedef int sig_atomic_t;

#if defined(__APPLE__)
typedef __YCXX_SIGSET_TYPE sigset_t;
#else
typedef struct {
  unsigned long __val[__YCXX_SIGSET_LONGS];
} sigset_t;
#endif

#define SIGHUP 1
#define SIGINT 2
#define SIGQUIT 3
#define SIGILL 4
#define SIGTRAP 5
#define SIGABRT 6
#define SIGFPE 8
#define SIGKILL 9
#define SIGSEGV 11
#define SIGPIPE 13
#define SIGALRM 14
#define SIGTERM 15

#define SIG_DFL ((void (*)(int))0)
#define SIG_IGN ((void (*)(int))1)
#define SIG_ERR ((void (*)(int))-1)

__YCXX_EXTERN_C_BEGIN

void (*signal(int, void (*)(int)))(int);
int raise(int);
int kill(__ycxx_pid_t, int);
int sigemptyset(sigset_t*);
int sigfillset(sigset_t*);
int sigaddset(sigset_t*, int);
int sigdelset(sigset_t*, int);
int sigismember(const sigset_t*, int);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_SIGNAL_H */
