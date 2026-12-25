// N3096 6.7.10. Each initializer can use the preceding declarator.
static int check(int input) {
    int first = {input + 1}, second = {first * 2,}, zero = {};
    int saved = {input = second,};
    if (zero || saved != second || input != second) return 1;
    return first != 6 || second != 12;
}

int main(void) {
    return check(5);
}
