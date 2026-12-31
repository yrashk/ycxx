// N3096 6.5.3.2p1. Unary address-of cannot designate a bit-field.
struct Flags { unsigned int mode : 3; };
unsigned int *bad(struct Flags *p) {
    return &p->mode;
}
//! error[ycxx]@4:16
//! error[gcc]@4:12
//! error[clang]@4:12
