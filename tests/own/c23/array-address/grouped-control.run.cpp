// [expr.unary.op] and [expr.sizeof]. The address designates the complete array.
int main() {
    int a[3] = {3, 5, 7};
    if (sizeof *(&a) != sizeof a) return 1;
    (*(&(a)))[1] = 11;
    return a[1] != 11;
}
