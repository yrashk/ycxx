// #3748: -fno-rtti leaves `__cpp_rtti` and `__GXX_RTTI` undefined, as in GCC and Clang.
// FLAGS: --target=x86_64-linux-gnu -fno-rtti
// ORACLE: clang
// XFAIL: gcc GCC does not support --target
__cpp_rtti __GXX_RTTI
