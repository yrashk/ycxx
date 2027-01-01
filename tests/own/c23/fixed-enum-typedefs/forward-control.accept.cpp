// [dcl.enum] and [dcl.typedef]. The opaque declaration already fixes the size.
enum Level : short;
static_assert(sizeof(enum Level) == sizeof(short));
typedef enum Level : short { Low = -7, High = 13 } Reading;
static_assert(sizeof(Reading) == sizeof(short));
static_assert(Low == -7);
static_assert(High == 13);
