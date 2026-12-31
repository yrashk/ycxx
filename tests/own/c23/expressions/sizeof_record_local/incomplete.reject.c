// N3096 6.5.3.4p1. The expression designates a type completed only after this use.
struct Pending;
unsigned long bad(struct Pending *p) {
    return sizeof(*p);
}
struct Pending { int code; };
//! error[ycxx]@4:20
//! error[gcc]@4:18
//! error[clang]@4:18
