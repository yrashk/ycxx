// N3096 6.5.2.2p2. The first argument must supply a value.
int combine(int, int);
int call(int n) {
    return combine((void)n, 2); //! error
}
