// N3096 6.5.2.3. Reading an opaque pointer does not make its members visible.
struct Other;
struct Link { struct Other *next; };
void clear(struct Link *p) {
    p->next->prev = nullptr; //! error:12
}
