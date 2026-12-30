// N3096 6.5.3.1. The member is const even though the receiver is mutable.
struct Frozen { const unsigned short small; };
int bad(struct Frozen *p) {
    return ++p->small;
}
//! error[ycxx]@4:17
//! error[gcc]@4:12
//! error[clang]@4:12
