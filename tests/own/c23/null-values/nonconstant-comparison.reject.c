// N3220 6.3.2.3p3 and 6.5.10p2.
int inspect(int *p) {
    int zero = 0;
    return zero != p; //! error
}
