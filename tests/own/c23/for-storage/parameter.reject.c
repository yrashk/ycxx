// N3096 6.7.10. A static initializer cannot read a parameter.
void check(int input) {
    for (static int i = input; i < 2; ++i) {} //! error
}
