// N3220 6.3.1.2, 6.5.5 and 6.7.3.3. Conversion into the completed type normalizes nonzero values.
// XFAIL: clang #3840 Clang rejects the assertions for nonzero even operands.
enum Switch : bool { off, on };
static_assert((enum Switch)0 == off);
static_assert((enum Switch)3 == on);
static_assert((enum Switch)8 == on);
static_assert((enum Switch)-4 == on);
