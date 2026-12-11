/* Clean-room ISO C23 <stddef.h> for zero-SDK cross targets (#3680). */
#ifndef __YCXX_CROSS_STDDEF_H
#define __YCXX_CROSS_STDDEF_H

typedef __PTRDIFF_TYPE__ ptrdiff_t;
typedef __SIZE_TYPE__ size_t;

#ifndef __cplusplus
typedef __WCHAR_TYPE__ wchar_t;
#endif

#ifndef NULL
#  ifdef __cplusplus
#    define NULL nullptr
#  else
#    define NULL ((void*)0)
#  endif
#endif

typedef struct {
  long long __integer;
  long double __floating;
} max_align_t;

#define offsetof(__type, __member) __builtin_offsetof(__type, __member)

#endif /* __YCXX_CROSS_STDDEF_H */
