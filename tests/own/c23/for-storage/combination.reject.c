// N3096 6.7.1. A typedef declaration cannot also specify static storage.
void check(void) {
    for (typedef static int T; 0; ) {} //! error
}
