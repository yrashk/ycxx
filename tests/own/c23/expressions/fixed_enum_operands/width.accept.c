// N3220 6.7.3.3, 6.5.4.4 and 6.3.1.1. The spelling of the initializer does not set the type.
enum Dial : unsigned char;
enum Dial : unsigned char {
    start = 251U,
    next,
    inside = sizeof(start),
    promoted = sizeof(+next)
};
static_assert(inside == 1);
static_assert(promoted == sizeof(int));
static_assert(sizeof(next) == 1);
static_assert(sizeof(+start) == sizeof(int));
static_assert(start - next == -1);
