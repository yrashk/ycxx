// N3096 6.3.2.1 and 6.5.16p2. The pointer itself is const.
struct Anchor { int *const target; };
void bad(struct Anchor *p, int n) {
    p->target += n;
}
//! error[ycxx]@4:8
//! error[gcc]@4:15
//! error[clang]@4:15
