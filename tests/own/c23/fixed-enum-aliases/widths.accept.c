// N3096 6.5.3.4, 6.7.2.2p20 and 6.7.8. Both tags are complete before their lists.
enum Segment : unsigned short;
typedef enum Segment Index;
enum Tick : long;
typedef enum Tick Clock;
static_assert(sizeof(Index) == sizeof(enum Segment));
static_assert(sizeof(Index) == sizeof(unsigned short));
static_assert(sizeof(Clock) == sizeof(enum Tick));
static_assert(sizeof(Clock) == sizeof(long));
