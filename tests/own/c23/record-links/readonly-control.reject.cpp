// [expr.ref] and [expr.ass]. The second selection designates a const subobject.
struct Link {
    const struct Link *next;
    struct Link *prev;
};
void clear(struct Link *p) {
    p->next->prev = nullptr; //! error
}
