// N3096 §6.5.8p2. An integer null pointer constant still has integer type.
int invalid(int *p) {
    return p >= 0; //! error@3:14
}
