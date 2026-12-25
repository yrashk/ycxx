// N3096 6.5.17p3. The grouped expression supplies one argument.
static void advance(int *p) {
    *p += 1;
}

static int combine(int a, int b) {
    return 10 * a + b;
}

int main(void) {
    int n = 2;
    int first = (advance(&n), n), second = 5;
    if (combine((advance(&n), n), second) != 45) return 1;
    if (n != 4 || first != 3) return 2;
    return 0;
}
