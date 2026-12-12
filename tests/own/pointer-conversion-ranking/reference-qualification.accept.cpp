// [over.ics.rank]/3.2.5: a reference binding yields its cv-unqualified referenced type, so
// binding `const volatile int* const&` to a temporary converted from `int*` differs from the
// conversion to `const int*` only in the qualification conversion, as the draft's example says.
// #1852
// XFAIL: clang Clang 23 finds the reference-binding pair ambiguous; -fcompat=clang follows it (docs/compatibility.toml, qualification-only-reference-binding)
int g(const int*);
int g(const volatile int* const&);

constexpr int r(const int* const&) { return 1; }
constexpr int r(const volatile int* const&) { return 2; }

int* p;
int i;
static_assert(sizeof(g(p)) == sizeof(int));
static_assert(r(&i) == 1);
