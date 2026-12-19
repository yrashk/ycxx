// N3096 6.8.6.4 and 6.5.16.1. Even a pointer-sized integer requires a cast.
unsigned long number(const void *p) {
    return p; //! error
}
