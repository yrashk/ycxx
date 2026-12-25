// N3096 6.3.2.1p1 and 6.5.16p2.
int bump(const int *count) {
    *count += 1; //! error
    return *count;
}
