// The alternate GNU attribute spelling also requires an empty argument list if one is present.
static inline __attribute__((__always_inline__(2))) int bump(int x) { return x + 1; } //! error
