// N3096 6.7. A local object and a typedef cannot share a name in one scope.
void check(void) {
    int Row;
    typedef int Item, Row[2]; //! error:23
}
