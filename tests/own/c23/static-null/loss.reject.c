// N3096 6.5.16.1. A null pointer value of type const void * retains const.
void check(void) {
    static int *p = (const void *)0; //! error
}
