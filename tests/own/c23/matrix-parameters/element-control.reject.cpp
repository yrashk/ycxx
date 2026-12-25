// [expr.assign]. The parameter still points to const elements.
void change(const int a[][3]) {
    a[0][1] = 9; //! error
}
