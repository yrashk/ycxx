// GCC: "requested alignment '3' is not a positive power of 2"; Clang: "not a power of 2".
struct Three { char c; } __attribute__((aligned(3))); //! error
