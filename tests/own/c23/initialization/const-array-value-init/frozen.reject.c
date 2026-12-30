// N3096 6.3.2.1p3 and 6.5.16p2. Conversion preserves the element qualifier.
struct Frozen { const int values[3]; };
int bad(void) {
    struct Frozen r = {};
    r.values[1] = 7; //! error:17
    return 0;
}
