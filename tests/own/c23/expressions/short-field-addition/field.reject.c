// N3220 6.5.17.1. The signed field is const even through a mutable pointer.
struct Locked { const short delta; };
int invalid(struct Locked *p) {
    p->delta += 1;
    return 0;
}
//! error[ycxx]@4:8
//! error[gcc]@4:14
//! error[clang]@4:14
