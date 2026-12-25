// N3096 6.7.10. The call requires both arguments even when its value is replaced.
int combine(int a, int b);
void check(int x) {
    int row[1] = {combine(x), [0] = x}; //! error
}
