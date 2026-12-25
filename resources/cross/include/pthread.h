/* Clean-room POSIX <pthread.h> with per-(os, arch) opaque ABI sizes (#3680). */
#ifndef __YCXX_CROSS_PTHREAD_H
#define __YCXX_CROSS_PTHREAD_H

#include <stddef.h>
#include <time.h>
#include <ycxx_abi/target_abi.h>

typedef unsigned long pthread_t;
typedef __YCXX_PTHREAD_KEY_TYPE pthread_key_t;

typedef union {
  char __size[__YCXX_PTHREAD_MUTEX_SIZE];
  long __align;
} pthread_mutex_t;

typedef union {
  char __size[__YCXX_PTHREAD_COND_SIZE];
  long long __align;
} pthread_cond_t;

typedef union {
  char __size[__YCXX_PTHREAD_RWLOCK_SIZE];
  long __align;
} pthread_rwlock_t;

typedef union {
  char __size[__YCXX_PTHREAD_ATTR_SIZE];
  long __align;
} pthread_attr_t;

typedef union {
  char __size[__YCXX_PTHREAD_MUTEXATTR_SIZE];
  int __align;
} pthread_mutexattr_t;

typedef union {
  char __size[__YCXX_PTHREAD_CONDATTR_SIZE];
  int __align;
} pthread_condattr_t;

#if defined(__APPLE__)
typedef struct {
  long __sig;
  char __opaque[__YCXX_PTHREAD_ONCE_SIZE - sizeof(long)];
} pthread_once_t;
#  define PTHREAD_ONCE_INIT { 0x30B1BCBA, {0} }
#else
typedef int pthread_once_t;
#  define PTHREAD_ONCE_INIT 0
#endif

#define PTHREAD_MUTEX_INITIALIZER {{0}}
#define PTHREAD_COND_INITIALIZER {{0}}
#define PTHREAD_RWLOCK_INITIALIZER {{0}}

__YCXX_EXTERN_C_BEGIN

int pthread_create(pthread_t*, const pthread_attr_t*, void* (*)(void*), void*);
int pthread_join(pthread_t, void**);
int pthread_detach(pthread_t);
pthread_t pthread_self(void);
int pthread_equal(pthread_t, pthread_t);

int pthread_mutex_init(pthread_mutex_t*, const pthread_mutexattr_t*);
int pthread_mutex_destroy(pthread_mutex_t*);
int pthread_mutex_lock(pthread_mutex_t*);
int pthread_mutex_trylock(pthread_mutex_t*);
int pthread_mutex_unlock(pthread_mutex_t*);

int pthread_cond_init(pthread_cond_t*, const pthread_condattr_t*);
int pthread_cond_destroy(pthread_cond_t*);
int pthread_cond_wait(pthread_cond_t*, pthread_mutex_t*);
int pthread_cond_timedwait(pthread_cond_t*, pthread_mutex_t*, const struct timespec*);
int pthread_cond_signal(pthread_cond_t*);
int pthread_cond_broadcast(pthread_cond_t*);

int pthread_once(pthread_once_t*, void (*)(void));
int pthread_key_create(pthread_key_t*, void (*)(void*));
int pthread_key_delete(pthread_key_t);
void* pthread_getspecific(pthread_key_t);
int pthread_setspecific(pthread_key_t, const void*);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_PTHREAD_H */
