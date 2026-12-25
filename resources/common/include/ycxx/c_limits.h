/* Standard integer limits from the target predefines (N3096 §5.2.4.2.1).
   Leave locale and POSIX overrides to the including resource or libc. */
#ifndef __YCXX_C_LIMITS_H
#define __YCXX_C_LIMITS_H

#define CHAR_BIT __CHAR_BIT__
#define SCHAR_MAX __SCHAR_MAX__
#define SCHAR_MIN (-__SCHAR_MAX__ - 1)
#define UCHAR_MAX (__SCHAR_MAX__ * 2 + 1)
#ifdef __CHAR_UNSIGNED__
#  define CHAR_MIN 0
#  define CHAR_MAX UCHAR_MAX
#else
#  define CHAR_MIN SCHAR_MIN
#  define CHAR_MAX SCHAR_MAX
#endif
#define MB_LEN_MAX 16
#define SHRT_MAX __SHRT_MAX__
#define SHRT_MIN (-__SHRT_MAX__ - 1)
#define USHRT_MAX (__SHRT_MAX__ * 2 + 1)
#define INT_MAX __INT_MAX__
#define INT_MIN (-__INT_MAX__ - 1)
#define UINT_MAX (__INT_MAX__ * 2U + 1U)
#define LONG_MAX __LONG_MAX__
#define LONG_MIN (-__LONG_MAX__ - 1L)
#define ULONG_MAX (__LONG_MAX__ * 2UL + 1UL)
#define LLONG_MAX __LONG_LONG_MAX__
#define LLONG_MIN (-__LONG_LONG_MAX__ - 1LL)
#define ULLONG_MAX (__LONG_LONG_MAX__ * 2ULL + 1ULL)

#ifndef __cplusplus
#  define BOOL_MAX 1
#  define BOOL_WIDTH __BOOL_WIDTH__
#  define CHAR_WIDTH __CHAR_BIT__
#  define SCHAR_WIDTH __CHAR_BIT__
#  define UCHAR_WIDTH __CHAR_BIT__
#  define SHRT_WIDTH __SHRT_WIDTH__
#  define USHRT_WIDTH __SHRT_WIDTH__
#  define INT_WIDTH __INT_WIDTH__
#  define UINT_WIDTH __INT_WIDTH__
#  define LONG_WIDTH __LONG_WIDTH__
#  define ULONG_WIDTH __LONG_WIDTH__
#  define LLONG_WIDTH __LLONG_WIDTH__
#  define ULLONG_WIDTH __LLONG_WIDTH__
/* No BITINT_MAXWIDTH or header version claim before #3423. */
#endif

#endif /* __YCXX_C_LIMITS_H */
