// N3096 6.7.10. Overriding an initializer cannot excuse invalid operands.
void check(int *p) {
    int row[1] = {[0] = p + p, [0] = 7}; //! error
}
