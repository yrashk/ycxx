// [stmt.goto]. An ordinary parameter cannot supply a label.
int bad(int leave) {
    goto leave; //! error
    return 0;
}
