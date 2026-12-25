// [expr.sizeof] and [expr.comma]. Only the final type determines the size.
int main() {
    int n = 3;
    int data[1 + sizeof((void)++n, (char)0)] = {5, 7};
    return n != 3 || sizeof data != 2 * sizeof(int) || data[1] != 7;
}
