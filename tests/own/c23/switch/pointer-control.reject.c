// N3220 6.8.5.3p1.
int select_value(int *p) {
    switch (p) { //! error
    default:
        break;
    }
    return 0;
}
