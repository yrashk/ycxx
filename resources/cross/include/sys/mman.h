/* Clean-room POSIX <sys/mman.h> (#3680). */
#ifndef __YCXX_CROSS_SYS_MMAN_H
#define __YCXX_CROSS_SYS_MMAN_H

#include <sys/types.h>
#include <ycxx_abi/target_abi.h>

#define PROT_NONE 0x0
#define PROT_READ 0x1
#define PROT_WRITE 0x2
#define PROT_EXEC 0x4

#define MAP_SHARED __YCXX_MAP_SHARED
#define MAP_PRIVATE __YCXX_MAP_PRIVATE
#define MAP_FIXED __YCXX_MAP_FIXED
#define MAP_ANON __YCXX_MAP_ANON
#define MAP_ANONYMOUS __YCXX_MAP_ANON
#define MAP_FAILED ((void*)-1)

#define MS_ASYNC 1
#define MS_INVALIDATE 2
#define MS_SYNC 4

__YCXX_EXTERN_C_BEGIN

void* mmap(void*, size_t, int, int, int, off_t);
int munmap(void*, size_t);
int mprotect(void*, size_t, int);
int msync(void*, size_t, int);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_SYS_MMAN_H */
