// __builtin_frexpl takes the value and a pointer to the exponent (#1625).
long double split(long double x) {
  return __builtin_frexpl(x); //! error
}
