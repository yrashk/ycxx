// [lex.icon] Table 8 (#3940) on ILP32 wasm32: decimal `z` above 2^31-1 and nondecimal `z` or
// `uz` above 2^32-1 are rejected.
// FLAGS: --target=wasm32-unknown-unknown
// XFAIL: gcc GCC selects its target without --target

auto decimal_overflow = 2147483648z; //! error
auto nondecimal_overflow = 0x100000000z; //! error
auto unsigned_overflow = 4294967296uz; //! error
