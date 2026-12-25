// [expr.assign]. A function cannot modify the namespace-scope const object.
static const int value = 3;

void change() {
    value = 7; //! error
}
