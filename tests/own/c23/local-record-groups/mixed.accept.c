// N3096 6.7.6.1. Stars and their qualifiers apply only to the adjoining name.
struct Cell { int value; };
int reserve(void) {
    struct Cell *const head, first, *volatile tail;
    struct Cell second, *cursor, last;
    return 0;
}
