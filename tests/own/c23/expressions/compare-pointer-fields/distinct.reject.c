// N3096 6.5.8p2. The pointed-to integer types are incompatible.
// FLAGS: -pedantic-errors
struct Mixed { unsigned char *cursor; int *end; };
int bad(struct Mixed *p) {
    return p->cursor < p->end; //! error:22
}
