// N3096 6.5.2.3 and 6.5.2.5. A scalar compound literal has no members.
typedef int Scalar;
int bad(void) {
    return (Scalar){7}.value;
}
//! error[ycxx]@4:13
//! error[gcc]@4:23
//! error[clang]@4:23
