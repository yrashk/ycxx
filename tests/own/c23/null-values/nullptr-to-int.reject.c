// N3220 6.5.3.3p2 and 6.5.17.2p1.
int number(int);
int caller(void) {
    return number(nullptr); //! error
}
