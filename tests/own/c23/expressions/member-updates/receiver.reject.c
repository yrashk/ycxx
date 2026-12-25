// N3096 6.5.2.3. The left operand must point to a structure or union.
int bad(int *m) {
    return ++m->runs;
}
//! error[ycxx]@3:14
//! error[gcc]@3:15
//! error[clang]@3:15
