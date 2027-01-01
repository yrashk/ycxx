// N3096 6.7.2.2p7,p21 and 6.7.8. A fixed enum is complete before its definition.
enum Level : short;
static_assert(sizeof(enum Level) == sizeof(short));
typedef enum Level : short { Low = -7, High = 13 } Reading;
static_assert(sizeof(Reading) == sizeof(short));
static_assert(Low == -7);
static_assert(High == 13);
