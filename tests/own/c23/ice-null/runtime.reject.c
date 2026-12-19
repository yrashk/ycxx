// N3096 6.3.2.3p3 and 6.5.15p3. A runtime subtraction lacks constant operands.
int *choose(int pick, int *p, int n) {
    return pick ? p : n - n; //! error:17
}
