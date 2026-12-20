// N3096 6.5.16.1. Conversion to void pointer cannot implicitly discard const.
void *expose(const int *p) {
    return p; //! error:12
}
