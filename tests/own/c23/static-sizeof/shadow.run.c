// N3096 6.2.1p7. The bound sees the outer row, the initializer sees the new row.
static int row[2];

int main(void) {
    {
        static int row[sizeof row / sizeof row[0] + 1] = {sizeof row / sizeof row[0]};
        if (row[0] != 3 || row[1] || row[2]) return 1;
    }
    static int original = sizeof row / sizeof row[0];
    return original != 2;
}
