// -fcompat=clang: Clang 23 does not apply [over.ics.rank]/3.2.5 between a reference binding and
// a conversion that binds no reference (docs/compatibility.toml,
// qualification-only-reference-binding). #1852
// FLAGS: -fcompat=clang
// XFAIL: gcc GCC 16.2 selects g(const int*), as the draft does
int g(const int*);
int g(const volatile int* const&);

constexpr int r(const int* const&) { return 1; }
constexpr int r(const volatile int* const&) { return 2; }

int* p;
int i;
int k = g(p); //! error
static_assert(r(&i) == 1);
