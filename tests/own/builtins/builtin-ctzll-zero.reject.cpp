// Spec mode: a reached zero operand is not a constant expression.
constexpr int trailing_zeros_of_zero = __builtin_ctzll(0ULL); //! error
