// N3096 6.3.2.3p3 and 6.7.10p12. A local object is not an integer constant expression.
int check(void) {
    int zero = 0;
    int *p = zero; //! error
    return 0;
}
