// [expr.assign]. The selected element is const.
static const int data[2][3] = {{2}, {3, 5, 7}};

void clear() {
    data[1][0] = 0; //! error
}
