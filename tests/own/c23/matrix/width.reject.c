// N3096 6.5.6. The pointed-to arrays have incompatible constant bounds.
int check(void) {
    int left[2][3];
    int right[2][4];
    return left - right; //! error
}
