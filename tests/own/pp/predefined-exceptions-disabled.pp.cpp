// #2050: -fno-exceptions leaves `__cpp_exceptions` undefined, as in GCC and Clang.
// FLAGS: --target=x86_64-linux-gnu -fno-exceptions
// ORACLE: clang
// XFAIL: gcc GCC does not support --target
__cpp_exceptions
