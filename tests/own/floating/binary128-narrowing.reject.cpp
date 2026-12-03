// [dcl.init.list]/7.2: a binary128 long double constant converted to float or double is narrowing
// when its value overflows, and not when it rounds or underflows (#1997).
// FLAGS: --target=aarch64-unknown-linux-gnu
// XFAIL: gcc GCC selects its target without --target
float a{1e300L}; //! error
double b{1e4000L}; //! error
double c{-0x1.fffffffffffff8p1023L}; //! error
double d{0.1L};
float e{1e-4000L};
double f{-0x1.fffffffffffff7fp1023L};
double g{__builtin_nanl("")};
constexpr long double h = 1.0L / 3;
float i{h};
