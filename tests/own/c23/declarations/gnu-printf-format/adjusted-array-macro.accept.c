// WG14 N3096 6.7.6.3p7 adjusts an array parameter to a pointer.
#define DOCUMENTED_PRINT(position, start) __attribute__((format(__printf__, position, start)))

extern int record_pattern(char *buffer, int capacity, const char pattern[12], ...)
    DOCUMENTED_PRINT(3, 4);
extern int record_pattern(char *buffer, int capacity, const char *pattern, ...);
