// #2630 The bitwise GNU __atomic builtins refuse a pointer object, and the address arithmetic
// takes an integer offset, as Clang 23 does. GCC 16.2 accepts both
// (docs/compatibility.toml, gnu-atomic-pointer-bitwise).
// XFAIL: gcc GCC 16.2 accepts bitwise operations on a pointer object and a pointer offset.
int* p;

void f() {
  __atomic_fetch_and(&p, 1, __ATOMIC_RELAXED);  //! error
  __atomic_or_fetch(&p, 1, __ATOMIC_RELAXED);  //! error
  __atomic_fetch_xor(&p, 1, __ATOMIC_RELAXED);  //! error
  __atomic_fetch_add(&p, p, __ATOMIC_RELAXED);  //! error
}
