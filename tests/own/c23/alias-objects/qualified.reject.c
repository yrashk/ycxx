// N3096 6.7.3p10. Applying const to the array alias qualifies its elements.
typedef int Pair[2];
void check(void) {
    const Pair values = {1, 2};
    values[0] = 3; //! error
}
