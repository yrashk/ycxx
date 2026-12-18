// N3220 6.8.5.3p3.
int duplicate(int value) {
    switch (value) {
    default:
        break;
    default:
        return 1;
    }
    return 0;
}
//! error[ycxx]@6:5
//! error[gcc]@6:5
//! error[clang]@4:5
