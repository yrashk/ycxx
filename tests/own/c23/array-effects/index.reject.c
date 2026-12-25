// N3096 6.7.10. A designator must still be an integer constant expression.
void check(int n) {
    int row[3] = {[n++] = 7}; //! error
}
