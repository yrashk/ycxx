// [expr.assign]. Subscripting does not remove const.
void change() {
    const int rows[2][2] = {{1}, {2}};
    rows[0][1] = 4; //! error
}
