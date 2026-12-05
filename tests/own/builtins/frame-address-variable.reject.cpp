// The level of `__builtin_return_address` and `__builtin_frame_address` must be a constant
// expression (#2097, compatibility.toml `frame-address-level`).
// XFAIL: gcc GCC refuses a variable level only when it generates code.
void* variable(unsigned n) { return __builtin_return_address(n); } //! error
