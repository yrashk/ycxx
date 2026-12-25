// N3096 6.5.16p2. A const element cannot be assigned to.
void change(void) {
    static const short row[2] = {1, 2};
    row[0] = 3;
}
//! error[ycxx]@4:8
//! error[gcc]@4:12
//! error[clang]@4:12
