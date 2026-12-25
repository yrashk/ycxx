// [expr.assign]. The pointer itself is const.
void check() {
    int a[2], b[2];
    int (*const p)[2] = &a;
    p = &b; //! error
}
