// [dcl.enum], [dcl.typedef] and [expr.sizeof].
enum Segment : unsigned short;
typedef enum Segment Index;
enum Tick : long;
typedef enum Tick Clock;
static_assert(sizeof(Index) == sizeof(unsigned short));
static_assert(sizeof(Clock) == sizeof(long));
int hidden(int Index) { return sizeof(Index) == sizeof(int); }
