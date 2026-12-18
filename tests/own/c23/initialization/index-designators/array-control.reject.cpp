// [dcl.init.aggr] C++ designated initializers name direct class members.
void invalid() {
    int data[4] = {[0] = 7}; //! error@3:20
}
