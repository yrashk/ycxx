// [expr.unary.op], [expr.log.and] and [expr.log.or]. C++ logical results are bool.
static int kind(bool) { return 1; }
static int kind(int) { return 2; }

int main() {
    int n = 0;
    if (kind(!nullptr) != 1) return 1;
    if (kind(nullptr && ++n) != 1 || n != 0) return 2;
    if (kind(nullptr || ++n) != 1 || n != 1) return 3;
    return nullptr ? 4 : 0;
}
