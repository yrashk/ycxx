// [expr.sizeof] and [dcl.array]. Each bound multiplies the element size.
int main() {
    if (sizeof(int[3]) != 3 * sizeof(int)) return 1;
    if (sizeof(short[2][3]) != 6 * sizeof(short)) return 2;
    return sizeof(char *[4]) != 4 * sizeof(char *);
}
