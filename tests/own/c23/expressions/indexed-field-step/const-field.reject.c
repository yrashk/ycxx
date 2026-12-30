// N3096 6.5.3.1p1. A mutable record may have a read-only member.
struct Fixed { const int level; };
int bad(struct Fixed *base) {
    return --base[1].level;
}
//! error[ycxx]@4:22
//! error[gcc]@4:12
//! error[clang]@4:12
