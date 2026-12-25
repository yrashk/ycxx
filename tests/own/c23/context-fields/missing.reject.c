// N3220 6.5.3.3–4. Member lookup occurs on the actual argument's receiver.
struct Record { void *context; };
int observe(const void *);
int direct(struct Record *p) {
    return observe(p->other);
}
//! error[ycxx]@5:23
//! error[gcc]@5:21
//! error[clang]@5:23
