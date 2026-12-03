// #1911, [bit.cast]/2, [expr.const]: the 6 padding bytes of an x86-64 Linux long double give
// indeterminate bits. Only an `unsigned char` or `std::byte` may hold them, and a constant
// expression cannot read one or have one as its value.
// FLAGS: --target=x86_64-pc-linux-gnu
// XFAIL: gcc GCC selects its target without --target, and gives padding bytes the value zero
struct Raw { unsigned long long lo; unsigned short hi; unsigned char pad[6]; };
struct Words { unsigned long long lo, hi; };

constexpr Words words = __builtin_bit_cast(Words, 1.0L); //! error
constexpr Raw raw = __builtin_bit_cast(Raw, 1.0L); //! error
constexpr unsigned char padding(long double x) { return __builtin_bit_cast(Raw, x).pad[0]; }
static_assert(padding(1.0L) == 0); //! error
