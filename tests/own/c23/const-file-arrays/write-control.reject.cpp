// [expr.assign]. Elements of the const array are not modifiable.
static const int row[2] = {3, 4};

void change() {
    row[1] = 7; //! error
}
