/* Clean-room ISO C23 <stdlib.h> (#3680). */
#ifndef __YCXX_CROSS_STDLIB_H
#define __YCXX_CROSS_STDLIB_H

#include <stddef.h>
#include <ycxx_abi/target_abi.h>

#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX 2147483647
#define MB_CUR_MAX 4

__YCXX_EXTERN_C_BEGIN

typedef struct { int quot; int rem; } div_t;
typedef struct { long quot; long rem; } ldiv_t;
typedef struct { long long quot; long long rem; } lldiv_t;

void* malloc(size_t);
void* calloc(size_t, size_t);
void* realloc(void*, size_t);
void* aligned_alloc(size_t, size_t);
int posix_memalign(void**, size_t, size_t);
void free(void*);

void abort(void);
void exit(int);
void _Exit(int);
void quick_exit(int);
int atexit(void (*)(void));
int at_quick_exit(void (*)(void));

char* getenv(const char*);
int setenv(const char*, const char*, int);
int unsetenv(const char*);
int system(const char*);

double atof(const char*);
int atoi(const char*);
long atol(const char*);
long long atoll(const char*);
double strtod(const char*, char**);
float strtof(const char*, char**);
long double strtold(const char*, char**);
int strfromd(char*, size_t, const char*, double);
int strfromf(char*, size_t, const char*, float);
int strfroml(char*, size_t, const char*, long double);
long strtol(const char*, char**, int);
long long strtoll(const char*, char**, int);
unsigned long strtoul(const char*, char**, int);
unsigned long long strtoull(const char*, char**, int);

int rand(void);
void srand(unsigned int);

void* bsearch(const void*, const void*, size_t, size_t, int (*)(const void*, const void*));
void qsort(void*, size_t, size_t, int (*)(const void*, const void*));

int abs(int);
long labs(long);
long long llabs(long long);
div_t div(int, int);
ldiv_t ldiv(long, long);
lldiv_t lldiv(long long, long long);

int mblen(const char*, size_t);
int mbtowc(wchar_t*, const char*, size_t);
int wctomb(char*, wchar_t);
size_t mbstowcs(wchar_t*, const char*, size_t);
size_t wcstombs(char*, const wchar_t*, size_t);

#if defined(__APPLE__)
void arc4random_buf(void*, size_t);
#elif defined(__linux__)
#  if __YCXX_GLIBC_LT(2, 36)
__YCXX_UNAVAILABLE_FN(arc4random_buf, void, (void*, size_t), "arc4random_buf requires glibc 2.36 or newer");
#  else
void arc4random_buf(void*, size_t);
#  endif
#endif

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_STDLIB_H */
