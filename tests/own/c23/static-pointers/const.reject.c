// N3096 6.5.16. The pointer object itself is const.
void save(int *p) {
    static int *const fixed = {};
    fixed = p; //! error
}
