// N3096 6.5.2.4p1. The pointer member cannot be incremented.
struct Fixed { int *const cursor; };
void bad(struct Fixed *p, int x) {
    *p->cursor++ = x;
}
//! error[ycxx]@4:15
//! error[gcc]@4:15
//! error[clang]@4:15
