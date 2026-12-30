// N3096 6.3.2.1 and 6.5.16. The inner assignment needs a modifiable member.
struct Frozen { unsigned long wide; const unsigned int small; };
int bad(struct Frozen *p) {
    p->wide = p->small = 0;
    return 0;
}
//! error[ycxx]@4:18
//! error[gcc]@4:24
//! error[clang]@4:24
