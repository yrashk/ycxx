// N3096 6.7.11. The condition must be a nonzero integer constant expression.
void check(int value) {
    static_assert(0, "failure");
}
//! error[ycxx]@3:19
//! error[gcc]@3:5
//! error[clang]@3:19
