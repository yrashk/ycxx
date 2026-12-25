// N3096 6.5.2.3 and 6.5.16. The second selection designates a const subobject.
struct Link {
    const struct Link *next;
    struct Link *prev;
};
void clear(struct Link *p) {
    p->next->prev = nullptr;
}
//! error[ycxx]@7:14
//! error[gcc]@7:19
//! error[clang]@7:19
