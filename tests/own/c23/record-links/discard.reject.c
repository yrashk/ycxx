// N3096 6.5.16.1. Assigning to a mutable pointer cannot remove pointee const.
struct Link { struct Link *next; };
void change(struct Link *p, const struct Link *other) {
    p->next = other;
}
//! error[ycxx]@4:15
//! error[gcc]@4:13
//! error[clang]@4:13
