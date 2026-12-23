extern int record_volatile(int level, int channel, volatile char *pattern, ...)
    __attribute__((__format__(printf, 3, 4)));

extern int record_const_volatile(int level, int channel, const volatile char *pattern, ...)
    __attribute__((format(__printf__, 3, 4)));
