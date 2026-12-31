// N3096 6.5.2.4 and 6.5.6. The pointer needs a complete element type.
struct Pending;
unsigned long bad(struct Pending *p) {
    return sizeof(p++->words); //! error:20
}
//! error[gcc]@4:22
