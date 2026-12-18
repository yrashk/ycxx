// N3220 6.5.17.1p2-3. The result of a C assignment is not an lvalue.
int invalid(int value) {
    return (value = 2) = 3; //! error
}
