// [expr.comma]. A void call completes before the following read.
static void tick(int *p) {
    ++*p;
}

static int next(int *p) {
    return tick(p), *p;
}

int main() {
    int value = 41;
    if (next(&value) != 42) return 1;
    return value != 42;
}
