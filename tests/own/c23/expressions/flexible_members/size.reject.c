// N3096 6.5.3.4 and 6.7.2.1. Only the enclosing structure is complete.
struct Frame { int length; char text[]; };
unsigned long bad(struct Frame *p) {
    return sizeof(p->text);
}
//! error[ycxx]@4:22
//! error[gcc]@4:18
//! error[clang]@4:18
