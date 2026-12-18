// N3220 6.5.7p3.
int distance(const char *left, const int *right) {
    return left - right; //! error
}
