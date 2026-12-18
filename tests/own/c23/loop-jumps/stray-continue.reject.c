// N3220 6.8.7.3p1.
int stray(int n) {
    if (n)
        continue; //! error
    return n;
}
