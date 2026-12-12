// #3748: with RTTI, ycxx defines `__cpp_rtti` and `__GXX_RTTI` as GCC and Clang do. The pinned
// draft's feature-test table does not list them (SD-6; DECISIONS §1.5, docs/EXTENSIONS.md).
// FLAGS: --target=aarch64-linux-gnu
// ORACLE: clang
// XFAIL: gcc GCC does not support --target
__cpp_rtti __GXX_RTTI
