// N3096 6.5.16.1. The return would implicitly discard the cast's qualifier.
int *restore(void *p) {
    return (const int *)p; //! error
}
