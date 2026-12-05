// A level above 65535, -1 converted to `unsigned int` included, is refused as Clang 23 refuses
// it ("outside the valid range"); each level is a load in the code (#2097, compatibility.toml
// `frame-address-level`).
// XFAIL: gcc GCC accepts any unsigned int level.
void* wrapped() { return __builtin_frame_address(-1); } //! error
void* large() { return __builtin_return_address(65536); } //! error
void* largest() { return __builtin_return_address(65535); }
