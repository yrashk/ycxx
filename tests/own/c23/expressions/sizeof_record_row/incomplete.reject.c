// N3096 6.5.2.1. A pointer to an incomplete type cannot be subscripted.
struct Opaque;
unsigned long bad(struct Opaque *rows) {
    return sizeof(rows[0]);
}
//! error[ycxx]@4:23
//! error[gcc]@4:23
//! error[gcc]@4:18
//! error[clang]@4:23
