// [lex.icon] Table 8 (#3940): decimal `z`/`Z` literals have only the signed size candidate,
// so 2^63 is rejected on LP64 targets in every compatibility mode.

auto too_large_decimal = 9223372036854775808z; //! error
auto too_large_decimal_upper = 9223372036854775808Z; //! error
