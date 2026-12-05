// __builtin_fpclassify classifies its last argument, which must be floating (#1625).
int classify(int x) {
  return __builtin_fpclassify(0, 1, 2, 3, 4, x); //! error
}
