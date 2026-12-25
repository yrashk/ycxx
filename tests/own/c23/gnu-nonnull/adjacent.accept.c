// N3220 4p6 and 6.10.5. Separate GNU attributes follow the same prototype.
struct Clock;
#define NO_THROW __attribute__((__nothrow__))
#define REQUIRED(indices) __attribute__((__nonnull__ indices))
extern int format(char *restrict, unsigned long, const char *, const struct Clock *)
    NO_THROW REQUIRED((1, 3, 4));
