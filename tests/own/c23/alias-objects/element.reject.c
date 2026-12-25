// N3096 6.5.16p2. The element remains const after array-to-pointer conversion.
typedef const int Pair[2];
void check(void) {
    Pair values = {1, 2};
    *values = 3; //! error
}
