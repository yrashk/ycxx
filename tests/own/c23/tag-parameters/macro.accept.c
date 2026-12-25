// N3220 6.10.5 and 6.7.3.4p13. A macro supplies the tag reference before a GNU suffix.
struct Clock;
#define CLOCK_ARG struct Clock *source
#define NO_THROW __attribute__((__nothrow__))
extern long ticks(CLOCK_ARG) NO_THROW;
extern long ticks(struct Clock *);
