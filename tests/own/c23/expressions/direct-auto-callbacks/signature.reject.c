// N3096 6.7.10 and 6.5.16.1. The parameter lists disagree.
// FLAGS: -pedantic-errors
int combine(int, int);
int bad(int n) {
    int (*op)(int) = combine;
    return op(n);
}
//! error[ycxx]@5:22
//! error[gcc]@5:22
//! error[clang]@5:11
