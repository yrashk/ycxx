// N3096 6.7.10p3. The typedef fixes the number of elements.
typedef int Pair[2];
void check(void) {
    Pair values = {1, 2, 3}; //! error:26
}
