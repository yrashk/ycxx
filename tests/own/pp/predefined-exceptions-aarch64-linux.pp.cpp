// #2050: with exceptions, ycxx defines `__cpp_exceptions` as GCC and Clang do on AArch64 Linux.
// FLAGS: --target=aarch64-linux-gnu
// ORACLE: clang
// XFAIL: gcc GCC does not support --target
__cpp_exceptions
