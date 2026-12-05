// #2050: arm64 Darwin leaves `__cpp_exceptions` undefined until its frames have landing pads
// (#1930), so libycxx's headers take their no-exceptions paths there. Clang defines it there, and
// GCC does not support --target.
// FLAGS: --target=arm64-apple-darwin
// XFAIL: clang,gcc Clang defines __cpp_exceptions on arm64 Darwin (PARITY: #1930)
#ifdef __cpp_exceptions
#error __cpp_exceptions before arm64 Darwin has landing pads
#endif
