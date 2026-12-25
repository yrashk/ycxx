// N3220 6.5.3.2 and 6.5.7. Even an address calculation needs a complete element type.
struct Entry;
int check(struct Entry *p) {
    struct Entry *slot = &p[1]; //! error:28
    return slot == p;
}
