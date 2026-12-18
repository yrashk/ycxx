// N3096 6.5.16p2. The pointer itself is const.
int check(void) {
    int *const fixed = 0;
    fixed = nullptr; //! error
    return 0;
}
