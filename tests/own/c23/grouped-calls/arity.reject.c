// N3096 6.5.2.2. The prototype still requires two arguments.
int combine(int a, int b);

int check(void) {
    return ((combine))(7); //! error
}
