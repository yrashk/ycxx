// [expr.cond]. Select one void arm and discard the result.
static void add(int *p, int amount) {
    *p += amount;
}

int main() {
    int n = 0;
    n ? add(&n, 2) : add(&n, 3);
    n ? add(&n, 5) : add(&n, 7);
    return n != 8;
}
