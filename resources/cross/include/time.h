/* Clean-room ISO C23 / POSIX <time.h> (#3680). */
#ifndef __YCXX_CROSS_TIME_H
#define __YCXX_CROSS_TIME_H

#include <stddef.h>
#include <ycxx_abi/target_abi.h>

typedef __ycxx_time_t time_t;
typedef __ycxx_clock_t clock_t;
typedef __ycxx_clockid_t clockid_t;

#define CLOCKS_PER_SEC ((clock_t)1000000L)
#define TIME_UTC 1
#define CLOCK_REALTIME __YCXX_CLOCK_REALTIME
#define CLOCK_MONOTONIC __YCXX_CLOCK_MONOTONIC

struct timespec {
  time_t tv_sec;
  long tv_nsec;
};

struct tm {
  int tm_sec;
  int tm_min;
  int tm_hour;
  int tm_mday;
  int tm_mon;
  int tm_year;
  int tm_wday;
  int tm_yday;
  int tm_isdst;
  long tm_gmtoff;
  const char* tm_zone;
};

__YCXX_EXTERN_C_BEGIN

clock_t clock(void);
double difftime(time_t, time_t);
time_t mktime(struct tm*);
time_t timegm(struct tm*);
time_t time(time_t*);
int timespec_get(struct timespec*, int);
#if defined(__APPLE__) && __YCXX_MACOS_LT(13, 0)
__YCXX_UNAVAILABLE_FN(timespec_getres, int, (struct timespec*, int), "timespec_getres requires macOS 13.0 or newer");
#else
int timespec_getres(struct timespec*, int);
#endif
char* asctime(const struct tm*);
char* ctime(const time_t*);
struct tm* gmtime(const time_t*);
struct tm* localtime(const time_t*);
struct tm* gmtime_r(const time_t*, struct tm*);
struct tm* localtime_r(const time_t*, struct tm*);
size_t strftime(char*, size_t, const char*, const struct tm*);
int nanosleep(const struct timespec*, struct timespec*);

#if defined(__APPLE__) && __YCXX_MACOS_LT(10, 12)
__YCXX_UNAVAILABLE_FN(clock_gettime, int, (clockid_t, struct timespec*), "clock_gettime requires macOS 10.12 or newer");
#else
int clock_gettime(clockid_t, struct timespec*);
#endif

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_TIME_H */
