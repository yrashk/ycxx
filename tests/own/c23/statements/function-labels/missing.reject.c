// N3096 6.2.1, 6.2.3 and 6.8.6.1. Neither the other function's label nor the parameter suffices.
int first(void) {
leave:
    return 0;
}
int bad(int leave) {
    goto leave;
    return 0;
}
//! error[ycxx]@7:10
//! error[gcc]@7:5
//! error[clang]@7:10
