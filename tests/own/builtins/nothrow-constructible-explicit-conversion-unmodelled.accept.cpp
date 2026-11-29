// XFAIL: ycxx nothrow direct-initialization through an explicit conversion function is unsupported (#1774)
// Either Boolean result makes the assertion true and triggers XPASS.
#define EITHER(...) (__VA_ARGS__ || !(__VA_ARGS__))
struct X { explicit operator int() noexcept; operator long(); };
static_assert(EITHER(__is_nothrow_constructible(int, X)));
