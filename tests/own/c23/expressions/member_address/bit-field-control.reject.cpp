// [expr.unary.op]. A bit-field has no address.
struct Flags { unsigned int mode : 3; };
unsigned int *bad(Flags *p) {
    return &p->mode; //! error
}
