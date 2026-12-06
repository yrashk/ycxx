// XFAIL: ycxx a conversion result that cannot bind the reference still makes the overload viable (#2841).
// Under [over.ics.ref], the int&& overload needs a viable sequence for its parameter.
struct Source { operator int&(); };
int pick(int&&);
long pick(...);
static_assert(__is_same(decltype(pick(Source{})), long));
