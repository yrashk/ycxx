// N3096 6.5.2.2 and 6.5.16.1. A pointer cannot implicitly initialize an int.
int take(int value);
int pass(const int *p) {
    return take(p); //! error
}
