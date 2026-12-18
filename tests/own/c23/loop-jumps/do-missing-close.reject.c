// N3220 6.8.6.1p1.
int test(int n) {
    do { --n; } while (n > 0; //! error
    return n; //! error[gcc]@4:14
} //! error[gcc]@5:1
