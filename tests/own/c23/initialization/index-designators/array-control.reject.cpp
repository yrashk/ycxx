// [dcl.init.aggr] C++ designated initializers name direct class members.
void invalid() {
    int data[4] = {[0] = 7};
}
//! error[gcc]@3:20
//! error[clang]@3:20
//! error[ycxx]@3:21
//! error[ycxx]@3:28
