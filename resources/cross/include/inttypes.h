/* Clean-room ISO C23 <inttypes.h> (#3680). */
#ifndef __YCXX_CROSS_INTTYPES_H
#define __YCXX_CROSS_INTTYPES_H

#include <stdint.h>
#include <ycxx_abi/target_abi.h>

#if defined(__APPLE__)
#  define __YCXX_PRI64_PREFIX "ll"
#else
#  define __YCXX_PRI64_PREFIX "l"
#endif

#define PRId8 "d"
#define PRId16 "d"
#define PRId32 "d"
#define PRId64 __YCXX_PRI64_PREFIX "d"
#define PRIi8 "i"
#define PRIi16 "i"
#define PRIi32 "i"
#define PRIi64 __YCXX_PRI64_PREFIX "i"
#define PRIu8 "u"
#define PRIu16 "u"
#define PRIu32 "u"
#define PRIu64 __YCXX_PRI64_PREFIX "u"
#define PRIx8 "x"
#define PRIx16 "x"
#define PRIx32 "x"
#define PRIx64 __YCXX_PRI64_PREFIX "x"
#define PRIX8 "X"
#define PRIX16 "X"
#define PRIX32 "X"
#define PRIX64 __YCXX_PRI64_PREFIX "X"
#define PRIdMAX "jd"
#define PRIuMAX "ju"
#define PRIxMAX "jx"
#define PRIdPTR "ld"
#define PRIuPTR "lu"
#define PRIxPTR "lx"

#define SCNd8 "hhd"
#define SCNd16 "hd"
#define SCNd32 "d"
#define SCNd64 __YCXX_PRI64_PREFIX "d"
#define SCNu8 "hhu"
#define SCNu16 "hu"
#define SCNu32 "u"
#define SCNu64 __YCXX_PRI64_PREFIX "u"
#define SCNx8 "hhx"
#define SCNx16 "hx"
#define SCNx32 "x"
#define SCNx64 __YCXX_PRI64_PREFIX "x"

__YCXX_EXTERN_C_BEGIN

typedef struct {
  intmax_t quot;
  intmax_t rem;
} imaxdiv_t;

intmax_t imaxabs(intmax_t);
imaxdiv_t imaxdiv(intmax_t, intmax_t);
intmax_t strtoimax(const char*, char**, int);
uintmax_t strtoumax(const char*, char**, int);
intmax_t wcstoimax(const wchar_t*, wchar_t**, int);
uintmax_t wcstoumax(const wchar_t*, wchar_t**, int);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_INTTYPES_H */
