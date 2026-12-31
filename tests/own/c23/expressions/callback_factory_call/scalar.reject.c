// N3096 6.5.2.2p1. An integer result cannot designate another function.
int number(void);
int bad(int n) {
    return number()(n);
}
//! error[ycxx]@4:20
//! error[gcc]@4:12
//! error[clang]@4:20
