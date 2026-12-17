// N3220 6.8.5.3p3.
int duplicate(int value) {
    switch (value) {
    default:
        break;
    default: // error[ycxx]@+0:5 error[gcc]@+0:5 error[clang]@-2:5
        return 1;
    }
    return 0;
}
