// N3096 6.5.16.1. Initialization cannot discard pointee qualification.
static const int limit = 5;
void check(void) {
    static int *p = &limit; //! error
}
