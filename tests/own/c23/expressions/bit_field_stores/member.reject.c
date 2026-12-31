// N3096 6.5.16p2. The inner assignment also needs a modifiable lvalue.
struct Locked { const signed int delta : 10; int mirror; };
void bad(struct Locked *p, int n) {
    p->mirror = p->delta = n;
}
//! error[ycxx]@4:20
// XFAIL: gcc #4817 GCC 16.2 only warns for a const-qualified bit-field.
//! error[clang]@4:26
//! error[gcc]@4:26
