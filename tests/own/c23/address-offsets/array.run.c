// N3096 6.3.2.1, 6.5.6 and 6.6. The bound is also a valid one-past offset.
int row[4] = {2, 3, 5, 7};
int *end = row + sizeof row / sizeof row[0];
static int *const middle = {row + (3 - 1),};
static const int *last = (row + 4) - 1;

int main(void) {
    if (end - row != 4 || middle != row + 2 || *middle != 5) return 1;
    if (last != end - 1 || *last != 7) return 2;
    *middle = 19;
    return row[2] != 19 || *(end - 2) != 19;
}
