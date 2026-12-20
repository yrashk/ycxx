// N3096 6.5.16. The integer is const through both pointer levels.
void check(const int **q) {
    **q = 3; //! error
}
