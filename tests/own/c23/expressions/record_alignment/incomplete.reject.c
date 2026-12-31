// N3096 6.5.3.4. A later definition cannot supply alignment here.
struct Pending;
unsigned long bad(void) {
    return alignof(struct Pending);
}
struct Pending { int tag; };
//! error[ycxx]@4:27
//! error[gcc]@4:20
//! error[clang]@4:12
