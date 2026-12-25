// N3096 §6.5.8p2. The pointed-to object types must be compatible.
int invalid(const char *p, const int *q) {
    return p <= q; //! error@3:14
}
