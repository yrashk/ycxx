// N3096 6.5.1 and 6.5.2.2. Parentheses preserve a function designator.
int inc(int x) {
    return x + 1;
}

static int combine(int a, int b) {
    return 10 * a + b;
}

int main(void) {
    if ((inc)(2) != 3) return 1;
    return ((combine))((inc)(1), ((inc))((inc)(3))) != 25;
}
