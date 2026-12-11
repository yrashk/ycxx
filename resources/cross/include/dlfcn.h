/* Clean-room POSIX <dlfcn.h> (#3680). */
#ifndef __YCXX_CROSS_DLFCN_H
#define __YCXX_CROSS_DLFCN_H

#include <ycxx_abi/target_abi.h>

#define RTLD_LAZY __YCXX_RTLD_LAZY
#define RTLD_NOW __YCXX_RTLD_NOW
#define RTLD_LOCAL __YCXX_RTLD_LOCAL
#define RTLD_GLOBAL __YCXX_RTLD_GLOBAL

__YCXX_EXTERN_C_BEGIN

void* dlopen(const char*, int);
void* dlsym(void*, const char*);
int dlclose(void*);
char* dlerror(void);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_DLFCN_H */
