// N3096 6.5.2.3. The pointer conversion does not complete the record.
struct Pending;
int bad(void *ctx) {
    struct Pending *p = (struct Pending *)ctx;
    return p->value;
}
//! error[ycxx]@5:12
//! error[gcc]@5:13
//! error[clang]@5:13
