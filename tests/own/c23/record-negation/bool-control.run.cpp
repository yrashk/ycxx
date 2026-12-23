// [expr.unary.op]. Overload resolution observes the bool result.
struct Pending;
int kind(bool) { return 1; }
int kind(int) { return 2; }
int check(const Pending *p) {
    if (kind(!p) != 1) return 1;
    if (kind(!!((p))) != 1) return 2;
    return 0;
}
int main() { return check(nullptr); }
