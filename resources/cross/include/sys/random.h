/* Clean-room Linux <sys/random.h> with glibc version gating (#3680). */
#ifndef __YCXX_CROSS_SYS_RANDOM_H
#define __YCXX_CROSS_SYS_RANDOM_H

#include <sys/types.h>
#include <ycxx_abi/target_abi.h>

#define GRND_NONBLOCK 0x0001
#define GRND_RANDOM 0x0002

__YCXX_EXTERN_C_BEGIN

#if defined(__linux__) && __YCXX_GLIBC_LT(2, 25)
__YCXX_UNAVAILABLE_FN(getrandom, ssize_t, (void*, size_t, unsigned int), "getrandom requires glibc 2.25 or newer");
#else
ssize_t getrandom(void*, size_t, unsigned int);
#endif

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_SYS_RANDOM_H */
