// N3220 6.8.7.4p1.
int stray(int n) {
    while (n > 0)
        --n;
    break; //! error
    return n;
}
