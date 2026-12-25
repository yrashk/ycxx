// N3220 6.7.11p12 and 6.5.17.2p1.
int read_first(const char *start) {
    char *p = start; //! error
    return *p;
}
