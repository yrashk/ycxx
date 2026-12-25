// [expr.comma]. The grouped comma expression supplies one integer argument.
static void twice(int *p) {
    *p *= 2;
}

static int combine(int a, int b) {
    return 10 * a + b;
}

int main() {
    int n = 3;
    int result = combine((((void)++n), (twice(&n)), n), 2);
    return n != 8 || result != 82;
}
