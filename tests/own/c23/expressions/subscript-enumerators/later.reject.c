// N3096 6.2.1 and 6.7.2.2. A later enumerator is not yet visible.
void bad(short *p, int pos) {
    p[pos & (Extent - 1)] = 17; //! error:14
}
enum { Extent = 8 };
