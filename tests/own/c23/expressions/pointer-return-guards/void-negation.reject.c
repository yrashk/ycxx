// N3096 §6.5.3.3p1. Logical negation needs a scalar operand.
void observe(int *p);
int invalid(int *p) {
    return !observe(p);
}
//! error[ycxx]@4:13
//! error[gcc]@4:12
//! error[clang]@4:12
