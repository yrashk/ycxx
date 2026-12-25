// N3096 6.5.2.2. The second argument needs a value even with nested groups.
int combine(int a, int b);
int check(int n) {
    return combine(2, (((void)n))); //! error
}
