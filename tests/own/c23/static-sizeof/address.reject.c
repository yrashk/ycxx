// N3096 6.6. The address of an automatic object is not an address constant.
void check(void) {
    int local = 3;
    static int *saved = &local; //! error
}
