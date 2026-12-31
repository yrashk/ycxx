// N3096 6.5.3.4p1. The enclosing structure has a size but the bit-field cannot be measured.
struct Flags { unsigned int mode : 3; };
unsigned long bad(void) {
    struct Flags item;
    return sizeof(item.mode);
}
//! error[ycxx]@5:24
//! error[gcc]@5:18
//! error[clang]@5:18
