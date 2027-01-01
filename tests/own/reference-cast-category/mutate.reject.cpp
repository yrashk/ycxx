// [expr.assign]. An lvalue referring to const int is not modifiable.
void bad(int& n) {
    static_cast<const int&>(n) = 17; //! error
}
