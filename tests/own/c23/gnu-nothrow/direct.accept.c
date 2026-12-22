// N3220 4p6 and 6.7.7.4. GNU nothrow can follow a function prototype.
extern long time_ticks(void) __attribute__((__nothrow__));
int sample(int index) __attribute__((nothrow));
