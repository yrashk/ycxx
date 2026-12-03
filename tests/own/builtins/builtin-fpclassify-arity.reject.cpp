// __builtin_fpclassify takes five results and the operand (#1625).
int classify(double x) {
  return __builtin_fpclassify(0, 1, 2, 3, x); //! error
}
