// N3096 6.7p3. Equivalent declarations repeat the same non-VM types.
typedef int *Cursor, Count, *const Anchor;
typedef signed int Count, *Cursor, *const Anchor;

void check(void) {
    typedef int *Local, *const Fixed;
    typedef const Local Fixed;
    typedef int *Local;
}
