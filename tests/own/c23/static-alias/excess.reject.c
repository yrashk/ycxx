// N3096 6.7.10. A third initializer exceeds the typedef bound.
typedef short Pair[2];
void check(void) {
    static Pair values = {1, 2, 3}; //! error:33
}
