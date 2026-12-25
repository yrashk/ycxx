// [expr.assign]. A const row pointer cannot be reassigned.
void skip(int (*const a)[3]) {
    a = a + 1; //! error
}
