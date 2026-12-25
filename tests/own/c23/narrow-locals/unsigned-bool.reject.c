// N3220 6.7.3.1p2. The bool type specifier cannot be combined with unsigned.
int check(void) {
    unsigned bool flag = true; //! error
    return flag;
}
