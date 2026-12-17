// N3220 6.3.2.1p1 and 6.5.3.5p1.
int sum(int *const p, int *end) {
    int total = 0;
    while (p != end)
        total += *p++; //! error
    return total;
}
