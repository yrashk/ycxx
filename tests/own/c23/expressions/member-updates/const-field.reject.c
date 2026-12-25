// N3096 6.5.3.1. The member itself is read-only.
struct Machine { const int runs; };
int bad(struct Machine *m) {
    return --m->runs;
}
//! error[ycxx]@4:17
//! error[gcc]@4:12
//! error[clang]@4:12
