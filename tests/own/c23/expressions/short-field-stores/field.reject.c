// N3220 6.3.2.1 and 6.5.17.1. A mutable receiver may have a const field.
struct Locked { const short delta; };
int invalid(struct Locked *p) {
    p->delta = 2;
    return 0;
}
//! error[ycxx]@4:8
//! error[gcc]@4:14
//! error[clang]@4:14
