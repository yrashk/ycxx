// N3096 6.7.10. A parameter cannot supply a static initializer.
int *keep(int *input) {
    static int *saved = input; //! error
    return saved;
}
