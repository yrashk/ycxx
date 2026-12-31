// N3096 6.3.2.1 and 6.5.2.4p1. An array member cannot be incremented.
struct Group { int readings[2]; };
int bad(struct Group *base) {
    base[0].readings++;
    return 0;
}
//! error[ycxx]@4:13
//! error[gcc]@4:21
//! error[clang]@4:21
