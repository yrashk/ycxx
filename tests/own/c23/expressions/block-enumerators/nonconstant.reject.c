// N3096 6.7.2.2. A parameter value is not an integer constant expression.
int invalid(int n) {
    enum { Count = n };
    return Count;
}
//! error[ycxx]@3:20
//! error[gcc]@3:12
//! error[clang]@3:20
