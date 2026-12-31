// N3096 6.5.2.3p2. The tag has no visible member declarations yet.
struct Pending;
void bad(struct Pending *p) {
    (p)->reading = 0;
}
//! error[ycxx]@4:10
//! error[gcc]@4:8
//! error[clang]@4:8
