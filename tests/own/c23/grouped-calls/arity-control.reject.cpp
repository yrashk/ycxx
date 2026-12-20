// [expr.call]. The grouped designator still requires two arguments.
int combine(int a, int b);

int check() {
    return (combine)(7); //! error
}
