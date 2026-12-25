// [cpp.replace] and [expr.call]. Grouping suppresses function-like macro invocation.
static int scale(int n) {
    return n * 3;
}

#define scale(n) ((n) + 1)

int main() {
    return ((scale))(scale(4)) != 15;
}
