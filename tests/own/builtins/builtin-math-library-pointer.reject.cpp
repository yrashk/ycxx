// __builtin_modfl stores the integral part through a long double*, not a double* (#1625).
long double split(long double x, double* whole) {
  return __builtin_modfl(x, whole); //! error
}
