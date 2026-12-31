// N3096 6.5.6 and 6.5.16.2p1. Pointer arithmetic requires a complete object type.
// FLAGS: -pedantic-errors
struct Erased { void *data; };
void bad(struct Erased *p, int n) {
    p->data += n;
}
//! error[ycxx]@5:13
//! error[gcc]@5:13
//! error[clang]@5:13
