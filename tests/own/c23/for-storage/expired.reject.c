// N3096 6.8.5.3. The name expires at the end of the loop despite static storage.
int check(void) {
    for (static int i = 1; i < 3; ++i) {}
    return i; //! error
}
