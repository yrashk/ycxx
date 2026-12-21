// N3096 6.7.3 and 6.7.8. Preserve an existing element qualifier.
int main(void) {
    typedef const int Row[3];
    typedef Row View;
    static View cells = {4, 5};
    const int *p = cells;
    return p[0] != 4 || p[1] != 5 || p[2];
}
