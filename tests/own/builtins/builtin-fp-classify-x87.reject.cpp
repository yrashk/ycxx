// REQUIRES: linux
// PARITY: by design: x86-64 Linux's long double is x87 extended; Apple arm64's is binary64.
// XFAIL: clang,gcc The host compilers classify x87 values. ycxx does not compute that format yet.
int classify(long double x) {
    return __builtin_isnan(x); //! error
}
