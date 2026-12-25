// N3096 6.5.1, 6.5.2.2 and 6.5.15. The last two choices share a nested condition.
static void append(int *p, int digit) {
    *p = 10 * *p + digit;
}

static void choose(int first, int second, int *out) {
    first ? ((append))(out, 1) : second ? (append)(out, 2) : (append(out, 3));
}

int main(void) {
    int n = 0;
    choose(1, 1, &n);
    choose(0, 1, &n);
    choose(0, 0, &n);
    return n != 123;
}
