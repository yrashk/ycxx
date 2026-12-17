// N3096 6.5.2.2p2.
int inspect(unsigned char, bool);
int caller(void) {
    return inspect(5); //! error
}
