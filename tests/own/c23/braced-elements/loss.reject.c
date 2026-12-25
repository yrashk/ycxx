// N3096 6.7.10. Braces do not permit removing the pointee qualifier.
void check(const int *p) {
    int *items[2] = {{}, {p}}; //! error
}
