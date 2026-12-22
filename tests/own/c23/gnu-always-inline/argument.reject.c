// GNU always_inline does not take an argument.
static inline __attribute__((always_inline(1))) int bump(int x) { return x + 1; } //! error
