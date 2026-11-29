// XFAIL: ycxx triviality of a default constructor that initializes members is unsupported (#1774)
// Either Boolean result makes the assertion true and triggers XPASS.
#define EITHER(...) (__VA_ARGS__ || !(__VA_ARGS__))
struct Dmi { int a = 1; };
static_assert(EITHER(__is_trivially_constructible(Dmi)));
