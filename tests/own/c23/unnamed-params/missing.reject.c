// N3096 6.5.2.2p2. Even the unnamed final parameter needs an argument.
int first(int x, int) {
    return x;
}
int call(void) {
    return first(17); //! error
}
