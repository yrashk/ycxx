// #2050: with exceptions, ycxx defines `__cpp_exceptions` as GCC and Clang do on x86-64 Linux. The
// pinned draft's feature-test table does not list it (DECISIONS §1.5, docs/EXTENSIONS.md).
// FLAGS: --target=x86_64-linux-gnu
// ORACLE: clang
// XFAIL: gcc GCC does not support --target
__cpp_exceptions
