// N3096 6.6 and 6.7.10. Scale array offsets before storing the fixed pointers.
static int row[4] = {2, 3, 5, 7};
static int *const positions[] = {row, row + 2, &row[1], row + 4};

int main(void) {
    if (*positions[0] != 2 || *positions[1] != 5 || *positions[2] != 3) return 1;
    if (positions[3] - positions[0] != 4) return 2;
    *positions[1] = 11;
    return row[2] != 11;
}
