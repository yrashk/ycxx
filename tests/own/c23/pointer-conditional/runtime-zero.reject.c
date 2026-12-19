// N3096 6.3.2.3p3 and 6.5.15p3. A variable is not a null pointer constant.
int *choose(int pick, int *p) {
    int zero = 0;
    return pick ? zero : p; //! error
}
