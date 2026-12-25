// N3096 6.2.1p7. Each declarator is complete before its initializer.
int main(void) {
    static int size = sizeof size, next = sizeof size + sizeof next;
    static int row[3] = {sizeof row, sizeof row[0], sizeof next};
    if (size != sizeof(int) || next != 2 * sizeof(int)) return 1;
    if (row[0] != 3 * sizeof(int) || row[1] != size) return 2;
    return row[2] != size;
}
