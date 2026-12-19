// [dcl.array], [expr.sizeof]. A prior object supplies a constant type size.
int main() {
    const unsigned short width = 37;
    int data[sizeof width + 1] = {17, 25};
    if (sizeof data != 3 * sizeof(int) || data[2] != 0) return 1;
    data[2] = data[0] + data[1];
    return data[2] != 42;
}
