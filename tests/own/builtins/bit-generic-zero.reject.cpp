// XFAIL: gcc GCC 16 returns the operand width for a zero operand in constant evaluation; ycxx follows Clang in spec mode and matches GCC under -fcompat=gcc (docs/compatibility.toml, constexpr-ctz-zero).
// Spec mode: without a fallback, a reached zero operand is not a constant expression, at any width.
constexpr int trailing_byte = __builtin_ctzg((unsigned char)0); //! error
constexpr int leading_word = __builtin_clzg(0u); //! error
__extension__ typedef unsigned __int128 u128;
constexpr int trailing_wide = __builtin_ctzg((u128)0); //! error
constexpr int leading_wide = __builtin_clzg((u128)0); //! error
