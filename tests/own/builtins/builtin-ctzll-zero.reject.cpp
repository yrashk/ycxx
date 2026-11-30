// XFAIL: gcc GCC 16 returns 64 for a zero operand in constant evaluation; ycxx follows Clang in spec mode and matches GCC under -fcompat=gcc (docs/compatibility.toml, constexpr-ctz-zero).
// Spec mode: a reached zero operand is not a constant expression.
constexpr int trailing_zeros_of_zero = __builtin_ctzll(0ULL); //! error
