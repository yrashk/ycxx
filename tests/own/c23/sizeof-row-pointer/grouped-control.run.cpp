// [expr.sizeof] and [dcl.array]. A pointer can refer to an entire row.
typedef int Row[3];
int main() {
    Row data = {};
    if (sizeof(int (*)[3]) != sizeof &data) return 1;
    if (sizeof(Row *) != sizeof &data) return 2;
    return sizeof(int *[3]) != 3 * sizeof(int *);
}
