// N3220 6.5.17.1. The field is read-only even through a mutable pointer.
struct Meter { const int total; };
int bad(struct Meter *m) {
    return m->total += 1;
}
//! error[ycxx]@4:15
//! error[gcc]@4:21
//! error[clang]@4:21
