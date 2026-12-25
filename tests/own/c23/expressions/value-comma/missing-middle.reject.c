// N3220 6.5.18p1 and 6.5.16.
int check(int value) {
    return value ? value, : 0; //! error
}
