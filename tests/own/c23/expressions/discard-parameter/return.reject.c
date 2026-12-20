// N3096 6.3.2.2 and 6.8.6.4. The type of the last operand is void.
int next(int n) {
    return (void)++n, (void)n; //! error
}
