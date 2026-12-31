// N3220 6.5.3.4 and 6.5.17.1. The pointer designates a read-only record.
typedef signed long Tick;
struct Stamp { Tick access; };
void bad(const struct Stamp *p, Tick time) {
    p->access = time;
}
//! error[ycxx]@5:8
//! error[gcc]@5:15
//! error[clang]@5:15
