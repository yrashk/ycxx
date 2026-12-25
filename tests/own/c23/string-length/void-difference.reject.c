// N3220 6.5.7p3. The pointed-to type must be complete.
int distance(void *left, void *right) {
    return left - right; //! error
}
