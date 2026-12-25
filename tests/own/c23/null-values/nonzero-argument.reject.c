// N3220 6.3.2.3p3, 6.5.3.3p2 and 6.5.17.2p1.
int inspect(const void *);
int caller(void) {
    return inspect(1UL); //! error
}
