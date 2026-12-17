// N3220 6.3.2.3p3 and 6.5.3.3p2. A zero-valued local is not an integer constant expression.
int inspect(int *);
int caller(void) {
    int zero = 0;
    return inspect(zero); //! error
}
