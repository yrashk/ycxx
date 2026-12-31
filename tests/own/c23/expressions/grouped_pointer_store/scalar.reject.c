// N3096 6.5.2.3p2. The receiver must point to a structure or union.
void bad(int *p) {
    (p)->reading = 0;
}
//! error[ycxx]@3:10
//! error[gcc]@3:8
//! error[clang]@3:8
