// [dcl.init.aggr]. C++ designators name direct class members.
void check() {
    static int row[3] = {[0] = 7};
}
//! error[gcc]@3:26
//! error[clang]@3:26
//! error[ycxx]@3:27
//! error[ycxx]@3:34
