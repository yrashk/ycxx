// [dcl.fct] and [expr.call]. The final pointer follows an unnamed stack argument.
static int compute(int, int b, int *, int, int, int, int, int h, int, int *out) {
    *out = b + h;
    return 0;
}

int main() {
    int result = 0;
    if (compute(1, 17, nullptr, 4, 5, 6, 7, 25, 9, &result)) return 1;
    return result != 42;
}
