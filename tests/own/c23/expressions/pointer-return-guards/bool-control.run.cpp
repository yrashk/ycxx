// [expr.unary.op], [expr.log.and], [expr.log.or]. C++ yields bool.
int kind(bool) { return 1; }
int kind(int) { return 2; }

int main() {
    int value = 0;
    int *p = &value;
    if (kind(!p) != 1) return 1;
    if (kind(p && p) != 1) return 2;
    if (kind(p || p) != 1) return 3;
    return 0;
}
