// N3220 6.7.3.4p13 and 6.7.7.4p14. A pointer alias denotes the same result type.
struct Clock { int hour; };
typedef struct Clock *ClockRef;
extern struct Clock *lookup(const long *ticks) __attribute__((__nothrow__));
ClockRef lookup(const long *);
