// N3096 6.5.3.2p4 and 6.5.2.2p1. The dereferenced field designates an integer.
struct Slot { int *handler; };
int bad(struct Slot *p, int n) {
    return (*p->handler)(n);
}
//! error[ycxx]@4:17
//! error[gcc]@4:13
//! error[clang]@4:25
